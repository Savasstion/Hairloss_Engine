#pragma once

#pragma region CPU_HINTS
// Tells the CPU that the caller is in a spin-wait loop
// Example use: while (isLocked.load()) { CpuPause(); }
inline void CpuPause()
{
#if defined(HW_X64) || defined(HW_X86)
	_mm_pause();
#else
	std::this_thread::yield();
#endif
}
#pragma endregion	// CPU_HINTS
