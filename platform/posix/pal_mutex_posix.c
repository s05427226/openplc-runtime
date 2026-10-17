#include <plc/pal/pal_mutex.h>

#include <pthread.h>
#include <string.h>

/*
 * posix backend (linux): a recursive mutex, so nested locking inside one
 * task cannot deadlock.
 */

typedef struct
{
    pthread_mutex_t mtx;
    pthread_mutexattr_t attr;
} pal_mutex_posix_t;

int pal_mutex_init(pal_mutex_t *m)
{
    pal_mutex_posix_t *p = (pal_mutex_posix_t *)m;

    if (m == NULL) {
        return PAL_FAIL;
    }
    if (pthread_mutexattr_init(&p->attr) != 0) {
        return PAL_FAIL;
    }
    (void)pthread_mutexattr_settype(&p->attr, PTHREAD_MUTEX_RECURSIVE);
    if (pthread_mutex_init(&p->mtx, &p->attr) != 0) {
        return PAL_FAIL;
    }
    return PAL_OK;
}

void pal_mutex_destroy(pal_mutex_t *m)
{
    pal_mutex_posix_t *p = (pal_mutex_posix_t *)m;

    if (m == NULL) {
        return;
    }
    (void)pthread_mutex_destroy(&p->mtx);
    (void)pthread_mutexattr_destroy(&p->attr);
}

void pal_mutex_lock(pal_mutex_t *m)
{
    pal_mutex_posix_t *p = (pal_mutex_posix_t *)m;

    if (m == NULL) {
        return;
    }
    (void)pthread_mutex_lock(&p->mtx);
}

void pal_mutex_unlock(pal_mutex_t *m)
{
    pal_mutex_posix_t *p = (pal_mutex_posix_t *)m;

    if (m == NULL) {
        return;
    }
    (void)pthread_mutex_unlock(&p->mtx);
}
