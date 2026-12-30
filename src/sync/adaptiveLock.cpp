#include "syncIncludes.h"

// Makes an unlocked lock
AdaptiveLock::AdaptiveLock()
{
	Clear();
}

// Releases the lock through Release()
AdaptiveLock::~AdaptiveLock()
{
	Release();
}

// Sets the state to unlocked. It does not wake threads that wait.
b8 AdaptiveLock::Clear()
{
	m_state.store(0, std::memory_order_relaxed);

	return true;
}

// Clears the lock. The lock owns no resources.
b8 AdaptiveLock::Release()
{
	Clear();

	return true;
}

// Locks the lock. If a different thread holds it, the function waits until that thread unlocks it.
// Spins for adaptiveLockSpinCount tries, because most holders unlock soon.
// Then it sets the state to 2 and waits in the OS (std::atomic wait). Unlock() wakes one waiter.
// A thread that wakes sets the state to 2 again, because more threads can wait.
void AdaptiveLock::Lock()
{
	// Spin
	for (u32 spinIndex = 0; spinIndex < adaptiveLockSpinCount; ++spinIndex)
	{
		u32 expectedState = 0;
		if (m_state.load(std::memory_order_relaxed) == 0 && m_state.compare_exchange_weak(expectedState, 1, std::memory_order_acquire, std::memory_order_relaxed))
		{
			return;
		}

		CpuPause();
	}

	// OS wait
	while (m_state.exchange(2, std::memory_order_acquire) != 0)
	{
		m_state.wait(2, std::memory_order_relaxed);
	}
}

// Locks the lock only if it is unlocked. It never waits. Returns false if a thread holds the lock.
b8 AdaptiveLock::TryLock()
{
	u32 expectedState = 0;

	return m_state.compare_exchange_strong(expectedState, 1, std::memory_order_acquire, std::memory_order_relaxed);
}

// Unlocks the lock, so that a different thread can lock it. Call it only from the thread that holds the lock.
// It wakes one waiter, but only if a thread can wait in the OS.
void AdaptiveLock::Unlock()
{
	if (m_state.exchange(0, std::memory_order_release) == 2)
	{
		m_state.notify_one();
	}
}
