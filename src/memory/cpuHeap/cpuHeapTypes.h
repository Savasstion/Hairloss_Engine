#pragma once

// CpuHeap creation parameters
// AllocateHeap() and CreateSubheap() use it.
// m_alignmentInBytes: 0 = platform default, or defaultSubheapAlignmentInBytes for a subheap
// m_allocatorType: MONOTONIC when zeroed
// m_pName: the heap copies it. nullptr = pDefaultCpuHeapName
struct CpuHeapCreationDesc
{
	u64 m_capacityInBytes;
	u64 m_alignmentInBytes;			// base alignment
	AllocatorType m_allocatorType;	// allocator to create
	const char* m_pName;			// name in the logs
};
