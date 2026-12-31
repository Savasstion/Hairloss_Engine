#pragma once

#include "../jobSystemIncludes.h"

#include "workerThreadDefines.h"
#include "workerThreadTypes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64WorkerThreadImpl.h"
#endif	// OS_WINDOWS && HW_64BITS

#include "workerThread.h"
