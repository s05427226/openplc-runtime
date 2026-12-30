#include <plc/pal/pal_thread.h>

#include <stdlib.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>

typedef struct
{
    pal_thread_fn_t entry;
    void           *arg;
} _trampoline_t;

static unsigned __stdcall _thread_trampoline(void *raw)
{
    _trampoline_t t = *(_trampoline_t *)raw;

    free(raw);
    t.entry(t.arg);
    return 0;
}

int pal_thread_create(pal_thread_t *thread,
                      pal_thread_fn_t entry,
                      void *arg,
                      uint32_t stack_size,
                      uint8_t priority)
{
    _trampoline_t *t;
    uintptr_t      h;
    unsigned       tid;

    if (thread == NULL || entry == NULL)
    {
        return PAL_FAIL;
    }

    t = (_trampoline_t *)malloc(sizeof(*t));
    if (t == NULL)
    {
        return PAL_FAIL;
    }
    t->entry = entry;
    t->arg   = arg;

    h = _beginthreadex(NULL,
                       stack_size ? stack_size : 0,
                       _thread_trampoline,
                       t,
                       0,
                       &tid);
    if (h == 0)
    {
        free(t);
        return PAL_FAIL;
    }

    thread->handle = (void *)h;

    if (priority != 0)
    {
        SetThreadPriority((HANDLE)h, (int)priority);
    }
    return PAL_OK;
}

int pal_thread_join(pal_thread_t *thread)
{
    DWORD res;

    if (thread == NULL || thread->handle == NULL)
    {
        return PAL_FAIL;
    }
    res = WaitForSingleObject((HANDLE)thread->handle, INFINITE);
    if (res != WAIT_OBJECT_0 || !CloseHandle((HANDLE)thread->handle))
        return PAL_FAIL;
    thread->handle = NULL;
    return PAL_OK;
}

void pal_thread_set_name(const char *name)
{
    /* Best effort: only available from Windows 10 1607 on. */
    (void)name;
}

uint32_t pal_get_pid(void)
{
    return (uint32_t)GetCurrentProcessId();
}
