#include "jobSystemIncludes.h"

// Makes a counter with the value 0 and no waiters
JobCounter::JobCounter()
{
	Clear();
}

// Releases the counter through Release()
JobCounter::~JobCounter()
{
	Release();
}

// Resets the value and the wait list. It keeps m_poolIndex, because the pool sets it one time.
b8 JobCounter::Clear()
{
	m_value.store(0, std::memory_order_relaxed);
	m_externalWaiterCount.store(0, std::memory_order_relaxed);
	m_lock.Clear();
	m_firstWaiterFiberIndex = invalidFiberIndex;

	return true;
}

// Clears the counter. The counter owns no resources.
b8 JobCounter::Release()
{
	Clear();

	return true;
}

// Returns the number of jobs that are not finished. A snapshot: a job can finish immediately after.
u32 JobCounter::GetValue() const
{
	return m_value.load(std::memory_order_acquire);
}
