#ifndef _PLC_PAL_IRQ_H_
#define _PLC_PAL_IRQ_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Each caller owns its saved local interrupt mask. Restore in LIFO order
 * on the same CPU. Never sleep or wait inside a critical section. */
typedef uintptr_t pal_irq_state_t;
pal_irq_state_t pal_irq_critical_enter(void);
void pal_irq_critical_exit(pal_irq_state_t saved);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_IRQ_H_ */
