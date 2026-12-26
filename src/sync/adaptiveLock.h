#pragma once

// Lock for short sections. It spins first, then waits in the OS until an unlock.
// m_state: 0 = unlocked, 1 = locked, 2 = locked and a thread can wait in the OS.
// No thread owns it. Because of this, one thread or fiber can lock it, and a different one can unlock it.
// Lock(): if the OS stops the holder, the other threads do not spin for all of that time. They wait in the OS.
// Lock(): do not wait for a counter while you hold it. The job system is the only exception.
class AdaptiveLock
{
public:
	std::atomic<u32> m_state;

	AdaptiveLock();
	~AdaptiveLock();
	AdaptiveLock(const AdaptiveLock&) = delete;
	AdaptiveLock& operator=(const AdaptiveLock&) = delete;
	b8 Clear();
	b8 Release();

	void Lock();
	b8 TryLock();
	void Unlock();
};
