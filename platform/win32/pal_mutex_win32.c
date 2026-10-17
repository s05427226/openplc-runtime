#include <plc/pal/pal_mutex.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/*
 * win32 backend: a critical section. It is recursive, which keeps nested
 * locking inside one task from deadlocking.
 */

int pal_mutex_init(pal_mutex_t *m)
{
    if (m == NULL) {
        return PAL_FAIL;
    }
    InitializeCriticalSection((CRITICAL_SECTION *)m);
    return PAL_OK;
}

void pal_mutex_destroy(pal_mutex_t *m)
{
    if (m == NULL) {
        return;
    }
    DeleteCriticalSection((CRITICAL_SECTION *)m);
}

void pal_mutex_lock(pal_mutex_t *m)
{
    if (m == NULL) {
        return;
    }
    EnterCriticalSection((CRITICAL_SECTION *)m);
}

void pal_mutex_unlock(pal_mutex_t *m)
{
    if (m == NULL) {
        return;
    }
    LeaveCriticalSection((CRITICAL_SECTION *)m);
}
