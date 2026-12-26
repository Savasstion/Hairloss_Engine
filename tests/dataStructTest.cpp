#include "testIncludes.h"

TEST_CASE("MpmcQueue Pops In Push Order", "[dataStruct]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	// Capacity 6: any capacity above 0 is valid. Three laps move the pop index past the end.
	MpmcQueue<u32> queue;
	REQUIRE(queue.Initialize(testHeap.GetAllocator(), 6));

	for (u32 lapIndex = 0; lapIndex < 3; ++lapIndex)
	{
		for (u32 value = 0; value < 6; ++value)
		{
			REQUIRE(queue.TryPush(lapIndex * 6 + value));
		}

		// Full
		REQUIRE_FALSE(queue.TryPush(99));
		REQUIRE(queue.GetCount() == 6);

		for (u32 value = 0; value < 4; ++value)
		{
			u32 poppedValue = 0;
			REQUIRE(queue.TryPop(poppedValue));
			REQUIRE(poppedValue == lapIndex * 6 + value);
		}

		// Two more pushes wrap around the end of the buffer
		REQUIRE(queue.TryPush(100));
		REQUIRE(queue.TryPush(101));

		const u32 expectedValues[4]{ lapIndex * 6 + 4, lapIndex * 6 + 5, 100, 101 };
		for (const u32 expectedValue : expectedValues)
		{
			u32 poppedValue = 0;
			REQUIRE(queue.TryPop(poppedValue));
			REQUIRE(poppedValue == expectedValue);
		}

		// Empty
		u32 poppedValue = 0;
		REQUIRE_FALSE(queue.TryPop(poppedValue));
		REQUIRE(queue.IsEmpty());
	}

	REQUIRE(queue.Release());
}

TEST_CASE("MpmcQueue Rejects A Bad Initialize", "[dataStruct]")
{
	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	MpmcQueue<u32> queue;
	REQUIRE_FALSE(queue.Initialize(nullptr, 8));
	REQUIRE_FALSE(queue.Initialize(testHeap.GetAllocator(), 0));
	REQUIRE(queue.Initialize(testHeap.GetAllocator(), 6));
	REQUIRE_FALSE(queue.Initialize(testHeap.GetAllocator(), 8));

	REQUIRE(queue.Release());
}

TEST_CASE("MpmcQueue Gives Each Value One Time With Many Threads", "[dataStruct]")
{
	constexpr u32 producerCount		= 4;
	constexpr u32 consumerCount		= 4;
	constexpr u32 valuesPerProducer	= 25000;
	constexpr u32 totalValueCount	= producerCount * valuesPerProducer;

	TestCpuHeap testHeap(KB(64), AllocatorType::FREE_LIST);

	MpmcQueue<u32> queue;
	REQUIRE(queue.Initialize(testHeap.GetAllocator(), 1024));

	static std::atomic<u32> popCounts[totalValueCount];
	for (std::atomic<u32>& popCount : popCounts)
	{
		popCount.store(0, std::memory_order_relaxed);
	}

	std::atomic<u32> poppedTotal = 0;

	std::thread producers[producerCount];
	for (u32 producerIndex = 0; producerIndex < producerCount; ++producerIndex)
	{
		producers[producerIndex] = std::thread([&queue, producerIndex]()
		{
			for (u32 valueIndex = 0; valueIndex < valuesPerProducer; ++valueIndex)
			{
				const u32 value = producerIndex * valuesPerProducer + valueIndex;
				while (!queue.TryPush(value))
				{
					std::this_thread::yield();
				}
			}
		});
	}

	std::thread consumers[consumerCount];
	for (std::thread& consumer : consumers)
	{
		consumer = std::thread([&queue, &poppedTotal]()
		{
			while (poppedTotal.load(std::memory_order_relaxed) < totalValueCount)
			{
				u32 value = 0;
				if (queue.TryPop(value))
				{
					popCounts[value].fetch_add(1, std::memory_order_relaxed);
					poppedTotal.fetch_add(1, std::memory_order_relaxed);
				}
				else
				{
					std::this_thread::yield();
				}
			}
		});
	}

	for (std::thread& producer : producers)
	{
		producer.join();
	}

	for (std::thread& consumer : consumers)
	{
		consumer.join();
	}

	b8 isEachValuePoppedOneTime = true;
	for (const std::atomic<u32>& popCount : popCounts)
	{
		isEachValuePoppedOneTime = isEachValuePoppedOneTime && popCount.load() == 1;
	}

	REQUIRE(poppedTotal.load() == totalValueCount);
	REQUIRE(isEachValuePoppedOneTime);
	REQUIRE(queue.Release());
}
