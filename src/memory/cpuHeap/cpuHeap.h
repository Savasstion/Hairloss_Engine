#pragma once

// Memory block that owns its one allocator
// Root heap: AllocateHeap() gets its memory from the OS.
// Subheap: CreateSubheap() of a parent heap makes it. Its object and its memory are in the parent.
// m_pCpuHeapImpl, m_pAllocator: owned, CRT allocated
// m_pParentHeap: not owned. nullptr for a root heap. It must stay alive longer than the subheap.
// m_alignment: only a subheap uses it, to give its memory back
// m_subheapCount: while it is not 0, Release() and the Reset() of the allocator fail
// m_name: a name that is too long loses its end
// GetName(): "" before AllocateHeap and after Release()
// GetAllocator(): nullptr until AllocateHeap succeeds, and after Release()
// Release(): deletes the allocator, then frees the memory. After this, pointers into the heap are dangling pointers.
// To release a subheap, call DeleteSubheap() of its parent. Release() does not free the CpuHeap object.
// Many threads can create and delete subheaps of one heap at the same time.
class CpuHeap
{
public:
	CpuHeapImpl* m_pCpuHeapImpl;
	CpuHeapAllocator* m_pAllocator;
	CpuHeap* m_pParentHeap;
	std::byte* m_pBase;
	u64 m_capacity;
	u64 m_alignment;
	std::atomic<u32> m_subheapCount;	// live subheaps
	c8 m_name[cpuHeapNameSizeInBytes];	// name in the logs

	CpuHeap();
	~CpuHeap();
	CpuHeap(const CpuHeap&) = delete;
	CpuHeap& operator=(const CpuHeap&) = delete;
	b8 Clear();
	b8 Release();

	b8 AllocateHeap(const CpuHeapCreationDesc& desc);
	CpuHeap* CreateSubheap(const CpuHeapCreationDesc& desc);
	b8 DeleteSubheap(CpuHeap*& pSubheap);
	std::byte* GetBasePointer() const;
	u64 GetCapacity() const;
	b8 IsAllocated() const;
	CpuHeapAllocator* GetAllocator() const;
	const char* GetName() const;
	CpuHeap* GetParentHeap() const;
	u32 GetSubheapCount() const;
private:
	b8 ReleaseMemory();
	b8 CreateAllocator(const AllocatorType allocatorType);
	void SetName(const char* pName);
};
