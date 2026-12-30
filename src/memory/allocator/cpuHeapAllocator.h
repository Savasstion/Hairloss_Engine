#pragma once

// Abstract base class. Each subclass owns a concrete pmr resource over a CpuHeap.
// m_pCpuHeap: not owned
// m_allocatorType: set by the subclass
// Initialize(): connects the allocator to its heap. Only CpuHeap calls it, through the friend declaration.
// BeginInitialize(): does the part of Initialize() that is the same for all subclasses
// CheckInitialized(): tells if the allocator has a heap that it can use
// CheckArrayCount(): tells if an array count is above 0 and small enough that its size in bytes does not overflow
// CheckNoSubheaps(): tells if a reset is safe. A reset gives the memory of live subheaps to other objects.
// LogNothingToDelete(): tells the user that a delete got a nullptr
// Check functions: if the result is false, they log an error with the name of the caller
// DeleteObject(), DeleteArray(): a nullptr is not a failure. They log a warning and return true.
// Example use: Window* pWindow = pAllocator->NewObject<Window>(pAllocator);
class CpuHeapAllocator
{
	friend class CpuHeap;

public:
	CpuHeap* m_pCpuHeap;
	AllocatorType m_allocatorType;
	b8 m_isInitialized;

	CpuHeapAllocator();
	virtual ~CpuHeapAllocator();
	CpuHeapAllocator(const CpuHeapAllocator&) = delete;
	CpuHeapAllocator& operator=(const CpuHeapAllocator&) = delete;
	b8 Clear();
	virtual b8 Release();

	// Returns the pmr resource that allocates from the heap. Use it for std::pmr containers.
	virtual std::pmr::memory_resource* GetMemoryResource() = 0;
	std::pmr::polymorphic_allocator<std::byte> GetPolymorphicAllocator();

	// Frees all allocations at the same time. Fails if the heap has live subheaps.
	virtual b8 Reset() = 0;

	// Allocates and constructs a T. Returns nullptr if the allocator is not initialized.
	template<typename T, typename... Args>
	T* NewObject(Args&&... args)
	{
		if (!CheckInitialized(__FUNCTION__))
		{
			return nullptr;
		}

		return GetPolymorphicAllocator().template new_object<T>(std::forward<Args>(args)...);
	}

	// Destroys the object, frees its memory and sets the pointer to nullptr. Use the same type as in NewObject.
	template<typename T>
	b8 DeleteObject(T*& pObject)
	{
		// A base pointer frees the wrong address and size
		static_assert(!std::is_polymorphic_v<T> || std::is_final_v<T>, "DeleteObject needs the exact type, mark polymorphic classes final");

		if (!pObject)
		{
			LogNothingToDelete(__FUNCTION__);

			return true;
		}

		// The allocator is released, but the heap memory is still there: destroy the object, but do not free it
		if (!CheckInitialized(__FUNCTION__))
		{
			pObject->~T();
			pObject = nullptr;

			return false;
		}

		GetPolymorphicAllocator().delete_object(const_cast<std::remove_cv_t<T>*>(pObject));
		pObject = nullptr;

		return true;
	}

	// Allocates and value-constructs count objects of T. Returns nullptr if the allocator is not initialized or count is not valid.
	// Example use: u32* pIndices = pAllocator->NewArray<u32>(256);
	template<typename T>
	T* NewArray(const size_t count)
	{
		// The maximum count stops an overflow of count * sizeof(T)
		if (!CheckInitialized(__FUNCTION__) || !CheckArrayCount(__FUNCTION__, count, SIZE_MAX / sizeof(T)))
		{
			return nullptr;
		}

		std::pmr::polymorphic_allocator<T> polymorphicAllocator(GetMemoryResource());
		T* pArray = polymorphicAllocator.allocate(count);
		std::uninitialized_value_construct_n(pArray, count);

		return pArray;
	}

	// Destroys count objects, frees the array and sets the pointer to nullptr. Use the same count as in NewArray.
	// Example use: pAllocator->DeleteArray(pIndices, 256);
	template<typename T>
	b8 DeleteArray(T*& pArray, const size_t count)
	{
		// A base pointer finds the wrong elements and frees the wrong size
		static_assert(!std::is_polymorphic_v<T> || std::is_final_v<T>, "DeleteArray needs the exact type, mark polymorphic classes final");

		if (!pArray)
		{
			LogNothingToDelete(__FUNCTION__);

			return true;
		}

		// A count that is not valid frees the wrong size: keep the array
		if (!CheckArrayCount(__FUNCTION__, count, SIZE_MAX / sizeof(T)))
		{
			return false;
		}

		std::destroy_n(pArray, count);

		// The allocator is released, but the heap memory is still there: do not free
		if (!CheckInitialized(__FUNCTION__))
		{
			pArray = nullptr;

			return false;
		}

		using ElementType = std::remove_cv_t<T>;
		std::pmr::polymorphic_allocator<ElementType> polymorphicAllocator(GetMemoryResource());
		polymorphicAllocator.deallocate(const_cast<ElementType*>(pArray), count);
		pArray = nullptr;

		return true;
	}

protected:
	virtual b8 Initialize(CpuHeap* pCpuHeap) = 0;			// builds the resource over the heap
	b8 BeginInitialize(CpuHeap* pCpuHeap);
	b8 CheckInitialized(const char* pCallerName) const;
	b8 CheckArrayCount(const char* pCallerName, const size_t count, const size_t maxCount) const;
	b8 CheckNoSubheaps(const char* pCallerName) const;
	void LogNothingToDelete(const char* pCallerName) const;
};
