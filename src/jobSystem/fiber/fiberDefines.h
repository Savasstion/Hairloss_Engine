#pragma once

// Fiber stack
constexpr u64 minFiberStackSizeInBytes = KB(64);
constexpr u64 fiberStackGuardSizeInBytes = KB(16);	// end of the stack, not committed
