#include "jobSystemIncludes.h"

JobMutex::JobMutex()
{
	Clear();
}

JobMutex::~JobMutex()
{
	Release();
}

b8 JobMutex::Clear()
{
	m_lockState.store(0, std::memory_order_relaxed);
	m_lock.Clear();
	m_firstWaiterFiberIndex	= invalidFiberIndex;
	m_lastWaiterFiberIndex	= invalidFiberIndex;
	m_externalWaiterCount	= 0;

	return true;
}

// Logs an error if a job holds the mutex or waits for it. Then it clears the mutex.
// It frees nothing. The fibers on the wait list are lost.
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

// A snapshot: a different job can lock or unlock it immediately after
b8 JobMutex::IsLocked() const
{
	return m_lockState.load(std::memory_order_acquire) != 0;
}
