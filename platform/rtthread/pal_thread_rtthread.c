#include <plc/pal/pal_thread.h>
#include <rtthread.h>

/* RT-Thread reclaims dynamic threads on return. The completion record
 * belongs to the joiner and outlives even an immediately exiting task. */
typedef struct
{
    pal_thread_fn_t entry;
    void *arg;
    rt_sem_t done;
} completion_t;

static void thread_entry(void *raw)
{
    completion_t *task = raw;
    task->entry(task->arg);
    /* The joiner may free task as soon as this wakes it. */
    rt_sem_release(task->done);
}

int pal_thread_create(pal_thread_t *thread, pal_thread_fn_t entry, void *arg,
                      uint32_t stack_size, uint8_t priority)
{
    if (!thread || !entry)
        return PAL_FAIL;

    completion_t *task = rt_malloc(sizeof(*task));
    if (!task)
        return PAL_FAIL;
    task->entry = entry;
    task->arg = arg;
    task->done = rt_sem_create("plcdone", 0, RT_IPC_FLAG_FIFO);
    if (!task->done)
        goto fail;

    rt_thread_t tid = rt_thread_create("plc", thread_entry, task,
                                       stack_size ? stack_size : 2048,
                                       priority ? priority : 20,
                                       RT_TICK_PER_SECOND / 10 + 1);
    if (tid && rt_thread_startup(tid) == RT_EOK) {
        thread->handle = task;
        return PAL_OK;
    }
    if (tid)
        rt_thread_delete(tid); /* Never started. */
    rt_sem_delete(task->done);
fail:
    rt_free(task);
    return PAL_FAIL;
}

int pal_thread_join(pal_thread_t *thread)
{
    if (!thread || !thread->handle)
        return PAL_FAIL;
    completion_t *task = thread->handle;
    if (rt_sem_take(task->done, RT_WAITING_FOREVER) != RT_EOK)
        return PAL_FAIL;
    rt_sem_delete(task->done);
    rt_free(task);
    thread->handle = NULL;
    return PAL_OK;
}

void pal_thread_set_name(const char *name)
{
    /* The portable RT-Thread API assigns names at creation. */
    (void)name;
}

uint32_t pal_get_pid(void)
{
    return (uint32_t)(uintptr_t)rt_thread_self();
}
