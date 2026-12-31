#pragma once

// Fiber-based job system. Worker threads take jobs from one FIFO job queue. Each job runs inside a fiber.
// m_pAllocator: not owned. It must stay alive longer than this job system.
// m_pThreadLocal: owned. Its key belongs to this job system.
// GetCurrentWorkerIndex(): returns invalidWorkerIndex outside this job system.
// Release(): keeps all resources if a worker does not stop. Keep the object alive after this failure.
// Destructor: aborts if Release() fails.
// Initialize(): creates the OS key, worker resources and threads. After it, the job system allocates nothing.
// Initialize(): locks the thread that calls it to the first available core. Call it on the main thread.
// Workers: worker i runs only on the available core i. Worker 0 shares the first core with the main thread.
// RunJobs(): safe from jobs and from other threads. *ppCounter gets a counter from the pool.
// WaitForCounter(): in a job, the fiber goes on the wait list of the counter and the worker runs other jobs. On other threads, the thread blocks.
// LockJobMutex(): in a job, the fiber goes on the wait list of the mutex if a different job holds it. On other threads, the thread blocks.
// Worker loop: a ready fiber first, then a new job. A job that sets a counter to the target of a fiber pushes that fiber to m_readyFibers.
// Idle workers spin for workerIdleSpinCount loops, then sleep on m_wakeEpoch. A push to the job queue or the ready queue wakes them.
// m_pFiberWaiters: one wait list entry for each fiber. The lock of a counter or a job mutex protects the entries of the fibers on its list.
// Fiber pool: a wait needs a free fiber or a ready fiber. If all workers wait for one and none can come, the job system logs and aborts.
// m_fiberWaitEpoch: changes when a worker starts to wait for a fiber, and when a thread outside the job system unlocks a job mutex
// Release(): stops and joins the workers. Call it only when no job runs. Call it before you release the heap of the allocator.
// If Initialize() fails, delete the object. Do not call Initialize() again.
class JobSystem
{
public:
	CpuHeapAllocator* m_pAllocator;
	JobSystemThreadLocal* m_pThreadLocal;
	WorkerState* m_pWorkerStates;
	u32 m_workerThreadCount;
	Fiber** m_ppFibers;
	JobWaiter* m_pFiberWaiters;
	u32 m_fiberCount;
	MpmcQueue<JobQueueEntry> m_jobQueue;
	MpmcQueue<u32> m_freeFibers;
	MpmcQueue<u32> m_readyFibers;
	JobCounter* m_pCounters;
	u32 m_counterCount;
	MpmcQueue<u32> m_freeCounters;
	std::atomic<b8> m_isQuitRequested;
	std::atomic<u32> m_sleepingWorkerCount;
	std::atomic<u32> m_fiberWaitWorkerCount;	// workers in AcquireNextFiber
	std::atomic<u64> m_fiberWaitEpoch;
	std::atomic<u32> m_threadLockCount;		// job mutexes that threads outside the job system hold
	std::atomic<u32> m_wakeEpoch;			// changes at each wake-up
	std::atomic<u32> m_startReportCount;	// workers that reported their start
	std::atomic<u32> m_startFailCount;
	b8 m_isInitialized;

	JobSystem(CpuHeapAllocator* pAllocator);
	~JobSystem();
	JobSystem(const JobSystem&) = delete;
	JobSystem& operator=(const JobSystem&) = delete;
	b8 Clear();
	b8 Release();

	b8 Initialize(const JobSystemCreationDesc& desc);
	b8 RunJobs(const JobDecl* pJobDecls, const u32 jobCount, JobCounter** ppCounter);
	b8 WaitForCounter(JobCounter* pCounter, const u32 targetValue);
	b8 WaitForCounterAndFree(JobCounter*& pCounter, const u32 targetValue);
	b8 FreeCounter(JobCounter*& pCounter);
	b8 LockJobMutex(JobMutex* pMutex);
	b8 TryLockJobMutex(JobMutex* pMutex);
	b8 UnlockJobMutex(JobMutex* pMutex);
	u32 GetCurrentWorkerIndex() const;
	u32 GetWorkerThreadCount() const;
	u32 GetWorkerCoreIndex(const u32 workerIndex) const;
	u32 GetSleepingWorkerCount() const;
	b8 IsWorkerThread() const;
private:
	static void WorkerThreadMain(void* pParam);
	static void FiberMain(void* pParam);
	void RunWorkerLoop();
	void RunSwitchAction();
	void SwitchToPoolFiber(const u32 targetFiberIndex);
	b8 TryResumeReadyFiber();
	b8 TryRunNextJob();
	void FinishJob(JobCounter* pCounter);
	b8 HasWork() const;
	void SleepUntilWork();
	void WakeWorkers(const u32 wakeCount);
	u32 AcquireNextFiber(const FiberWaitTarget& waitTarget, b8& isReadyFiber);
	void EnterFiberWait();
	b8 IsWaitDone(const FiberWaitTarget& waitTarget) const;
	void ReturnNextFiber(const u32 fiberIndex, const b8 isReadyFiber);
	b8 IsFiberPoolDeadlocked(const u64 fiberWaitEpoch) const;
	b8 ReleaseFiberToPool(const u32 fiberIndex);
	void PushToPool(MpmcQueue<u32>& poolQueue, const u32 index);
	b8 CreateFibers(const u32 fiberCount, const u64 stackSizeInBytes);
	b8 CreateCounters(const u32 counterCount);
	b8 StartWorkerThreads(const u32* pCoreIndices, const u32 coreCount);
	b8 WaitForWorkerStart();
	void ReportWorkerStart(const b8 isStarted);
	b8 WaitForCounterOnThread(JobCounter* pCounter, const u32 targetValue);
	b8 LockJobMutexOnThread(JobMutex* pMutex);
	void CountThreadUnlock();
};

