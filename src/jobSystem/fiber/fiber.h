#pragma once

// Platform-agnostic fiber: a stack and saved registers. It sends all calls to FiberImpl.
// m_pAllocator: not owned. It must stay alive longer than the fiber.
// m_pFiberImpl: owned, allocated from m_pAllocator
// CreateFiberContext() or ConvertCurrentThread(): call one of them, one time
// SwitchTo(): call it only on the fiber that runs now on the current thread
// Release(): do not call it on the fiber that runs now
class Fiber
{
public:
	CpuHeapAllocator* m_pAllocator;
	FiberImpl* m_pFiberImpl;

	Fiber(CpuHeapAllocator* pAllocator);
	~Fiber();
	Fiber(const Fiber&) = delete;
	Fiber& operator=(const Fiber&) = delete;
	b8 Clear();
	b8 Release();

	b8 CreateFiberContext(const FiberCreationDesc& desc);
	b8 ConvertCurrentThread();
	b8 RevertCurrentThread();
	b8 SwitchTo(Fiber* pTargetFiber);
	void* GetNativeFiberHandle() const;
};
