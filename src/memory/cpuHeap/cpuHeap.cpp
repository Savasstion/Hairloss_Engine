#include "cpuHeapIncludes.h"

// Makes an empty heap. It creates the platform impl with CRT new, because the heap cannot allocate itself.
// It allocates no memory. To allocate memory, call AllocateHeap(). To make a subheap, call CreateSubheap() on the parent.
CpuHeap::CpuHeap()
{
	Clear();

	m_pCpuHeapImpl = new CpuHeapImpl();
}

// Releases the heap through Release()
CpuHeap::~CpuHeap()
{
	Release();
}

// Sets all members to their empty values. Frees nothing.
b8 CpuHeap::Clear()
{
	m_pCpuHeapImpl	= nullptr;
	m_pAllocator	= nullptr;
	m_pParentHeap	= nullptr;
	m_pBase			= nullptr;
	m_capacity		= 0;
	m_alignment		= 0;
	m_subheapCount.store(0, std::memory_order_relaxed);
	m_name[0]		= '\0';

	return true;
}

// Gives all memory of the heap back. It deletes the allocator, frees the memory, then deletes the impl.
// Fails and changes nothing if the heap has live subheaps. If the destructor calls it then, the memory leaks.
// The destructors of objects in the heap do not run. Before you call it, use DeleteObject on objects that own resources outside the heap.
// After this, you cannot allocate the heap again. Pointers into the heap and to its allocator become dangling pointers.
b8 CpuHeap::Release()
{
	const u32 subheapCount = GetSubheapCount();
	if (subheapCount != 0)
	{
		LogError(
			"{}: Heap \"{}\" has {} live subheaps, delete them first",
			__FUNCTION__,
			GetName(),
			subheapCount
		);

		return false;
	}

	// Allocator first, so that it releases its buffer before the heap frees the memory
	if (m_pAllocator)
	{
		delete m_pAllocator;
		m_pAllocator = nullptr;

		DebugLog(
			"{}: Heap \"{}\" deleted its allocator",
			__FUNCTION__,
			GetName()
		);
	}

	const b8 isAllocated		= IsAllocated();
	const u64 capacityInBytes	= GetCapacity();
	const CpuHeap* pParentHeap	= m_pParentHeap;

	const b8 isReleased = ReleaseMemory();
	if (!isReleased)
	{
		DebugLogError(
			"{}: Heap \"{}\" did not release its memory",
			__FUNCTION__,
			GetName()
		);
	}
	else if (isAllocated && pParentHeap)
	{
		DebugLog(
			"{}: Heap \"{}\" released {} bytes to heap \"{}\"",
			__FUNCTION__,
			GetName(),
			capacityInBytes,
			pParentHeap->GetName()
		);
	}
	else if (isAllocated)
	{
		DebugLog(
			"{}: Heap \"{}\" released {} bytes",
			__FUNCTION__,
			GetName(),
			capacityInBytes
		);
	}

	delete m_pCpuHeapImpl;

	Clear();

	return isReleased;
}

// Makes a root heap: allocates the memory from the OS, then creates the allocator that desc.m_allocatorType selects.
// If it cannot create the allocator, it gives the memory back. Then you can call it again.
// Fails if the heap is already allocated or after Release(). For a subheap, use CreateSubheap().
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

	if (IsAllocated())
	{
		DebugLogError(
			"{}: Heap \"{}\" is already allocated",
			__FUNCTION__,
			GetName()
		);

		return false;
	}

	SetName(desc.m_pName);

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

	m_pBase		= m_pCpuHeapImpl->GetBasePointer();
	m_capacity	= m_pCpuHeapImpl->GetCapacity();

	DebugLog(
		"{}: Heap \"{}\" allocated {} bytes",
		__FUNCTION__,
		GetName(),
		GetCapacity()
	);

	if (!CreateAllocator(desc.m_allocatorType))
	{
		ReleaseMemory();

		DebugLogError(
			"{}: Heap \"{}\": allocator creation failed, heap memory released",
			__FUNCTION__,
			GetName()
		);

		return false;
	}

	return true;
}

// Makes a heap that manages a part of the memory of this heap. The CpuHeap object is also in this heap.
// An alignment of 0 selects defaultSubheapAlignmentInBytes. Other values must be a power of two.
// Returns nullptr if this heap is not allocated, the desc is not valid or the allocator creation fails.
// If this heap does not have sufficient free memory, it logs and aborts, as for all allocations.
// To free the subheap, call DeleteSubheap() on this heap.
CpuHeap* CpuHeap::CreateSubheap(const CpuHeapCreationDesc& desc)
{
	if (!m_pAllocator)
	{
		DebugLogError(
			"{}: Parent heap is not allocated",
			__FUNCTION__
		);

		return nullptr;
	}

	if (desc.m_capacityInBytes == 0 || desc.m_capacityInBytes > GetCapacity())
	{
		DebugLogError(
			"{}: Capacity {} is not valid. Heap \"{}\" has {} bytes",
			__FUNCTION__,
			desc.m_capacityInBytes,
			GetName(),
			GetCapacity()
		);

		return nullptr;
	}

	const u64 alignmentInBytes = desc.m_alignmentInBytes == 0 ? defaultSubheapAlignmentInBytes : desc.m_alignmentInBytes;
	if (!IsPowerOfTwo(alignmentInBytes))
	{
		DebugLogError(
			"{}: Alignment {} must be a power of two",
			__FUNCTION__,
			alignmentInBytes
		);

		return nullptr;
	}

	CpuHeap* pSubheap = m_pAllocator->NewObject<CpuHeap>();
	if (!pSubheap)
	{
		return nullptr;
	}

	// Subheap memory
	void* pSubheapMemory = m_pAllocator->GetMemoryResource()->allocate(
		static_cast<size_t>(desc.m_capacityInBytes),
		static_cast<size_t>(alignmentInBytes)
	);

	pSubheap->m_pParentHeap	= this;
	pSubheap->m_pBase		= static_cast<std::byte*>(pSubheapMemory);
	pSubheap->m_capacity	= desc.m_capacityInBytes;
	pSubheap->m_alignment	= alignmentInBytes;
	pSubheap->SetName(desc.m_pName);
	m_subheapCount.fetch_add(1, std::memory_order_relaxed);

	DebugLog(
		"{}: Heap \"{}\" allocated {} bytes from heap \"{}\"",
		__FUNCTION__,
		pSubheap->GetName(),
		pSubheap->GetCapacity(),
		GetName()
	);

	if (!pSubheap->CreateAllocator(desc.m_allocatorType))
	{
		DebugLogError(
			"{}: Heap \"{}\": allocator creation failed",
			__FUNCTION__,
			pSubheap->GetName()
		);

		DeleteSubheap(pSubheap);

		return nullptr;
	}

	return pSubheap;
}

// Releases the subheap, frees its CpuHeap object and sets the pointer to nullptr.
// If the pointer is already nullptr, it logs a warning and returns true.
// Fails and changes nothing if this heap is not the parent, or if the subheap has live subheaps.
// The destructors of objects in the subheap do not run. The rules of Release() apply.
b8 CpuHeap::DeleteSubheap(CpuHeap*& pSubheap)
{
	if (!pSubheap)
	{
		DebugLogWarning(
			"{}: Heap \"{}\": the subheap pointer is nullptr, nothing to delete",
			__FUNCTION__,
			GetName()
		);

		return true;
	}

	if (pSubheap->m_pParentHeap != this)
	{
		LogError(
			"{}: Heap \"{}\" is not a subheap of heap \"{}\"",
			__FUNCTION__,
			pSubheap->GetName(),
			GetName()
		);

		return false;
	}

	if (!pSubheap->Release())
	{
		return false;
	}

	return m_pAllocator->DeleteObject(pSubheap);
}

// Returns the address of the first byte of the heap. Returns nullptr if the heap is not allocated.
std::byte* CpuHeap::GetBasePointer() const
{
	return m_pBase;
}

// Returns the full size of the heap in bytes, not the free size
u64 CpuHeap::GetCapacity() const
{
	return m_capacity;
}

// Tells if the heap has memory
b8 CpuHeap::IsAllocated() const
{
	return m_pBase != nullptr;
}

// Returns the allocator of the heap. Use it to create and delete all objects in the heap.
CpuHeapAllocator* CpuHeap::GetAllocator() const
{
	return m_pAllocator;
}

// Returns the name that identifies the heap in the logs
const char* CpuHeap::GetName() const
{
	return m_name;
}

// Returns the heap that this subheap is in. Returns nullptr for a root heap.
CpuHeap* CpuHeap::GetParentHeap() const
{
	return m_pParentHeap;
}

// Returns the number of live subheaps. Only direct subheaps count, not the subheaps of a subheap.
u32 CpuHeap::GetSubheapCount() const
{
	return m_subheapCount.load(std::memory_order_acquire);
}

// Gives the memory back to the parent heap or to the OS. It keeps the impl, so that AllocateHeap() can run again.
// Returns false if the OS does not free the memory.
b8 CpuHeap::ReleaseMemory()
{
	b8 isReleased = true;

	if (m_pParentHeap)
	{
		m_pParentHeap->GetAllocator()->GetMemoryResource()->deallocate(
			m_pBase,
			static_cast<size_t>(m_capacity),
			static_cast<size_t>(m_alignment)
		);
		m_pParentHeap->m_subheapCount.fetch_sub(1, std::memory_order_release);
	}
	else if (m_pCpuHeapImpl)
	{
		isReleased = m_pCpuHeapImpl->Release();
	}

	m_pParentHeap	= nullptr;
	m_pBase			= nullptr;
	m_capacity		= 0;
	m_alignment		= 0;

	return isReleased;
}

// Creates (CRT new) and initializes the allocator for allocatorType over the memory of this heap.
// If it fails, it keeps nothing, and the caller gives the memory back.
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

// Sets the name that identifies the heap in the logs.
// It copies the name, so that the caller does not need to keep it. nullptr selects pDefaultCpuHeapName.
void CpuHeap::SetName(const char* pName)
{
	const std::string_view name	= pName ? pName : pDefaultCpuHeapName;
	const size_t length			= name.copy(m_name, cpuHeapNameSizeInBytes - 1);
	m_name[length]				= '\0';
}
