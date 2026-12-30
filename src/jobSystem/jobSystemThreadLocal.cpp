#include "jobSystemIncludes.h"

// Worker index of the current thread
static thread_local u32 currentWorkerIndex = invalidWorkerIndex;

// Returns the worker index of the current thread. Returns invalidWorkerIndex outside the job system.
// It reads the TLS slot of the current thread. This file is the only TLS access.
// A fiber can resume on a different thread. A separate function and MSVC /GT make sure that the compiler reads the slot again.
u32 GetCurrentWorkerIndex()
{
	return currentWorkerIndex;
}

// Sets the worker index of the current thread. Each worker thread calls it at its start and at its stop.
void SetCurrentWorkerIndex(const u32 workerIndex)
{
	currentWorkerIndex = workerIndex;
}
