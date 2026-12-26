#pragma once

// Mutex for long sections in jobs. If a different job holds it, the fiber waits, not the worker.
// JobSystem::LockJobMutex(), TryLockJobMutex() and UnlockJobMutex() use it. Only JobSystem changes the members.
// m_lockState: 0 = unlocked, 1 = locked. Unlock gives a locked mutex directly to the first fiber on the wait list.
// m_lock: protects the wait list and m_externalWaiterCount. A fiber that waits keeps it locked during its switch. The next fiber unlocks it.
// Wait list: FIFO, linked through JobSystem::m_pFiberWaiters. invalidFiberIndex if no fiber waits.
// m_externalWaiterCount: threads outside the job system that block in LockJobMutex
// No owner: a job can lock it on one worker and unlock it on a different worker after a wait.
// Not recursive: a job that locks it two times waits for itself forever.
// Destroy it only when it is unlocked and nothing waits for it. Release() logs an error if not.
class JobMutex
{
public:
	std::atomic<u32> m_lockState;
	AdaptiveLock m_lock;
	u32 m_firstWaiterFiberIndex;	// first fiber on the wait list
	u32 m_lastWaiterFiberIndex;		// last fiber on the wait list
	u32 m_externalWaiterCount;

	JobMutex();
	~JobMutex();
	JobMutex(const JobMutex&) = delete;
	JobMutex& operator=(const JobMutex&) = delete;
	b8 Clear();
	b8 Release();

	b8 IsLocked() const;
};
