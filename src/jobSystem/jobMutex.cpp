#include "jobSystemIncludes.h"

// Makes an unlocked mutex with no waiters
JobMutex::JobMutex()
{
	Clear();
}

// Releases the mutex through Release()
JobMutex::~JobMutex()
{
	Release();
}

// Sets the mutex to unlocked and removes all waiters from its wait list. It does not resume them.
b8 JobMutex::Clear()
{
	m_lockState.store(0, std::memory_order_relaxed);
	m_lock.Clear();
	m_firstWaiterFiberIndex	= invalidFiberIndex;
	m_lastWaiterFiberIndex	= invalidFiberIndex;
	m_externalWaiterCount	= 0;

	return true;
}

// Clears the mutex at the end of its life. The mutex owns no resources.
// Fails and logs an error if a job holds the mutex or waits for it. It clears the mutex in both cases.
// The fibers on the wait list are then lost.
b8 JobMutex::Release()
{
	m_lock.Lock();
	const b8 isInUse = IsLocked() || m_firstWaiterFiberIndex != invalidFiberIndex || m_externalWaiterCount > 0;
	m_lock.Unlock();

	if (isInUse)
	{
		LogError(
			"{}: Job mutex is still locked or has waiters",
			__FUNCTION__
		);

		Clear();

		return false;
	}

	Clear();

	return true;
}

// Tells if a job or a thread holds the mutex. A snapshot: a different job can lock or unlock it immediately after.
b8 JobMutex::IsLocked() const
{
	return m_lockState.load(std::memory_order_acquire) != 0;
}
