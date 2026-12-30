#include <plc/pal/pal_mutex.h>

#include <plc/pal/pal_irq.h>

/* Single core, foreground callers only. An ISR cannot wait for a lock
 * held by the code it interrupted. Keep masking local to each attempt. */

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
    for (;;) {
        pal_irq_state_t saved = pal_irq_critical_enter();
        bool acquired = *lock == 0;
        if (acquired)
            *lock = 1;
        pal_irq_critical_exit(saved);
        if (acquired)
            return;
    }
}

void pal_mutex_unlock(pal_mutex_t *m)
{
    volatile int *lock = (volatile int *)m;

    if (m == NULL) {
        return;
    }
    pal_irq_state_t saved = pal_irq_critical_enter();
    *lock = 0;
    pal_irq_critical_exit(saved);
}
