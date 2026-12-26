#pragma once

// win64 fiber impl over the Win32 fiber API
// m_pNativeFiber: owned if m_isThreadFiber is false. Release() calls DeleteFiber.
// m_isThreadFiber: true after ConvertCurrentThread(). Call RevertCurrentThread() on the same thread.
class FiberImpl
{
public:
	void* m_pNativeFiber;
	FiberEntryPoint m_pEntryPoint;
	void* m_pParam;
	b8 m_isThreadFiber;

	FiberImpl();
	~FiberImpl();
	b8 Clear();
	b8 Release();

	b8 CreateFiberContext(const FiberCreationDesc& desc);
	b8 ConvertCurrentThread();
	b8 RevertCurrentThread();
	b8 SwitchTo(Fiber* pTargetFiber);
	void* GetNativeFiberHandle() const;
private:
	static void WINAPI NativeFiberEntry(void* pParam);
};
