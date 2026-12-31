#include "jobSystemIncludes.h"

// Creates the platform impl with the supplied allocator.
JobSystemThreadLocal::JobSystemThreadLocal(CpuHeapAllocator* pAllocator)
{
	Clear();
	m_pAllocator = pAllocator;
	if (!m_pAllocator)
	{
		DebugLogError(
			"{}: TLS needs an allocator",
			__FUNCTION__
		);

		return;
	}

	m_pJobSystemThreadLocalImpl = m_pAllocator->NewObject<JobSystemThreadLocalImpl>();
}

// Releases the OS key and its impl.
JobSystemThreadLocal::~JobSystemThreadLocal()
{
	if (!Release())
	{
		std::abort();
	}
}

// Sets all members to their empty values. Frees nothing.
b8 JobSystemThreadLocal::Clear()
{
	m_pAllocator					= nullptr;
	m_pJobSystemThreadLocalImpl	= nullptr;

	return true;
}

// Releases the OS key, then deletes the impl. Keeps the impl if key release fails.
b8 JobSystemThreadLocal::Release()
{
	if (m_pJobSystemThreadLocalImpl)
	{
		if (!m_pJobSystemThreadLocalImpl->Release())
		{
			return false;
		}

		if (!m_pAllocator->DeleteObject(m_pJobSystemThreadLocalImpl))
		{
			return false;
		}
	}

	return Clear();
}

// Creates the OS key through the impl.
b8 JobSystemThreadLocal::Initialize()
{
	if (!m_pJobSystemThreadLocalImpl)
	{
		DebugLogError(
			"{}: TLS implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pJobSystemThreadLocalImpl->Initialize();
}

// Binds the state to the current OS thread. nullptr clears the slot.
b8 JobSystemThreadLocal::SetCurrentWorkerState(WorkerState* pWorkerState)
{
	if (!m_pJobSystemThreadLocalImpl)
	{
		DebugLogError(
			"{}: TLS implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pJobSystemThreadLocalImpl->SetCurrentWorkerState(pWorkerState);
}

// Reads the state of the current OS thread. Returns nullptr before Initialize() and after Release().
WorkerState* JobSystemThreadLocal::GetCurrentWorkerState() const
{
	return m_pJobSystemThreadLocalImpl ? m_pJobSystemThreadLocalImpl->GetCurrentWorkerState() : nullptr;
}
