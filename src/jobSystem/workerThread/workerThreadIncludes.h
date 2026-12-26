#pragma once

#include "../jobSystemIncludes.h"

#include "workerThreadDefines.h"
#include "workerThreadTypes.h"

#if defined(OS_WINDOWS) && defined(HW_X64)
	#include "platform/win64/win64WorkerThreadImpl.h"
#endif

#include "workerThread.h"
