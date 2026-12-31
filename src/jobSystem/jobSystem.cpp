#include "jobSystemIncludes.h"

// Creates the TLS abstraction with pAllocator. It starts no worker.
// To create the fibers and start the workers, call Initialize().
JobSystem::JobSystem(CpuHeapAllocator* pAllocator)
{
	Clear();

	m_pAllocator = pAllocator;
	if (!m_pAllocator)
	{
		DebugLogError(
			"{}: JobSystem needs an allocator",
			__FUNCTION__
		);

		return;
	}

	m_pThreadLocal = m_pAllocator->NewObject<JobSystemThreadLocal>(m_pAllocator);
}

// Releases the job system through Release()
JobSystem::~JobSystem()
{
	if (!Release())
	{
		std::abort();
	}
}

// Sets all members to their empty values. Stops no worker and frees nothing.
b8 JobSystem::Clear()
{
	m_pAllocator		= nullptr;
	m_pThreadLocal		= nullptr;
	m_pWorkerStates		= nullptr;
	m_workerThreadCount	= 0;
	m_ppFibers			= nullptr;
	m_pFiberWaiters		= nullptr;
	m_fiberCount		= 0;
	m_pCounters			= nullptr;
	m_counterCount		= 0;
	m_isInitialized		= false;
	m_isQuitRequested.store(false, std::memory_order_relaxed);
	m_sleepingWorkerCount.store(0, std::memory_order_relaxed);
	m_fiberWaitWorkerCount.store(0, std::memory_order_relaxed);
	m_fiberWaitEpoch.store(0, std::memory_order_relaxed);
	m_threadLockCount.store(0, std::memory_order_relaxed);
	m_wakeEpoch.store(0, std::memory_order_relaxed);
	m_startReportCount.store(0, std::memory_order_relaxed);
	m_startFailCount.store(0, std::memory_order_relaxed);

	return true;
}

// Stops the job system and frees all its memory.
// Asks the workers to stop and joins them. Then it deletes the threads, the fibers, the counters and the queues.
// Call it only when no job runs and no fiber waits. Fibers on a wait list are lost.
// If a worker does not stop, it keeps all resources. The caller must keep this object and its heap alive.
b8 JobSystem::Release()
{
	// Worker threads first: no fiber runs after this. Workers that sleep wake up and see the quit request.
	m_isQuitRequested.store(true, std::memory_order_release);
	m_wakeEpoch.fetch_add(1, std::memory_order_release);
	m_wakeEpoch.notify_all();

	b8 isEachWorkerStopped = true;
	if (m_pWorkerStates)
	{
		for (u32 workerIndex = 0; workerIndex < m_workerThreadCount; ++workerIndex)
		{
			WorkerThread* pThread = m_pWorkerStates[workerIndex].m_pThread;
			if (pThread && !pThread->JoinThread())
			{
				LogError(
					"{}: Worker {} did not stop",
					__FUNCTION__,
					workerIndex
				);

				isEachWorkerStopped = false;
			}
		}
	}

	// A worker that still runs can use all members: free nothing
	if (!isEachWorkerStopped)
	{
		LogError(
			"{}: Workers still run. The job system memory stays allocated",
			__FUNCTION__
		);

		return false;
	}

	// Release the key before the worker states. All worker threads have stopped.
	if (m_pThreadLocal)
	{
		if (!m_pThreadLocal->Release())
		{
			return false;
		}

		if (!m_pAllocator->DeleteObject(m_pThreadLocal))
		{
			return false;
		}

		m_pThreadLocal = nullptr;
	}

	// After an incomplete Initialize, some objects do not exist
	b8 isReleased = true;
	if (m_pAllocator && m_pWorkerStates)
	{
		for (u32 workerIndex = 0; workerIndex < m_workerThreadCount; ++workerIndex)
		{
			WorkerState& workerState = m_pWorkerStates[workerIndex];
			if (workerState.m_pThread)
			{
				isReleased = m_pAllocator->DeleteObject(workerState.m_pThread) && isReleased;
			}

			if (workerState.m_pThreadFiber)
			{
				isReleased = m_pAllocator->DeleteObject(workerState.m_pThreadFiber) && isReleased;
			}
		}

		isReleased = m_pAllocator->DeleteArray(m_pWorkerStates, m_workerThreadCount) && isReleased;
	}

	// Pool fibers
	if (m_pAllocator && m_ppFibers)
	{
		for (u32 fiberIndex = 0; fiberIndex < m_fiberCount; ++fiberIndex)
		{
			if (m_ppFibers[fiberIndex])
			{
				isReleased = m_pAllocator->DeleteObject(m_ppFibers[fiberIndex]) && isReleased;
			}
		}

		isReleased = m_pAllocator->DeleteArray(m_ppFibers, m_fiberCount) && isReleased;
	}

	if (m_pAllocator && m_pFiberWaiters)
	{
		isReleased = m_pAllocator->DeleteArray(m_pFiberWaiters, m_fiberCount) && isReleased;
	}

	// Counters and queues
	if (m_pAllocator && m_pCounters)
	{
		isReleased = m_pAllocator->DeleteArray(m_pCounters, m_counterCount) && isReleased;
	}

	isReleased = m_jobQueue.Release() && isReleased;
	isReleased = m_freeFibers.Release() && isReleased;
	isReleased = m_readyFibers.Release() && isReleased;
	isReleased = m_freeCounters.Release() && isReleased;

	if (!isReleased)
	{
		LogError(
			"{}: Job system release had errors",
			__FUNCTION__
		);
	}
	else if (m_isInitialized)
	{
		DebugLog(
			"{}: Job system released",
			__FUNCTION__
		);
	}

	Clear();

	return isReleased;
}

// Starts the job system: creates the queues, the fibers, the counters and the worker threads.
// Order: core list, main thread core lock, TLS key, queues, fibers, counters, then worker threads.
// Zero values in desc use the defaults. The main thread and worker 0 get the first available core. Worker i gets the available core i.
// With more workers than cores, the cores repeat, and two workers share a core. Then the function logs a warning.
// If a step fails, it releases all that it made. Then delete the object.
b8 JobSystem::Initialize(const JobSystemCreationDesc& desc)
{
	if (m_isInitialized || !m_pAllocator)
	{
		DebugLogError(
			"{}: Needs an allocator and no earlier Initialize",
			__FUNCTION__
		);

		return false;
	}

	// Core list
	u32 coreIndices[maxCoreCount]{};
	const u32 coreCount = WorkerThread::GetAvailableCores(coreIndices, maxCoreCount);
	if (coreCount == 0)
	{
		LogError(
			"{}: No available core",
			__FUNCTION__
		);

		return false;
	}

	// Settings
	const u32 workerThreadCount		= desc.m_workerThreadCount != 0 ? desc.m_workerThreadCount : coreCount;
	const u32 fiberCount			= desc.m_fiberCount != 0 ? desc.m_fiberCount : defaultFiberCount;
	const u64 stackSizeInBytes		= desc.m_fiberStackSizeInBytes != 0 ? desc.m_fiberStackSizeInBytes : defaultFiberStackSizeInBytes;
	const u32 jobQueueCapacity		= desc.m_jobQueueCapacity != 0 ? desc.m_jobQueueCapacity : defaultJobQueueCapacity;
	const u32 counterCount			= desc.m_jobCounterCount != 0 ? desc.m_jobCounterCount : defaultJobCounterCount;

	// Each worker needs a loop fiber and a spare fiber for a job that waits
	if (fiberCount < workerThreadCount * 2)
	{
		DebugLogError(
			"{}: {} fibers is not enough for {} workers. Use at least {}",
			__FUNCTION__,
			fiberCount,
			workerThreadCount,
			workerThreadCount * 2
		);

		return false;
	}

	if (workerThreadCount > coreCount)
	{
		LogWarning(
			"{}: {} workers on {} cores. Some workers share a core",
			__FUNCTION__,
			workerThreadCount,
			coreCount
		);
	}

	// Main thread core lock
	if (!WorkerThread::LockCurrentThreadToCore(coreIndices[0]))
	{
		LogError(
			"{}: Main thread lock to core {} failed",
			__FUNCTION__,
			coreIndices[0]
		);

		return false;
	}

	m_workerThreadCount = workerThreadCount;

	// TLS key
	if (!m_pThreadLocal || !m_pThreadLocal->Initialize())
	{
		LogError(
			"{}: Worker TLS creation failed",
			__FUNCTION__
		);

		Release();

		return false;
	}

	// Queues
	const b8 isQueueCreated = m_jobQueue.Initialize(m_pAllocator, jobQueueCapacity) && m_readyFibers.Initialize(m_pAllocator, fiberCount);
	if (!isQueueCreated)
	{
		LogError(
			"{}: Job queue creation failed",
			__FUNCTION__
		);

		Release();

		return false;
	}

	// Fibers
	if (!CreateFibers(fiberCount, stackSizeInBytes))
	{
		LogError(
			"{}: Fiber creation failed",
			__FUNCTION__
		);

		Release();

		return false;
	}

	// Counters
	if (!CreateCounters(counterCount))
	{
		LogError(
			"{}: Counter creation failed",
			__FUNCTION__
		);

		Release();

		return false;
	}

	// Worker threads
	if (!StartWorkerThreads(coreIndices, coreCount))
	{
		LogError(
			"{}: Worker thread start failed",
			__FUNCTION__
		);

		Release();

		return false;
	}

	// Each worker reports if it started its loop
	if (!WaitForWorkerStart())
	{
		LogError(
			"{}: {} of {} workers did not start",
			__FUNCTION__,
			m_startFailCount.load(std::memory_order_acquire),
			m_workerThreadCount
		);

		Release();

		return false;
	}

	m_isInitialized = true;

	DebugLog(
		"{}: {} workers, main thread on core {}, {} fibers, {} counters",
		__FUNCTION__,
		m_workerThreadCount,
		coreIndices[0],
		fiberCount,
		counterCount
	);

	return true;
}

// Gives jobCount jobs to the workers and returns before the jobs are complete. Use the counter to wait for them.
// Takes a counter from the pool and sets it to jobCount. Then it pushes each job to the job queue and wakes workers that sleep.
// The caller owns the counter. Free it with WaitForCounterAndFree() or FreeCounter().
// ppCounter can be nullptr for jobs that nobody waits for.
// If the job queue is full, the function spins until a worker takes a job. Make the job queue large enough.
b8 JobSystem::RunJobs(const JobDecl* pJobDecls, const u32 jobCount, JobCounter** ppCounter)
{
	if (!m_isInitialized || !pJobDecls || jobCount == 0)
	{
		DebugLogError(
			"{}: Needs an initialized job system and at least one job",
			__FUNCTION__
		);

		return false;
	}

	// Validate all jobs before a push
	for (u32 jobIndex = 0; jobIndex < jobCount; ++jobIndex)
	{
		const JobDecl& jobDecl = pJobDecls[jobIndex];
		if (!jobDecl.m_pEntryPoint)
		{
			DebugLogError(
				"{}: Job {} has no entry point",
				__FUNCTION__,
				jobIndex
			);

			return false;
		}
	}

	// Counter from the pool
	JobCounter* pCounter = nullptr;
	if (ppCounter)
	{
		u32 counterIndex = 0;
		if (!m_freeCounters.TryPop(counterIndex))
		{
			LogError(
				"{}: Counter pool is empty",
				__FUNCTION__
			);

			return false;
		}

		pCounter = &m_pCounters[counterIndex];
		pCounter->m_value.store(jobCount, std::memory_order_release);
		*ppCounter = pCounter;
	}

	// Push to the job queue
	b8 isFullLogged = false;
	for (u32 jobIndex = 0; jobIndex < jobCount; ++jobIndex)
	{
		const JobQueueEntry entry
		{
			pJobDecls[jobIndex],
			pCounter
		};

		while (!m_jobQueue.TryPush(entry))
		{
			// Workers that sleep must empty the queue, so wake all of them
			if (!isFullLogged)
			{
				LogWarning(
					"{}: Job queue is full, spinning",
					__FUNCTION__
				);

				WakeWorkers(m_workerThreadCount);
				isFullLogged = true;
			}

			CpuPause();
		}
	}

	WakeWorkers(jobCount);

	return true;
}

// Waits until the counter value is targetValue or less.
// In a job: the fiber goes on the wait list of the counter, and the worker continues on a different fiber. No thread blocks.
// The wait list has no limit: it links the fibers through m_pFiberWaiters.
// On other threads: the thread blocks with std::atomic::wait.
// The job can resume on a different worker. Do not hold an AdaptiveLock when you call it. You can hold a JobMutex.
b8 JobSystem::WaitForCounter(JobCounter* pCounter, const u32 targetValue)
{
	if (!pCounter)
	{
		DebugLogError(
			"{}: Counter is nullptr",
			__FUNCTION__
		);

		return false;
	}

	// Fast path
	if (pCounter->GetValue() <= targetValue)
	{
		return true;
	}

	if (!IsWorkerThread())
	{
		return WaitForCounterOnThread(pCounter, targetValue);
	}

	// Take the next fiber before the lock, so that the lock is short
	b8 isReadyFiber = false;
	const FiberWaitTarget waitTarget{ pCounter, targetValue, nullptr };
	const u32 nextFiberIndex = AcquireNextFiber(waitTarget, isReadyFiber);

	// The counter reached the target while no fiber was free
	if (nextFiberIndex == invalidFiberIndex)
	{
		return true;
	}

	pCounter->m_lock.Lock();
	if (pCounter->GetValue() <= targetValue)
	{
		pCounter->m_lock.Unlock();
		ReturnNextFiber(nextFiberIndex, isReadyFiber);

		return true;
	}

	// Add this fiber to the front of the wait list
	WorkerState& workerState	= m_pWorkerStates[GetCurrentWorkerIndex()];
	const u32 currentFiberIndex	= workerState.m_currentFiberIndex;

	m_pFiberWaiters[currentFiberIndex] = JobWaiter
	{
		targetValue,
		pCounter->m_firstWaiterFiberIndex
	};

	pCounter->m_firstWaiterFiberIndex = currentFiberIndex;

	// The next fiber unlocks the counter. Only then can FinishJob see this fiber and resume it.
	workerState.m_switchAction		= FiberSwitchAction::UNLOCK_COUNTER;
	workerState.m_pSwitchCounter	= pCounter;

	SwitchToPoolFiber(nextFiberIndex);

	// Resumed by a worker, possibly a different one: the counter reached the target
	return true;
}

// Waits until the counter value is targetValue or less. Then it gives the counter back to the pool.
// Only one waiter can free a counter.
b8 JobSystem::WaitForCounterAndFree(JobCounter*& pCounter, const u32 targetValue)
{
	if (!WaitForCounter(pCounter, targetValue))
	{
		DebugLogError(
			"{}: Wait failed, counter is not freed",
			__FUNCTION__
		);

		return false;
	}

	return FreeCounter(pCounter);
}

// Gives the counter back to the pool and sets the pointer to nullptr.
// If the pointer is already nullptr, it logs a warning and returns true.
// Fails if the counter value is not 0 or if fibers wait for it.
// The lock makes sure that the last FinishJob is complete. Then it waits until the threads outside the job system leave their wait.
// They leave soon, because the value is 0. Free a counter only when no other code can start a wait on it.
b8 JobSystem::FreeCounter(JobCounter*& pCounter)
{
	if (!pCounter)
	{
		DebugLogWarning(
			"{}: Counter is nullptr, nothing to free",
			__FUNCTION__
		);

		return true;
	}

	pCounter->m_lock.Lock();
	const b8 isIdle = pCounter->GetValue() == 0 && pCounter->m_firstWaiterFiberIndex == invalidFiberIndex;
	pCounter->m_lock.Unlock();

	if (!isIdle)
	{
		DebugLogError(
			"{}: Counter is still in use",
			__FUNCTION__
		);

		return false;
	}

	while (pCounter->m_externalWaiterCount.load() > 0)
	{
		CpuPause();
	}

	// Clear before the push: after the push, a different thread can take the counter
	const u32 poolIndex = pCounter->m_poolIndex;
	pCounter->Clear();
	pCounter = nullptr;

	PushToPool(m_freeCounters, poolIndex);

	return true;
}

// Locks the job mutex, so that only one job or thread uses the protected data. If it is locked, the function waits.
// Fast path: one compare-exchange if the mutex is unlocked.
// In a job: if a different job holds the mutex, the fiber goes to the end of the wait list. The worker continues on a different fiber.
// UnlockJobMutex() gives the mutex directly to the first fiber on the list. So, when the fiber resumes, it holds the mutex.
// On other threads: the thread blocks with std::atomic::wait.
// The job can resume on a different worker. Do not hold an AdaptiveLock when you call it.
b8 JobSystem::LockJobMutex(JobMutex* pMutex)
{
	if (!pMutex)
	{
		DebugLogError(
			"{}: Job mutex is nullptr",
			__FUNCTION__
		);

		return false;
	}

	// Fast path
	if (TryLockJobMutex(pMutex))
	{
		return true;
	}

	if (!IsWorkerThread())
	{
		return LockJobMutexOnThread(pMutex);
	}

	// Take the next fiber before the lock, so that the lock is short
	b8 isReadyFiber = false;
	const FiberWaitTarget waitTarget{ nullptr, 0, pMutex };
	u32 nextFiberIndex = AcquireNextFiber(waitTarget, isReadyFiber);

	// The mutex was unlocked while no fiber was free. A different job can take it first.
	while (nextFiberIndex == invalidFiberIndex)
	{
		if (TryLockJobMutex(pMutex))
		{
			return true;
		}

		nextFiberIndex = AcquireNextFiber(waitTarget, isReadyFiber);
	}

	pMutex->m_lock.Lock();
	if (TryLockJobMutex(pMutex))
	{
		pMutex->m_lock.Unlock();
		ReturnNextFiber(nextFiberIndex, isReadyFiber);

		return true;
	}

	// Add this fiber to the end of the wait list
	WorkerState& workerState	= m_pWorkerStates[GetCurrentWorkerIndex()];
	const u32 currentFiberIndex	= workerState.m_currentFiberIndex;

	m_pFiberWaiters[currentFiberIndex] = JobWaiter
	{
		0,
		invalidFiberIndex
	};

	if (pMutex->m_lastWaiterFiberIndex == invalidFiberIndex)
	{
		pMutex->m_firstWaiterFiberIndex = currentFiberIndex;
	}
	else
	{
		m_pFiberWaiters[pMutex->m_lastWaiterFiberIndex].m_nextFiberIndex = currentFiberIndex;
	}

	pMutex->m_lastWaiterFiberIndex = currentFiberIndex;

	// The next fiber unlocks the wait list. Only then can UnlockJobMutex see this fiber and resume it.
	workerState.m_switchAction		= FiberSwitchAction::UNLOCK_JOB_MUTEX;
	workerState.m_pSwitchJobMutex	= pMutex;

	SwitchToPoolFiber(nextFiberIndex);

	// Resumed by a worker, possibly a different one: this job holds the mutex
	return true;
}

// Locks the job mutex only if it is unlocked. It never waits.
// A thread outside the job system counts itself before it takes the mutex. So a worker that sees the locked mutex also sees the count.
b8 JobSystem::TryLockJobMutex(JobMutex* pMutex)
{
	if (!pMutex)
	{
		DebugLogError(
			"{}: Job mutex is nullptr",
			__FUNCTION__
		);

		return false;
	}

	const b8 isOutsideThread = !IsWorkerThread();
	if (isOutsideThread)
	{
		m_threadLockCount.fetch_add(1);
	}

	u32 expectedState = 0;
	const b8 isLocked = pMutex->m_lockState.compare_exchange_strong(expectedState, 1, std::memory_order_acq_rel, std::memory_order_acquire);
	if (!isLocked && isOutsideThread)
	{
		m_threadLockCount.fetch_sub(1);
	}

	return isLocked;
}

// Unlocks the job mutex. Call it only from the job or the thread that holds it.
// If a fiber waits, the mutex stays locked and goes to that fiber. The fiber goes to the ready queue.
// The direct hand-off makes sure that a different job cannot take the mutex first. So a fiber does not wait two times.
// If no fiber waits, the mutex unlocks and the threads outside the job system wake up. A job can still take it before them.
// The function does not use the mutex after the wait list unlock. The new holder can destroy it then.
b8 JobSystem::UnlockJobMutex(JobMutex* pMutex)
{
	if (!pMutex)
	{
		DebugLogError(
			"{}: Job mutex is nullptr",
			__FUNCTION__
		);

		return false;
	}

	pMutex->m_lock.Lock();

	if (!pMutex->IsLocked())
	{
		pMutex->m_lock.Unlock();

		LogError(
			"{}: Job mutex is not locked",
			__FUNCTION__
		);

		return false;
	}

	// No fiber waits: unlock
	const u32 readyFiberIndex = pMutex->m_firstWaiterFiberIndex;
	if (readyFiberIndex == invalidFiberIndex)
	{
		pMutex->m_lockState.store(0, std::memory_order_release);
		if (pMutex->m_externalWaiterCount > 0)
		{
			pMutex->m_lockState.notify_all();
		}

		pMutex->m_lock.Unlock();
		CountThreadUnlock();

		return true;
	}

	// Hand-off: remove the first fiber. m_lockState stays 1.
	JobWaiter& waiter				= m_pFiberWaiters[readyFiberIndex];
	pMutex->m_firstWaiterFiberIndex	= waiter.m_nextFiberIndex;
	waiter.m_nextFiberIndex			= invalidFiberIndex;
	if (pMutex->m_firstWaiterFiberIndex == invalidFiberIndex)
	{
		pMutex->m_lastWaiterFiberIndex = invalidFiberIndex;
	}

	pMutex->m_lock.Unlock();

	// Do not use pMutex after the unlock. The fiber is off the list and fully switched out, so the push is safe here.
	PushToPool(m_readyFibers, readyFiberIndex);
	CountThreadUnlock();
	WakeWorkers(1);

	return true;
}

// Returns this job system's worker index for the current OS thread.
// Reads the OS slot again on each call. No state means invalidWorkerIndex.
u32 JobSystem::GetCurrentWorkerIndex() const
{
	WorkerState* pWorkerState = m_pThreadLocal ? m_pThreadLocal->GetCurrentWorkerState() : nullptr;

	return pWorkerState ? pWorkerState->m_workerIndex : invalidWorkerIndex;
}

// Returns the number of worker threads
u32 JobSystem::GetWorkerThreadCount() const
{
	return m_workerThreadCount;
}

// Returns the logical core of a worker. For tests and the profiler.
u32 JobSystem::GetWorkerCoreIndex(const u32 workerIndex) const
{
	if (!m_pWorkerStates || workerIndex >= m_workerThreadCount)
	{
		DebugLogError(
			"{}: Worker index {} is not valid. Worker count: {}",
			__FUNCTION__,
			workerIndex,
			m_workerThreadCount
		);

		return 0;
	}

	return m_pWorkerStates[workerIndex].m_coreIndex;
}

// Returns the number of workers that sleep now. A snapshot, for tests and the profiler.
u32 JobSystem::GetSleepingWorkerCount() const
{
	return m_sleepingWorkerCount.load(std::memory_order_relaxed);
}

// Tells if the current thread is a worker thread. Only a worker can switch fibers in a wait. Other threads block.
b8 JobSystem::IsWorkerThread() const
{
	return GetCurrentWorkerIndex() != invalidWorkerIndex;
}

// Runs one worker thread, from its start to its stop.
// It converts the thread to a fiber, then switches to a pool fiber that runs the worker loop.
// The loop switches back here when Release() asks the workers to stop.
// It reports its start to Initialize(). If the conversion fails or no fiber is free, it reports a failure, logs and stops.
// No job runs before Initialize() returns, so all fibers are free here. A pop failure is a bug.
void JobSystem::WorkerThreadMain(void* pParam)
{
	WorkerState* pWorkerState	= static_cast<WorkerState*>(pParam);
	JobSystem* pJobSystem		= pWorkerState->m_pJobSystem;

	if (!pJobSystem->m_pThreadLocal->SetCurrentWorkerState(pWorkerState))
	{
		pJobSystem->ReportWorkerStart(false);

		return;
	}

	if (!pWorkerState->m_pThreadFiber->ConvertCurrentThread())
	{
		LogError(
			"{}: Worker {} did not start, thread to fiber conversion failed",
			__FUNCTION__,
			pWorkerState->m_workerIndex
		);

		pJobSystem->ReportWorkerStart(false);

		return;
	}

	// First loop fiber
	u32 fiberIndex = invalidFiberIndex;
	if (!pJobSystem->m_freeFibers.TryPop(fiberIndex))
	{
		LogError(
			"{}: Worker {} did not start, no free fiber",
			__FUNCTION__,
			pWorkerState->m_workerIndex
		);

		if (!pWorkerState->m_pThreadFiber->RevertCurrentThread())
		{
			LogWarning(
				"{}: Worker {} fiber to thread conversion failed",
				__FUNCTION__,
				pWorkerState->m_workerIndex
			);
		}

		pJobSystem->ReportWorkerStart(false);

		return;
	}

	pJobSystem->ReportWorkerStart(true);

	pWorkerState->m_currentFiberIndex = fiberIndex;
	if (!pWorkerState->m_pThreadFiber->SwitchTo(pJobSystem->m_ppFibers[fiberIndex]))
	{
		LogError(
			"{}: Worker {} did not start, switch to fiber {} failed",
			__FUNCTION__,
			pWorkerState->m_workerIndex,
			fiberIndex
		);

		pWorkerState->m_currentFiberIndex = invalidFiberIndex;
		pJobSystem->ReleaseFiberToPool(fiberIndex);
	}

	// The loop stopped
	if (!pWorkerState->m_pThreadFiber->RevertCurrentThread())
	{
		LogWarning(
			"{}: Worker {} fiber to thread conversion failed",
			__FUNCTION__,
			pWorkerState->m_workerIndex
		);
	}

}

// Runs the worker loop on a pool fiber. It is the start routine of all pool fibers. It never returns.
void JobSystem::FiberMain(void* pParam)
{
	JobSystem* pJobSystem = static_cast<JobSystem*>(pParam);
	pJobSystem->RunWorkerLoop();
}

// Finds work for the current worker and does it, until Release() asks the workers to stop.
// Order: the switch action, a ready fiber, then a new job.
// A fiber can stop in this loop and resume later on a different worker. Because of this, each step reads the worker index again.
// With no work, the worker spins for workerIdleSpinCount loops, because a new job often comes soon. Then it sleeps.
void JobSystem::RunWorkerLoop()
{
	RunSwitchAction();

	u32 idleSpinCount = 0;
	while (!m_isQuitRequested.load(std::memory_order_acquire))
	{
		if (TryResumeReadyFiber() || TryRunNextJob())
		{
			idleSpinCount = 0;

			continue;
		}

		if (idleSpinCount < workerIdleSpinCount)
		{
			++idleSpinCount;
			CpuPause();

			continue;
		}

		SleepUntilWork();
		idleSpinCount = 0;
	}

	// Stop: go back to the thread fiber of this worker. If not possible, the thread cannot stop and Release() cannot join it.
	WorkerState& workerState = m_pWorkerStates[GetCurrentWorkerIndex()];
	if (!m_ppFibers[workerState.m_currentFiberIndex]->SwitchTo(workerState.m_pThreadFiber))
	{
		LogError(
			"{}: Worker {} cannot switch back to its thread fiber",
			__FUNCTION__,
			workerState.m_workerIndex
		);

		std::abort();
	}
}

// Does the work that the previous fiber left on this worker. The previous fiber is now fully switched out.
// Only after this point can a different worker resume or reuse that fiber.
void JobSystem::RunSwitchAction()
{
	WorkerState& workerState = m_pWorkerStates[GetCurrentWorkerIndex()];

	switch (workerState.m_switchAction)
	{
	case FiberSwitchAction::FREE_FIBER:
		ReleaseFiberToPool(workerState.m_switchFiberIndex);
		break;
	case FiberSwitchAction::UNLOCK_COUNTER:
		if (!workerState.m_pSwitchCounter)
		{
			LogError(
				"{}: Worker {} has UNLOCK_COUNTER but no counter",
				__FUNCTION__,
				workerState.m_workerIndex
			);

			break;
		}

		workerState.m_pSwitchCounter->m_lock.Unlock();
		break;
	case FiberSwitchAction::UNLOCK_JOB_MUTEX:
		if (!workerState.m_pSwitchJobMutex)
		{
			LogError(
				"{}: Worker {} has UNLOCK_JOB_MUTEX but no job mutex",
				__FUNCTION__,
				workerState.m_workerIndex
			);

			break;
		}

		workerState.m_pSwitchJobMutex->m_lock.Unlock();
		break;
	default:
		break;
	}

	workerState.m_switchAction		= FiberSwitchAction::NONE;
	workerState.m_switchFiberIndex	= invalidFiberIndex;
	workerState.m_pSwitchCounter	= nullptr;
	workerState.m_pSwitchJobMutex	= nullptr;
}

// Switches this worker to the pool fiber targetFiberIndex.
// The code after the switch runs only when a fiber switches back here, possibly on a different worker.
// Then it does the switch action that the previous fiber left on that worker.
// If the switch fails, the wait lists and the switch action are not valid. Then the function logs and aborts.
void JobSystem::SwitchToPoolFiber(const u32 targetFiberIndex)
{
	WorkerState& workerState	= m_pWorkerStates[GetCurrentWorkerIndex()];
	Fiber* pCurrentFiber		= m_ppFibers[workerState.m_currentFiberIndex];

	workerState.m_currentFiberIndex = targetFiberIndex;
	if (!pCurrentFiber->SwitchTo(m_ppFibers[targetFiberIndex]))
	{
		LogError(
			"{}: Worker {} cannot switch to fiber {}",
			__FUNCTION__,
			workerState.m_workerIndex,
			targetFiberIndex
		);

		std::abort();
	}

	// Resumed. Do not use workerState here: it can be the state of a different worker.
	RunSwitchAction();
}

// Resumes a fiber whose wait is complete. The current fiber goes back to the pool after the switch.
b8 JobSystem::TryResumeReadyFiber()
{
	u32 readyFiberIndex = invalidFiberIndex;
	if (!m_readyFibers.TryPop(readyFiberIndex))
	{
		return false;
	}

	WorkerState& workerState		= m_pWorkerStates[GetCurrentWorkerIndex()];
	workerState.m_switchAction		= FiberSwitchAction::FREE_FIBER;
	workerState.m_switchFiberIndex	= workerState.m_currentFiberIndex;

	SwitchToPoolFiber(readyFiberIndex);

	return true;
}

// Takes the next job and runs it on the current fiber. Then it decrements the counter of the job.
b8 JobSystem::TryRunNextJob()
{
	JobQueueEntry entry{};
	if (!m_jobQueue.TryPop(entry))
	{
		return false;
	}

	entry.m_decl.m_pEntryPoint(this, entry.m_decl.m_pParam);
	FinishJob(entry.m_pCounter);

	return true;
}

// Decrements the counter of a finished job. Then it resumes the fibers and threads that wait for the new value.
// All work on the counter is under its lock, the decrement too. FreeCounter takes the same lock.
// Because of this, a waiter that sees the new value cannot free and reuse the counter while this function uses it.
// The wait list is under the counter lock. A waiter adds itself under the same lock, so no wake-up is lost.
// Cost: O(fibers on the wait list).
// The decrement and m_externalWaiterCount use seq_cst, so that a blocked thread always sees the change.
void JobSystem::FinishJob(JobCounter* pCounter)
{
	if (!pCounter)
	{
		return;
	}

	pCounter->m_lock.Lock();

	const u32 oldValue = pCounter->m_value.fetch_sub(1);
	const u32 newValue = oldValue - 1;

	// More finished jobs than RunJobs counted
	if (oldValue == 0)
	{
		LogError(
			"{}: Counter {} was already 0",
			__FUNCTION__,
			pCounter->m_poolIndex
		);
	}

	// Fibers on the wait list. pLink points to the link that holds the current fiber.
	u32 readyFiberCount = 0;
	u32* pLink = &pCounter->m_firstWaiterFiberIndex;
	while (*pLink != invalidFiberIndex)
	{
		const u32 fiberIndex	= *pLink;
		JobWaiter& waiter		= m_pFiberWaiters[fiberIndex];
		if (newValue > waiter.m_targetValue)
		{
			pLink = &waiter.m_nextFiberIndex;
			continue;
		}

		// Ready: remove it before the push. After the push, the fiber can resume and use its entry again.
		*pLink					= waiter.m_nextFiberIndex;
		waiter.m_nextFiberIndex	= invalidFiberIndex;

		PushToPool(m_readyFibers, fiberIndex);
		++readyFiberCount;
	}

	// Threads outside the job system
	if (pCounter->m_externalWaiterCount.load() > 0)
	{
		pCounter->m_value.notify_all();
	}

	pCounter->m_lock.Unlock();

	// Do not use pCounter after the unlock: a waiter can free it now
	if (readyFiberCount > 0)
	{
		WakeWorkers(readyFiberCount);
	}
}

// Tells if the job queue or the ready queue has an item. A snapshot: other workers can take the item first.
b8 JobSystem::HasWork() const
{
	return !m_readyFibers.IsEmpty() || !m_jobQueue.IsEmpty();
}

// Puts this worker to sleep while there is no work, so that it does not use the CPU.
// It sleeps until WakeWorkers() or Release() changes m_wakeEpoch.
// The worker counts itself as asleep, then checks for work one more time. WakeWorkers() pushes, then reads the count.
// The two seq_cst fences make sure that at least one side sees the other, so no wake-up is lost.
// A wake-up with no work for this worker is possible. The worker loop then spins and sleeps again.
void JobSystem::SleepUntilWork()
{
	const u32 wakeEpoch = m_wakeEpoch.load(std::memory_order_acquire);
	m_sleepingWorkerCount.fetch_add(1, std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_seq_cst);

	if (!HasWork() && !m_isQuitRequested.load(std::memory_order_acquire))
	{
		m_wakeEpoch.wait(wakeEpoch, std::memory_order_acquire);
	}

	m_sleepingWorkerCount.fetch_sub(1, std::memory_order_relaxed);
}

// Wakes up to wakeCount workers that sleep. Call it after a push to the job queue or to the ready queue.
// Workers that sleep and get no notify stay asleep, also when m_wakeEpoch changed.
void JobSystem::WakeWorkers(const u32 wakeCount)
{
	std::atomic_thread_fence(std::memory_order_seq_cst);

	const u32 sleepingWorkerCount = m_sleepingWorkerCount.load(std::memory_order_relaxed);
	if (sleepingWorkerCount == 0 || wakeCount == 0)
	{
		return;
	}

	m_wakeEpoch.fetch_add(1, std::memory_order_release);
	if (wakeCount >= sleepingWorkerCount)
	{
		m_wakeEpoch.notify_all();

		return;
	}

	for (u32 wakeIndex = 0; wakeIndex < wakeCount; ++wakeIndex)
	{
		m_wakeEpoch.notify_one();
	}
}

// Gets the fiber that this worker runs while the current job waits: a free fiber first, then a ready fiber.
// A ready fiber continues its own job after the switch, and it does the switch action of this worker.
// If both queues are empty, it logs one time and spins. Jobs on other workers can free or ready a fiber.
// Returns invalidFiberIndex if the wait is done while it spins. Then the job needs no other fiber.
// m_fiberWaitWorkerCount counts only workers that hold no next fiber. A worker leaves the count before it pops.
// If no job can continue, it logs and aborts. Fix: increase the fiber count, or make fewer jobs wait at the same time.
u32 JobSystem::AcquireNextFiber(const FiberWaitTarget& waitTarget, b8& isReadyFiber)
{
	u32 fiberIndex	= invalidFiberIndex;
	isReadyFiber	= false;

	// Fast path
	if (m_freeFibers.TryPop(fiberIndex))
	{
		return fiberIndex;
	}

	EnterFiberWait();

	b8 isEmptyLogged = false;
	while (true)
	{
		// Read the epoch before the checks. The checks are then valid for this epoch.
		const u64 fiberWaitEpoch = m_fiberWaitEpoch.load();
		if (IsWaitDone(waitTarget))
		{
			m_fiberWaitWorkerCount.fetch_sub(1);

			return invalidFiberIndex;
		}

		if (!m_freeFibers.IsEmpty() || !m_readyFibers.IsEmpty())
		{
			m_fiberWaitWorkerCount.fetch_sub(1);

			if (m_freeFibers.TryPop(fiberIndex))
			{
				return fiberIndex;
			}

			if (m_readyFibers.TryPop(fiberIndex))
			{
				isReadyFiber = true;

				return fiberIndex;
			}

			// A different worker took the fiber first
			EnterFiberWait();

			continue;
		}

		if (!isEmptyLogged)
		{
			LogWarning(
				"{}: Fiber pool is empty, spinning",
				__FUNCTION__
			);

			isEmptyLogged = true;
		}

		m_pWorkerStates[GetCurrentWorkerIndex()].m_checkedWaitEpoch.store(fiberWaitEpoch);
		if (IsFiberPoolDeadlocked(fiberWaitEpoch))
		{
			LogError(
				"{}: Fiber pool deadlock. All {} workers wait for a fiber, and no fiber is free or ready. Fiber count: {}",
				__FUNCTION__,
				m_workerThreadCount,
				m_fiberCount
			);

			std::abort();
		}

		CpuPause();
	}
}

// Counts this worker as a worker that waits for a fiber. IsFiberPoolDeadlocked() reads this count.
// The new epoch makes the earlier checks of the other workers not valid, because this worker possibly ended their waits.
void JobSystem::EnterFiberWait()
{
	m_fiberWaitWorkerCount.fetch_add(1);
	m_fiberWaitEpoch.fetch_add(1);
}

// Tells if a wait can end: the counter reached its target, or the job mutex is unlocked.
b8 JobSystem::IsWaitDone(const FiberWaitTarget& waitTarget) const
{
	if (waitTarget.m_pCounter)
	{
		return waitTarget.m_pCounter->GetValue() <= waitTarget.m_targetValue;
	}

	return !waitTarget.m_pMutex->IsLocked();
}

// Gives back a fiber from AcquireNextFiber that the wait did not use.
// A ready fiber goes back to the ready queue, because its job must continue.
void JobSystem::ReturnNextFiber(const u32 fiberIndex, const b8 isReadyFiber)
{
	if (!isReadyFiber)
	{
		ReleaseFiberToPool(fiberIndex);

		return;
	}

	PushToPool(m_readyFibers, fiberIndex);
	WakeWorkers(1);
}

// Tells if no job can continue: all workers wait for a fiber, and each found no fiber and no end of its wait in this epoch.
// The epoch changes when a worker starts to wait. So all checks of the current epoch are later than the last work of each worker.
// A thread outside the job system can also end a wait, if it holds a job mutex. Then this is not a deadlock.
// The epoch read at the end makes sure that no worker left and came back during the checks.
b8 JobSystem::IsFiberPoolDeadlocked(const u64 fiberWaitEpoch) const
{
	if (m_fiberWaitWorkerCount.load() != m_workerThreadCount)
	{
		return false;
	}

	for (u32 workerIndex = 0; workerIndex < m_workerThreadCount; ++workerIndex)
	{
		if (m_pWorkerStates[workerIndex].m_checkedWaitEpoch.load() != fiberWaitEpoch)
		{
			return false;
		}
	}

	return m_fiberWaitWorkerCount.load() == m_workerThreadCount && m_threadLockCount.load() == 0 && m_fiberWaitEpoch.load() == fiberWaitEpoch;
}

// Puts a fiber back in the free fiber queue, so that a different job can use it. Fails only if the index is not valid.
b8 JobSystem::ReleaseFiberToPool(const u32 fiberIndex)
{
	if (fiberIndex >= m_fiberCount)
	{
		LogError(
			"{}: Fiber index {} is not valid. Fiber count: {}",
			__FUNCTION__,
			fiberIndex,
			m_fiberCount
		);

		return false;
	}

	PushToPool(m_freeFibers, fiberIndex);

	return true;
}

// Pushes the index of a fiber or a counter to its queue. The queue can hold all its items, so the push cannot fail.
// A failure means that an index is in the queue two times. Then a fiber or a counter is used two times, so the function logs and aborts.
void JobSystem::PushToPool(MpmcQueue<u32>& poolQueue, const u32 index)
{
	if (!poolQueue.TryPush(index))
	{
		LogError(
			"{}: Pool queue is full at index {}. Capacity: {}",
			__FUNCTION__,
			index,
			poolQueue.GetCapacity()
		);

		std::abort();
	}
}

// Creates all pool fibers and fills the free fiber queue
b8 JobSystem::CreateFibers(const u32 fiberCount, const u64 stackSizeInBytes)
{
	if (!m_freeFibers.Initialize(m_pAllocator, fiberCount))
	{
		LogError(
			"{}: Free fiber queue creation failed",
			__FUNCTION__
		);

		return false;
	}

	m_ppFibers = m_pAllocator->NewArray<Fiber*>(fiberCount);
	if (!m_ppFibers)
	{
		LogError(
			"{}: Fiber table allocation for {} fibers failed",
			__FUNCTION__,
			fiberCount
		);

		return false;
	}

	m_fiberCount = fiberCount;

	// Wait list entries
	m_pFiberWaiters = m_pAllocator->NewArray<JobWaiter>(fiberCount);
	if (!m_pFiberWaiters)
	{
		LogError(
			"{}: Wait list allocation for {} fibers failed",
			__FUNCTION__,
			fiberCount
		);

		return false;
	}

	for (u32 fiberIndex = 0; fiberIndex < fiberCount; ++fiberIndex)
	{
		m_pFiberWaiters[fiberIndex] = JobWaiter{ 0, invalidFiberIndex };
	}

	const FiberCreationDesc fiberDesc
	{
		JobSystem::FiberMain,
		this,
		stackSizeInBytes
	};

	for (u32 fiberIndex = 0; fiberIndex < fiberCount; ++fiberIndex)
	{
		m_ppFibers[fiberIndex] = m_pAllocator->NewObject<Fiber>(m_pAllocator);
		if (!m_ppFibers[fiberIndex])
		{
			LogError(
				"{}: Fiber {} allocation failed",
				__FUNCTION__,
				fiberIndex
			);

			return false;
		}

		if (!m_ppFibers[fiberIndex]->CreateFiberContext(fiberDesc))
		{
			LogError(
				"{}: Fiber {} context creation with a {} byte stack failed",
				__FUNCTION__,
				fiberIndex,
				stackSizeInBytes
			);

			return false;
		}

		PushToPool(m_freeFibers, fiberIndex);
	}

	return true;
}

// Creates the counter pool and fills the free queue
b8 JobSystem::CreateCounters(const u32 counterCount)
{
	if (!m_freeCounters.Initialize(m_pAllocator, counterCount))
	{
		LogError(
			"{}: Free counter queue creation failed",
			__FUNCTION__
		);

		return false;
	}

	m_pCounters = m_pAllocator->NewArray<JobCounter>(counterCount);
	if (!m_pCounters)
	{
		LogError(
			"{}: Counter array allocation for {} counters failed",
			__FUNCTION__,
			counterCount
		);

		return false;
	}

	m_counterCount = counterCount;

	for (u32 counterIndex = 0; counterIndex < counterCount; ++counterIndex)
	{
		m_pCounters[counterIndex].m_poolIndex = counterIndex;
		PushToPool(m_freeCounters, counterIndex);
	}

	return true;
}

// Creates the worker states, the thread fibers and the threads. The threads start last, after all allocation.
// pCoreIndices[0] is the core of the main thread and worker 0. Worker i gets pCoreIndices[i % coreCount].
b8 JobSystem::StartWorkerThreads(const u32* pCoreIndices, const u32 coreCount)
{
	m_pWorkerStates = m_pAllocator->NewArray<WorkerState>(m_workerThreadCount);
	if (!m_pWorkerStates)
	{
		LogError(
			"{}: Worker state allocation for {} workers failed",
			__FUNCTION__,
			m_workerThreadCount
		);

		return false;
	}

	// Objects first, so a failure stops no thread that runs
	for (u32 workerIndex = 0; workerIndex < m_workerThreadCount; ++workerIndex)
	{
		WorkerState& workerState		= m_pWorkerStates[workerIndex];
		workerState.m_pJobSystem		= this;
		workerState.m_workerIndex		= workerIndex;
		workerState.m_coreIndex			= pCoreIndices[workerIndex % coreCount];
		workerState.m_currentFiberIndex	= invalidFiberIndex;
		workerState.m_switchFiberIndex	= invalidFiberIndex;
		workerState.m_pThread			= m_pAllocator->NewObject<WorkerThread>(m_pAllocator);
		workerState.m_pThreadFiber		= m_pAllocator->NewObject<Fiber>(m_pAllocator);

		if (!workerState.m_pThread || !workerState.m_pThreadFiber)
		{
			LogError(
				"{}: Worker {} thread or thread fiber allocation failed",
				__FUNCTION__,
				workerIndex
			);

			return false;
		}
	}

	// Thread start
	for (u32 workerIndex = 0; workerIndex < m_workerThreadCount; ++workerIndex)
	{
		WorkerState& workerState = m_pWorkerStates[workerIndex];

		const WorkerThreadCreationDesc threadDesc
		{
			JobSystem::WorkerThreadMain,
			&workerState,
			workerState.m_coreIndex,
			workerIndex
		};

		if (!workerState.m_pThread->StartThread(threadDesc))
		{
			LogError(
				"{}: Worker {} thread start failed",
				__FUNCTION__,
				workerIndex
			);

			return false;
		}
	}

	return true;
}

// Blocks the current thread until each started worker reported its start. Returns false if a worker failed.
b8 JobSystem::WaitForWorkerStart()
{
	u32 reportCount = m_startReportCount.load(std::memory_order_acquire);
	while (reportCount < m_workerThreadCount)
	{
		m_startReportCount.wait(reportCount, std::memory_order_acquire);
		reportCount = m_startReportCount.load(std::memory_order_acquire);
	}

	return m_startFailCount.load(std::memory_order_acquire) == 0;
}

// Tells Initialize() if this worker started. Each worker thread calls it one time, before its first job.
void JobSystem::ReportWorkerStart(const b8 isStarted)
{
	if (!isStarted)
	{
		m_startFailCount.fetch_add(1, std::memory_order_release);
	}

	m_startReportCount.fetch_add(1, std::memory_order_release);
	m_startReportCount.notify_all();
}

// Blocks a thread outside the job system until the counter value is targetValue or less
b8 JobSystem::WaitForCounterOnThread(JobCounter* pCounter, const u32 targetValue)
{
	pCounter->m_externalWaiterCount.fetch_add(1);

	u32 value = pCounter->m_value.load();
	while (value > targetValue)
	{
		pCounter->m_value.wait(value);
		value = pCounter->m_value.load();
	}

	// Last use of the counter. After it, FreeCounter can free the counter.
	pCounter->m_externalWaiterCount.fetch_sub(1);

	return true;
}

// Blocks a thread outside the job system until it holds the job mutex.
// The thread counts itself as a waiter under the wait list lock. UnlockJobMutex() reads the count under the same lock, so no wake-up is lost.
// A job can take the mutex between the wake-up and the next try. Then the thread waits again.
b8 JobSystem::LockJobMutexOnThread(JobMutex* pMutex)
{
	pMutex->m_lock.Lock();
	++pMutex->m_externalWaiterCount;

	while (!TryLockJobMutex(pMutex))
	{
		pMutex->m_lock.Unlock();
		pMutex->m_lockState.wait(1, std::memory_order_acquire);
		pMutex->m_lock.Lock();
	}

	--pMutex->m_externalWaiterCount;
	pMutex->m_lock.Unlock();

	return true;
}

// Removes a job mutex from m_threadLockCount, if a thread outside the job system unlocked it. Call it after the unlock or the push.
// The epoch changes before the count. So a worker that sees the lower count also sees that its earlier checks are not valid.
void JobSystem::CountThreadUnlock()
{
	if (IsWorkerThread())
	{
		return;
	}

	m_fiberWaitEpoch.fetch_add(1);
	m_threadLockCount.fetch_sub(1);
}
