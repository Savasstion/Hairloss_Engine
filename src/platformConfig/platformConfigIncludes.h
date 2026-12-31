#pragma once

#include "platformConfigDefines.h"
#include "platformConfigTypes.h"

#include <memory>
#include <new>
#include <print>
#include <format>
#include <string_view>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <concepts>
#include <type_traits>
#include <vector>
#include <algorithm>
#include <memory_resource>
#include <atomic>
#include <thread>
#include <chrono>

#if defined(HW_X64) || defined(HW_X86)
	#include <immintrin.h>
#endif	// HW_X64 || HW_X86

#include "platformConfigUtils.h"

#include "../logging/loggingIncludes.h"
#include "../memory/memoryIncludes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)	// Win64
	#include "platform/win64/win64PlatformIncludes.h"
#elif defined(OS_LINUX) && defined(HW_64BITS)
	#include "platform/linux64/linux64PlatformIncludes.h"
#endif	// OS_WINDOWS || OS_LINUX
