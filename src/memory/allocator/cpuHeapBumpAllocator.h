#pragma once

// Linear allocator over a CpuHeap, freed only by Reset()
// Reset(): makes all allocations invalid. This also applies to pmr containers on GetMemoryResource().
// Many threads can allocate and free at the same time. Reset() and Release() need that no other thread uses the heap.
class CpuHeapBumpAllocator final : public CpuHeapAllocator
{
public:
	std::pmr::monotonic_buffer_resource m_monotonicResource;
	LockedMemoryResource m_lockedResource;	// lock around m_monotonicResource

	CpuHeapBumpAllocator();
	~CpuHeapBumpAllocator() override;
	b8 Clear();
	b8 Release() override;

	b8 Reset() override;
	std::pmr::memory_resource* GetMemoryResource() override;
private:
	b8 Initialize(CpuHeap* pCpuHeap) override;
	void RebuildResource(std::byte* pBuffer, const size_t sizeInBytes);
};
