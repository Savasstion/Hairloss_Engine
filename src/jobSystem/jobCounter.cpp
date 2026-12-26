#include "jobSystemIncludes.h"

JobCounter::JobCounter()
{
	Clear();
}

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

b8 JobCounter::Release()
{
	Clear();

	return true;
}

u32 JobCounter::GetValue() const
{
	return m_value.load(std::memory_order_acquire);
}
