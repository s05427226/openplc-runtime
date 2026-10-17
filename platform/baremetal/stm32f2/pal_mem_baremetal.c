#include <plc/pal/pal_mem.h>

#include <stddef.h>

/*
 * Bare metal backend: there is no heap, so allocation comes from a static
 * pool. Size it for the worst case of the runtime; pal_malloc() returns
 * NULL once the pool is exhausted, which the callers already handle.
 */

#define PAL_HEAP_SIZE  4096u

static unsigned char pal_heap[PAL_HEAP_SIZE];
static size_t        pal_heap_used = 0;

/* 4 byte aligned bump allocator, no free (bare metal runtimes are static). */
void *pal_malloc(size_t size)
{
    size_t aligned = (size + 3u) & ~((size_t)3u);
    void *p;

    if ((pal_heap_used + aligned) > PAL_HEAP_SIZE) {
        return NULL;
    }
    p = &pal_heap[pal_heap_used];
    pal_heap_used += aligned;
    return p;
}

void *pal_calloc(size_t num, size_t size)
{
    void *p = pal_malloc(num * size);

    if (p == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < (num * size); i++) {
        ((unsigned char *)p)[i] = 0u;
    }
    return p;
}

void pal_free(void *ptr)
{
    (void)ptr;                           /* nothing to do, static pool    */
}
