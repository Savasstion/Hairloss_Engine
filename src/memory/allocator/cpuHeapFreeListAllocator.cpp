#include "allocatorIncludes.h"

// Makes an allocator with no buffer. It cannot allocate until Initialize().
CpuHeapFreeListAllocator::CpuHeapFreeListAllocator()
	: m_lockedResource(&m_freeListResource)
{
	CpuHeapFreeListAllocator::Clear();
}

// Releases the allocator through Release()
CpuHeapFreeListAllocator::~CpuHeapFreeListAllocator()
{
	CpuHeapFreeListAllocator::Release();
}

// Sets the base members to their empty values and sets the allocator type to FREE_LIST. Frees nothing.
b8 CpuHeapFreeListAllocator::Clear()
{
	CpuHeapAllocator::Clear();

	m_allocatorType = AllocatorType::FREE_LIST;

	return true;
}

// Releases the heap buffer, then clears the allocator
// Live objects stay in memory. Their destructors do not run.
b8 CpuHeapFreeListAllocator::Release()
{
	// Release the heap buffer before CpuHeap frees the memory
	m_freeListResource.Release();

	CpuHeapAllocator::Release();

	CpuHeapFreeListAllocator::Clear();

	return true;
}

// Frees all allocations at the same time: the full heap becomes one free block again.
// After this, all allocations are invalid and their destructors do not run.
// Fails and changes nothing if the heap has live subheaps.
b8 CpuHeapFreeListAllocator::Reset()
{
	if (!CheckInitialized(__FUNCTION__) || !CheckNoSubheaps(__FUNCTION__))
	{
		return false;
	}

	return m_freeListResource.Reset();
}

// Returns the free list resource with its lock. Many threads can use it at the same time.
std::pmr::memory_resource* CpuHeapFreeListAllocator::GetMemoryResource()
{
	return &m_lockedResource;
}

// Connects the allocator to the heap: makes the free list over the full heap. Only CpuHeap calls this function.
// If it fails, it sets the heap pointer to nullptr again.
b8 CpuHeapFreeListAllocator::Initialize(CpuHeap* pCpuHeap)
{
	if (!BeginInitialize(pCpuHeap))
	{
		return false;
	}

	if (!m_freeListResource.Initialize(pCpuHeap->GetBasePointer(), static_cast<size_t>(pCpuHeap->GetCapacity()), GetNoGrowthMemoryResource()))
	{
		m_pCpuHeap = nullptr;

		DebugLogError(
			"{}: FreeListMemoryResource initialization failed",
			__FUNCTION__
		);

		return false;
	}

	m_isInitialized = true;

	return true;
}
