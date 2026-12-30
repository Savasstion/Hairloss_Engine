#include "loggingIncludes.h"

// Prints that a function is not implemented. Use it in a stub function.
// Output: "[DEV] <function> is not implemented"
void LogNotImplemented(const char* pFunctionName)
{
	std::println("[DEV] {} is not implemented", pFunctionName);
}
