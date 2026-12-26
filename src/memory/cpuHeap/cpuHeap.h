#pragma once

// Memory block that owns its one allocator
// m_pCpuHeapImpl, m_pAllocator: owned, CRT allocated
// m_name: a name that is too long loses its end
// GetName(): "" before AllocateHeap and after Release()
// GetAllocator(): nullptr until AllocateHeap succeeds, and after Release()
// Release(): deletes the allocator, then frees the memory. After this, pointers into the heap are dangling pointers.
class CpuHeap
{
public:
	CpuHeapImpl* m_pCpuHeapImpl;
	CpuHeapAllocator* m_pAllocator;
	c8 m_name[cpuHeapNameSizeInBytes];	// name in the logs

	CpuHeap();
	~CpuHeap();
	CpuHeap(const CpuHeap&) = delete;
	CpuHeap& operator=(const CpuHeap&) = delete;
	b8 Clear();
	b8 Release();

	b8 AllocateHeap(const CpuHeapCreationDesc& desc);
	std::byte* GetBasePointer() const;
	u64 GetCapacity() const;
	b8 IsAllocated() const;
	CpuHeapAllocator* GetAllocator() const;
	const char* GetName() const;
private:
	b8 CreateAllocator(const AllocatorType allocatorType);
	void SetName(const char* pName);
};
