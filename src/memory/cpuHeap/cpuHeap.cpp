#include "cpuHeapIncludes.h"

// Creates the platform impl with CRT new, because the heap cannot allocate itself.
// It allocates no memory. To allocate memory, call AllocateHeap().
CpuHeap::CpuHeap()
{
	Clear();

	m_pCpuHeapImpl = new CpuHeapImpl();
}

CpuHeap::~CpuHeap()
{
	Release();
}

b8 CpuHeap::Clear()
{
	m_pCpuHeapImpl	= nullptr;
	m_pAllocator	= nullptr;
	m_name[0]		= '\0';

	return true;
}

// Deletes the allocator, frees the memory, then deletes the impl
// The destructors of objects in the heap do not run. Before you call it, use DeleteObject on objects that own resources outside the heap.
// After this, you cannot allocate the heap again. Pointers into the heap and to its allocator become dangling pointers.
b8 CpuHeap::Release()
{
	b8 isReleased = true;

	// Allocator first, so that it releases its buffer before the impl frees the memory
	if (m_pAllocator)
	{
		delete m_pAllocator;

		DebugLog(
			"{}: Heap \"{}\" deleted its allocator",
			__FUNCTION__,
			GetName()
		);
	}

	if (m_pCpuHeapImpl)
	{
		const b8 isAllocated		= IsAllocated();
		const u64 capacityInBytes	= GetCapacity();

		isReleased = m_pCpuHeapImpl->Release();
		if (isAllocated && isReleased)
		{
			DebugLog(
				"{}: Heap \"{}\" released {} bytes",
				__FUNCTION__,
				GetName(),
				capacityInBytes
			);
		}
		else if (!isReleased)
		{
			DebugLogError(
				"{}: Heap \"{}\" did not release its memory",
				__FUNCTION__,
				GetName()
			);
		}

		delete m_pCpuHeapImpl;
	}

	Clear();

	return isReleased;
}

// Allocates the memory, then creates the allocator that desc.m_allocatorType selects.
// If it cannot create the allocator, it gives the memory back. Then you can call it again.
// Fails if the heap is already allocated or after Release().
b8 CpuHeap::AllocateHeap(const CpuHeapCreationDesc& desc)
{
	if (!m_pCpuHeapImpl)
	{
		DebugLogError(
			"{}: Heap was released",
			__FUNCTION__
		);

		return false;
	}

	// A heap that is already allocated keeps its name
	if (!IsAllocated())
	{
		SetName(desc.m_pName);
	}

	if (!m_pCpuHeapImpl->AllocateHeap(desc))
	{
		DebugLogError(
			"{}: Heap \"{}\": allocation of {} bytes failed",
			__FUNCTION__,
			GetName(),
			desc.m_capacityInBytes
		);

		return false;
	}

	DebugLog(
		"{}: Heap \"{}\" allocated {} bytes",
		__FUNCTION__,
		GetName(),
		GetCapacity()
	);

	if (!CreateAllocator(desc.m_allocatorType))
	{
		m_pCpuHeapImpl->Release();

		DebugLogError(
			"{}: Heap \"{}\": allocator creation failed, heap memory released",
			__FUNCTION__,
			GetName()
		);

		return false;
	}

	return true;
}

std::byte* CpuHeap::GetBasePointer() const
{
	return m_pCpuHeapImpl ? m_pCpuHeapImpl->GetBasePointer() : nullptr;
}

u64 CpuHeap::GetCapacity() const
{
	return m_pCpuHeapImpl ? m_pCpuHeapImpl->GetCapacity() : 0;
}

b8 CpuHeap::IsAllocated() const
{
	return m_pCpuHeapImpl ? m_pCpuHeapImpl->IsAllocated() : false;
}

CpuHeapAllocator* CpuHeap::GetAllocator() const
{
	return m_pAllocator;
}

const char* CpuHeap::GetName() const
{
	return m_name;
}

// Creates (CRT new) and initializes the allocator for allocatorType over the memory of this heap.
// If it fails, it keeps nothing, and AllocateHeap gives the memory back.
b8 CpuHeap::CreateAllocator(const AllocatorType allocatorType)
{
	CpuHeapAllocator* pAllocator	= nullptr;
	const char* pAllocatorName		= nullptr;

	switch (allocatorType)
	{
	case AllocatorType::MONOTONIC:
		pAllocator		= new CpuHeapBumpAllocator();
		pAllocatorName	= "CpuHeapBumpAllocator";
		break;
	case AllocatorType::FREE_LIST:
		pAllocator		= new CpuHeapFreeListAllocator();
		pAllocatorName	= "CpuHeapFreeListAllocator";
		break;
	default:
		DebugLogError(
			"{}: Unsupported AllocatorType",
			__FUNCTION__
		);

		return false;
	}

	if (!pAllocator->Initialize(this))
	{
		delete pAllocator;

		DebugLogError(
			"{}: {} initialization failed",
			__FUNCTION__,
			pAllocatorName
		);

		return false;
	}

	m_pAllocator = pAllocator;

	DebugLog(
		"{}: Heap \"{}\" created {}",
		__FUNCTION__,
		GetName(),
		pAllocatorName
	);

	return true;
}

// Copies the name, so that the caller does not need to keep it. nullptr selects pDefaultCpuHeapName.
void CpuHeap::SetName(const char* pName)
{
	const std::string_view name	= pName ? pName : pDefaultCpuHeapName;
	const size_t length			= name.copy(m_name, cpuHeapNameSizeInBytes - 1);
	m_name[length]				= '\0';
}
