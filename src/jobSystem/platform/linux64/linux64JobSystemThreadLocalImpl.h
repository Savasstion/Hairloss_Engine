#pragma once

// OS TLS key. The slot holds a WorkerState pointer that this impl does not own.
// Release(): call only after all threads that use the key stop.
class JobSystemThreadLocalImpl
{
public:
	pthread_key_t m_key;
	b8 m_isInitialized;

	JobSystemThreadLocalImpl();
	~JobSystemThreadLocalImpl();
	JobSystemThreadLocalImpl(const JobSystemThreadLocalImpl&) = delete;
	JobSystemThreadLocalImpl& operator=(const JobSystemThreadLocalImpl&) = delete;
	b8 Clear();
	b8 Release();

	b8 Initialize();
	b8 SetCurrentWorkerState(WorkerState* pWorkerState);
	WorkerState* GetCurrentWorkerState() const;
};
