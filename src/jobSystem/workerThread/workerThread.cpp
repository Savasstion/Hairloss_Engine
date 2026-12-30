#include "workerThreadIncludes.h"

// Allocates the WorkerThreadImpl from pAllocator. It does not start the OS thread. To start it, call StartThread().
WorkerThread::WorkerThread(CpuHeapAllocator* pAllocator)
{
	Clear();

	m_pAllocator = pAllocator;
	if (!m_pAllocator)
	{
		DebugLogError(
			"{}: WorkerThread needs an allocator",
			__FUNCTION__
		);

		return;
	}

	m_pWorkerThreadImpl = m_pAllocator->NewObject<WorkerThreadImpl>();
}

// Releases the thread through Release()
WorkerThread::~WorkerThread()
{
	Release();
}

// Sets all members to their empty values. Frees nothing.
b8 WorkerThread::Clear()
{
	m_pAllocator		= nullptr;
	m_pWorkerThreadImpl	= nullptr;

	return true;
}

// Deletes the WorkerThreadImpl. The WorkerThreadImpl destructor joins the OS thread.
b8 WorkerThread::Release()
{
	if (m_pAllocator)
	{
		m_pAllocator->DeleteObject(m_pWorkerThreadImpl);
	}

	Clear();

	return true;
}

// Starts the OS thread on the logical core in desc. The thread runs the entry point in desc.
b8 WorkerThread::StartThread(const WorkerThreadCreationDesc& desc)
{
	if (!m_pWorkerThreadImpl)
	{
		DebugLogError(
			"{}: WorkerThread implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pWorkerThreadImpl->StartThread(desc);
}

// Waits until the thread ends. The entry point must return, or the function waits forever.
b8 WorkerThread::JoinThread()
{
	if (!m_pWorkerThreadImpl)
	{
		DebugLogError(
			"{}: WorkerThread implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pWorkerThreadImpl->JoinThread();
}

// Writes the logical cores that this process can use to pCoreIndices, in order. Returns the count.
// Example use: u32 coreIndices[maxCoreCount]{}; const u32 coreCount = WorkerThread::GetAvailableCores(coreIndices, maxCoreCount);
u32 WorkerThread::GetAvailableCores(u32* pCoreIndices, const u32 maxCount)
{
	if (!pCoreIndices || maxCount == 0)
	{
		DebugLogError(
			"{}: Needs an array with a size above 0",
			__FUNCTION__
		);

		return 0;
	}

	return WorkerThreadImpl::GetAvailableCores(pCoreIndices, maxCount);
}

// Locks the current thread to one logical core, so that the OS does not move it to a different core.
b8 WorkerThread::LockCurrentThreadToCore(const u32 coreIndex)
{
	return WorkerThreadImpl::LockCurrentThreadToCore(coreIndex);
}

// Returns the logical core that runs the current thread now. For tests and the profiler.
u32 WorkerThread::GetCurrentCoreIndex()
{
	return WorkerThreadImpl::GetCurrentCoreIndex();
}
