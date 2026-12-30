#include "allocatorIncludes.h"

// Makes an allocator with no buffer. An allocation before Initialize aborts and does not use the CRT heap.
CpuHeapBumpAllocator::CpuHeapBumpAllocator()
	: m_monotonicResource(GetNoGrowthMemoryResource()), m_lockedResource(&m_monotonicResource)
{
	CpuHeapBumpAllocator::Clear();
}

// Releases the allocator through Release()
CpuHeapBumpAllocator::~CpuHeapBumpAllocator()
{
	CpuHeapBumpAllocator::Release();
}

// Sets the base members to their empty values and sets the allocator type to MONOTONIC. Frees nothing.
b8 CpuHeapBumpAllocator::Clear()
{
	CpuHeapAllocator::Clear();

	m_allocatorType = AllocatorType::MONOTONIC;

	return true;
}

// Releases the heap buffer, then clears the allocator
// Live objects stay in memory. Their destructors do not run.
b8 CpuHeapBumpAllocator::Release()
{
	// Release the heap buffer before CpuHeap frees the memory
	RebuildResource(nullptr, 0);

	CpuHeapAllocator::Release();

	CpuHeapBumpAllocator::Clear();

	return true;
}

// Frees all allocations at the same time: the next allocation starts at the start of the heap again.
// After this, all allocations are invalid and their destructors do not run. Use it for per-frame data.
// Fails and changes nothing if the heap has live subheaps.
b8 CpuHeapBumpAllocator::Reset()
{
	if (!CheckInitialized(__FUNCTION__) || !CheckNoSubheaps(__FUNCTION__))
	{
		return false;
	}

	// release() can keep its position in the initial buffer. To move back to the start, make the resource again.
	RebuildResource(m_pCpuHeap->GetBasePointer(), static_cast<size_t>(m_pCpuHeap->GetCapacity()));

	return true;
}

// Returns the monotonic resource with its lock. Many threads can use it at the same time.
std::pmr::memory_resource* CpuHeapBumpAllocator::GetMemoryResource()
{
	return &m_lockedResource;
}

// Connects the allocator to the heap: makes the monotonic resource over the full heap. Only CpuHeap calls this function.
b8 CpuHeapBumpAllocator::Initialize(CpuHeap* pCpuHeap)
{
	if (!BeginInitialize(pCpuHeap))
	{
		return false;
	}

	RebuildResource(pCpuHeap->GetBasePointer(), static_cast<size_t>(pCpuHeap->GetCapacity()));
	m_isInitialized = true;

	return true;
}

// Makes the monotonic resource again over pBuffer, with no allocations. nullptr = no buffer.
// The resource gets its buffer only at construction. For this reason, the function destroys it and constructs it in place.
void CpuHeapBumpAllocator::RebuildResource(std::byte* pBuffer, const size_t sizeInBytes)
{
	std::destroy_at(&m_monotonicResource);

	if (pBuffer)
	{
		std::construct_at(&m_monotonicResource, pBuffer, sizeInBytes, GetNoGrowthMemoryResource());
	}
	else
	{
		std::construct_at(&m_monotonicResource, GetNoGrowthMemoryResource());
	}
}
