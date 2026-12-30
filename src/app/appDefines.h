#pragma once

// App heap
constexpr u64 defaultAppHeapCapacityInBytes = GB(1);
constexpr const char* pDefaultAppHeapName = "App heap";

// Subheaps of the app heap
constexpr const char* pDefaultJobSystemHeapName = "Job system heap";
constexpr const char* pDefaultWindowHeapName = "Window heap";
