#pragma once

#include "../platformConfig/platformConfigIncludes.h"
#include "../sync/syncIncludes.h"
#include "../dataStruct/dataStructIncludes.h"

#include "jobSystemDefines.h"
#include "jobSystemTypes.h"

#include "jobCounter.h"
#include "jobMutex.h"
#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64JobSystemThreadLocalImpl.h"
#elif defined(OS_LINUX) && defined(HW_64BITS)
	#include "platform/linux64/linux64JobSystemThreadLocalImpl.h"
#endif	// OS_WINDOWS || OS_LINUX

#include "jobSystemThreadLocal.h"
#include "jobSystem.h"

#include "fiber/fiberIncludes.h"
#include "workerThread/workerThreadIncludes.h"
