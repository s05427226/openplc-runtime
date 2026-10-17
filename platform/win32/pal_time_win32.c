#include <plc/pal/pal_time.h>

/*
 * win32 backend: QueryPerformanceCounter based monotonic tick.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static LARGE_INTEGER _freq;
static int           _freq_ok = 0;

static void _init_freq(void)
{
    if (!_freq_ok)
    {
        _freq_ok = 1;
        QueryPerformanceFrequency(&_freq);
    }
}

uint64_t pal_time_ms(void)
{
    LARGE_INTEGER counter;

    _init_freq();
    if (_freq.QuadPart == 0)
    {
        return (uint64_t)GetTickCount();
    }
    QueryPerformanceCounter(&counter);
    return (uint64_t)(counter.QuadPart * 1000ULL / (uint64_t)_freq.QuadPart);
}

uint64_t pal_time_us(void)
{
    LARGE_INTEGER counter;

    _init_freq();
    if (_freq.QuadPart == 0)
    {
        return (uint64_t)GetTickCount() * 1000ULL;
    }
    QueryPerformanceCounter(&counter);
    return (uint64_t)(counter.QuadPart * 1000000ULL / (uint64_t)_freq.QuadPart);
}

void pal_sleep_ms(uint32_t ms)
{
    Sleep((DWORD)ms);
}

void pal_sleep_us(uint32_t us)
{
    /* Sleep() has millisecond granularity only. */
    if (us >= 1000)
    {
        Sleep((DWORD)(us / 1000));
    }
    else
    {
        Sleep(0);
    }
}

int pal_gettimeofday(pal_timeval_t *tv, void *tz)
{
    FILETIME ft;
    ULARGE_INTEGER ui;
    const uint64_t EPOCH_DIFF = 116444736000000000ULL; /* 1601 -> 1970, 100ns */

    (void)tz;
    if (tv == NULL)
    {
        return PAL_FAIL;
    }

    GetSystemTimeAsFileTime(&ft);
    ui.LowPart  = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;

    tv->tv_sec  = (int64_t)((ui.QuadPart - EPOCH_DIFF) / 10000000ULL);
    tv->tv_usec = (int64_t)(((ui.QuadPart - EPOCH_DIFF) % 10000000ULL) / 10ULL);
    return PAL_OK;
}
