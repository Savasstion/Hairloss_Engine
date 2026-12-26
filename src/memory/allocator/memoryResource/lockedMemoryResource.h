#pragma once

// Puts a lock around a pmr resource, so that many threads can allocate and free at the same time.
// m_pResource: not owned. Use it only through this class while other threads can allocate.
// m_lock: held for one allocate or one free. Constructors and destructors of objects run outside it.
// Example use: LockedMemoryResource lockedResource(&monotonicResource);
class LockedMemoryResource final : public std::pmr::memory_resource
{
public:
	std::pmr::memory_resource* m_pResource;
	AdaptiveLock m_lock;

	LockedMemoryResource(std::pmr::memory_resource* pResource);
	LockedMemoryResource(const LockedMemoryResource&) = delete;
	LockedMemoryResource& operator=(const LockedMemoryResource&) = delete;
private:
	void* do_allocate(size_t sizeInBytes, size_t alignmentInBytes) override;
	void do_deallocate(void* pData, size_t sizeInBytes, size_t alignmentInBytes) override;
	bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;
};
