#pragma once

// Fiber pool
constexpr u32 defaultFiberCount = 128;
constexpr u64 defaultFiberStackSizeInBytes = KB(128);

// Queues and counters
constexpr u32 defaultJobQueueCapacity = 4096;
constexpr u32 defaultJobCounterCount = 1024;

// Idle workers
constexpr u32 workerIdleSpinCount = 1024;		// CpuPause loops before sleep

// Fiber pool deadlock
constexpr u32 fiberDeadlockConfirmCount = 4096;	// checks in a row before abort

// Job system heap
constexpr u64 defaultJobSystemHeapCapacityInBytes = MB(1);

// Invalid indices
constexpr u32 invalidWorkerIndex = 0xFFFFFFFF;
constexpr u32 invalidFiberIndex = 0xFFFFFFFF;
