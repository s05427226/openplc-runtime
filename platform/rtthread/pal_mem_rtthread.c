#include <plc/pal/pal_mem.h>

#include <rtthread.h>

/*
 * RT-Thread backend: the kernel heap allocator.
 */

void *pal_malloc(size_t size)
{
    return rt_malloc(size);
}

void *pal_calloc(size_t num, size_t size)
{
    return rt_calloc(num, size);
}

void pal_free(void *ptr)
{
    rt_free(ptr);
}
