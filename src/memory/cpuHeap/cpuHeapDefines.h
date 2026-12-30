#pragma once

// Heap name
constexpr size_t cpuHeapNameSizeInBytes = 32;	// with the end character
constexpr const char* pDefaultCpuHeapName = "Unnamed heap";

// Subheaps
constexpr u64 defaultSubheapAlignmentInBytes = 64;	// one cache line
