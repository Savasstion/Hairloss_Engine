#include "allocatorIncludes.h"

CpuHeapAllocator::CpuHeapAllocator()
{
	CpuHeapAllocator::Clear();
}

CpuHeapAllocator::~CpuHeapAllocator()
{
	CpuHeapAllocator::Release();
}

b8 CpuHeapAllocator::Clear()
{
	m_pCpuHeap		= nullptr;
	m_allocatorType	= AllocatorType::UNDEFINED;
	m_isInitialized	= false;

	return true;
}

// Clears only the base state. Subclasses override this function to release their resource first.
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

// The first step of each subclass Initialize. Validates the heap and keeps it.
// Fails if the allocator is already initialized or the heap is not allocated. Then the subclass makes its resource.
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

// Logs with the name of the caller if the allocator is not initialized.
// This function is in the .cpp file because of the include order. It lets the NewObject and DeleteObject templates log.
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

// Checks that an array count is 1 to maxCount. NewArray and DeleteArray call it, because templates in the header cannot log.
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

// Checks that the heap has no live subheaps. A reset gives their memory to other objects, so each subclass Reset calls it first.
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
