#pragma once

// Bounded multi-producer, multi-consumer FIFO queue. A fixed-size ring buffer under an AdaptiveLock.
// m_pAllocator: not owned. It must stay alive longer than the queue.
// Initialize(): allocates all items. Call it before other threads use the queue. After it, nothing allocates.
// TryPush(): returns false only if the queue is full. TryPop(): returns false only if the queue is empty.
// The lock makes the results exact. If the OS stops a thread in a push or a pop, the other threads spin, then wait in the OS.
// IsEmpty(), GetCount(): a snapshot with no lock. It can be old. Use it only to skip a TryPop() that has no use.
// Do not wait or switch fibers in a push or a pop.
// Example use: MpmcQueue<u32> freeFibers; freeFibers.Initialize(pAllocator, 128); freeFibers.TryPush(7);
template<typename T>
class MpmcQueue
{
public:
	CpuHeapAllocator* m_pAllocator;
	T* m_pItems;
	u32 m_capacity;
	u32 m_popIndex;				// oldest item
	std::atomic<u32> m_count;	// written under m_lock
	AdaptiveLock m_lock;

	// Makes a queue with no items and no capacity. Call Initialize() before the first push.
	MpmcQueue()
	{
		Clear();
	}

	// Releases the queue through Release()
	~MpmcQueue()
	{
		Release();
	}

	MpmcQueue(const MpmcQueue&) = delete;
	MpmcQueue& operator=(const MpmcQueue&) = delete;

	// Sets all members to their empty values. Frees nothing.
	b8 Clear()
	{
		m_pAllocator	= nullptr;
		m_pItems		= nullptr;
		m_capacity		= 0;
		m_popIndex		= 0;
		m_count.store(0, std::memory_order_relaxed);
		m_lock.Clear();

		return true;
	}

	// Destroys all items and frees the ring buffer. Call it only when no other thread uses the queue.
	b8 Release()
	{
		b8 isReleased = true;
		if (m_pAllocator && m_pItems)
		{
			isReleased = m_pAllocator->DeleteArray(m_pItems, m_capacity);
			if (!isReleased)
			{
				DebugLogError(
					"{}: Item array deletion for {} items failed",
					__FUNCTION__,
					m_capacity
				);
			}
		}

		Clear();

		return isReleased;
	}

	// Allocates the ring buffer for capacity items. Fails if the queue is already initialized.
	b8 Initialize(CpuHeapAllocator* pAllocator, const u32 capacity)
	{
		if (m_pItems || !pAllocator || capacity == 0)
		{
			DebugLogError(
				"{}: Needs an allocator, a capacity above 0 and no earlier Initialize. Capacity: {}",
				__FUNCTION__,
				capacity
			);

			return false;
		}

		m_pItems = pAllocator->NewArray<T>(capacity);
		if (!m_pItems)
		{
			DebugLogError(
				"{}: Item array allocation for {} items failed",
				__FUNCTION__,
				capacity
			);

			return false;
		}

		m_pAllocator	= pAllocator;
		m_capacity		= capacity;

		return true;
	}

	// Adds a copy of value at the end of the queue. Returns false if the queue is full.
	b8 TryPush(const T& value)
	{
		m_lock.Lock();

		const u32 count = m_count.load(std::memory_order_relaxed);
		if (count == m_capacity)
		{
			m_lock.Unlock();

			return false;
		}

		m_pItems[(m_popIndex + count) % m_capacity] = value;
		m_count.store(count + 1, std::memory_order_relaxed);

		m_lock.Unlock();

		return true;
	}

	// Removes the oldest item and writes it to outValue. Returns false if the queue is empty.
	b8 TryPop(T& outValue)
	{
		m_lock.Lock();

		const u32 count = m_count.load(std::memory_order_relaxed);
		if (count == 0)
		{
			m_lock.Unlock();

			return false;
		}

		outValue	= m_pItems[m_popIndex];
		m_popIndex	= (m_popIndex + 1) % m_capacity;
		m_count.store(count - 1, std::memory_order_relaxed);

		m_lock.Unlock();

		return true;
	}

	// Tells if the queue has no items. A snapshot: a different thread can change the queue immediately after.
	b8 IsEmpty() const
	{
		return m_count.load(std::memory_order_relaxed) == 0;
	}

	// Returns the number of items in the queue. A snapshot, as for IsEmpty().
	u32 GetCount() const
	{
		return m_count.load(std::memory_order_relaxed);
	}

	// Returns the maximum number of items
	u32 GetCapacity() const
	{
		return m_capacity;
	}
};
