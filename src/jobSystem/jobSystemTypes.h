#pragma once

// Work that the next fiber does on a worker, immediately after a switch
// FREE_FIBER: the old fiber goes back to the free fiber queue
// UNLOCK_COUNTER: the old fiber is on the wait list of a counter. The next fiber unlocks that counter.
// UNLOCK_JOB_MUTEX: the old fiber is on the wait list of a job mutex. The next fiber unlocks the wait list lock of that mutex.
enum class FiberSwitchAction
{
	NONE,
	FREE_FIBER,
	UNLOCK_COUNTER,
	UNLOCK_JOB_MUTEX,
	UNDEFINED
};

// Forward declarations
class JobSystem;
class JobSystemThreadLocal;
class JobCounter;
class JobMutex;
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

// Wait list entry of one fiber. A fiber waits for one counter or one job mutex at a time, so one entry for each fiber is enough.
// m_targetValue: not used on the wait list of a job mutex
// m_nextFiberIndex: invalidFiberIndex at the end of the list
struct JobWaiter
{
	u32 m_targetValue;
	u32 m_nextFiberIndex;	// next fiber on the same wait list
};

// The counter or the job mutex that a job waits for. The other pointer is nullptr.
struct FiberWaitTarget
{
	const JobCounter* m_pCounter;
	u32 m_targetValue;
	const JobMutex* m_pMutex;
};

// State of one worker thread
// Only the fiber that runs on this worker reads or writes it. Exception: all workers read m_checkedWaitEpoch.
// m_pThreadFiber: the converted OS thread. It runs only at start and at stop.
// m_switchAction, m_switchFiberIndex, m_pSwitchCounter, m_pSwitchJobMutex: set before a switch, done by the next fiber
// m_checkedWaitEpoch: JobSystem::m_fiberWaitEpoch at the last check that found no fiber and no end of the wait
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
	JobMutex* m_pSwitchJobMutex;
	std::atomic<u64> m_checkedWaitEpoch;
};
