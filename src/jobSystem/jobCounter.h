#pragma once

// Atomic job counter from the JobSystem pool. RunJobs sets it to the job count. Each finished job decrements it.
// m_lock: protects the wait list. A fiber that waits keeps it locked during its switch. The next fiber unlocks it.
// m_firstWaiterFiberIndex: the wait list is linked through JobSystem::m_pFiberWaiters. invalidFiberIndex if no fiber waits.
// m_externalWaiterCount: threads outside the job system that block in WaitForCounter
// m_poolIndex: slot in the pool, for FreeCounter
// Only JobSystem changes the members. Other code only calls GetValue().
class JobCounter
{
public:
	std::atomic<u32> m_value;
	std::atomic<u32> m_externalWaiterCount;
	AdaptiveLock m_lock;
	u32 m_firstWaiterFiberIndex;	// first fiber on the wait list
	u32 m_poolIndex;

	JobCounter();
	~JobCounter();
	JobCounter(const JobCounter&) = delete;
	JobCounter& operator=(const JobCounter&) = delete;
	b8 Clear();
	b8 Release();

	u32 GetValue() const;
};
