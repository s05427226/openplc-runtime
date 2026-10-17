#ifndef _PLC_PAL_MUTEX_H_
#define _PLC_PAL_MUTEX_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL mutex.
 *
 * Used by the modules that are shared between tasks - the internal bus
 * (PLCIB) for instance, where the CPU module and an IO module may run in
 * different threads on the PC simulation board.
 *
 * Backends:
 *   win32       CRITICAL_SECTION
 *   posix       pthread_mutex (recursive, so nested locking cannot deadlock)
 *   rt-thread   rt_mutex
 *   bare metal  interrupt protected spinlock (single core)
 */

typedef struct
{
    uint8_t opaque[64];      /* large enough for every backend          */
} pal_mutex_t;

int  pal_mutex_init(pal_mutex_t *m);
void pal_mutex_destroy(pal_mutex_t *m);
void pal_mutex_lock(pal_mutex_t *m);
void pal_mutex_unlock(pal_mutex_t *m);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_MUTEX_H_ */
