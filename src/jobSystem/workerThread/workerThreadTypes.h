#pragma once

// Thread function
// Example use: void WorkerThreadMain(void* pParam);
using WorkerThreadEntryPoint = void(*)(void* pParam);

// WorkerThread creation parameters
// m_coreIndex: the thread runs only on this logical core
// m_workerIndex: used in the thread name for the debugger
struct WorkerThreadCreationDesc
{
	WorkerThreadEntryPoint m_pEntryPoint;
	void* m_pParam;
	u32 m_coreIndex;
	u32 m_workerIndex;
};
