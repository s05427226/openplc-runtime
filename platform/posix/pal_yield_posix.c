#include <plc/pal/pal_yield.h>

#include <sched.h>

/*
 * posix backend (linux).
 */

void pal_yield(void)
{
    sched_yield();
}
