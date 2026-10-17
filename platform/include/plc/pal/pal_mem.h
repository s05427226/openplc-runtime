#ifndef _PLC_PAL_MEM_H_
#define _PLC_PAL_MEM_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL memory services.
 *
 * Needed because the allocator differs per platform (RT-Thread and some
 * bare-metal setups do not expose malloc, or expose a different one).
 */

/* Allocate size bytes, zero filled. Returns NULL when out of memory. */
void *pal_malloc(size_t size);

/* Allocate a zero filled array of num elements of size bytes each. */
void *pal_calloc(size_t num, size_t size);

/* Release a block obtained from pal_malloc() / pal_calloc(). */
void  pal_free(void *ptr);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_MEM_H_ */
