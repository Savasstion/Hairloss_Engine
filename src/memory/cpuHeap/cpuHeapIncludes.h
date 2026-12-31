#pragma once

#include "../memoryIncludes.h"

#include "cpuHeapDefines.h"
#include "cpuHeapTypes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64CpuHeapImpl.h"
#endif	// OS_WINDOWS && HW_64BITS

#include "cpuHeap.h"
