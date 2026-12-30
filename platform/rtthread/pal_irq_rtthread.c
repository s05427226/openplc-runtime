#include <plc/pal/pal_irq.h>

/*
 * RT-Thread backend: the runtime is a thread, so interrupt level locking is
 * expressed with rt_hw_interrupt_disable()/enable().
 */

#include <rtthread.h>

pal_irq_state_t pal_irq_critical_enter(void)
{
    return (pal_irq_state_t)rt_hw_interrupt_disable();
}

void pal_irq_critical_exit(pal_irq_state_t saved)
{
    rt_hw_interrupt_enable((rt_base_t)saved);
}
