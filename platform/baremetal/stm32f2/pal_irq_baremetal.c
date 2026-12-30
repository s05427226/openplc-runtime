#include <plc/pal/pal_irq.h>

pal_irq_state_t pal_irq_critical_enter(void)
{
    pal_irq_state_t saved;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(saved) :: "memory");
    return saved;
}

void pal_irq_critical_exit(pal_irq_state_t saved)
{
    __asm volatile("msr primask, %0" :: "r"(saved) : "memory");
}
