#include <plc/pal/pal_mutex.h>

#include <rtthread.h>

/*
 * RT-Thread backend: a kernel mutex.
 */

int pal_mutex_init(pal_mutex_t *m)
{
    rt_mutex_t mtx;

    if (m == NULL) {
        return PAL_FAIL;
    }
    mtx = rt_mutex_create("pal_m", RT_IPC_FLAG_PRIO_INHERIT);
    if (mtx == NULL) {
        return PAL_FAIL;
    }
    *(rt_mutex_t *)m = mtx;
    return PAL_OK;
}

void pal_mutex_destroy(pal_mutex_t *m)
{
    if (m == NULL) {
        return;
    }
    rt_mutex_delete(*(rt_mutex_t *)m);
}

void pal_mutex_lock(pal_mutex_t *m)
{
    if (m == NULL) {
        return;
    }
    (void)rt_mutex_take(*(rt_mutex_t *)m, RT_WAITING_FOREVER);
}

void pal_mutex_unlock(pal_mutex_t *m)
{
    if (m == NULL) {
        return;
    }
    (void)rt_mutex_release(*(rt_mutex_t *)m);
}
