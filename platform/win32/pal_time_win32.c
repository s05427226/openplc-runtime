#include <plc/pal/pal_time.h>

/*
 * win32 backend: QueryPerformanceCounter based monotonic tick.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

static INIT_ONCE period_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK init_period(PINIT_ONCE once, PVOID param, PVOID *context)
{
    TIMECAPS caps;
    (void)once;
    (void)param;
    (void)context;
    if (timeGetDevCaps(&caps, sizeof(caps)) == TIMERR_NOERROR && caps.wPeriodMin)
        timeBeginPeriod(caps.wPeriodMin);
    return TRUE;
}

uint64_t pal_time_us(void)
{
    LARGE_INTEGER freq, counter;
    if (!QueryPerformanceFrequency(&freq) || !freq.QuadPart ||
        !QueryPerformanceCounter(&counter))
        return GetTickCount64() * 1000ULL;

    /* Split whole seconds first. Scaling the raw counter overflows after
     * about 21 days at 10 MHz. */
    uint64_t ticks = (uint64_t)counter.QuadPart;
    uint64_t hz = (uint64_t)freq.QuadPart;
    return ticks / hz * 1000000ULL + ticks % hz * 1000000ULL / hz;
}

uint64_t pal_time_ms(void)
{
    return pal_time_us() / 1000;
}

void pal_sleep_ms(uint32_t ms)
{
    InitOnceExecuteOnce(&period_once, init_period, NULL, NULL);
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
