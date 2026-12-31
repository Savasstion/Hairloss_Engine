#include "../../jobSystemIncludes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)

// Creates an impl with no OS key.
JobSystemThreadLocalImpl::JobSystemThreadLocalImpl()
{
	Clear();
}

// Releases the OS key.
JobSystemThreadLocalImpl::~JobSystemThreadLocalImpl()
{
	if (!Release())
	{
		std::abort();
	}
}

// Sets all members to their empty values. Frees nothing.
b8 JobSystemThreadLocalImpl::Clear()
{
	m_key			= 0;
	m_isInitialized	= false;

	return true;
}

// Releases the OS key. Keeps the key if the OS call fails.
b8 JobSystemThreadLocalImpl::Release()
{
	if (m_isInitialized)
	{
		const b8 isReleased = TlsFree(m_key) != 0;
		if (!isReleased)
		{
			LogError(
				"{}: TLS key release failed: {}",
				__FUNCTION__,
				GetLastError()
			);

			return false;
		}

		DebugLog(
			"{}: TLS key released",
			__FUNCTION__
		);
	}

	return Clear();
}

// Allocates one OS TLS key.
b8 JobSystemThreadLocalImpl::Initialize()
{
	if (m_isInitialized)
	{
		DebugLogError(
			"{}: TLS key already exists",
			__FUNCTION__
		);

		return false;
	}

	m_key = TlsAlloc();
	if (m_key == TLS_OUT_OF_INDEXES)
	{
		LogError(
			"{}: TLS key creation failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		return false;
	}

	m_isInitialized = true;
	DebugLog(
		"{}: TLS key created",
		__FUNCTION__
	);

	return true;
}

// Stores the state for the current OS thread. nullptr clears the slot.
b8 JobSystemThreadLocalImpl::SetCurrentWorkerState(WorkerState* pWorkerState)
{
	if (!m_isInitialized)
	{
		DebugLogError(
			"{}: TLS key does not exist",
			__FUNCTION__
		);

		return false;
	}

	const b8 isSet = TlsSetValue(m_key, pWorkerState) != 0;
	if (!isSet)
	{
		LogError(
			"{}: TLS state assignment failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		return false;
	}

	return true;
}

// Reads the state for the current OS thread. An unset slot returns nullptr.
WorkerState* JobSystemThreadLocalImpl::GetCurrentWorkerState() const
{
	if (!m_isInitialized)
	{
		return nullptr;
	}

	const DWORD lastError = GetLastError();
	WorkerState* pWorkerState = static_cast<WorkerState*>(TlsGetValue(m_key));
	SetLastError(lastError);

	return pWorkerState;
}

#endif	// OS_WINDOWS && HW_64BITS
