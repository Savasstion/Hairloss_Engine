#pragma once

// Fiber function. It must never return: on win64, a return stops the thread.
// Example use: void FiberMain(void* pParam);
using FiberEntryPoint = void(*)(void* pParam);

// Fiber creation parameters
// m_stackSizeInBytes: minFiberStackSizeInBytes or more. Reserved at creation, and committed without its last fiberStackGuardSizeInBytes.
struct FiberCreationDesc
{
	FiberEntryPoint m_pEntryPoint;
	void* m_pParam;
	u64 m_stackSizeInBytes;
};
