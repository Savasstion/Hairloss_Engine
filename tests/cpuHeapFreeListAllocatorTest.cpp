#include "testIncludes.h"

namespace
{
	s32 constructedCount = 0;
	s32 destructedCount = 0;

	// Counts the calls of its constructor and its destructor
	struct CountedObject
	{
		u64 m_value;

		CountedObject(const u64 value) : m_value(value) { ++constructedCount; }
		~CountedObject() { ++destructedCount; }
	};

	// Counts the calls of its constructor and its destructor. It has a default constructor, for arrays.
	struct ArrayElement
	{
		u64 m_value;

		ArrayElement() : m_value(7) { ++constructedCount; }
		~ArrayElement() { ++destructedCount; }
	};

	struct alignas(64) WideObject
	{
		u8 m_bytes[64];
	};

	// Returns the free list resource of the heap
	// Example use: GetFreeList(testHeap).GetFreeBlockCount();
	FreeListMemoryResource& GetFreeList(const TestCpuHeap& testHeap)
	{
		return static_cast<CpuHeapFreeListAllocator*>(testHeap.GetAllocator())->m_freeListResource;
	}
}

TEST_CASE("CpuHeapFreeListAllocator Starts As One Free Block", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	REQUIRE(testHeap.GetAllocator()->m_allocatorType == AllocatorType::FREE_LIST);
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == KB(64));
}

TEST_CASE("CpuHeapFreeListAllocator NewObject And DeleteObject", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	constructedCount	= 0;
	destructedCount		= 0;

	CountedObject* pObject = testHeap.GetAllocator()->NewObject<CountedObject>(42ull);
	REQUIRE(pObject != nullptr);
	REQUIRE(pObject->m_value == 42);
	REQUIRE(constructedCount == 1);
	REQUIRE(testHeap.IsInHeap(pObject));

	REQUIRE(testHeap.GetAllocator()->DeleteObject(pObject));
	REQUIRE(pObject == nullptr);
	REQUIRE(destructedCount == 1);

	// You can also delete const objects
	const CountedObject* pConstObject = testHeap.GetAllocator()->NewObject<CountedObject>(7ull);
	REQUIRE(testHeap.GetAllocator()->DeleteObject(pConstObject));
	REQUIRE(pConstObject == nullptr);
}

TEST_CASE("CpuHeapFreeListAllocator Reuses Freed Memory", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	CountedObject* pFirst = testHeap.GetAllocator()->NewObject<CountedObject>(1ull);
	CountedObject* pFirstAddress = pFirst;
	REQUIRE(testHeap.GetAllocator()->DeleteObject(pFirst));

	CountedObject* pSecond = testHeap.GetAllocator()->NewObject<CountedObject>(2ull);
	REQUIRE(pSecond == pFirstAddress);
}

TEST_CASE("CpuHeapFreeListAllocator Picks The Best Fit", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	std::pmr::memory_resource* pResource = testHeap.GetAllocator()->GetMemoryResource();

	void* pA = pResource->allocate(256, 8);
	void* pB = pResource->allocate(64, 8);
	void* pC = pResource->allocate(128, 8);
	void* pD = pResource->allocate(64, 8);

	// Free blocks of 272 (A) and 144 (C) bytes, with live blocks between them, and the tail
	pResource->deallocate(pA, 256, 8);
	pResource->deallocate(pC, 128, 8);
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 3);

	// Needs 120 bytes. First fit takes A, but best fit takes C.
	void* pFit = pResource->allocate(100, 8);
	REQUIRE(pFit == pC);

	pResource->deallocate(pFit, 100, 8);
	pResource->deallocate(pB, 64, 8);
	pResource->deallocate(pD, 64, 8);
}

TEST_CASE("CpuHeapFreeListAllocator Merges Free Neighbours", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();

	u64* pFirst		= pAllocator->NewObject<u64>(1ull);
	u64* pSecond	= pAllocator->NewObject<u64>(2ull);
	u64* pThird		= pAllocator->NewObject<u64>(3ull);
	u64* pFourth	= pAllocator->NewObject<u64>(4ull);

	// Not in order, to merge with the next block, the previous block and both
	REQUIRE(pAllocator->DeleteObject(pSecond));
	REQUIRE(pAllocator->DeleteObject(pFourth));
	REQUIRE(pAllocator->DeleteObject(pFirst));
	REQUIRE(pAllocator->DeleteObject(pThird));

	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == KB(64));
}

TEST_CASE("CpuHeapFreeListAllocator Honours Alignment", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();

	pAllocator->NewObject<u8>();
	WideObject* pWide = pAllocator->NewObject<WideObject>();
	REQUIRE(pWide != nullptr);
	REQUIRE(reinterpret_cast<u64>(pWide) % 64 == 0);

	// The object stays aligned when it uses a freed block again
	REQUIRE(pAllocator->DeleteObject(pWide));
	pWide = pAllocator->NewObject<WideObject>();
	REQUIRE(reinterpret_cast<u64>(pWide) % 64 == 0);
}

TEST_CASE("CpuHeapFreeListAllocator Backs pmr Containers", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	{
		std::pmr::vector<u64> values(testHeap.GetAllocator()->GetMemoryResource());
		for (u64 index = 0; index < 100; ++index)
		{
			values.push_back(index * 3);
		}

		REQUIRE(values[99] == 297);
		REQUIRE(testHeap.IsInHeap(values.data()));
	}

	// Each growth freed the old buffer, and the destructor freed the last buffer
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == KB(64));
}

TEST_CASE("CpuHeapFreeListAllocator Reset Frees Everything", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	testHeap.GetAllocator()->NewObject<u64>(1ull);
	testHeap.GetAllocator()->NewObject<WideObject>();

	REQUIRE(testHeap.GetAllocator()->Reset());
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == KB(64));
}

TEST_CASE("CpuHeapFreeListAllocator Ignores Foreign Pointers", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	u64 notInHeap = 0;

	// Logs and does not change the free list
	testHeap.GetAllocator()->GetMemoryResource()->deallocate(&notInHeap, sizeof(u64), alignof(u64));
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == KB(64));
}

TEST_CASE("CpuHeapFreeListAllocator NewArray Constructs And DeleteArray Destroys", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	constructedCount	= 0;
	destructedCount		= 0;

	const size_t freeBytesBefore = GetFreeList(testHeap).GetFreeBytes();

	ArrayElement* pArray = pAllocator->NewArray<ArrayElement>(16);
	REQUIRE(pArray != nullptr);
	REQUIRE(testHeap.IsInHeap(pArray));
	REQUIRE(constructedCount == 16);
	for (u32 elementIndex = 0; elementIndex < 16; ++elementIndex)
	{
		REQUIRE(pArray[elementIndex].m_value == 7);
	}

	REQUIRE(GetFreeList(testHeap).GetFreeBytes() < freeBytesBefore);

	REQUIRE(pAllocator->DeleteArray(pArray, 16));
	REQUIRE(pArray == nullptr);
	REQUIRE(destructedCount == 16);

	// You can also delete const arrays
	const ArrayElement* pConstArray = pAllocator->NewArray<ArrayElement>(8);
	REQUIRE(pAllocator->DeleteArray(pConstArray, 8));
	REQUIRE(pConstArray == nullptr);
	REQUIRE(destructedCount == 24);

	// The blocks go back to the free list and merge again
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == freeBytesBefore);
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
}

TEST_CASE("CpuHeapFreeListAllocator NewArray And DeleteArray Fail Safely With Bad Counts", "[memory]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	constructedCount	= 0;
	destructedCount		= 0;

	// Count 0, and a count that makes count * sizeof(T) overflow
	REQUIRE(pAllocator->NewArray<ArrayElement>(0) == nullptr);
	REQUIRE(pAllocator->NewArray<ArrayElement>(SIZE_MAX) == nullptr);
	REQUIRE(constructedCount == 0);

	// A count of 0 does not free the array
	ArrayElement* pArray = pAllocator->NewArray<ArrayElement>(4);
	REQUIRE_FALSE(pAllocator->DeleteArray(pArray, 0));
	REQUIRE(pArray != nullptr);
	REQUIRE(destructedCount == 0);

	REQUIRE(pAllocator->DeleteArray(pArray, 4));
	REQUIRE(destructedCount == 4);

	// A nullptr only logs a warning, because there is nothing to delete
	REQUIRE(pAllocator->DeleteArray(pArray, 4));
	u64* pNoObject = nullptr;
	REQUIRE(pAllocator->DeleteObject(pNoObject));
}

TEST_CASE("CpuHeapFreeListAllocator Allocates And Frees On Many Threads", "[memory]")
{
	constexpr u32 threadCount	= 4;
	constexpr u32 arrayCount	= 8;
	constexpr u32 roundCount	= 2000;

	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);
	CpuHeapAllocator* pAllocator = testHeap.GetAllocator();
	std::atomic<u32> badValueCount = 0;

	std::thread threads[threadCount];
	for (u32 threadIndex = 0; threadIndex < threadCount; ++threadIndex)
	{
		threads[threadIndex] = std::thread([pAllocator, &badValueCount, threadIndex]()
		{
			for (u32 roundIndex = 0; roundIndex < roundCount; ++roundIndex)
			{
				// Different sizes, to split and merge blocks
				u32* pArrays[arrayCount]{};
				for (u32 arrayIndex = 0; arrayIndex < arrayCount; ++arrayIndex)
				{
					const u32 valueCount	= 1 + (roundIndex + arrayIndex * 5) % 32;
					pArrays[arrayIndex]		= pAllocator->NewArray<u32>(valueCount);
					std::fill_n(pArrays[arrayIndex], valueCount, threadIndex);
				}

				// A block that two threads own has the values of the other thread
				for (u32 arrayIndex = 0; arrayIndex < arrayCount; ++arrayIndex)
				{
					const u32 valueCount = 1 + (roundIndex + arrayIndex * 5) % 32;
					for (u32 valueIndex = 0; valueIndex < valueCount; ++valueIndex)
					{
						if (pArrays[arrayIndex][valueIndex] != threadIndex)
						{
							badValueCount.fetch_add(1, std::memory_order_relaxed);
						}
					}

					pAllocator->DeleteArray(pArrays[arrayIndex], valueCount);
				}
			}
		});
	}

	for (std::thread& thread : threads)
	{
		thread.join();
	}

	REQUIRE(badValueCount.load() == 0);

	// All blocks came back and merged again
	REQUIRE(GetFreeList(testHeap).GetFreeBlockCount() == 1);
	REQUIRE(GetFreeList(testHeap).GetFreeBytes() == KB(64));
}
