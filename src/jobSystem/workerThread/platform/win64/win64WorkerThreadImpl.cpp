#include "../../workerThreadIncludes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)

// Makes an impl with no OS thread
WorkerThreadImpl::WorkerThreadImpl()
{
	Clear();
}

// Joins the thread through Release()
WorkerThreadImpl::~WorkerThreadImpl()
{
	Release();
}

// Sets all members to their empty values. It does not stop the thread or close its handle.
b8 WorkerThreadImpl::Clear()
{
	m_pThreadHandle	= nullptr;
	m_pEntryPoint	= nullptr;
	m_pParam		= nullptr;
	m_threadId		= 0;

	return true;
}

// Waits until the thread ends, closes its handle, then clears the state. Returns false if the wait fails.
b8 WorkerThreadImpl::Release()
{
	const b8 isJoined = m_pThreadHandle ? JoinThread() : true;

	Clear();

	return isJoined;
}

// Starts an OS thread that runs desc.m_pEntryPoint on one logical core.
// Creates the thread suspended. Then it locks the thread to logical core desc.m_coreIndex, sets the debugger name and resumes the thread.
// The lock prevents core switches. If the lock fails, the thread stops before it runs code, and the function fails.
b8 WorkerThreadImpl::StartThread(const WorkerThreadCreationDesc& desc)
{
	if (m_pThreadHandle)
	{
		DebugLogWarning(
			"{}: Thread already started, skipping",
			__FUNCTION__
		);

		return false;
	}

	if (!desc.m_pEntryPoint || desc.m_coreIndex >= maxCoreCount)
	{
		DebugLogError(
			"{}: Needs an entry point and a core index below {}. Core index: {}",
			__FUNCTION__,
			maxCoreCount,
			desc.m_coreIndex
		);

		return false;
	}

	m_pEntryPoint	= desc.m_pEntryPoint;
	m_pParam		= desc.m_pParam;

	// Thread creation
	DWORD threadId = 0;
	HANDLE pThreadHandle = CreateThread(
		nullptr,
		0,
		WorkerThreadImpl::NativeThreadEntry,
		this,
		CREATE_SUSPENDED,
		&threadId
	);

	if (!pThreadHandle)
	{
		LogError(
			"{}: CreateThread failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		Clear();

		return false;
	}

	// Core lock
	const DWORD_PTR affinityMask = static_cast<DWORD_PTR>(1) << desc.m_coreIndex;
	if (SetThreadAffinityMask(pThreadHandle, affinityMask) == 0)
	{
		LogError(
			"{}: SetThreadAffinityMask for worker {} on core {} failed: {}",
			__FUNCTION__,
			desc.m_workerIndex,
			desc.m_coreIndex,
			GetLastError()
		);

		StopSuspendedThread(pThreadHandle);
		Clear();

		return false;
	}

	// Debugger name
	wchar_t threadName[32]{};
	if (swprintf_s(threadName, L"Hairloss Worker %u", desc.m_workerIndex) < 0)
	{
		LogWarning(
			"{}: Name for worker {} failed, thread has no name",
			__FUNCTION__,
			desc.m_workerIndex
		);
	}
	else
	{
		const HRESULT result = SetThreadDescription(pThreadHandle, threadName);
		if (FAILED(result))
		{
			LogWarning(
				"{}: SetThreadDescription for worker {} failed: {:#x}",
				__FUNCTION__,
				desc.m_workerIndex,
				static_cast<u32>(result)
			);
		}
	}

	// Thread start
	if (ResumeThread(pThreadHandle) == static_cast<DWORD>(-1))
	{
		LogError(
			"{}: ResumeThread for worker {} failed: {}",
			__FUNCTION__,
			desc.m_workerIndex,
			GetLastError()
		);

		StopSuspendedThread(pThreadHandle);
		Clear();

		return false;
	}

	m_pThreadHandle	= pThreadHandle;
	m_threadId		= static_cast<u32>(threadId);

	DebugLog(
		"{}: Started worker {} on core {}",
		__FUNCTION__,
		desc.m_workerIndex,
		desc.m_coreIndex
	);

	return true;
}

// Waits until the entry point returns, then closes the handle
b8 WorkerThreadImpl::JoinThread()
{
	if (!m_pThreadHandle)
	{
		return true;
	}

	const DWORD waitResult = WaitForSingleObject(m_pThreadHandle, INFINITE);
	if (waitResult != WAIT_OBJECT_0)
	{
		LogError(
			"{}: WaitForSingleObject failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		return false;
	}

	if (!CloseHandle(m_pThreadHandle))
	{
		LogWarning(
			"{}: CloseHandle failed: {}",
			__FUNCTION__,
			GetLastError()
		);
	}

	Clear();

	return true;
}

// Writes the logical cores that this process can use to pCoreIndices, in order. Returns the count.
// It reads the process affinity mask of processor group 0. Each set bit is one logical core that the process can use.
// If the system has more logical cores than group 0, it logs one warning. The other groups stay unused.
u32 WorkerThreadImpl::GetAvailableCores(u32* pCoreIndices, const u32 maxCount)
{
	DWORD_PTR processMask	= 0;
	DWORD_PTR systemMask	= 0;
	if (!GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask))
	{
		LogError(
			"{}: GetProcessAffinityMask failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		return 0;
	}

	const DWORD systemCoreCount = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
	if (systemCoreCount > maxCoreCount)
	{
		LogWarning(
			"{}: The system has {} logical cores. Only processor group 0 is used",
			__FUNCTION__,
			systemCoreCount
		);
	}

	u32 coreCount = 0;
	for (u32 coreIndex = 0; coreIndex < maxCoreCount && coreCount < maxCount; ++coreIndex)
	{
		if ((processMask >> coreIndex) & 1)
		{
			pCoreIndices[coreCount] = coreIndex;
			++coreCount;
		}
	}

	return coreCount;
}

// Locks the current thread to one logical core, so that the OS does not move it to a different core.
b8 WorkerThreadImpl::LockCurrentThreadToCore(const u32 coreIndex)
{
	if (coreIndex >= maxCoreCount)
	{
		DebugLogError(
			"{}: Core index {} is not below {}",
			__FUNCTION__,
			coreIndex,
			maxCoreCount
		);

		return false;
	}

	const DWORD_PTR affinityMask = static_cast<DWORD_PTR>(1) << coreIndex;
	if (SetThreadAffinityMask(GetCurrentThread(), affinityMask) == 0)
	{
		LogError(
			"{}: SetThreadAffinityMask on core {} failed: {}",
			__FUNCTION__,
			coreIndex,
			GetLastError()
		);

		return false;
	}

	return true;
}

// Returns the logical core that runs the current thread now
u32 WorkerThreadImpl::GetCurrentCoreIndex()
{
	return static_cast<u32>(GetCurrentProcessorNumber());
}

// Runs the engine entry point on a new thread. Win32 calls it when the thread starts.
DWORD WINAPI WorkerThreadImpl::NativeThreadEntry(void* pParam)
{
	WorkerThreadImpl* pWorkerThreadImpl = static_cast<WorkerThreadImpl*>(pParam);
	pWorkerThreadImpl->m_pEntryPoint(pWorkerThreadImpl->m_pParam);

	return 0;
}

// Stops a thread that never ran, then closes its handle. TerminateThread is safe here, because the thread ran no code.
void WorkerThreadImpl::StopSuspendedThread(HANDLE pThreadHandle)
{
	if (!TerminateThread(pThreadHandle, 1))
	{
		LogError(
			"{}: TerminateThread failed: {}",
			__FUNCTION__,
			GetLastError()
		);
	}

	if (!CloseHandle(pThreadHandle))
	{
		LogWarning(
			"{}: CloseHandle failed: {}",
			__FUNCTION__,
			GetLastError()
		);
	}
}

#endif	// OS_WINDOWS && HW_64BITS
