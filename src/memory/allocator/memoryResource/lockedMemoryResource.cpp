#include "memoryResourceIncludes.h"

LockedMemoryResource::LockedMemoryResource(std::pmr::memory_resource* pResource)
	: m_pResource(pResource)
{
}

// If the heap is full, the resource aborts while the lock is held. No other thread continues after that.
void* LockedMemoryResource::do_allocate(size_t sizeInBytes, size_t alignmentInBytes)
{
	m_lock.Lock();
	void* pData = m_pResource->allocate(sizeInBytes, alignmentInBytes);
	m_lock.Unlock();

	return pData;
}

void LockedMemoryResource::do_deallocate(void* pData, size_t sizeInBytes, size_t alignmentInBytes)
{
	m_lock.Lock();
	m_pResource->deallocate(pData, sizeInBytes, alignmentInBytes);
	m_lock.Unlock();
}

// Equal only to itself. Containers on different heaps do not share memory.
bool LockedMemoryResource::do_is_equal(const std::pmr::memory_resource& other) const noexcept
{
	return this == &other;
}
