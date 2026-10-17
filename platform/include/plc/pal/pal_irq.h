#ifndef _PLC_PAL_IRQ_H_
#define _PLC_PAL_IRQ_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL interrupt control.
 *
 * On hosted platforms (win32 / linux / rt-thread) the runtime is a normal
 * user space process, so these are no-ops. On bare-metal they map to
 * __disable_irq() / __enable_irq() (Cortex-M) and are used to protect the
 * I/O tick counter shared between the main loop and the timer ISR.
 *
 * The historical macro names are kept so that existing code compiles
 * unchanged.
 */

#define PLC_DISABLE_INTERRUPTS()  pal_irq_disable()
#define PLC_ENABLE_INTERRUPTS()   pal_irq_enable()

void pal_irq_disable(void);
void pal_irq_enable(void);

/* Critical section nesting helper (optional, best effort). */
void pal_irq_critical_enter(void);
void pal_irq_critical_exit(void);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_IRQ_H_ */
