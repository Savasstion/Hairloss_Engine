#include "testIncludes.h"

namespace
{
	// Returns the free list resource of a FREE_LIST heap
	// Example use: GetFreeList(testHeap.m_cpuHeap).GetFreeBytes();
	FreeListMemoryResource& GetFreeList(const CpuHeap& cpuHeap)
	{
		return static_cast<CpuHeapFreeListAllocator*>(cpuHeap.GetAllocator())->m_freeListResource;
	}

	// Tells if all bytes of the inner heap are in the outer heap
	// Example use: REQUIRE(IsHeapInHeap(*pSubheap, testHeap.m_cpuHeap));
	b8 IsHeapInHeap(const CpuHeap& innerHeap, const CpuHeap& outerHeap)
	{
		return innerHeap.GetBasePointer() >= outerHeap.GetBasePointer()
			&& innerHeap.GetBasePointer() + innerHeap.GetCapacity() <= outerHeap.GetBasePointer() + outerHeap.GetCapacity();
	}
}
TEST_CASE("CpuHeap Allocation", "[memory]")
{
	CpuHeap cpuHeap;
	CpuHeapCreationDesc cpuHeapDesc
	{
		MB(1),
		0
	};

	REQUIRE(cpuHeap.AllocateHeap(cpuHeapDesc));
	REQUIRE(cpuHeap.IsAllocated());
	REQUIRE(cpuHeap.GetBasePointer() != nullptr);
	REQUIRE(cpuHeap.GetCapacity() == MB(1));

	// You can write to all of the memory
	cpuHeap.GetBasePointer()[0]				= std::byte{ 0xAB };
	cpuHeap.GetBasePointer()[MB(1) - 1]		= std::byte{ 0xCD };
	REQUIRE(cpuHeap.GetBasePointer()[0] == std::byte{ 0xAB });
	REQUIRE(cpuHeap.GetBasePointer()[MB(1) - 1] == std::byte{ 0xCD });
}

TEST_CASE("CpuHeap Rejects Invalid Desc", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{}));					// zero capacity
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(4), 3 }));		// not a power of two
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(4), MB(1) }));	// above granularity
	REQUIRE_FALSE(cpuHeap.IsAllocated());
}

TEST_CASE("CpuHeap Refuses Reallocation And Releases", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 16 }));
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 16 }));
	REQUIRE(cpuHeap.Release());
}

TEST_CASE("CpuHeap Creates Its Allocator", "[memory]")
{
	CpuHeap cpuHeap;
	REQUIRE(cpuHeap.GetAllocator() == nullptr);

	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC }));
	REQUIRE(cpuHeap.GetAllocator() != nullptr);
	REQUIRE(cpuHeap.GetAllocator()->m_allocatorType == AllocatorType::MONOTONIC);
	REQUIRE(cpuHeap.GetAllocator()->m_pCpuHeap == &cpuHeap);

	REQUIRE(cpuHeap.Release());
	REQUIRE(cpuHeap.GetAllocator() == nullptr);
}

TEST_CASE("CpuHeap Rejects An Undefined Allocator", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::UNDEFINED }));
	REQUIRE_FALSE(cpuHeap.IsAllocated());
	REQUIRE(cpuHeap.GetAllocator() == nullptr);

	// The memory was given back, and a valid desc still works
	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0 }));
	REQUIRE(cpuHeap.GetAllocator() != nullptr);
}

TEST_CASE("CpuHeap Creates A Free List Allocator", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::FREE_LIST }));
	REQUIRE(cpuHeap.GetAllocator() != nullptr);
	REQUIRE(cpuHeap.GetAllocator()->m_allocatorType == AllocatorType::FREE_LIST);
}

TEST_CASE("CpuHeap Keeps Its Name Until Release", "[memory]")
{
	CpuHeap cpuHeap;
	REQUIRE(std::string_view(cpuHeap.GetName()).empty());

	// The heap copies the name
	c8 name[] = "Level heap";
	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC, name }));
	name[0] = 'X';

	// A second call fails and does not change the name
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC, "Other heap" }));

	REQUIRE(std::string_view(cpuHeap.GetName()) == "Level heap");

	REQUIRE(cpuHeap.Release());
	REQUIRE(std::string_view(cpuHeap.GetName()).empty());
}

TEST_CASE("CpuHeap Uses A Default Name And Cuts Long Names", "[memory]")
{
	CpuHeap unnamedHeap;
	REQUIRE(unnamedHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64) }));
	REQUIRE(std::string_view(unnamedHeap.GetName()) == pDefaultCpuHeapName);

	const std::string_view longName = "A heap name that has many more characters than the buffer";
	CpuHeap longNameHeap;
	REQUIRE(longNameHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC, longName.data() }));
	REQUIRE(std::string_view(longNameHeap.GetName()) == longName.substr(0, cpuHeapNameSizeInBytes - 1));
}

TEST_CASE("CpuHeap CreateSubheap Uses Memory Of The Parent", "[memory]")
{
	const AllocatorType parentTypes[] = { AllocatorType::MONOTONIC, AllocatorType::FREE_LIST };
	const AllocatorType subheapTypes[] = { AllocatorType::MONOTONIC, AllocatorType::FREE_LIST };

	for (const AllocatorType parentType : parentTypes)
	{
		for (const AllocatorType subheapType : subheapTypes)
		{
			TestCpuHeap testHeap(KB(64), parentType);
			CpuHeap& parentHeap = testHeap.m_cpuHeap;

			CpuHeap* pSubheap = parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(16), 0, subheapType, "Subheap" });
			REQUIRE(pSubheap != nullptr);
			REQUIRE(testHeap.IsInHeap(pSubheap));
			REQUIRE(pSubheap->IsAllocated());
			REQUIRE(pSubheap->GetCapacity() == KB(16));
			REQUIRE(reinterpret_cast<u64>(pSubheap->GetBasePointer()) % defaultSubheapAlignmentInBytes == 0);
			REQUIRE(IsHeapInHeap(*pSubheap, parentHeap));
			REQUIRE(std::string_view(pSubheap->GetName()) == "Subheap");
			REQUIRE(pSubheap->GetParentHeap() == &parentHeap);
			REQUIRE(parentHeap.GetParentHeap() == nullptr);
			REQUIRE(parentHeap.GetSubheapCount() == 1);

			// The subheap has its own allocator, and its objects are in the subheap
			REQUIRE(pSubheap->GetAllocator() != parentHeap.GetAllocator());
			REQUIRE(pSubheap->GetAllocator()->m_allocatorType == subheapType);
			u64* pValue = pSubheap->GetAllocator()->NewObject<u64>(42ull);
			REQUIRE(reinterpret_cast<std::byte*>(pValue) >= pSubheap->GetBasePointer());
			REQUIRE(reinterpret_cast<std::byte*>(pValue) < pSubheap->GetBasePointer() + pSubheap->GetCapacity());

			// A subheap is already allocated
			REQUIRE_FALSE(pSubheap->AllocateHeap(CpuHeapCreationDesc{ KB(64) }));
			REQUIRE(*pValue == 42);

			REQUIRE(parentHeap.DeleteSubheap(pSubheap));
			REQUIRE(pSubheap == nullptr);
			REQUIRE(parentHeap.GetSubheapCount() == 0);
		}
	}
}

TEST_CASE("CpuHeap CreateSubheap Obeys The Alignment", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	CpuHeap* pSubheap = testHeap.m_cpuHeap.CreateSubheap(CpuHeapCreationDesc{ KB(4), KB(4) });
	REQUIRE(pSubheap != nullptr);
	REQUIRE(reinterpret_cast<u64>(pSubheap->GetBasePointer()) % KB(4) == 0);
	REQUIRE(testHeap.m_cpuHeap.DeleteSubheap(pSubheap));
}

TEST_CASE("CpuHeap Subheaps Do Not Overlap", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeap& parentHeap = testHeap.m_cpuHeap;

	CpuHeap* pFirst		= parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(8), 0, AllocatorType::MONOTONIC, "First" });
	CpuHeap* pSecond	= parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(8), 0, AllocatorType::FREE_LIST, "Second" });
	REQUIRE(pFirst != nullptr);
	REQUIRE(pSecond != nullptr);
	REQUIRE(parentHeap.GetSubheapCount() == 2);

	const b8 isFirstBelow = pFirst->GetBasePointer() + pFirst->GetCapacity() <= pSecond->GetBasePointer();
	const b8 isSecondBelow = pSecond->GetBasePointer() + pSecond->GetCapacity() <= pFirst->GetBasePointer();
	REQUIRE((isFirstBelow || isSecondBelow));

	// Write all bytes of the first subheap, then reset it. The second subheap and the parent do not change.
	u32* pValues = pSecond->GetAllocator()->NewArray<u32>(256);
	std::fill_n(pValues, 256, 7u);
	std::fill_n(pFirst->GetBasePointer(), pFirst->GetCapacity(), std::byte{ 0xFF });
	REQUIRE(pFirst->GetAllocator()->Reset());
	REQUIRE(std::all_of(pValues, pValues + 256, [](const u32 value) { return value == 7; }));

	REQUIRE(pSecond->GetAllocator()->DeleteArray(pValues, 256));
	REQUIRE(parentHeap.DeleteSubheap(pFirst));
	REQUIRE(parentHeap.DeleteSubheap(pSecond));
}

TEST_CASE("CpuHeap DeleteSubheap Gives The Memory Back", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeap& parentHeap = testHeap.m_cpuHeap;

	CpuHeap* pFirst		= parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(16) });
	CpuHeap* pSecond	= parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(16) });
	REQUIRE(GetFreeList(parentHeap).GetFreeBytes() < KB(32));

	REQUIRE(parentHeap.DeleteSubheap(pFirst));
	REQUIRE(parentHeap.DeleteSubheap(pSecond));
	REQUIRE(pFirst == nullptr);
	REQUIRE(pSecond == nullptr);
	REQUIRE(GetFreeList(parentHeap).GetFreeBytes() == KB(64));
	REQUIRE(GetFreeList(parentHeap).GetFreeBlockCount() == 1);

	// The memory is free for a larger subheap
	CpuHeap* pLarge = parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(48) });
	REQUIRE(pLarge != nullptr);
	REQUIRE(parentHeap.DeleteSubheap(pLarge));
}

TEST_CASE("CpuHeap Refuses Release And Reset With Live Subheaps", "[memory]")
{
	const AllocatorType parentTypes[] = { AllocatorType::MONOTONIC, AllocatorType::FREE_LIST };

	for (const AllocatorType parentType : parentTypes)
	{
		TestCpuHeap testHeap(KB(64), parentType);
		CpuHeap& parentHeap = testHeap.m_cpuHeap;

		CpuHeap* pSubheap = parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(16) });
		REQUIRE(pSubheap != nullptr);
		u64* pValue = pSubheap->GetAllocator()->NewObject<u64>(42ull);

		REQUIRE_FALSE(parentHeap.GetAllocator()->Reset());
		REQUIRE_FALSE(parentHeap.Release());

		// Nothing changed: the two heaps still work
		REQUIRE(parentHeap.IsAllocated());
		REQUIRE(parentHeap.GetAllocator()->NewObject<u64>(1ull) != nullptr);
		REQUIRE(*pValue == 42);
		REQUIRE(pSubheap->GetAllocator()->NewObject<u64>(2ull) != nullptr);

		REQUIRE(parentHeap.DeleteSubheap(pSubheap));
		REQUIRE(parentHeap.GetAllocator()->Reset());
		REQUIRE(parentHeap.Release());
	}
}

TEST_CASE("CpuHeap CreateSubheap Rejects Invalid Input", "[memory]")
{
	CpuHeap emptyHeap;
	REQUIRE(emptyHeap.CreateSubheap(CpuHeapCreationDesc{ KB(4) }) == nullptr);

	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeap& parentHeap = testHeap.m_cpuHeap;

	REQUIRE(parentHeap.CreateSubheap(CpuHeapCreationDesc{}) == nullptr);											// zero capacity
	REQUIRE(parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(65) }) == nullptr);									// larger than the parent
	REQUIRE(parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(4), 3 }) == nullptr);									// not a power of two
	REQUIRE(parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(4), 0, AllocatorType::UNDEFINED }) == nullptr);		// no allocator
	REQUIRE(parentHeap.CreateSubheap(CpuHeapCreationDesc{ 8, 0, AllocatorType::FREE_LIST }) == nullptr);			// too small for a free node

	// Each failure gave its memory back
	REQUIRE(parentHeap.GetSubheapCount() == 0);
	REQUIRE(GetFreeList(parentHeap).GetFreeBytes() == KB(64));
	REQUIRE(GetFreeList(parentHeap).GetFreeBlockCount() == 1);
}

TEST_CASE("CpuHeap DeleteSubheap Accepts Only Its Own Subheaps", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	TestCpuHeap otherTestHeap(KB(64), AllocatorType::FREE_LIST);

	// Only logs a warning, because there is nothing to delete
	CpuHeap* pNoHeap = nullptr;
	REQUIRE(testHeap.m_cpuHeap.DeleteSubheap(pNoHeap));

	CpuHeap* pSubheap = testHeap.m_cpuHeap.CreateSubheap(CpuHeapCreationDesc{ KB(16) });
	REQUIRE_FALSE(otherTestHeap.m_cpuHeap.DeleteSubheap(pSubheap));
	REQUIRE(pSubheap != nullptr);
	REQUIRE(pSubheap->IsAllocated());

	// A root heap has no parent
	CpuHeap* pRootHeap = &otherTestHeap.m_cpuHeap;
	REQUIRE_FALSE(testHeap.m_cpuHeap.DeleteSubheap(pRootHeap));
	REQUIRE(otherTestHeap.m_cpuHeap.IsAllocated());

	REQUIRE(testHeap.m_cpuHeap.DeleteSubheap(pSubheap));

	// The pointer is nullptr after the first call, and a second call does nothing
	REQUIRE(testHeap.m_cpuHeap.DeleteSubheap(pSubheap));
	REQUIRE(testHeap.m_cpuHeap.GetSubheapCount() == 0);
}

TEST_CASE("CpuHeap Subheaps Can Have Subheaps", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeap& rootHeap = testHeap.m_cpuHeap;

	CpuHeap* pMiddle = rootHeap.CreateSubheap(CpuHeapCreationDesc{ KB(32), 0, AllocatorType::FREE_LIST, "Middle" });
	REQUIRE(pMiddle != nullptr);
	CpuHeap* pInner = pMiddle->CreateSubheap(CpuHeapCreationDesc{ KB(8), 0, AllocatorType::MONOTONIC, "Inner" });
	REQUIRE(pInner != nullptr);
	REQUIRE(IsHeapInHeap(*pInner, *pMiddle));

	// Each heap counts only its own subheaps
	REQUIRE(rootHeap.GetSubheapCount() == 1);
	REQUIRE(pMiddle->GetSubheapCount() == 1);

	// The inner subheap goes first
	REQUIRE_FALSE(rootHeap.DeleteSubheap(pMiddle));
	REQUIRE(pMiddle != nullptr);
	REQUIRE(pInner->GetAllocator()->NewObject<u64>(1ull) != nullptr);

	REQUIRE(pMiddle->DeleteSubheap(pInner));
	REQUIRE(rootHeap.DeleteSubheap(pMiddle));
	REQUIRE(GetFreeList(rootHeap).GetFreeBytes() == KB(64));
}

TEST_CASE("CpuHeap Creates And Deletes Subheaps On Many Threads", "[memory]")
{
	constexpr u32 threadCount	= 4;
	constexpr u32 roundCount	= 200;

	TestCpuHeap testHeap(KB(256), AllocatorType::FREE_LIST);
	CpuHeap& parentHeap = testHeap.m_cpuHeap;
	std::atomic<u32> failCount = 0;

	std::thread threads[threadCount];
	for (u32 threadIndex = 0; threadIndex < threadCount; ++threadIndex)
	{
		threads[threadIndex] = std::thread([&parentHeap, &failCount, threadIndex]()
		{
			for (u32 roundIndex = 0; roundIndex < roundCount; ++roundIndex)
			{
				CpuHeap* pSubheap = parentHeap.CreateSubheap(CpuHeapCreationDesc{ KB(4) + roundIndex % 7 * KB(1) });
				if (!pSubheap)
				{
					failCount.fetch_add(1, std::memory_order_relaxed);
					continue;
				}

				// A block that two threads own has the values of the other thread
				u32* pValues = pSubheap->GetAllocator()->NewArray<u32>(512);
				std::fill_n(pValues, 512, threadIndex);
				std::this_thread::yield();
				if (!std::all_of(pValues, pValues + 512, [threadIndex](const u32 value) { return value == threadIndex; }))
				{
					failCount.fetch_add(1, std::memory_order_relaxed);
				}

				if (!parentHeap.DeleteSubheap(pSubheap))
				{
					failCount.fetch_add(1, std::memory_order_relaxed);
				}
			}
		});
	}

	for (std::thread& thread : threads)
	{
		thread.join();
	}

	REQUIRE(failCount.load() == 0);
	REQUIRE(parentHeap.GetSubheapCount() == 0);
	REQUIRE(GetFreeList(parentHeap).GetFreeBytes() == KB(256));
	REQUIRE(GetFreeList(parentHeap).GetFreeBlockCount() == 1);
}
