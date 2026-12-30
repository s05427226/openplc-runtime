#include <plc/pal/pal_mutex.h>

#include <pthread.h>
#include <string.h>

/*
 * posix backend (linux): a recursive mutex, so nested locking inside one
 * task cannot deadlock.
 */

typedef char pal_mutex_storage_check[
    sizeof(pthread_mutex_t) <= sizeof(pal_mutex_t) ? 1 : -1];

int pal_mutex_init(pal_mutex_t *m)
{
    pthread_mutexattr_t attr;
    if (!m || pthread_mutexattr_init(&attr) != 0)
        return PAL_FAIL;

    int ret = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    if (ret == 0)
        ret = pthread_mutex_init((pthread_mutex_t *)m, &attr);
    pthread_mutexattr_destroy(&attr);
    return ret == 0 ? PAL_OK : PAL_FAIL;
}

void pal_mutex_destroy(pal_mutex_t *m)
{
    if (m)
        (void)pthread_mutex_destroy((pthread_mutex_t *)m);
}

void pal_mutex_lock(pal_mutex_t *m)
{
    if (m)
        (void)pthread_mutex_lock((pthread_mutex_t *)m);
}

void pal_mutex_unlock(pal_mutex_t *m)
{
    if (m)
        (void)pthread_mutex_unlock((pthread_mutex_t *)m);
}
