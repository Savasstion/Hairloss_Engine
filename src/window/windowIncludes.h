#pragma once

#include "../platformConfig/platformConfigIncludes.h"
#include "windowDefines.h"
#include "windowTypes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64WindowImpl.h"
#endif	// OS_WINDOWS && HW_64BITS

#include "window.h"