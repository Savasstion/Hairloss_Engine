#include "../../fiberIncludes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)

// Makes an impl with no OS fiber
FiberImpl::FiberImpl()
{
	Clear();
}

// Releases the fiber through Release()
FiberImpl::~FiberImpl()
{
	Release();
}

// Sets all members to their empty values. Deletes nothing.
b8 FiberImpl::Clear()
{
	m_pNativeFiber	= nullptr;
	m_pEntryPoint	= nullptr;
	m_pParam		= nullptr;
	m_isThreadFiber	= false;

	return true;
}

// Deletes the Win32 fiber and its stack. Do not call it on the fiber that runs now.
// It does not delete a converted thread. Call RevertCurrentThread() on that thread.
b8 FiberImpl::Release()
{
	if (m_pNativeFiber && !m_isThreadFiber)
	{
		DeleteFiber(m_pNativeFiber);
	}

	Clear();

	return true;
}

// Creates a Win32 fiber with its own stack. The fiber starts at the first SwitchTo() to it.
// It commits the stack without its end, so that almost no page fault occurs in a frame.
// The guard pages are in the end that is not committed. A stack overflow stops the program there.
// Do not use the same size for commit and reserve: Windows then reserves 1 MiB.
// FIBER_FLAG_FLOAT_SWITCH also saves the floating-point state.
b8 FiberImpl::CreateFiberContext(const FiberCreationDesc& desc)
{
	if (m_pNativeFiber)
	{
		DebugLogWarning(
			"{}: Fiber already exists, skipping",
			__FUNCTION__
		);

		return false;
	}

	if (!desc.m_pEntryPoint || desc.m_stackSizeInBytes < minFiberStackSizeInBytes)
	{
		DebugLogError(
			"{}: Needs an entry point and a stack of {} bytes or more. Stack size: {}",
			__FUNCTION__,
			minFiberStackSizeInBytes,
			desc.m_stackSizeInBytes
		);

		return false;
	}

	m_pEntryPoint	= desc.m_pEntryPoint;
	m_pParam		= desc.m_pParam;

	// Fiber creation
	m_pNativeFiber = CreateFiberEx(
		static_cast<SIZE_T>(desc.m_stackSizeInBytes - fiberStackGuardSizeInBytes),
		static_cast<SIZE_T>(desc.m_stackSizeInBytes),
		FIBER_FLAG_FLOAT_SWITCH,
		FiberImpl::NativeFiberEntry,
		this
	);

	if (!m_pNativeFiber)
	{
		LogError(
			"{}: CreateFiberEx with a {} byte stack failed: {}",
			__FUNCTION__,
			desc.m_stackSizeInBytes,
			GetLastError()
		);

		Clear();

		return false;
	}

	return true;
}

// Converts the current thread to a fiber. A thread must be a fiber before it can switch to other fibers.
b8 FiberImpl::ConvertCurrentThread()
{
	if (m_pNativeFiber)
	{
		DebugLogWarning(
			"{}: Fiber already exists, skipping",
			__FUNCTION__
		);

		return false;
	}

	m_pNativeFiber = ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
	if (!m_pNativeFiber)
	{
		LogError(
			"{}: ConvertThreadToFiberEx failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		return false;
	}

	m_isThreadFiber = true;

	return true;
}

// Converts the current thread back to a normal thread. Call it on the thread fiber, after the last switch back.
b8 FiberImpl::RevertCurrentThread()
{
	if (!m_isThreadFiber)
	{
		DebugLogError(
			"{}: Fiber is not a converted thread",
			__FUNCTION__
		);

		return false;
	}

	if (!ConvertFiberToThread())
	{
		LogError(
			"{}: ConvertFiberToThread failed: {}",
			__FUNCTION__,
			GetLastError()
		);

		return false;
	}

	Clear();

	return true;
}

// Stops the current fiber and runs pTargetFiber on the current thread.
// The function returns only when a different fiber switches back. Fails if pTargetFiber has no OS fiber.
b8 FiberImpl::SwitchTo(Fiber* pTargetFiber)
{
	void* pTargetNativeFiber = pTargetFiber ? pTargetFiber->GetNativeFiberHandle() : nullptr;
	if (!pTargetNativeFiber)
	{
		DebugLogError(
			"{}: Target fiber does not exist",
			__FUNCTION__
		);

		return false;
	}

	SwitchToFiber(pTargetNativeFiber);

	return true;
}

// Returns the Win32 fiber address. Returns nullptr if there is no fiber.
void* FiberImpl::GetNativeFiberHandle() const
{
	return m_pNativeFiber;
}

// Runs the engine entry point on a new fiber. Win32 calls it at the first switch to the fiber.
// If the entry point returns, the function aborts, because a return from a fiber stops the thread.
void WINAPI FiberImpl::NativeFiberEntry(void* pParam)
{
	FiberImpl* pFiberImpl = static_cast<FiberImpl*>(pParam);
	pFiberImpl->m_pEntryPoint(pFiberImpl->m_pParam);

	LogError(
		"{}: Fiber entry point returned",
		__FUNCTION__
	);

	std::abort();
}

#endif	// OS_WINDOWS && HW_64BITS
