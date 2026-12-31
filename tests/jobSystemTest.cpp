#include "testIncludes.h"

#pragma region TEST_JOBS
// Adds 1 to the std::atomic<u32> in pParam
void IncrementJob(JobSystem*, void* pParam)
{
	std::atomic<u32>* pCount = static_cast<std::atomic<u32>*>(pParam);
	pCount->fetch_add(1, std::memory_order_relaxed);
}

// Parent job: starts childJobCount children and waits inside the job
struct ParentJobData
{
	std::atomic<u32>* m_pChildCount;
	u32 m_childJobCount;
	b8 m_isWaitSuccessful;
};

// Starts the child jobs, waits for them in the job, then records if the wait was successful
void ParentJob(JobSystem* pJobSystem, void* pParam)
{
	ParentJobData* pData = static_cast<ParentJobData*>(pParam);

	JobDecl childDecls[64]{};
	for (u32 childIndex = 0; childIndex < pData->m_childJobCount; ++childIndex)
	{
		childDecls[childIndex].m_pEntryPoint	= IncrementJob;
		childDecls[childIndex].m_pParam			= pData->m_pChildCount;
	}

	JobCounter* pCounter = nullptr;
	pJobSystem->RunJobs(childDecls, pData->m_childJobCount, &pCounter);

	// The fiber sleeps here. It can resume on a different worker.
	pData->m_isWaitSuccessful = pJobSystem->WaitForCounterAndFree(pCounter, 0) && pData->m_pChildCount->load() >= pData->m_childJobCount;
}

// Gate job data: the job sets m_isEntered, then spins until m_isOpen is true
struct GateJobData
{
	std::atomic<b8> m_isEntered;
	std::atomic<b8> m_isOpen;
};

// Keeps the only worker busy until the test opens the gate
void GateJob(JobSystem*, void* pParam)
{
	GateJobData* pData = static_cast<GateJobData*>(pParam);
	pData->m_isEntered.store(true, std::memory_order_release);

	while (!pData->m_isOpen.load(std::memory_order_acquire))
	{
		CpuPause();
	}
}

// Writes its job id into the next slot of the order record
constexpr u32 orderJobCount = 8;

struct OrderRecord
{
	std::atomic<u32> m_nextSlot;
	u32 m_order[orderJobCount];
};

struct OrderJobData
{
	OrderRecord* m_pRecord;
	u32 m_jobId;
};

// Writes its job id into the next slot of the order record
void RecordOrderJob(JobSystem*, void* pParam)
{
	OrderJobData* pData = static_cast<OrderJobData*>(pParam);
	const u32 slot = pData->m_pRecord->m_nextSlot.fetch_add(1);
	pData->m_pRecord->m_order[slot] = pData->m_jobId;
}

// Uses 64 KiB of stack: half of the default fiber stack
void LargeStackJob(JobSystem*, void* pParam)
{
	volatile u8 stackData[KB(64)];
	for (u64 byteIndex = 0; byteIndex < sizeof(stackData); byteIndex += KB(4))
	{
		stackData[byteIndex] = static_cast<u8>(byteIndex);
	}

	IncrementJob(nullptr, pParam);
}

// Frame job: starts frameChildJobCount children, waits inside the job, then counts the frame
constexpr u32 frameChildJobCount = 16;

struct FrameJobData
{
	std::atomic<u32> m_childCount;
	u64 m_frameIndex;
	b8 m_isEveryWaitSuccessful;
};

// Starts the child jobs of one frame and waits for them. Then it checks the child count and goes to the next frame.
void UpdateTestFrameJob(JobSystem* pJobSystem, void* pParam)
{
	FrameJobData* pData = static_cast<FrameJobData*>(pParam);

	JobDecl childDecls[frameChildJobCount]{};
	for (JobDecl& childDecl : childDecls)
	{
		childDecl.m_pEntryPoint	= IncrementJob;
		childDecl.m_pParam		= &pData->m_childCount;
	}

	JobCounter* pCounter = nullptr;
	const b8 isWaitSuccessful = pJobSystem->RunJobs(childDecls, frameChildJobCount, &pCounter) && pJobSystem->WaitForCounterAndFree(pCounter, 0);
	if (!isWaitSuccessful || pData->m_childCount.load() != (pData->m_frameIndex + 1) * frameChildJobCount)
	{
		pData->m_isEveryWaitSuccessful = false;
	}

	++pData->m_frameIndex;
}

// Data hand-off: the main thread writes the frame data before RunJobs. The frame job writes only its own output buffer.
constexpr u32 handOffBufferCount	= 2;
constexpr u32 handOffChildJobCount	= 8;
constexpr u32 handOffWritePattern	= 7;

struct TestHandOffIn
{
	u64 m_inFrameIndex;
	u64 m_writeCount;
};

struct TestHandOffOut
{
	u64 m_frameIndex;
	u64 m_inFrameIndex;
	u64 m_writeCount;
};

struct TestHandOffState
{
	TestHandOffIn m_pendingIn;
	TestHandOffIn m_frameIn;
	TestHandOffOut m_frameOut[handOffBufferCount];
	u64 m_frameCount;
	std::atomic<u32> m_badInCount;
};

// Checks that the frame data is the data of the current frame. It only reads the data.
void ReadHandOffInJob(JobSystem*, void* pParam)
{
	TestHandOffState* pState = static_cast<TestHandOffState*>(pParam);

	if (pState->m_frameIn.m_inFrameIndex != pState->m_frameCount - 1)
	{
		pState->m_badInCount.fetch_add(1);
	}
}

// Runs the child jobs of one frame, then copies the frame data to the output buffer of that frame.
// It reads m_frameIn and m_frameCount. It writes only its own output buffer.
void UpdateHandOffFrameJob(JobSystem* pJobSystem, void* pParam)
{
	TestHandOffState* pState = static_cast<TestHandOffState*>(pParam);
	const u64 frameIndex = pState->m_frameCount - 1;

	JobDecl childDecls[handOffChildJobCount]{};
	for (JobDecl& childDecl : childDecls)
	{
		childDecl.m_pEntryPoint	= ReadHandOffInJob;
		childDecl.m_pParam		= pState;
	}

	JobCounter* pCounter = nullptr;
	if (!pJobSystem->RunJobs(childDecls, handOffChildJobCount, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
	{
		pState->m_badInCount.fetch_add(1);
	}

	TestHandOffOut& frameOut = pState->m_frameOut[frameIndex % handOffBufferCount];

	frameOut.m_frameIndex	= frameIndex;
	frameOut.m_inFrameIndex	= pState->m_frameIn.m_inFrameIndex;
	frameOut.m_writeCount	= pState->m_frameIn.m_writeCount;
}

// Empty fiber pool: two jobs wait for a gate job, then a third job waits with no free fiber
struct EmptyPoolData
{
	JobCounter* m_pGateCounter;
	std::atomic<b8> m_isGateRunning;
	std::atomic<b8> m_isGateOpen;
	std::atomic<b8> m_isChildOpen;
	std::atomic<u32> m_failCount;
};

// Keeps its worker busy until the test opens the gate
void SpinUntilGateOpenJob(JobSystem*, void* pParam)
{
	EmptyPoolData* pData = static_cast<EmptyPoolData*>(pParam);

	pData->m_isGateRunning.store(true);
	while (!pData->m_isGateOpen.load())
	{
		CpuPause();
	}
}

// Waits for the gate job, so that its fiber stays on the wait list
void WaitForGateCounterJob(JobSystem* pJobSystem, void* pParam)
{
	EmptyPoolData* pData = static_cast<EmptyPoolData*>(pParam);

	if (!pJobSystem->WaitForCounter(pData->m_pGateCounter, 0))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Keeps its worker busy until the test lets the child job end
void SpinUntilChildOpenJob(JobSystem*, void* pParam)
{
	EmptyPoolData* pData = static_cast<EmptyPoolData*>(pParam);

	while (!pData->m_isChildOpen.load())
	{
		CpuPause();
	}
}

// Starts the child job that spins, then waits for it while the fiber pool is empty
void WaitForSpinChildJob(JobSystem* pJobSystem, void* pParam)
{
	EmptyPoolData* pData = static_cast<EmptyPoolData*>(pParam);

	JobDecl childDecl
	{
		SpinUntilChildOpenJob, pData
	};

	JobCounter* pCounter = nullptr;
	if (!pJobSystem->RunJobs(&childDecl, 1, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Wait that ends while its worker has no free fiber
// Hold job 0 ends when its gate opens. Hold job 1 then waits for a child job.
constexpr u32 holdJobCount = 2;

struct EndedWaitData
{
	JobCounter* m_pHoldCounter;
	std::atomic<u32> m_runningHoldCount;
	std::atomic<b8> m_isHoldOpen[holdJobCount];
	std::atomic<u32> m_childCount;
	std::atomic<u32> m_failCount;
};

struct EndedWaitParam
{
	EndedWaitData* m_pData;
	u32 m_value;	// hold job index or target value
};

// Keeps its worker busy until its gate opens. Hold job 1 then starts a child job and waits for it.
void HoldThenWaitForChildJob(JobSystem* pJobSystem, void* pParam)
{
	EndedWaitParam* pHoldParam	= static_cast<EndedWaitParam*>(pParam);
	EndedWaitData* pData		= pHoldParam->m_pData;

	pData->m_runningHoldCount.fetch_add(1);
	while (!pData->m_isHoldOpen[pHoldParam->m_value].load())
	{
		CpuPause();
	}

	if (pHoldParam->m_value == 0)
	{
		return;
	}

	JobDecl childDecl{ IncrementJob, &pData->m_childCount };
	JobCounter* pCounter = nullptr;
	if (!pJobSystem->RunJobs(&childDecl, 1, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Waits until the hold counter reaches the target value in its parameter
void WaitForHoldCounterJob(JobSystem* pJobSystem, void* pParam)
{
	EndedWaitParam* pWaitParam	= static_cast<EndedWaitParam*>(pParam);
	EndedWaitData* pData		= pWaitParam->m_pData;

	if (!pJobSystem->WaitForCounter(pData->m_pHoldCounter, pWaitParam->m_value))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Waits until isDone returns true. It polls every 1 ms, for up to 2 s. Returns false if the time ends.
// Example use: REQUIRE(WaitUntil([&]() { return isRunning.load(); }));
template<typename T>
	requires std::invocable<const T&>
b8 WaitUntil(const T& isDone)
{
	for (u32 tryIndex = 0; tryIndex < 2000; ++tryIndex)
	{
		if (isDone())
		{
			return true;
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}

	return false;
}

// Long wait list: jobs wait for one counter with two targets
constexpr u32 longListWaitJobCount = 64;	// half wait for 1, half wait for 0

struct LongListData
{
	JobCounter* m_pGateCounter;
	std::atomic<u32> m_runningGateCount;
	std::atomic<b8> m_isGateOpen[2];
	std::atomic<u32> m_resumedCount[2];	// index is the target value
	std::atomic<u32> m_failCount;
};

struct LongListGateParam
{
	LongListData* m_pData;
	u32 m_gateIndex;
};

struct LongListWaitParam
{
	LongListData* m_pData;
	u32 m_targetValue;
};

// Keeps its worker busy until the test opens the gate of this job
void SpinUntilListGateOpenJob(JobSystem*, void* pParam)
{
	LongListGateParam* pGateParam = static_cast<LongListGateParam*>(pParam);

	pGateParam->m_pData->m_runningGateCount.fetch_add(1);
	while (!pGateParam->m_pData->m_isGateOpen[pGateParam->m_gateIndex].load())
	{
		CpuPause();
	}
}

// Waits for the gate counter with its own target value, then counts itself as resumed for that value
void WaitForListGateJob(JobSystem* pJobSystem, void* pParam)
{
	LongListWaitParam* pWaitParam	= static_cast<LongListWaitParam*>(pParam);
	LongListData* pData				= pWaitParam->m_pData;

	if (!pJobSystem->WaitForCounter(pData->m_pGateCounter, pWaitParam->m_targetValue))
	{
		pData->m_failCount.fetch_add(1);
	}

	pData->m_resumedCount[pWaitParam->m_targetValue].fetch_add(1);
}

// Counts the fibers on the wait list of pCounter, under its lock
u32 CountWaitingFibers(JobSystem* pJobSystem, JobCounter* pCounter)
{
	u32 waiterCount = 0;

	pCounter->m_lock.Lock();
	for (u32 fiberIndex = pCounter->m_firstWaiterFiberIndex; fiberIndex != invalidFiberIndex; fiberIndex = pJobSystem->m_pFiberWaiters[fiberIndex].m_nextFiberIndex)
	{
		++waiterCount;
	}
	pCounter->m_lock.Unlock();

	return waiterCount;
}

// Worker index check: each worker index must belong to one thread, also after waits
constexpr u32 workerIndexJobCount		= 96;	// below the spare fiber count
constexpr u32 workerIndexWaitCount		= 16;
constexpr u32 workerIndexMaxWorkerCount	= 64;

struct WorkerIndexData
{
	AdaptiveLock m_lock;
	std::thread::id m_threadIds[workerIndexMaxWorkerCount];
	std::atomic<u32> m_checkCount;
	std::atomic<u32> m_failCount;
};

// Checks that each worker index belongs to only one thread.
// It records the thread of the worker index. It counts a failure if a different thread used the same index before.
void CheckWorkerIndex(JobSystem* pJobSystem, WorkerIndexData* pData)
{
	const u32 workerIndex				= pJobSystem->GetCurrentWorkerIndex();
	const std::thread::id threadId		= std::this_thread::get_id();
	if (workerIndex >= workerIndexMaxWorkerCount)
	{
		pData->m_failCount.fetch_add(1);

		return;
	}

	pData->m_lock.Lock();
	std::thread::id& knownThreadId = pData->m_threadIds[workerIndex];
	if (knownThreadId == std::thread::id{})
	{
		knownThreadId = threadId;
	}
	else if (knownThreadId != threadId)
	{
		pData->m_failCount.fetch_add(1);
	}
	pData->m_lock.Unlock();

	pData->m_checkCount.fetch_add(1);
}

// Does nothing. The parent job only needs a child to wait for.
void EmptyWorkerIndexChildJob(JobSystem*, void*)
{
}

// Checks the worker index before and after each wait. The job can resume on a different worker.
void CheckWorkerIndexAcrossWaitsJob(JobSystem* pJobSystem, void* pParam)
{
	WorkerIndexData* pData = static_cast<WorkerIndexData*>(pParam);

	CheckWorkerIndex(pJobSystem, pData);
	for (u32 waitIndex = 0; waitIndex < workerIndexWaitCount; ++waitIndex)
	{
		JobDecl childDecl
		{
			EmptyWorkerIndexChildJob, nullptr
		};

		JobCounter* pCounter = nullptr;
		if (!pJobSystem->RunJobs(&childDecl, 1, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
		{
			pData->m_failCount.fetch_add(1);
		}

		CheckWorkerIndex(pJobSystem, pData);
	}
}

// Core check: each worker must run on its own core, also after a wait
constexpr u32 coreCheckJobCount = 32;	// below the spare fiber count with 64 workers

struct CoreCheckData
{
	std::atomic<u32> m_checkCount;
	std::atomic<u32> m_failCount;
};

// Checks that the current thread is a worker and runs on the core of that worker. If not, it counts a failure.
void CheckWorkerCore(JobSystem* pJobSystem, CoreCheckData* pData)
{
	const u32 workerIndex = pJobSystem->GetCurrentWorkerIndex();
	if (workerIndex == invalidWorkerIndex || WorkerThread::GetCurrentCoreIndex() != pJobSystem->GetWorkerCoreIndex(workerIndex))
	{
		pData->m_failCount.fetch_add(1);
	}

	pData->m_checkCount.fetch_add(1);
}

// Checks the core before and after a wait. The job can resume on a different worker.
void CheckWorkerCoreJob(JobSystem* pJobSystem, void* pParam)
{
	CoreCheckData* pData = static_cast<CoreCheckData*>(pParam);
	CheckWorkerCore(pJobSystem, pData);

	JobDecl childDecl
	{
		EmptyWorkerIndexChildJob, nullptr
	};

	JobCounter* pCounter = nullptr;
	if (!pJobSystem->RunJobs(&childDecl, 1, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
	{
		pData->m_failCount.fetch_add(1);
	}

	CheckWorkerCore(pJobSystem, pData);
}
#pragma endregion	// TEST_JOBS

TEST_CASE("Job System Runs Jobs From Main Thread", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	std::atomic<u32> count{ 0 };
	JobDecl jobDecls[256]{};
	for (JobDecl& jobDecl : jobDecls)
	{
		jobDecl.m_pEntryPoint	= IncrementJob;
		jobDecl.m_pParam		= &count;
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(jobDecls, 256, &pCounter));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));
	REQUIRE(count.load() == 256);
	REQUIRE(pCounter == nullptr);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Waits Inside Jobs", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	// 32 parents x 64 children, all parents wait at the same time
	constexpr u32 parentCount = 32;
	std::atomic<u32> childCounts[parentCount]{};
	ParentJobData parentData[parentCount]{};
	JobDecl parentDecls[parentCount]{};
	for (u32 parentIndex = 0; parentIndex < parentCount; ++parentIndex)
	{
		parentData[parentIndex]					= ParentJobData{ &childCounts[parentIndex], 64, false };
		parentDecls[parentIndex].m_pEntryPoint	= ParentJob;
		parentDecls[parentIndex].m_pParam		= &parentData[parentIndex];
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(parentDecls, parentCount, &pCounter));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));

	for (u32 parentIndex = 0; parentIndex < parentCount; ++parentIndex)
	{
		REQUIRE(parentData[parentIndex].m_isWaitSuccessful);
		REQUIRE(childCounts[parentIndex].load() == 64);
	}

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Runs Jobs In Push Order On One Worker", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 1 }));

	// The gate keeps the only worker busy while the main thread pushes the jobs
	GateJobData gateData{};
	JobDecl gateDecl{ GateJob, &gateData };
	JobCounter* pGateCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(&gateDecl, 1, &pGateCounter));

	while (!gateData.m_isEntered.load(std::memory_order_acquire))
	{
		CpuPause();
	}

	// Two RunJobs calls: the job queue is one FIFO queue
	OrderRecord record{};
	OrderJobData orderData[orderJobCount]{};
	JobDecl orderDecls[orderJobCount]{};
	for (u32 jobIndex = 0; jobIndex < orderJobCount; ++jobIndex)
	{
		orderData[jobIndex]					= OrderJobData{ &record, jobIndex };
		orderDecls[jobIndex].m_pEntryPoint	= RecordOrderJob;
		orderDecls[jobIndex].m_pParam		= &orderData[jobIndex];
	}

	JobCounter* pOrderCounters[2]{};
	REQUIRE(pJobSystem->RunJobs(orderDecls, orderJobCount / 2, &pOrderCounters[0]));
	REQUIRE(pJobSystem->RunJobs(&orderDecls[orderJobCount / 2], orderJobCount / 2, &pOrderCounters[1]));

	gateData.m_isOpen.store(true, std::memory_order_release);
	REQUIRE(pJobSystem->WaitForCounterAndFree(pGateCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pOrderCounters[0], 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pOrderCounters[1], 0));

	for (u32 jobIndex = 0; jobIndex < orderJobCount; ++jobIndex)
	{
		REQUIRE(record.m_order[jobIndex] == jobIndex);
	}

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Runs Jobs That Use Half The Fiber Stack", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 2 }));

	std::atomic<u32> count{ 0 };
	JobDecl jobDecls[16]{};
	for (JobDecl& jobDecl : jobDecls)
	{
		jobDecl.m_pEntryPoint	= LargeStackJob;
		jobDecl.m_pParam		= &count;
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(jobDecls, 16, &pCounter));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));
	REQUIRE(count.load() == 16);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Fails When The Counter Pool Is Empty", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);

	JobSystemCreationDesc jobSystemDesc{ 2 };
	jobSystemDesc.m_jobCounterCount = 2;
	REQUIRE(pJobSystem->Initialize(jobSystemDesc));

	std::atomic<u32> count{ 0 };
	JobDecl jobDecl{ IncrementJob, &count };
	JobCounter* pCounters[3]{};
	REQUIRE(pJobSystem->RunJobs(&jobDecl, 1, &pCounters[0]));
	REQUIRE(pJobSystem->RunJobs(&jobDecl, 1, &pCounters[1]));
	REQUIRE_FALSE(pJobSystem->RunJobs(&jobDecl, 1, &pCounters[2]));

	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounters[0], 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounters[1], 0));
	REQUIRE(pJobSystem->RunJobs(&jobDecl, 1, &pCounters[2]));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounters[2], 0));

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Stress Waits", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{}));

	// 200 rounds of 32 parents that wait
	for (u32 roundIndex = 0; roundIndex < 200; ++roundIndex)
	{
		constexpr u32 parentCount = 32;
		std::atomic<u32> childCounts[parentCount]{};
		ParentJobData parentData[parentCount]{};
		JobDecl parentDecls[parentCount]{};
		for (u32 parentIndex = 0; parentIndex < parentCount; ++parentIndex)
		{
			parentData[parentIndex]					= ParentJobData{ &childCounts[parentIndex], 16, false };
			parentDecls[parentIndex].m_pEntryPoint	= ParentJob;
			parentDecls[parentIndex].m_pParam		= &parentData[parentIndex];
		}

		JobCounter* pCounter = nullptr;
		REQUIRE(pJobSystem->RunJobs(parentDecls, parentCount, &pCounter));
		REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));

		for (u32 parentIndex = 0; parentIndex < parentCount; ++parentIndex)
		{
			REQUIRE(parentData[parentIndex].m_isWaitSuccessful);
		}
	}

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Workers Sleep When Idle And Wake For New Jobs", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 2 }));

	// Waits up to 2 seconds until all workers sleep
	const auto areAllWorkersAsleep = [pJobSystem]()
	{
		for (u32 tryIndex = 0; tryIndex < 2000; ++tryIndex)
		{
			if (pJobSystem->GetSleepingWorkerCount() == pJobSystem->GetWorkerThreadCount())
			{
				return true;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		return false;
	};

	REQUIRE(areAllWorkersAsleep());

	for (u32 roundIndex = 0; roundIndex < 3; ++roundIndex)
	{
		std::atomic<u32> count{ 0 };
		JobDecl jobDecls[64]{};
		for (JobDecl& jobDecl : jobDecls)
		{
			jobDecl.m_pEntryPoint	= IncrementJob;
			jobDecl.m_pParam		= &count;
		}

		JobCounter* pCounter = nullptr;
		REQUIRE(pJobSystem->RunJobs(jobDecls, 64, &pCounter));
		REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));
		REQUIRE(count.load() == 64);
		REQUIRE(areAllWorkersAsleep());
	}

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Fits In Its Default Heap", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem != nullptr);

	// 32 workers is more than most PCs need. All other values are the defaults.
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 32 }));
	REQUIRE(testHeap.IsInHeap(pJobSystem));

	// Heap use: the next allocation starts after all job system memory
	u8* pProbe = pAllocator->NewObject<u8>();
	REQUIRE(testHeap.IsInHeap(pProbe));
	Log(
		"{}: Job system heap use with 32 workers: {} KiB",
		__FUNCTION__,
		(pProbe - reinterpret_cast<const u8*>(testHeap.m_cpuHeap.GetBasePointer())) / KB(1)
	);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Runs One Frame Job For Each Frame From A Non-Worker Thread", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	FrameJobData frameData{};
	frameData.m_isEveryWaitSuccessful = true;

	// Wait for the last frame job, then start the next one
	constexpr u32 frameCount = 200;
	JobCounter* pFrameCounter = nullptr;
	for (u32 frameIndex = 0; frameIndex < frameCount; ++frameIndex)
	{
		if (pFrameCounter)
		{
			REQUIRE(pJobSystem->WaitForCounterAndFree(pFrameCounter, 0));
			REQUIRE(frameData.m_frameIndex == frameIndex);
		}

		JobDecl frameJobDecl
		{
			UpdateTestFrameJob, &frameData,
			"UpdateTestFrameJob"
		};

		REQUIRE(pJobSystem->RunJobs(&frameJobDecl, 1, &pFrameCounter));
	}

	// End of the loop: wait for the last frame job
	REQUIRE(pJobSystem->WaitForCounterAndFree(pFrameCounter, 0));
	REQUIRE(frameData.m_frameIndex == frameCount);
	REQUIRE(frameData.m_childCount.load() == frameCount * frameChildJobCount);
	REQUIRE(frameData.m_isEveryWaitSuccessful);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Gives Data To Each Frame Job And Its Output Back To The Main Thread", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	TestHandOffState frameState{};

	// Main loop: wait for the last frame job, copy the data, start the next frame job
	constexpr u32 frameCount = 200;
	JobCounter* pFrameCounter = nullptr;
	for (u32 frameIndex = 0; frameIndex < frameCount; ++frameIndex)
	{
		if (pFrameCounter)
		{
			REQUIRE(pJobSystem->WaitForCounterAndFree(pFrameCounter, 0));
		}

		const b8 isFrameDone		= frameState.m_frameCount > 0;
		const u64 doneFrameIndex	= isFrameDone ? frameState.m_frameCount - 1 : 0;

		// Copy of the pending data, then reset of its write count
		frameState.m_pendingIn.m_inFrameIndex	= frameIndex;
		frameState.m_frameIn						= frameState.m_pendingIn;
		frameState.m_pendingIn.m_writeCount		= 0;

		++frameState.m_frameCount;

		JobDecl frameJobDecl
		{
			UpdateHandOffFrameJob, &frameState,
			"UpdateHandOffFrameJob"
		};

		REQUIRE(pJobSystem->RunJobs(&frameJobDecl, 1, &pFrameCounter));

		// The main thread writes new data while the frame job runs
		for (u32 writeIndex = 0; writeIndex < frameIndex % handOffWritePattern; ++writeIndex)
		{
			++frameState.m_pendingIn.m_writeCount;
		}

		// Output of the done frame, read while the next frame job runs
		if (isFrameDone)
		{
			const TestHandOffOut& frameOut		= frameState.m_frameOut[doneFrameIndex % handOffBufferCount];
			const u64 expectedWriteCount		= doneFrameIndex > 0 ? (doneFrameIndex - 1) % handOffWritePattern : 0;

			REQUIRE(frameOut.m_frameIndex == doneFrameIndex);
			REQUIRE(frameOut.m_inFrameIndex == doneFrameIndex);
			REQUIRE(frameOut.m_writeCount == expectedWriteCount);
		}
	}

	// End of the loop: wait for the last frame job
	REQUIRE(pJobSystem->WaitForCounterAndFree(pFrameCounter, 0));
	REQUIRE(frameState.m_frameOut[(frameCount - 1) % handOffBufferCount].m_frameIndex == frameCount - 1);
	REQUIRE(frameState.m_badInCount.load() == 0);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Waits With An Empty Fiber Pool", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);

	// Smallest pool: one loop fiber and one spare fiber for each worker
	JobSystemCreationDesc jobSystemDesc{};
	jobSystemDesc.m_workerThreadCount	= 2;
	jobSystemDesc.m_fiberCount			= 4;
	REQUIRE(pJobSystem->Initialize(jobSystemDesc));

	EmptyPoolData poolData{};

	// The gate job keeps one worker busy
	JobDecl gateDecl
	{
		SpinUntilGateOpenJob, &poolData
	};

	REQUIRE(pJobSystem->RunJobs(&gateDecl, 1, &poolData.m_pGateCounter));
	REQUIRE(WaitUntil([&]() { return poolData.m_isGateRunning.load(); }));

	// Two waits on the other worker take the two spare fibers
	JobDecl waitDecls[2]{};
	for (JobDecl& waitDecl : waitDecls)
	{
		waitDecl.m_pEntryPoint	= WaitForGateCounterJob;
		waitDecl.m_pParam		= &poolData;
	}

	JobCounter* pWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(waitDecls, 2, &pWaitCounter));
	REQUIRE(WaitUntil([&]() { return pJobSystem->m_freeFibers.IsEmpty(); }));

	// The third wait finds no free fiber and spins
	JobDecl childWaitDecl
	{
		WaitForSpinChildJob, &poolData
	};

	JobCounter* pChildWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(&childWaitDecl, 1, &pChildWaitCounter));
	REQUIRE(WaitUntil([&]() { return pJobSystem->m_fiberWaitWorkerCount.load() == 1; }));

	// The gate makes two fibers ready. The wait that spins can take one of them.
	poolData.m_isChildOpen.store(true);
	poolData.m_isGateOpen.store(true);

	REQUIRE(pJobSystem->WaitForCounterAndFree(pChildWaitCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pWaitCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(poolData.m_pGateCounter, 0));
	REQUIRE(poolData.m_failCount.load() == 0);
	REQUIRE(pJobSystem->m_fiberWaitWorkerCount.load() == 0);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Continues A Wait That Ends While No Fiber Is Free", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);

	// One loop fiber and one spare fiber for each worker
	JobSystemCreationDesc jobSystemDesc{};
	jobSystemDesc.m_workerThreadCount	= 3;
	jobSystemDesc.m_fiberCount			= 6;
	REQUIRE(pJobSystem->Initialize(jobSystemDesc));

	EndedWaitData waitData{};

	// The two hold jobs keep two workers busy
	EndedWaitParam holdParams[holdJobCount]
	{
		{ &waitData, 0 },
		{ &waitData, 1 }
	};

	JobDecl holdDecls[holdJobCount]
	{
		{ HoldThenWaitForChildJob, &holdParams[0] },
		{ HoldThenWaitForChildJob, &holdParams[1] }
	};

	REQUIRE(pJobSystem->RunJobs(holdDecls, holdJobCount, &waitData.m_pHoldCounter));
	REQUIRE(WaitUntil([&]() { return waitData.m_runningHoldCount.load() == holdJobCount; }));

	// Three waits on the third worker take the spare fibers
	EndedWaitParam fullWaitParam{ &waitData, 0 };
	JobDecl fullWaitDecls[3]{};
	for (JobDecl& fullWaitDecl : fullWaitDecls)
	{
		fullWaitDecl.m_pEntryPoint	= WaitForHoldCounterJob;
		fullWaitDecl.m_pParam		= &fullWaitParam;
	}

	JobCounter* pFullWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(fullWaitDecls, 3, &pFullWaitCounter));
	REQUIRE(WaitUntil([&]() { return pJobSystem->m_freeFibers.IsEmpty(); }));

	// The third worker spins for a fiber. Its wait ends when hold job 0 ends.
	EndedWaitParam halfWaitParam{ &waitData, 1 };
	JobDecl halfWaitDecl{ WaitForHoldCounterJob, &halfWaitParam };
	JobCounter* pHalfWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(&halfWaitDecl, 1, &pHalfWaitCounter));
	REQUIRE(WaitUntil([&]() { return pJobSystem->m_fiberWaitWorkerCount.load() == 1; }));

	// The worker of hold job 0 takes this wait next
	JobCounter* pLateWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(fullWaitDecls, 1, &pLateWaitCounter));

	// Now all workers wait with no free fiber. The wait of the third worker is complete, so it must continue and run the child job.
	waitData.m_isHoldOpen[0].store(true);
	waitData.m_isHoldOpen[1].store(true);

	REQUIRE(pJobSystem->WaitForCounterAndFree(pHalfWaitCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pLateWaitCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pFullWaitCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(waitData.m_pHoldCounter, 0));
	REQUIRE(waitData.m_childCount.load() == 1);
	REQUIRE(waitData.m_failCount.load() == 0);
	REQUIRE(pJobSystem->m_fiberWaitWorkerCount.load() == 0);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Lets Many Fibers Wait For One Counter", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	LongListData listData{};

	// Two gate jobs. The counter goes to 1, then to 0.
	LongListGateParam gateParams[2]
	{
		{ &listData, 0 },
		{ &listData, 1 }
	};

	JobDecl gateDecls[2]
	{
		{ SpinUntilListGateOpenJob, &gateParams[0] },
		{ SpinUntilListGateOpenJob, &gateParams[1] }
	};

	REQUIRE(pJobSystem->RunJobs(gateDecls, 2, &listData.m_pGateCounter));
	REQUIRE(WaitUntil([&]() { return listData.m_runningGateCount.load() == 2; }));

	// All wait jobs go on the wait list
	LongListWaitParam waitParams[longListWaitJobCount]{};
	JobDecl waitDecls[longListWaitJobCount]{};
	for (u32 jobIndex = 0; jobIndex < longListWaitJobCount; ++jobIndex)
	{
		waitParams[jobIndex]				= LongListWaitParam{ &listData, jobIndex % 2 };
		waitDecls[jobIndex].m_pEntryPoint	= WaitForListGateJob;
		waitDecls[jobIndex].m_pParam		= &waitParams[jobIndex];
	}

	JobCounter* pWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(waitDecls, longListWaitJobCount, &pWaitCounter));
	REQUIRE(WaitUntil([&]() { return CountWaitingFibers(pJobSystem, listData.m_pGateCounter) == longListWaitJobCount; }));

	// First gate: only the jobs that wait for 1 resume
	listData.m_isGateOpen[0].store(true);
	REQUIRE(WaitUntil([&]() { return listData.m_resumedCount[1].load() == longListWaitJobCount / 2; }));
	REQUIRE(listData.m_resumedCount[0].load() == 0);
	REQUIRE(CountWaitingFibers(pJobSystem, listData.m_pGateCounter) == longListWaitJobCount / 2);

	// Second gate: all other jobs resume
	listData.m_isGateOpen[1].store(true);
	REQUIRE(pJobSystem->WaitForCounterAndFree(pWaitCounter, 0));
	REQUIRE(listData.m_resumedCount[0].load() == longListWaitJobCount / 2);
	REQUIRE(listData.m_failCount.load() == 0);
	REQUIRE(pJobSystem->WaitForCounterAndFree(listData.m_pGateCounter, 0));

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Keeps The Worker Index Correct After Waits", "[jobSystem]")
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	WorkerIndexData indexData{};

	JobDecl jobDecls[workerIndexJobCount]{};
	for (JobDecl& jobDecl : jobDecls)
	{
		jobDecl.m_pEntryPoint	= CheckWorkerIndexAcrossWaitsJob;
		jobDecl.m_pParam		= &indexData;
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(jobDecls, workerIndexJobCount, &pCounter));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));

	REQUIRE(indexData.m_checkCount.load() == workerIndexJobCount * (workerIndexWaitCount + 1));
	REQUIRE(indexData.m_failCount.load() == 0);
	REQUIRE(pJobSystem->GetCurrentWorkerIndex() == invalidWorkerIndex);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Locks Each Worker And The Main Thread To A Core", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);

	// Default worker count: one worker for each available core
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{}));

	u32 coreIndices[maxCoreCount]{};
	const u32 coreCount = WorkerThread::GetAvailableCores(coreIndices, maxCoreCount);
	REQUIRE(pJobSystem->GetWorkerThreadCount() == coreCount);
	REQUIRE(WorkerThread::GetCurrentCoreIndex() == coreIndices[0]);

	for (u32 workerIndex = 0; workerIndex < pJobSystem->GetWorkerThreadCount(); ++workerIndex)
	{
		REQUIRE(pJobSystem->GetWorkerCoreIndex(workerIndex) == coreIndices[workerIndex % coreCount]);
	}

	// Each job checks the core of its thread. Jobs that wait can resume on a different worker.
	CoreCheckData coreData{};
	JobDecl jobDecls[coreCheckJobCount]{};
	for (JobDecl& jobDecl : jobDecls)
	{
		jobDecl.m_pEntryPoint	= CheckWorkerCoreJob;
		jobDecl.m_pParam		= &coreData;
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(jobDecls, coreCheckJobCount, &pCounter));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));
	REQUIRE(coreData.m_checkCount.load() == coreCheckJobCount * 2);
	REQUIRE(coreData.m_failCount.load() == 0);

	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job System Wakes A Sleeping Worker For Fibers That A Job Made Ready", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 2 }));

	// The gate job keeps one worker busy
	EmptyPoolData gateData{};
	JobDecl gateDecl
	{
		SpinUntilGateOpenJob, &gateData
	};

	REQUIRE(pJobSystem->RunJobs(&gateDecl, 1, &gateData.m_pGateCounter));
	REQUIRE(WaitUntil([&]() { return gateData.m_isGateRunning.load(); }));

	// The other worker runs the waits. Their fibers go on the wait list of the gate counter. Then that worker sleeps.
	constexpr u32 waitJobCount = 8;
	JobDecl waitDecls[waitJobCount]{};
	for (JobDecl& waitDecl : waitDecls)
	{
		waitDecl.m_pEntryPoint	= WaitForGateCounterJob;
		waitDecl.m_pParam		= &gateData;
	}

	JobCounter* pWaitCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(waitDecls, waitJobCount, &pWaitCounter));
	REQUIRE(WaitUntil([&]() { return pJobSystem->GetSleepingWorkerCount() == 1 && pJobSystem->m_jobQueue.IsEmpty(); }));

	// The gate job ends. Its counter goes to 0, and its worker pushes the 8 fibers to the ready queue and wakes the worker that sleeps.
	gateData.m_isGateOpen.store(true);

	REQUIRE(pJobSystem->WaitForCounterAndFree(pWaitCounter, 0));
	REQUIRE(pJobSystem->WaitForCounterAndFree(gateData.m_pGateCounter, 0));
	REQUIRE(gateData.m_failCount.load() == 0);

	// All workers sleep again, and all spare fibers are free
	REQUIRE(WaitUntil([&]() { return pJobSystem->GetSleepingWorkerCount() == 2; }));
	REQUIRE(pJobSystem->m_freeFibers.GetCount() == pJobSystem->m_fiberCount - pJobSystem->GetWorkerThreadCount());

	pAllocator->DeleteObject(pJobSystem);
}

#pragma region JOB_MUTEX_TEST_JOBS
constexpr u32 mutexSectionJobCount		= 64;
constexpr u32 mutexMainThreadLockCount	= 64;

// Section data for the job mutex tests
// m_sectionCount: not atomic. Only the holder of the job mutex reads and writes it.
struct MutexSectionData
{
	JobMutex* m_pMutex;
	u32 m_sectionCount;
	std::atomic<u32> m_insideCount;		// holders inside the section
	std::atomic<u32> m_childCount;
	std::atomic<u32> m_failCount;
};

// Locks the mutex, then waits for a child job inside the section. Then it adds 1 to the section count.
void LockAndWaitJob(JobSystem* pJobSystem, void* pParam)
{
	MutexSectionData* pData = static_cast<MutexSectionData*>(pParam);
	if (!pJobSystem->LockJobMutex(pData->m_pMutex))
	{
		pData->m_failCount.fetch_add(1);

		return;
	}

	if (pData->m_insideCount.fetch_add(1) != 0)
	{
		pData->m_failCount.fetch_add(1);
	}

	const u32 sectionCount = pData->m_sectionCount;

	// Wait with the mutex locked: the fiber stops, the worker runs the child
	JobDecl childDecl{ IncrementJob, &pData->m_childCount };
	JobCounter* pCounter = nullptr;
	if (!pJobSystem->RunJobs(&childDecl, 1, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
	{
		pData->m_failCount.fetch_add(1);
	}

	pData->m_sectionCount = sectionCount + 1;
	pData->m_insideCount.fetch_sub(1);

	if (!pJobSystem->UnlockJobMutex(pData->m_pMutex))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Records the order in which the jobs get the job mutex
struct MutexOrderData
{
	JobMutex* m_pMutex;
	OrderRecord* m_pRecord;
	u32 m_jobId;
};

// Locks the job mutex and writes its job id into the next slot of the order record
void LockAndRecordOrderJob(JobSystem* pJobSystem, void* pParam)
{
	MutexOrderData* pData = static_cast<MutexOrderData*>(pParam);
	if (!pJobSystem->LockJobMutex(pData->m_pMutex))
	{
		return;
	}

	OrderRecord* pRecord = pData->m_pRecord;
	pRecord->m_order[pRecord->m_nextSlot.fetch_add(1)] = pData->m_jobId;

	pJobSystem->UnlockJobMutex(pData->m_pMutex);
}

// Holds the job mutex until a thread outside the job system waits for it
// m_value: not atomic. Only the holder of the job mutex reads and writes it.
struct MutexHoldData
{
	JobMutex* m_pMutex;
	std::atomic<b8> m_isLocked;
	u32 m_value;
};

// Holds the job mutex until a thread outside the job system waits for it. Then it sets m_value and unlocks the mutex.
void HoldUntilThreadWaitsJob(JobSystem* pJobSystem, void* pParam)
{
	MutexHoldData* pData = static_cast<MutexHoldData*>(pParam);
	if (!pJobSystem->LockJobMutex(pData->m_pMutex))
	{
		return;
	}

	pData->m_isLocked.store(true, std::memory_order_release);

	u32 externalWaiterCount = 0;
	while (externalWaiterCount == 0)
	{
		pData->m_pMutex->m_lock.Lock();
		externalWaiterCount = pData->m_pMutex->m_externalWaiterCount;
		pData->m_pMutex->m_lock.Unlock();

		CpuPause();
	}

	pData->m_value = 42;
	pJobSystem->UnlockJobMutex(pData->m_pMutex);
}

// Counts the fibers on the wait list of pMutex, under its lock
u32 CountMutexWaitingFibers(JobSystem* pJobSystem, JobMutex* pMutex)
{
	u32 waiterCount = 0;

	pMutex->m_lock.Lock();
	for (u32 fiberIndex = pMutex->m_firstWaiterFiberIndex; fiberIndex != invalidFiberIndex; fiberIndex = pJobSystem->m_pFiberWaiters[fiberIndex].m_nextFiberIndex)
	{
		++waiterCount;
	}
	pMutex->m_lock.Unlock();

	return waiterCount;
}

// Locks and unlocks a job mutex, then counts itself
struct MutexCountData
{
	JobMutex* m_pMutex;
	std::atomic<u32> m_doneCount;
	std::atomic<u32> m_failCount;
};

// Locks and unlocks the job mutex, then counts itself as done
void LockAndCountJob(JobSystem* pJobSystem, void* pParam)
{
	MutexCountData* pData = static_cast<MutexCountData*>(pParam);
	if (!pJobSystem->LockJobMutex(pData->m_pMutex) || !pJobSystem->UnlockJobMutex(pData->m_pMutex))
	{
		pData->m_failCount.fetch_add(1);
	}

	pData->m_doneCount.fetch_add(1);
}
#pragma endregion	// JOB_MUTEX_TEST_JOBS

TEST_CASE("Job Mutex Locks And Unlocks On The Main Thread", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 2 }));

	JobMutex* pMutex = pAllocator->NewObject<JobMutex>();
	REQUIRE_FALSE(pMutex->IsLocked());

	REQUIRE(pJobSystem->TryLockJobMutex(pMutex));
	REQUIRE(pMutex->IsLocked());
	REQUIRE_FALSE(pJobSystem->TryLockJobMutex(pMutex));
	REQUIRE(pJobSystem->UnlockJobMutex(pMutex));
	REQUIRE_FALSE(pMutex->IsLocked());

	// A second unlock fails and logs an error
	REQUIRE_FALSE(pJobSystem->UnlockJobMutex(pMutex));

	REQUIRE(pJobSystem->LockJobMutex(pMutex));
	REQUIRE(pJobSystem->UnlockJobMutex(pMutex));
	REQUIRE_FALSE(pJobSystem->LockJobMutex(nullptr));

	REQUIRE(pMutex->Release());
	pAllocator->DeleteObject(pMutex);
	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job Mutex Protects A Section That Waits For A Counter", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 4 }));

	MutexSectionData sectionData{};
	sectionData.m_pMutex = pAllocator->NewObject<JobMutex>();

	JobDecl jobDecls[mutexSectionJobCount]{};
	for (JobDecl& jobDecl : jobDecls)
	{
		jobDecl.m_pEntryPoint	= LockAndWaitJob;
		jobDecl.m_pParam		= &sectionData;
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(jobDecls, mutexSectionJobCount, &pCounter));

	// The main thread also uses the section, so it blocks between the jobs
	for (u32 lockIndex = 0; lockIndex < mutexMainThreadLockCount; ++lockIndex)
	{
		REQUIRE(pJobSystem->LockJobMutex(sectionData.m_pMutex));
		REQUIRE(sectionData.m_insideCount.fetch_add(1) == 0);
		++sectionData.m_sectionCount;
		sectionData.m_insideCount.fetch_sub(1);
		REQUIRE(pJobSystem->UnlockJobMutex(sectionData.m_pMutex));
	}

	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));
	REQUIRE(sectionData.m_failCount.load() == 0);
	REQUIRE(sectionData.m_childCount.load() == mutexSectionJobCount);
	REQUIRE(sectionData.m_sectionCount == mutexSectionJobCount + mutexMainThreadLockCount);
	REQUIRE_FALSE(sectionData.m_pMutex->IsLocked());

	pAllocator->DeleteObject(sectionData.m_pMutex);
	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job Mutex Goes To The Fibers On Its Wait List In Order On One Worker", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 1 }));

	// The main thread holds the mutex, so all jobs go on the wait list
	JobMutex* pMutex = pAllocator->NewObject<JobMutex>();
	REQUIRE(pJobSystem->LockJobMutex(pMutex));

	OrderRecord record{};
	MutexOrderData orderData[orderJobCount]{};
	JobDecl orderDecls[orderJobCount]{};
	for (u32 jobIndex = 0; jobIndex < orderJobCount; ++jobIndex)
	{
		orderData[jobIndex]					= MutexOrderData{ pMutex, &record, jobIndex };
		orderDecls[jobIndex].m_pEntryPoint	= LockAndRecordOrderJob;
		orderDecls[jobIndex].m_pParam		= &orderData[jobIndex];
	}

	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(orderDecls, orderJobCount, &pCounter));

	// One worker holds all waits: the fibers wait, not the worker
	REQUIRE(WaitUntil([&]() { return CountMutexWaitingFibers(pJobSystem, pMutex) == orderJobCount; }));
	REQUIRE(record.m_nextSlot.load() == 0);

	REQUIRE(pJobSystem->UnlockJobMutex(pMutex));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));

	for (u32 jobIndex = 0; jobIndex < orderJobCount; ++jobIndex)
	{
		REQUIRE(record.m_order[jobIndex] == jobIndex);
	}

	REQUIRE_FALSE(pMutex->IsLocked());

	pAllocator->DeleteObject(pMutex);
	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job Mutex Blocks A Thread Outside The Job System", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{ 2 }));

	MutexHoldData holdData{};
	holdData.m_pMutex = pAllocator->NewObject<JobMutex>();

	JobDecl holdDecl{ HoldUntilThreadWaitsJob, &holdData };
	JobCounter* pCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(&holdDecl, 1, &pCounter));
	REQUIRE(WaitUntil([&]() { return holdData.m_isLocked.load(std::memory_order_acquire); }));

	// Blocks until the job sees this thread on the waiter count and unlocks
	REQUIRE(pJobSystem->LockJobMutex(holdData.m_pMutex));
	REQUIRE(holdData.m_value == 42);
	REQUIRE(pJobSystem->UnlockJobMutex(holdData.m_pMutex));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));

	pAllocator->DeleteObject(holdData.m_pMutex);
	pAllocator->DeleteObject(pJobSystem);
}

TEST_CASE("Job Mutex Held By The Main Thread Is Not A Fiber Pool Deadlock", "[jobSystem]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);

	// One loop fiber and one spare fiber for each worker
	JobSystemCreationDesc jobSystemDesc{};
	jobSystemDesc.m_workerThreadCount	= 2;
	jobSystemDesc.m_fiberCount			= 4;
	REQUIRE(pJobSystem->Initialize(jobSystemDesc));

	// The main thread holds both mutexes
	MutexCountData listData{ pAllocator->NewObject<JobMutex>() };
	MutexCountData spinData{ pAllocator->NewObject<JobMutex>() };
	REQUIRE(pJobSystem->LockJobMutex(listData.m_pMutex));
	REQUIRE(pJobSystem->LockJobMutex(spinData.m_pMutex));

	// Two jobs go on the wait list of the first mutex. They take the two spare fibers.
	JobDecl listDecls[2]
	{
		{ LockAndCountJob, &listData },
		{ LockAndCountJob, &listData }
	};

	JobCounter* pListCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(listDecls, 2, &pListCounter));
	REQUIRE(WaitUntil([&]() { return CountMutexWaitingFibers(pJobSystem, listData.m_pMutex) == 2; }));

	// Two jobs wait for the second mutex. Now all workers spin for a fiber.
	JobDecl spinDecls[2]
	{
		{ LockAndCountJob, &spinData },
		{ LockAndCountJob, &spinData }
	};

	JobCounter* pSpinCounter = nullptr;
	REQUIRE(pJobSystem->RunJobs(spinDecls, 2, &pSpinCounter));
	REQUIRE(WaitUntil([&]() { return pJobSystem->m_fiberWaitWorkerCount.load() == 2; }));

	// Time for many deadlock checks
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	REQUIRE(spinData.m_doneCount.load() == 0);

	// No fiber is on the list of the second mutex. The jobs that spin must see the unlock.
	REQUIRE(pJobSystem->UnlockJobMutex(spinData.m_pMutex));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pSpinCounter, 0));
	REQUIRE(spinData.m_doneCount.load() == 2);
	REQUIRE(listData.m_doneCount.load() == 0);

	REQUIRE(pJobSystem->UnlockJobMutex(listData.m_pMutex));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pListCounter, 0));
	REQUIRE(listData.m_doneCount.load() == 2);
	REQUIRE(listData.m_failCount.load() + spinData.m_failCount.load() == 0);
	REQUIRE(pJobSystem->m_threadLockCount.load() == 0);

	pAllocator->DeleteObject(spinData.m_pMutex);
	pAllocator->DeleteObject(listData.m_pMutex);
	pAllocator->DeleteObject(pJobSystem);
}

#pragma region SUM_TEST_JOBS
constexpr u64 sumTestNumberCount		= 12'000'000;		// random numbers in A, and in B
constexpr u64 sumBenchmarkNumberCount	= 12'000'000'000;	// random numbers in A, and in B
constexpr u32 sumTestMaxNumber			= 100;

// One part of A or B. One child job adds one part.
struct SumPart
{
	u64 m_seed;
	u64 m_numberCount;
	u64 m_sum;
};

// Data of all jobs of the sum test. It stays alive until SumMainJob ends.
// Counters: SumMainJob sets each counter before it starts a job that waits for it. SumMainJob also frees them.
// m_endTime: C is ready, before the print
struct SumTestData
{
	SumPart m_partsA[maxCoreCount];
	SumPart m_partsB[maxCoreCount];
	u32 m_partCount;
	u64 m_a;
	u64 m_b;
	u64 m_c;
	JobCounter* m_pCalculateACounter;
	JobCounter* m_pCalculateBCounter;
	JobCounter* m_pSumABCounter;
	JobCounter* m_pPrintCCounter;
	std::chrono::steady_clock::time_point m_endTime;
	std::atomic<u32> m_failCount;
};

// Changes the random state and returns 32 random bits
u32 GetRandomBits(u64& randomState)
{
	randomState = randomState * 0xFF1CD035 + 5;

	return static_cast<u32>(randomState >> 32);
}

// Divides numberCount into partCount parts, each with its own seed.
// If the division has a remainder, the first parts get one more number each.
void MakeSumParts(SumPart* pParts, const u32 partCount, const u64 numberCount, u64& randomState)
{
	for (u32 partIndex = 0; partIndex < partCount; ++partIndex)
	{
		const u64 highBits	= GetRandomBits(randomState);
		const u64 lowBits	= GetRandomBits(randomState);

		pParts[partIndex].m_seed		= (highBits << 32) | lowBits;
		pParts[partIndex].m_numberCount	= numberCount / partCount + (partIndex < numberCount % partCount ? 1 : 0);
	}
}

// Adds the random numbers of one part, from 1 to sumTestMaxNumber. The single-threaded version and the child jobs use it.
u64 AddRandomNumbers(const SumPart& part)
{
	u64 randomState	= part.m_seed;
	u64 sum			= 0;
	for (u64 numberIndex = 0; numberIndex < part.m_numberCount; ++numberIndex)
	{
		sum += ((static_cast<u64>(GetRandomBits(randomState)) * sumTestMaxNumber) >> 32) + 1;
	}

	return sum;
}

// Adds all parts on the current thread, with no jobs
u64 AddPartsOnThread(const SumPart* pParts, const u32 partCount)
{
	u64 sum = 0;
	for (u32 partIndex = 0; partIndex < partCount; ++partIndex)
	{
		sum += AddRandomNumbers(pParts[partIndex]);
	}

	return sum;
}

// Adds the random numbers of one part and keeps the sum in that part
void AddNumbersJob(JobSystem*, void* pParam)
{
	SumPart* pPart	= static_cast<SumPart*>(pParam);
	pPart->m_sum	= AddRandomNumbers(*pPart);
}

// Adds all parts with one child job for each part. Call it only in a job.
b8 AddPartsWithJobs(JobSystem* pJobSystem, SumPart* pParts, const u32 partCount, u64& sum)
{
	JobDecl childDecls[maxCoreCount]{};
	for (u32 partIndex = 0; partIndex < partCount; ++partIndex)
	{
		childDecls[partIndex] = JobDecl{ AddNumbersJob, &pParts[partIndex], "AddNumbers" };
	}

	JobCounter* pCounter = nullptr;
	if (!pJobSystem->RunJobs(childDecls, partCount, &pCounter) || !pJobSystem->WaitForCounterAndFree(pCounter, 0))
	{
		return false;
	}

	sum = 0;
	for (u32 partIndex = 0; partIndex < partCount; ++partIndex)
	{
		sum += pParts[partIndex].m_sum;
	}

	return true;
}

// Calculates A with child jobs
void CalculateAJob(JobSystem* pJobSystem, void* pParam)
{
	SumTestData* pData = static_cast<SumTestData*>(pParam);
	if (!AddPartsWithJobs(pJobSystem, pData->m_partsA, pData->m_partCount, pData->m_a))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Calculates B with child jobs
void CalculateBJob(JobSystem* pJobSystem, void* pParam)
{
	SumTestData* pData = static_cast<SumTestData*>(pParam);
	if (!AddPartsWithJobs(pJobSystem, pData->m_partsB, pData->m_partCount, pData->m_b))
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Waits for CalculateA and CalculateB, then sets C
void SumABJob(JobSystem* pJobSystem, void* pParam)
{
	SumTestData* pData = static_cast<SumTestData*>(pParam);
	if (!pJobSystem->WaitForCounter(pData->m_pCalculateACounter, 0) || !pJobSystem->WaitForCounter(pData->m_pCalculateBCounter, 0))
	{
		pData->m_failCount.fetch_add(1);

		return;
	}

	pData->m_c = pData->m_a + pData->m_b;
}

// Waits for CalculateA, CalculateB and SumAB, then prints the result
void PrintCJob(JobSystem* pJobSystem, void* pParam)
{
	SumTestData* pData = static_cast<SumTestData*>(pParam);

	const b8 isReady = pJobSystem->WaitForCounter(pData->m_pCalculateACounter, 0)
		&& pJobSystem->WaitForCounter(pData->m_pCalculateBCounter, 0)
		&& pJobSystem->WaitForCounter(pData->m_pSumABCounter, 0);

	if (!isReady)
	{
		pData->m_failCount.fetch_add(1);

		return;
	}

	pData->m_endTime = std::chrono::steady_clock::now();

	Log(
		"{}: A = {}, B = {}, C = A + B = {}",
		__FUNCTION__,
		pData->m_a,
		pData->m_b,
		pData->m_c
	);
}

// Starts the four jobs, then waits for them.
// It frees the counters in the reverse order, because the later jobs wait for the counters of the earlier jobs.
// It also waits if a start failed, because the other jobs still use the data.
void SumMainJob(JobSystem* pJobSystem, void* pParam)
{
	SumTestData* pData = static_cast<SumTestData*>(pParam);

	const JobDecl calculateADecl{ CalculateAJob, pData, "CalculateA" };
	const JobDecl calculateBDecl{ CalculateBJob, pData, "CalculateB" };
	const JobDecl sumABDecl{ SumABJob, pData, "SumAB" };
	const JobDecl printCDecl{ PrintCJob, pData, "PrintC" };

	b8 isSuccess = pJobSystem->RunJobs(&calculateADecl, 1, &pData->m_pCalculateACounter);
	isSuccess = pJobSystem->RunJobs(&calculateBDecl, 1, &pData->m_pCalculateBCounter) && isSuccess;
	isSuccess = pJobSystem->RunJobs(&sumABDecl, 1, &pData->m_pSumABCounter) && isSuccess;
	isSuccess = pJobSystem->RunJobs(&printCDecl, 1, &pData->m_pPrintCCounter) && isSuccess;

	isSuccess = pJobSystem->WaitForCounterAndFree(pData->m_pPrintCCounter, 0) && isSuccess;
	isSuccess = pJobSystem->WaitForCounterAndFree(pData->m_pSumABCounter, 0) && isSuccess;
	isSuccess = pJobSystem->WaitForCounterAndFree(pData->m_pCalculateBCounter, 0) && isSuccess;
	isSuccess = pJobSystem->WaitForCounterAndFree(pData->m_pCalculateACounter, 0) && isSuccess;

	if (!isSuccess)
	{
		pData->m_failCount.fetch_add(1);
	}
}

// Returns the milliseconds between two times
f64 GetMilliseconds(const std::chrono::steady_clock::time_point startTime, const std::chrono::steady_clock::time_point endTime)
{
	return std::chrono::duration<f64, std::milli>(endTime - startTime).count();
}

// Compares one thread with the job system: calculates A, B and C in both ways. The results must be equal.
// It logs the two times, without the prints and without the start of the job system. It does not check them, because they depend on the PC.
// The numbers come from the Catch2 seed. To get the same numbers again, use --rng-seed.
void RunSumTest(const u64 numberCount)
{
	TestCpuHeap testHeap(defaultJobSystemHeapCapacityInBytes, AllocatorType::MONOTONIC);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	JobSystem* pJobSystem			= pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pJobSystem->Initialize(JobSystemCreationDesc{}));

	// One part for each worker
	SumTestData sumData{};
	sumData.m_partCount = std::min<u32>(pJobSystem->GetWorkerThreadCount(), maxCoreCount);

	u64 randomState = Catch::getSeed();
	MakeSumParts(sumData.m_partsA, sumData.m_partCount, numberCount, randomState);
	MakeSumParts(sumData.m_partsB, sumData.m_partCount, numberCount, randomState);

	// Single-threaded. The workers have no jobs and sleep.
	const auto threadStartTime	= std::chrono::steady_clock::now();
	const u64 a					= AddPartsOnThread(sumData.m_partsA, sumData.m_partCount);
	const u64 b					= AddPartsOnThread(sumData.m_partsB, sumData.m_partCount);
	const u64 c					= a + b;
	const auto threadEndTime	= std::chrono::steady_clock::now();

	// Job system
	const JobDecl mainDecl{ SumMainJob, &sumData, "SumMain" };
	JobCounter* pCounter = nullptr;

	const auto jobStartTime = std::chrono::steady_clock::now();
	REQUIRE(pJobSystem->RunJobs(&mainDecl, 1, &pCounter));
	REQUIRE(pJobSystem->WaitForCounterAndFree(pCounter, 0));

	REQUIRE(sumData.m_failCount.load() == 0);
	REQUIRE(sumData.m_a == a);
	REQUIRE(sumData.m_b == b);
	REQUIRE(sumData.m_c == c);

	// Each number is from 1 to sumTestMaxNumber
	REQUIRE(a >= numberCount);
	REQUIRE(a <= numberCount * sumTestMaxNumber);

	const f64 threadTimeInMilliseconds	= GetMilliseconds(threadStartTime, threadEndTime);
	const f64 jobTimeInMilliseconds		= GetMilliseconds(jobStartTime, sumData.m_endTime);
	Log(
		"{}: {} numbers in A and in B. Single-threaded: {:.2f} ms, job system: {:.2f} ms, {:.1f} times faster",
		__FUNCTION__,
		numberCount,
		threadTimeInMilliseconds,
		jobTimeInMilliseconds,
		threadTimeInMilliseconds / jobTimeInMilliseconds
	);

	pAllocator->DeleteObject(pJobSystem);
}
#pragma endregion	// SUM_TEST_JOBS

TEST_CASE("Job System Adds Random Numbers With The Same Result As One Thread", "[jobSystem]")
{
	RunSumTest(sumTestNumberCount);
}

// Hidden: it takes a long time, so it runs only with the filter [benchmark]
TEST_CASE("Benchmark Of 12 Billion Random Numbers With Jobs And On One Thread", "[.][benchmark]")
{
	RunSumTest(sumBenchmarkNumberCount);
}
