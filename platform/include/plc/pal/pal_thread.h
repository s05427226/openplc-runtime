#ifndef _PLC_PAL_THREAD_H_
#define _PLC_PAL_THREAD_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL threading.
 *
 * The runtime only needs very little: one detached helper thread (debug
 * server, LED blinker) and a thread name for diagnostics. RT-Thread maps
 * this to rt_thread_*, Windows to _beginthreadex/CreateThread and Linux to
 * pthreads.
 */

typedef void *(*pal_thread_fn_t)(void *arg);

/* Opaque thread handle, big enough for any native handle. */
typedef struct
{
    void *handle;
} pal_thread_t;

#define PAL_THREAD_STACK_DEFAULT (0)

/* Create and start a thread. Returns PAL_OK / PAL_FAIL. */
int pal_thread_create(pal_thread_t *thread,
                      pal_thread_fn_t entry,
                      void *arg,
                      uint32_t stack_size,
                      uint8_t priority);

/* Wait for the thread to finish (detached threads must not be joined). */
int pal_thread_join(pal_thread_t *thread);

/* Set the name of the calling thread (max 15 chars, best effort). */
void pal_thread_set_name(const char *name);

/* Current process / thread id, used as ICMP ping identifier. */
uint32_t pal_get_pid(void);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_THREAD_H_ */
