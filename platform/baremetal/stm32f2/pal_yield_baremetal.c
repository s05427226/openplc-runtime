#include <plc/pal/pal_yield.h>

/*
 * Bare metal backend: there is no scheduler to yield to, so this is a no-op.
 * Polling loops on a bare metal target are driven by interrupts instead.
 */

void pal_yield(void)
{
}
