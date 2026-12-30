#include "allocatorIncludes.h"

// Makes an allocator with no heap. It cannot allocate until Initialize().
CpuHeapAllocator::CpuHeapAllocator()
{
	CpuHeapAllocator::Clear();
}

// Releases the base state. The destructor of the subclass releases the resource before.
CpuHeapAllocator::~CpuHeapAllocator()
{
	CpuHeapAllocator::Release();
}

// Sets all base members to their empty values. Frees nothing.
b8 CpuHeapAllocator::Clear()
{
	m_pCpuHeap		= nullptr;
	m_allocatorType	= AllocatorType::UNDEFINED;
	m_isInitialized	= false;

	return true;
}

// Disconnects the allocator from its heap. Subclasses override this function to release their resource first.
b8 CpuHeapAllocator::Release()
{
	CpuHeapAllocator::Clear();

	return true;
}

// Returns a pmr allocator over the resource of the subclass. Use it in allocator-aware code.
std::pmr::polymorphic_allocator<std::byte> CpuHeapAllocator::GetPolymorphicAllocator()
{
	return std::pmr::polymorphic_allocator<std::byte>(GetMemoryResource());
}

// Validates the heap and keeps it. Each subclass Initialize() calls it first, then makes its resource.
// Fails if the allocator is already initialized or the heap is not allocated.
b8 CpuHeapAllocator::BeginInitialize(CpuHeap* pCpuHeap)
{
	if (m_isInitialized)
	{
		DebugLogWarning(
			"{}: CpuHeapAllocator is already initialized, skipping",
			__FUNCTION__
		);

		return false;
	}

	if (!pCpuHeap || !pCpuHeap->IsAllocated())
	{
		DebugLogError(
			"{}: Needs an allocated CpuHeap",
			__FUNCTION__
		);

		return false;
	}

	m_pCpuHeap = pCpuHeap;

	return true;
}

// Tells if the allocator has a heap that it can use. Functions that allocate, free or reset call it first.
// If not, it logs an error with the name of the caller.
// It is in the .cpp file because of the include order: templates in the header cannot log.
b8 CpuHeapAllocator::CheckInitialized(const char* pCallerName) const
{
	if (!m_isInitialized)
	{
		DebugLogError(
			"{}: CpuHeapAllocator is not initialized",
			pCallerName
		);

		return false;
	}

	return true;
}

// Tells if an array count is 1 to maxCount. This stops empty arrays and an overflow of the size in bytes.
// If not, it logs an error with the name of the caller.
// NewArray and DeleteArray call it, because templates in the header cannot log.
b8 CpuHeapAllocator::CheckArrayCount(const char* pCallerName, const size_t count, const size_t maxCount) const
{
	if (count == 0 || count > maxCount)
	{
		DebugLogError(
			"{}: Array count {} is not valid. Use 1 to {}",
			pCallerName,
			count,
			maxCount
		);

		return false;
	}

	return true;
}

// Tells if the heap has no live subheaps, so that a reset is safe. A reset gives the memory of live subheaps to other objects.
// If not, it logs an error with the name of the caller. Each subclass Reset() calls it first.
// The allocator must be initialized.
b8 CpuHeapAllocator::CheckNoSubheaps(const char* pCallerName) const
{
	const u32 subheapCount = m_pCpuHeap->GetSubheapCount();
	if (subheapCount != 0)
	{
		LogError(
			"{}: Heap \"{}\" has {} live subheaps, delete them first",
			pCallerName,
			m_pCpuHeap->GetName(),
			subheapCount
		);

		return false;
	}

	return true;
}

// Tells the user that a delete got a nullptr, which is usually a mistake. It logs a warning with the name of the caller.
// DeleteObject and DeleteArray call it, because templates in the header cannot log.
void CpuHeapAllocator::LogNothingToDelete(const char* pCallerName) const
{
	DebugLogWarning(
		"{}: The pointer is nullptr, nothing to delete",
		pCallerName
	);
}
