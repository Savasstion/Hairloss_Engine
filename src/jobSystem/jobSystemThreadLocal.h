#pragma once

// OS TLS key for one job system.
// m_pAllocator: not owned. It must stay alive longer than this object.
// m_pJobSystemThreadLocalImpl: owned, allocated from m_pAllocator.
// SetCurrentWorkerState(): keeps a pointer, not owned, until key release, thread exit, or the next call.
// Release(): call only when no other thread can use this key.
class JobSystemThreadLocal
{
public:
	CpuHeapAllocator* m_pAllocator;
	JobSystemThreadLocalImpl* m_pJobSystemThreadLocalImpl;

	JobSystemThreadLocal(CpuHeapAllocator* pAllocator);
	~JobSystemThreadLocal();
	JobSystemThreadLocal(const JobSystemThreadLocal&) = delete;
	JobSystemThreadLocal& operator=(const JobSystemThreadLocal&) = delete;
	b8 Clear();
	b8 Release();

	b8 Initialize();
	b8 SetCurrentWorkerState(WorkerState* pWorkerState);
	WorkerState* GetCurrentWorkerState() const;
};
