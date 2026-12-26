#pragma once

// win64 worker thread impl over CreateThread
// m_pThreadHandle: owned. JoinThread() waits for the thread, then closes the handle. Release() calls JoinThread().
// Core functions: only processor group 0 (logical cores 0 to 63)
class WorkerThreadImpl
{
public:
	HANDLE m_pThreadHandle;
	WorkerThreadEntryPoint m_pEntryPoint;
	void* m_pParam;
	u32 m_threadId;

	WorkerThreadImpl();
	~WorkerThreadImpl();
	b8 Clear();
	b8 Release();

	b8 StartThread(const WorkerThreadCreationDesc& desc);
	b8 JoinThread();

	static u32 GetAvailableCores(u32* pCoreIndices, const u32 maxCount);
	static b8 LockCurrentThreadToCore(const u32 coreIndex);
	static u32 GetCurrentCoreIndex();
private:
	static DWORD WINAPI NativeThreadEntry(void* pParam);
	static void StopSuspendedThread(HANDLE pThreadHandle);
};
