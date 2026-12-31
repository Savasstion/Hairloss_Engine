#pragma once

#include "../jobSystemIncludes.h"

#include "fiberDefines.h"
#include "fiberTypes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64FiberImpl.h"
#endif	// OS_WINDOWS && HW_64BITS

#include "fiber.h"
