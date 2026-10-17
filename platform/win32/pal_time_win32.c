#include <plc/pal/pal_time.h>

/*
 * win32 backend: QueryPerformanceCounter based monotonic tick.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

static LARGE_INTEGER _freq;
static TIMECAPS      _tc;
static int           _freq_ok = 0;
static int           _period_set = 0;

static void _init_freq(void)
{
    if (!_freq_ok)
    {
        _freq_ok = 1;
        QueryPerformanceFrequency(&_freq);
    }
}

/*
 * The Windows scheduler has a default timer resolution of 15.6 ms, which
 * turns Sleep(1) into a 15 ms sleep. A PLC runtime polls its buses and LEDs
 * with millisecond granularity, so the resolution is raised once at start up.
 */
static void _init_period(void)
{
    if (!_period_set)
    {
        _period_set = 1;
        if (timeGetDevCaps(&_tc, sizeof(_tc)) == TIMERR_NOERROR)
        {
            if (_tc.wPeriodMin > 0)
            {
                timeBeginPeriod(_tc.wPeriodMin);
            }
        }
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
    _init_period();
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
