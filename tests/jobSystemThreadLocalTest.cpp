#include "testIncludes.h"

namespace
{
	constexpr u32 migrationTurnsPerThread = 32;

	// State for a fiber that moves between two OS threads.
	// The main thread owns all pointers until both threads stop.
	struct MigrationData
	{
		JobSystemThreadLocal* m_pThreadLocal;
		Fiber* m_pFiber;
		Fiber* m_pThreadFibers[2];
		WorkerState m_workerStates[2];
		std::atomic<u32> m_turn;
		std::atomic<u32> m_visitCount;
		std::atomic<b8> m_isFailed;
	};

	struct MigrationThreadParam
	{
		MigrationData* m_pData;
		u32 m_threadIndex;
	};

	// Checks the OS TLS state before and after each switch to a different thread.
	// Example use: FiberCreationDesc{ RunMigrationFiber, &data, minFiberStackSizeInBytes }.
	void RunMigrationFiber(void* pParam)
	{
		MigrationData* pData = static_cast<MigrationData*>(pParam);
		u32 threadIndex = 0;
		for (;;)
		{
			if (pData->m_pThreadLocal->GetCurrentWorkerState() != &pData->m_workerStates[threadIndex])
			{
				pData->m_isFailed.store(true);
			}

			pData->m_visitCount.fetch_add(1);
			if (!pData->m_pFiber->SwitchTo(pData->m_pThreadFibers[threadIndex]))
			{
				std::abort();
			}

			threadIndex = 1 - threadIndex;
			if (pData->m_pThreadLocal->GetCurrentWorkerState() != &pData->m_workerStates[threadIndex])
			{
				pData->m_isFailed.store(true);
			}
		}
	}

	// Runs the shared fiber only after the other thread has stopped it.
	// Example use: WorkerThreadCreationDesc{ RunMigrationThread, &param, coreIndex, threadIndex }.
	void RunMigrationThread(void* pParam)
	{
		MigrationThreadParam* pThreadParam = static_cast<MigrationThreadParam*>(pParam);
		MigrationData* pData = pThreadParam->m_pData;
		const u32 threadIndex = pThreadParam->m_threadIndex;
		Fiber* pThreadFiber = pData->m_pThreadFibers[threadIndex];
		if (!pData->m_pThreadLocal->SetCurrentWorkerState(&pData->m_workerStates[threadIndex]))
		{
			pData->m_isFailed.store(true);

			return;
		}

		if (!pThreadFiber->ConvertCurrentThread())
		{
			pData->m_isFailed.store(true);

			return;
		}

		for (u32 turnIndex = 0; turnIndex < migrationTurnsPerThread; ++turnIndex)
		{
			while (pData->m_turn.load(std::memory_order_acquire) != threadIndex && !pData->m_isFailed.load())
			{
				CpuPause();
			}

			if (pData->m_isFailed.load())
			{
				break;
			}

			if (!pThreadFiber->SwitchTo(pData->m_pFiber))
			{
				pData->m_isFailed.store(true);

				break;
			}

			pData->m_turn.store(1 - threadIndex, std::memory_order_release);
		}

		if (!pThreadFiber->RevertCurrentThread())
		{
			pData->m_isFailed.store(true);
		}
	}

	struct InstanceCheckData
	{
		JobSystem* m_pOtherJobSystem;
		std::atomic<u32> m_failCount;
	};

	// Checks that a worker belongs only to its own job system.
	// Example use: JobDecl{ CheckJobSystemInstance, &data }.
	void CheckJobSystemInstance(JobSystem* pJobSystem, void* pParam)
	{
		InstanceCheckData* pData = static_cast<InstanceCheckData*>(pParam);
		if (pJobSystem->GetCurrentWorkerIndex() == invalidWorkerIndex ||
			!pJobSystem->IsWorkerThread() ||
			pData->m_pOtherJobSystem->GetCurrentWorkerIndex() != invalidWorkerIndex ||
			pData->m_pOtherJobSystem->IsWorkerThread())
		{
			pData->m_failCount.fetch_add(1);
		}
	}
}

TEST_CASE("Job System TLS Keeps Keys Separate And Supports Worker Zero", "[jobSystem][tls]")
{
	TestCpuHeap testHeap(KB(16), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	JobSystemThreadLocal* pFirst = pAllocator->NewObject<JobSystemThreadLocal>(pAllocator);
	JobSystemThreadLocal* pSecond = pAllocator->NewObject<JobSystemThreadLocal>(pAllocator);
	WorkerState firstState{};
	WorkerState secondState{};
	secondState.m_workerIndex = 7;

	REQUIRE(pFirst->GetCurrentWorkerState() == nullptr);
	REQUIRE_FALSE(pFirst->SetCurrentWorkerState(&firstState));
	REQUIRE(pFirst->Initialize());
	REQUIRE_FALSE(pFirst->Initialize());
	REQUIRE(pSecond->Initialize());
	REQUIRE(pFirst->GetCurrentWorkerState() == nullptr);
	REQUIRE(pSecond->GetCurrentWorkerState() == nullptr);
	REQUIRE(pFirst->SetCurrentWorkerState(&firstState));
	REQUIRE(pSecond->SetCurrentWorkerState(&secondState));
	REQUIRE(pFirst->GetCurrentWorkerState() == &firstState);
	REQUIRE(pFirst->GetCurrentWorkerState()->m_workerIndex == 0);
	REQUIRE(pSecond->GetCurrentWorkerState() == &secondState);
	REQUIRE(pFirst->SetCurrentWorkerState(nullptr));
	REQUIRE(pFirst->GetCurrentWorkerState() == nullptr);
	REQUIRE(pSecond->GetCurrentWorkerState() == &secondState);
	REQUIRE(pFirst->Release());
	REQUIRE(pFirst->Release());
	REQUIRE(pFirst->GetCurrentWorkerState() == nullptr);
	REQUIRE_FALSE(pFirst->SetCurrentWorkerState(&firstState));
	REQUIRE(pSecond->SetCurrentWorkerState(nullptr));
	REQUIRE(pAllocator->DeleteObject(pSecond));
	REQUIRE(pAllocator->DeleteObject(pFirst));
}

TEST_CASE("Job System TLS Releases Keys For Reuse", "[jobSystem][tls]")
{
	TestCpuHeap testHeap(KB(16), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	for (u32 keyIndex = 0; keyIndex < 128; ++keyIndex)
	{
		JobSystemThreadLocal* pStorage = pAllocator->NewObject<JobSystemThreadLocal>(pAllocator);
		REQUIRE(pStorage->Initialize());
		REQUIRE(pStorage->GetCurrentWorkerState() == nullptr);
		WorkerState workerState{};
		REQUIRE(pStorage->SetCurrentWorkerState(&workerState));
		REQUIRE(pAllocator->DeleteObject(pStorage));
	}

	JobSystemThreadLocal* pNoAllocator = pAllocator->NewObject<JobSystemThreadLocal>(nullptr);
	REQUIRE_FALSE(pNoAllocator->Initialize());
	REQUIRE_FALSE(pNoAllocator->SetCurrentWorkerState(nullptr));
	REQUIRE(pNoAllocator->GetCurrentWorkerState() == nullptr);
	REQUIRE(pAllocator->DeleteObject(pNoAllocator));
}

TEST_CASE("Job System TLS Follows The OS Thread When A Fiber Moves", "[jobSystem][tls]")
{
	TestCpuHeap testHeap(KB(32), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	MigrationData data{};
	data.m_pThreadLocal = pAllocator->NewObject<JobSystemThreadLocal>(pAllocator);
	data.m_pFiber = pAllocator->NewObject<Fiber>(pAllocator);
	REQUIRE(data.m_pThreadLocal->Initialize());
	REQUIRE(data.m_pFiber->CreateFiberContext(FiberCreationDesc{ RunMigrationFiber, &data, minFiberStackSizeInBytes }));

	u32 coreIndices[maxCoreCount]{};
	REQUIRE(WorkerThread::GetAvailableCores(coreIndices, maxCoreCount) > 0);
	WorkerThread* pThreads[2]{};
	MigrationThreadParam params[2]{};
	b8 isEachThreadStarted = true;
	for (u32 threadIndex = 0; threadIndex < 2; ++threadIndex)
	{
		data.m_workerStates[threadIndex].m_workerIndex = threadIndex;
		data.m_pThreadFibers[threadIndex] = pAllocator->NewObject<Fiber>(pAllocator);
		pThreads[threadIndex] = pAllocator->NewObject<WorkerThread>(pAllocator);
		params[threadIndex] = MigrationThreadParam{ &data, threadIndex };
	}

	for (u32 threadIndex = 0; threadIndex < 2; ++threadIndex)
	{
		const WorkerThreadCreationDesc desc
		{
			RunMigrationThread, &params[threadIndex], coreIndices[0], threadIndex
		};
		if (!pThreads[threadIndex]->StartThread(desc))
		{
			isEachThreadStarted = false;
			data.m_isFailed.store(true);
		}
	}

	for (WorkerThread* pThread : pThreads)
	{
		REQUIRE(pThread->JoinThread());
	}

	const b8 isMainThreadUnset = data.m_pThreadLocal->GetCurrentWorkerState() == nullptr;
	for (u32 threadIndex = 0; threadIndex < 2; ++threadIndex)
	{
		REQUIRE(pAllocator->DeleteObject(pThreads[threadIndex]));
		REQUIRE(pAllocator->DeleteObject(data.m_pThreadFibers[threadIndex]));
	}
	REQUIRE(pAllocator->DeleteObject(data.m_pFiber));
	REQUIRE(pAllocator->DeleteObject(data.m_pThreadLocal));

	REQUIRE(isEachThreadStarted);
	REQUIRE_FALSE(data.m_isFailed.load());
	REQUIRE(data.m_visitCount.load() == migrationTurnsPerThread * 2);
	REQUIRE(isMainThreadUnset);
}

TEST_CASE("Job Systems Keep Worker Membership Separate", "[jobSystem][tls]")
{
	TestCpuHeap testHeap(MB(4), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	JobSystem* pFirst = pAllocator->NewObject<JobSystem>(pAllocator);
	JobSystem* pSecond = pAllocator->NewObject<JobSystem>(pAllocator);
	REQUIRE(pFirst->GetCurrentWorkerIndex() == invalidWorkerIndex);
	REQUIRE(pFirst->Initialize(JobSystemCreationDesc{ 2 }));
	REQUIRE(pSecond->Initialize(JobSystemCreationDesc{ 2 }));

	InstanceCheckData firstData{ pSecond, 0 };
	InstanceCheckData secondData{ pFirst, 0 };
	const JobDecl firstDecl{ CheckJobSystemInstance, &firstData };
	const JobDecl secondDecl{ CheckJobSystemInstance, &secondData };
	JobCounter* pFirstCounter = nullptr;
	JobCounter* pSecondCounter = nullptr;
	REQUIRE(pFirst->RunJobs(&firstDecl, 1, &pFirstCounter));
	REQUIRE(pSecond->RunJobs(&secondDecl, 1, &pSecondCounter));
	REQUIRE(pFirst->WaitForCounterAndFree(pFirstCounter, 0));
	REQUIRE(pSecond->WaitForCounterAndFree(pSecondCounter, 0));
	REQUIRE(firstData.m_failCount.load() == 0);
	REQUIRE(secondData.m_failCount.load() == 0);
	REQUIRE(pFirst->GetCurrentWorkerIndex() == invalidWorkerIndex);
	REQUIRE(pSecond->GetCurrentWorkerIndex() == invalidWorkerIndex);
	REQUIRE(pFirst->Release());
	REQUIRE(pFirst->GetCurrentWorkerIndex() == invalidWorkerIndex);
	REQUIRE(pAllocator->DeleteObject(pSecond));
	REQUIRE(pAllocator->DeleteObject(pFirst));
}
