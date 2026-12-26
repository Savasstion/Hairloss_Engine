#include "testIncludes.h"

namespace
{
	// Sets the std::atomic<b8> in pParam to true
	void SetFlagThreadMain(void* pParam)
	{
		static_cast<std::atomic<b8>*>(pParam)->store(true, std::memory_order_release);
	}

	// Writes the current core to the std::atomic<u32> in pParam
	void RecordCoreThreadMain(void* pParam)
	{
		static_cast<std::atomic<u32>*>(pParam)->store(WorkerThread::GetCurrentCoreIndex(), std::memory_order_release);
	}
}

TEST_CASE("WorkerThread Runs Its Entry Point And Joins", "[workerThread]")
{
	TestCpuHeap testHeap(KB(16), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	WorkerThread* pThread			= pAllocator->NewObject<WorkerThread>(pAllocator);

	u32 coreIndices[maxCoreCount]{};
	REQUIRE(WorkerThread::GetAvailableCores(coreIndices, maxCoreCount) > 0);

	std::atomic<b8> isFlagSet{ false };
	const WorkerThreadCreationDesc threadDesc
	{
		SetFlagThreadMain,
		&isFlagSet,
		coreIndices[0],
		0
	};

	REQUIRE(pThread->StartThread(threadDesc));
	REQUIRE_FALSE(pThread->StartThread(threadDesc));
	REQUIRE(pThread->JoinThread());
	REQUIRE(isFlagSet.load(std::memory_order_acquire));

	// A second join does nothing
	REQUIRE(pThread->JoinThread());
	REQUIRE(pAllocator->DeleteObject(pThread));
}

TEST_CASE("WorkerThread Runs Only On Its Core", "[workerThread]")
{
	TestCpuHeap testHeap(KB(16), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator	= testHeap.GetAllocator();
	WorkerThread* pThread			= pAllocator->NewObject<WorkerThread>(pAllocator);

	// The last available core
	u32 coreIndices[maxCoreCount]{};
	const u32 coreCount = WorkerThread::GetAvailableCores(coreIndices, maxCoreCount);
	REQUIRE(coreCount > 0);
	const u32 coreIndex = coreIndices[coreCount - 1];

	std::atomic<u32> recordedCoreIndex{ maxCoreCount };
	const WorkerThreadCreationDesc threadDesc
	{
		RecordCoreThreadMain,
		&recordedCoreIndex,
		coreIndex,
		0
	};

	REQUIRE(pThread->StartThread(threadDesc));
	REQUIRE(pThread->JoinThread());
	REQUIRE(recordedCoreIndex.load(std::memory_order_acquire) == coreIndex);

	REQUIRE(pAllocator->DeleteObject(pThread));
}

TEST_CASE("WorkerThread Fails Safely", "[workerThread]")
{
	TestCpuHeap testHeap(KB(16), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();

	WorkerThread* pThread = pAllocator->NewObject<WorkerThread>(pAllocator);
	REQUIRE_FALSE(pThread->StartThread(WorkerThreadCreationDesc{}));

	// A core index that is not valid
	std::atomic<b8> isFlagSet{ false };
	const WorkerThreadCreationDesc badCoreDesc
	{
		SetFlagThreadMain,
		&isFlagSet,
		maxCoreCount,
		0
	};

	REQUIRE_FALSE(pThread->StartThread(badCoreDesc));

	// A core that the process cannot use. The thread stops before it runs code.
	u32 coreIndices[maxCoreCount]{};
	const u32 coreCount = WorkerThread::GetAvailableCores(coreIndices, maxCoreCount);
	u32 missingCoreIndex = 0;
	while (missingCoreIndex < coreCount && coreIndices[missingCoreIndex] == missingCoreIndex)
	{
		++missingCoreIndex;
	}

	if (missingCoreIndex < maxCoreCount)
	{
		const WorkerThreadCreationDesc missingCoreDesc
		{
			SetFlagThreadMain,
			&isFlagSet,
			missingCoreIndex,
			0
		};

		REQUIRE_FALSE(pThread->StartThread(missingCoreDesc));
	}

	REQUIRE(pThread->JoinThread());
	REQUIRE_FALSE(isFlagSet.load());
	REQUIRE(pAllocator->DeleteObject(pThread));

	// Without an allocator, the thread has no impl
	WorkerThread* pNoAllocatorThread = pAllocator->NewObject<WorkerThread>(nullptr);
	REQUIRE_FALSE(pNoAllocatorThread->StartThread(WorkerThreadCreationDesc{}));
	REQUIRE(pAllocator->DeleteObject(pNoAllocatorThread));

	// Core list arguments
	REQUIRE(WorkerThread::GetAvailableCores(nullptr, maxCoreCount) == 0);
}
