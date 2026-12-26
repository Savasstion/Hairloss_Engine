#pragma once

#include "../jobSystemIncludes.h"

#include "fiberDefines.h"
#include "fiberTypes.h"

#if defined(OS_WINDOWS) && defined(HW_X64)
	#include "platform/win64/win64FiberImpl.h"
#endif

#include "fiber.h"
