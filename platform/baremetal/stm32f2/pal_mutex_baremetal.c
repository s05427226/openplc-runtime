#include <plc/pal/pal_mutex.h>

#include <plc/pal/pal_irq.h>

/*
 * Bare metal backend: a spinlock protected by disabling interrupts.
 * Correct for a single core system, which is what the runtime targets.
 */

int pal_mutex_init(pal_mutex_t *m)
{
    volatile int *lock = (volatile int *)m;

    if (m == NULL) {
        return PAL_FAIL;
    }
    *lock = 0;
    return PAL_OK;
}

void pal_mutex_destroy(pal_mutex_t *m)
{
    (void)m;
}

void pal_mutex_lock(pal_mutex_t *m)
{
    volatile int *lock = (volatile int *)m;

    if (m == NULL) {
        return;
    }
    pal_irq_disable();
    while (*lock != 0) {
        /* Spin: the holder will release it before it can be preempted. */
    }
    *lock = 1;
    pal_irq_enable();
}

void pal_mutex_unlock(pal_mutex_t *m)
{
    volatile int *lock = (volatile int *)m;

    if (m == NULL) {
        return;
    }
    pal_irq_disable();
    *lock = 0;
    pal_irq_enable();
}
