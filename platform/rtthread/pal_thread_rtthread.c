#include <plc/pal/pal_thread.h>

/*
 * RT-Thread backend: rt_thread_create().
 */

#include <rtthread.h>

typedef struct
{
    pal_thread_fn_t entry;
    void           *arg;
} _trampoline_t;

static void _thread_entry(void *raw)
{
    _trampoline_t *t = (_trampoline_t *)raw;
    pal_thread_fn_t entry;
    void           *arg;

    entry = t->entry;
    arg   = t->arg;
    rt_free(t);

    entry(arg);
}

int pal_thread_create(pal_thread_t *thread,
                      pal_thread_fn_t entry,
                      void *arg,
                      uint32_t stack_size,
                      uint8_t priority)
{
    _trampoline_t *t;
    rt_thread_t    tid;
    static rt_uint32_t _counter = 0;
    char           name[RT_NAME_MAX];

    if (thread == NULL || entry == NULL)
    {
        return PAL_FAIL;
    }

    t = (_trampoline_t *)rt_malloc(sizeof(*t));
    if (t == NULL)
    {
        return PAL_FAIL;
    }
    t->entry = entry;
    t->arg   = arg;

    rt_snprintf(name, sizeof(name), "plc_t%02d", (int)(_counter++ % 100));

    tid = rt_thread_create(name,
                           _thread_entry,
                           t,
                           stack_size ? stack_size : 2048,
                           priority ? priority : 20,
                           RT_TICK_PER_SECOND / 10);
    if (tid == RT_NULL)
    {
        rt_free(t);
        return PAL_FAIL;
    }

    rt_thread_startup(tid);
    thread->handle = (void *)tid;
    return PAL_OK;
}

int pal_thread_join(pal_thread_t *thread)
{
    rt_thread_t tid;
    rt_err_t    ret;

    if (thread == NULL || thread->handle == NULL)
    {
        return PAL_FAIL;
    }
    tid = (rt_thread_t)thread->handle;
    ret = rt_thread_delete(tid);
    thread->handle = NULL;
    return (ret == RT_EOK) ? PAL_OK : PAL_FAIL;
}

void pal_thread_set_name(const char *name)
{
    rt_thread_t self = rt_thread_self();

    if (self != RT_NULL && name != NULL)
    {
        rt_thread_set_name(self, name);
    }
}

uint32_t pal_get_pid(void)
{
    return (uint32_t)(uintptr_t)rt_thread_self();
}
