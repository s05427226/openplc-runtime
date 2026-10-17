#include <plc/pal/pal_irq.h>

/*
 * RT-Thread backend: the runtime is a thread, so interrupt level locking is
 * expressed with rt_hw_interrupt_disable()/enable().
 */

#include <rtthread.h>

void pal_irq_disable(void)
{
    rt_hw_interrupt_disable();
}

void pal_irq_enable(void)
{
    rt_hw_interrupt_enable();
}

static rt_base_t _level;

void pal_irq_critical_enter(void)
{
    _level = rt_hw_interrupt_disable();
}

void pal_irq_critical_exit(void)
{
    rt_hw_interrupt_enable(_level);
}
