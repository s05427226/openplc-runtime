#include <plc_wait_tmr.h>
#include <plc/pal/pal.h>

/*
 * System tick. The value is now provided by the Platform Abstraction Layer
 * (QueryPerformanceCounter on Windows, CLOCK_MONOTONIC on Linux, the RT-Thread
 * tick or SysTick on embedded targets), so this file no longer contains any
 * platform specific code.
 */

unsigned long long get_system_milliseconds()
{
    return (unsigned long long)pal_time_ms();
}
