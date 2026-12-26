#include "testIncludes.h"

TEST_CASE("CpuHeap Allocation", "[memory]")
{
	CpuHeap cpuHeap;
	CpuHeapCreationDesc cpuHeapDesc
	{
		MB(1),
		0
	};

	REQUIRE(cpuHeap.AllocateHeap(cpuHeapDesc));
	REQUIRE(cpuHeap.IsAllocated());
	REQUIRE(cpuHeap.GetBasePointer() != nullptr);
	REQUIRE(cpuHeap.GetCapacity() == MB(1));

	// You can write to all of the memory
	cpuHeap.GetBasePointer()[0]				= std::byte{ 0xAB };
	cpuHeap.GetBasePointer()[MB(1) - 1]		= std::byte{ 0xCD };
	REQUIRE(cpuHeap.GetBasePointer()[0] == std::byte{ 0xAB });
	REQUIRE(cpuHeap.GetBasePointer()[MB(1) - 1] == std::byte{ 0xCD });
}

TEST_CASE("CpuHeap Rejects Invalid Desc", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{}));					// zero capacity
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(4), 3 }));		// not a power of two
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(4), MB(1) }));	// above granularity
	REQUIRE_FALSE(cpuHeap.IsAllocated());
}

TEST_CASE("CpuHeap Refuses Reallocation And Releases", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 16 }));
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 16 }));
	REQUIRE(cpuHeap.Release());
}

TEST_CASE("CpuHeap Creates Its Allocator", "[memory]")
{
	CpuHeap cpuHeap;
	REQUIRE(cpuHeap.GetAllocator() == nullptr);

	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC }));
	REQUIRE(cpuHeap.GetAllocator() != nullptr);
	REQUIRE(cpuHeap.GetAllocator()->m_allocatorType == AllocatorType::MONOTONIC);
	REQUIRE(cpuHeap.GetAllocator()->m_pCpuHeap == &cpuHeap);

	REQUIRE(cpuHeap.Release());
	REQUIRE(cpuHeap.GetAllocator() == nullptr);
}

TEST_CASE("CpuHeap Rejects An Undefined Allocator", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::UNDEFINED }));
	REQUIRE_FALSE(cpuHeap.IsAllocated());
	REQUIRE(cpuHeap.GetAllocator() == nullptr);

	// The memory was given back, and a valid desc still works
	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0 }));
	REQUIRE(cpuHeap.GetAllocator() != nullptr);
}

TEST_CASE("CpuHeap Creates A Free List Allocator", "[memory]")
{
	CpuHeap cpuHeap;

	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::FREE_LIST }));
	REQUIRE(cpuHeap.GetAllocator() != nullptr);
	REQUIRE(cpuHeap.GetAllocator()->m_allocatorType == AllocatorType::FREE_LIST);
}

TEST_CASE("CpuHeap Keeps Its Name Until Release", "[memory]")
{
	CpuHeap cpuHeap;
	REQUIRE(std::string_view(cpuHeap.GetName()).empty());

	// The heap copies the name
	c8 name[] = "Level heap";
	REQUIRE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC, name }));
	name[0] = 'X';

	// A second call fails and does not change the name
	REQUIRE_FALSE(cpuHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC, "Other heap" }));

	REQUIRE(std::string_view(cpuHeap.GetName()) == "Level heap");

	REQUIRE(cpuHeap.Release());
	REQUIRE(std::string_view(cpuHeap.GetName()).empty());
}

TEST_CASE("CpuHeap Uses A Default Name And Cuts Long Names", "[memory]")
{
	CpuHeap unnamedHeap;
	REQUIRE(unnamedHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64) }));
	REQUIRE(std::string_view(unnamedHeap.GetName()) == pDefaultCpuHeapName);

	const std::string_view longName = "A heap name that has many more characters than the buffer";
	CpuHeap longNameHeap;
	REQUIRE(longNameHeap.AllocateHeap(CpuHeapCreationDesc{ KB(64), 0, AllocatorType::MONOTONIC, longName.data() }));
	REQUIRE(std::string_view(longNameHeap.GetName()) == longName.substr(0, cpuHeapNameSizeInBytes - 1));
}
