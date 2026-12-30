#include "fiberIncludes.h"

// Allocates the FiberImpl from pAllocator. It does not create the OS fiber. To create it, call CreateFiberContext().
// Without an allocator, it logs and keeps the impl as nullptr. Then, later calls fail safely.
Fiber::Fiber(CpuHeapAllocator* pAllocator)
{
	Clear();

	m_pAllocator = pAllocator;
	if (!m_pAllocator)
	{
		DebugLogError(
			"{}: Fiber needs an allocator",
			__FUNCTION__
		);

		return;
	}

	m_pFiberImpl = m_pAllocator->NewObject<FiberImpl>();
}

// Releases the fiber through Release()
Fiber::~Fiber()
{
	Release();
}

// Sets all members to their empty values. Frees nothing.
b8 Fiber::Clear()
{
	m_pAllocator	= nullptr;
	m_pFiberImpl	= nullptr;

	return true;
}

// Deletes the FiberImpl. The FiberImpl destructor deletes the OS fiber.
b8 Fiber::Release()
{
	if (m_pAllocator)
	{
		m_pAllocator->DeleteObject(m_pFiberImpl);
	}

	Clear();

	return true;
}

// Creates the OS fiber with its own stack. It does not run until the first SwitchTo() to it.
b8 Fiber::CreateFiberContext(const FiberCreationDesc& desc)
{
	if (!m_pFiberImpl)
	{
		DebugLogError(
			"{}: Fiber implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pFiberImpl->CreateFiberContext(desc);
}

// Converts the current thread to a fiber. A thread must be a fiber before it can switch to other fibers.
b8 Fiber::ConvertCurrentThread()
{
	if (!m_pFiberImpl)
	{
		DebugLogError(
			"{}: Fiber implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pFiberImpl->ConvertCurrentThread();
}

// Converts the current thread back to a normal thread. Call it on the thread fiber, after the last switch back.
b8 Fiber::RevertCurrentThread()
{
	if (!m_pFiberImpl)
	{
		DebugLogError(
			"{}: Fiber implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pFiberImpl->RevertCurrentThread();
}

// Stops this fiber and runs pTargetFiber on the current thread. It saves the registers of this fiber.
// The function returns only when a different fiber switches back to this fiber, possibly on a different thread.
b8 Fiber::SwitchTo(Fiber* pTargetFiber)
{
	if (!m_pFiberImpl)
	{
		DebugLogError(
			"{}: Fiber implementation was not allocated",
			__FUNCTION__
		);

		return false;
	}

	return m_pFiberImpl->SwitchTo(pTargetFiber);
}

// Returns the type-erased OS fiber (the Win32 fiber address on win64). Returns nullptr if there is no fiber.
void* Fiber::GetNativeFiberHandle() const
{
	return m_pFiberImpl ? m_pFiberImpl->GetNativeFiberHandle() : nullptr;
}
