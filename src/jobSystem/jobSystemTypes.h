#pragma once

// Work that the next fiber does on a worker, immediately after a switch
// FREE_FIBER: the old fiber goes back to the free fiber queue
// UNLOCK_COUNTER: the old fiber is on the wait list of a counter. The next fiber unlocks that counter.
enum class FiberSwitchAction
{
	NONE,
	FREE_FIBER,
	UNLOCK_COUNTER,
	UNDEFINED
};

// Forward declarations
class JobSystem;
class JobCounter;
class Fiber;
class WorkerThread;

// Job function
// Example use: void AnimateObjectJob(JobSystem* pJobSystem, void* pParam);
using JobEntryPoint = void(*)(JobSystem* pJobSystem, void* pParam);

// One job. Make it on the stack. RunJobs copies it.
// m_pDebugName: static string or nullptr
struct JobDecl
{
	JobEntryPoint m_pEntryPoint;
	void* m_pParam;
	const char* m_pDebugName;
};

// JobSystem creation parameters
// m_workerThreadCount: 0 = one worker for each available logical core
// Other zero counts and sizes: the defaults in jobSystemDefines.h
struct JobSystemCreationDesc
{
	u32 m_workerThreadCount;
	u32 m_fiberCount;
	u64 m_fiberStackSizeInBytes;
	u32 m_jobQueueCapacity;
	u32 m_jobCounterCount;
};

// Job in the job queue
struct JobQueueEntry
{
	JobDecl m_decl;
	JobCounter* m_pCounter;
};

// Wait list entry of one fiber. A fiber waits for one counter at a time, so one entry for each fiber is enough.
// m_nextFiberIndex: invalidFiberIndex at the end of the list
struct JobWaiter
{
	u32 m_targetValue;
	u32 m_nextFiberIndex;	// next fiber on the same wait list
};

// State of one worker thread
// Only the fiber that runs on this worker reads or writes it.
// m_pThreadFiber: the converted OS thread. It runs only at start and at stop.
// m_switchAction, m_switchFiberIndex, m_pSwitchCounter: set before a switch, done by the next fiber
struct WorkerState
{
	JobSystem* m_pJobSystem;
	WorkerThread* m_pThread;
	Fiber* m_pThreadFiber;
	u32 m_workerIndex;
	u32 m_coreIndex;
	u32 m_currentFiberIndex;
	FiberSwitchAction m_switchAction;
	u32 m_switchFiberIndex;
	JobCounter* m_pSwitchCounter;
};
