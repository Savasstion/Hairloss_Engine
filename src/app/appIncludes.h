#pragma once

#include "../platformConfig/platformConfigIncludes.h"
#include "../window/windowIncludes.h"
#include "../jobSystem/jobSystemIncludes.h"

#include "appDefines.h"
#include "appTypes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64App.h"
#endif	// OS_WINDOWS && HW_64BITS

#include "app.h"
