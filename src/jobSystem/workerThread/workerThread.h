#pragma once

// Platform-agnostic OS thread for the job system. It sends all calls to WorkerThreadImpl.
// m_pAllocator: not owned. It must stay alive longer than the thread object.
// m_pWorkerThreadImpl: owned, allocated from m_pAllocator
// StartThread(): the thread runs only on the logical core in the desc, from its first instruction
// Release(): joins the thread first. The entry point must return before.
// Static functions: they need no WorkerThread object
class WorkerThread
{
public:
	CpuHeapAllocator* m_pAllocator;
	WorkerThreadImpl* m_pWorkerThreadImpl;

	WorkerThread(CpuHeapAllocator* pAllocator);
	~WorkerThread();
	WorkerThread(const WorkerThread&) = delete;
	WorkerThread& operator=(const WorkerThread&) = delete;
	b8 Clear();
	b8 Release();

	b8 StartThread(const WorkerThreadCreationDesc& desc);
	b8 JoinThread();

	static u32 GetAvailableCores(u32* pCoreIndices, const u32 maxCount);
	static b8 LockCurrentThreadToCore(const u32 coreIndex);
	static u32 GetCurrentCoreIndex();
};
