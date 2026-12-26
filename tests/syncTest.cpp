#include "testIncludes.h"

TEST_CASE("AdaptiveLock TryLock Fails While Locked", "[sync]")
{
	AdaptiveLock lock;

	REQUIRE(lock.TryLock());
	REQUIRE_FALSE(lock.TryLock());

	lock.Unlock();
	REQUIRE(lock.TryLock());

	lock.Unlock();
}

TEST_CASE("AdaptiveLock Protects A Shared Value", "[sync]")
{
	constexpr u32 threadCount		= 4;
	constexpr u32 incrementCount	= 100000;

	AdaptiveLock lock;
	u64 sharedValue = 0;

	std::thread threads[threadCount];
	for (std::thread& thread : threads)
	{
		thread = std::thread([&lock, &sharedValue]()
		{
			for (u32 incrementIndex = 0; incrementIndex < incrementCount; ++incrementIndex)
			{
				lock.Lock();
				++sharedValue;
				lock.Unlock();
			}
		});
	}

	for (std::thread& thread : threads)
	{
		thread.join();
	}

	REQUIRE(sharedValue == static_cast<u64>(threadCount) * incrementCount);
}

TEST_CASE("AdaptiveLock Waits In The OS While The Holder Keeps It", "[sync]")
{
	constexpr u32 threadCount = 3;

	AdaptiveLock lock;
	u32 sharedValue = 0;

	// The main thread holds the lock much longer than the spin
	lock.Lock();

	std::thread threads[threadCount];
	for (std::thread& thread : threads)
	{
		thread = std::thread([&lock, &sharedValue]()
		{
			lock.Lock();
			++sharedValue;
			lock.Unlock();
		});
	}

	// State 2: one or more threads wait in the OS, or will do so immediately
	const std::chrono::steady_clock::time_point endTime = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (lock.m_state.load() != 2 && std::chrono::steady_clock::now() < endTime)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}

	// Gives all threads the time to go into the OS wait
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	const u32 stateWhileLocked = lock.m_state.load();
	const u32 valueWhileLocked = sharedValue;

	// A failed REQUIRE must not leave threads that can be joined
	lock.Unlock();
	for (std::thread& thread : threads)
	{
		thread.join();
	}

	REQUIRE(stateWhileLocked == 2);
	REQUIRE(valueWhileLocked == 0);
	REQUIRE(sharedValue == threadCount);
	REQUIRE(lock.m_state.load() == 0);
}

TEST_CASE("AdaptiveLock Unlocks On A Different Thread", "[sync]")
{
	AdaptiveLock lock;
	lock.Lock();

	std::thread unlockThread([&lock]()
	{
		lock.Unlock();
	});

	unlockThread.join();

	REQUIRE(lock.TryLock());
	lock.Unlock();
}
