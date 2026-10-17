#include <plc/pal/pal_mem.h>

#include <stdlib.h>

/*
 * posix backend (linux, rt-thread with libc): the C runtime allocator.
 */

void *pal_malloc(size_t size)
{
    return malloc(size);
}

void *pal_calloc(size_t num, size_t size)
{
    return calloc(num, size);
}

void pal_free(void *ptr)
{
    free(ptr);
}
