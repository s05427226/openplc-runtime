#include <plc/pal/pal_yield.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/*
 * win32 backend.
 */

void pal_yield(void)
{
    SwitchToThread();
}
