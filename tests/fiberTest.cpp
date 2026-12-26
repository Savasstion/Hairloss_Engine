#include "testIncludes.h"

namespace
{
	// Data for PingFiberMain
	struct PingFiberData
	{
		Fiber* m_pThreadFiber;
		Fiber* m_pPingFiber;
		u32 m_pingCount;
	};

	// Adds 1 to the count, then switches back to the thread fiber. It never returns.
	void PingFiberMain(void* pParam)
	{
		PingFiberData* pData = static_cast<PingFiberData*>(pParam);
		for (;;)
		{
			++pData->m_pingCount;
			pData->m_pPingFiber->SwitchTo(pData->m_pThreadFiber);
		}
	}
}

TEST_CASE("Fiber Switches To A Fiber And Back", "[fiber]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();

	Fiber* pThreadFiber	= pAllocator->NewObject<Fiber>(pAllocator);
	Fiber* pPingFiber	= pAllocator->NewObject<Fiber>(pAllocator);
	REQUIRE(pThreadFiber->ConvertCurrentThread());

	PingFiberData pingData{ pThreadFiber, pPingFiber, 0 };
	const FiberCreationDesc fiberDesc
	{
		PingFiberMain,
		&pingData,
		minFiberStackSizeInBytes
	};

	REQUIRE(pPingFiber->CreateFiberContext(fiberDesc));
	REQUIRE(pPingFiber->GetNativeFiberHandle() != nullptr);

	// Each switch runs one loop of PingFiberMain
	for (u32 switchIndex = 0; switchIndex < 3; ++switchIndex)
	{
		REQUIRE(pThreadFiber->SwitchTo(pPingFiber));
	}

	REQUIRE(pingData.m_pingCount == 3);

	// Delete the stopped fiber before the thread becomes a normal thread again
	REQUIRE(pAllocator->DeleteObject(pPingFiber));
	REQUIRE(pThreadFiber->RevertCurrentThread());
	REQUIRE(pAllocator->DeleteObject(pThreadFiber));
}

TEST_CASE("Fiber Fails Safely", "[fiber]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();

	Fiber* pFiber = pAllocator->NewObject<Fiber>(pAllocator);
	REQUIRE_FALSE(pFiber->CreateFiberContext(FiberCreationDesc{}));
	REQUIRE_FALSE(pFiber->CreateFiberContext(FiberCreationDesc{ PingFiberMain, nullptr, minFiberStackSizeInBytes - 1 }));
	REQUIRE(pFiber->GetNativeFiberHandle() == nullptr);
	REQUIRE_FALSE(pFiber->SwitchTo(nullptr));
	REQUIRE_FALSE(pFiber->RevertCurrentThread());
	REQUIRE(pAllocator->DeleteObject(pFiber));

	// Without an allocator, the fiber has no impl
	Fiber* pNoAllocatorFiber = pAllocator->NewObject<Fiber>(nullptr);
	REQUIRE_FALSE(pNoAllocatorFiber->ConvertCurrentThread());
	REQUIRE(pAllocator->DeleteObject(pNoAllocatorFiber));
}
