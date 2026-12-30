#include <plc/pal/pal_irq.h>

/* Hosted PALs use mutexes for inter-thread synchronization. */
pal_irq_state_t pal_irq_critical_enter(void)
{
    return 0;
}

void pal_irq_critical_exit(pal_irq_state_t saved)
{
    (void)saved;
}
