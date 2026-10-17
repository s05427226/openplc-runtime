#include <plc/pal/pal_yield.h>

#include <rtthread.h>

/*
 * RT-Thread backend.
 */

void pal_yield(void)
{
    rt_thread_yield();
}
