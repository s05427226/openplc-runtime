#include <plc/pal/pal_thread.h>

/*
 * POSIX backend (pthreads).
 */

#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

typedef struct
{
    pal_thread_fn_t entry;
    void           *arg;
} _trampoline_t;

static void *_thread_trampoline(void *raw)
{
    _trampoline_t *t = (_trampoline_t *)raw;
    pal_thread_fn_t entry;
    void           *arg;

    entry = t->entry;
    arg   = t->arg;
    free(t);

    entry(arg);
    return NULL;
}

int pal_thread_create(pal_thread_t *thread,
                      pal_thread_fn_t entry,
                      void *arg,
                      uint32_t stack_size,
                      uint8_t priority)
{
    _trampoline_t *t;
    pthread_attr_t attr;
    pthread_t      tid;
    int            ret;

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

    pthread_attr_init(&attr);
    if (stack_size != 0)
    {
        pthread_attr_setstacksize(&attr, (size_t)stack_size);
    }

    ret = pthread_create(&tid, &attr, _thread_trampoline, t);
    pthread_attr_destroy(&attr);
    if (ret != 0)
    {
        free(t);
        return PAL_FAIL;
    }

    thread->handle = (void *)(uintptr_t)tid;
    return PAL_OK;
}

int pal_thread_join(pal_thread_t *thread)
{
    pthread_t tid;

    if (thread == NULL || thread->handle == NULL)
    {
        return PAL_FAIL;
    }
    tid = (pthread_t)(uintptr_t)thread->handle;
    if (pthread_join(tid, NULL) != 0)
        return PAL_FAIL;
    thread->handle = NULL;
    return PAL_OK;
}

void pal_thread_set_name(const char *name)
{
#if defined(PR_SET_NAME) && defined(__linux__)
    if (name != NULL)
    {
        prctl(PR_SET_NAME, (unsigned long)name, 0, 0, 0);
    }
#else
    (void)name;
#endif
}

uint32_t pal_get_pid(void)
{
    return (uint32_t)getpid();
}
