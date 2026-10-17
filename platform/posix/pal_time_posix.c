#include <plc/pal/pal_time.h>

/*
 * POSIX backend (Linux / RT-Thread with POSIX layer / any *nix host):
 * CLOCK_MONOTONIC for the tick, gettimeofday() for the wall clock.
 */

#include <time.h>
#include <sys/time.h>
#include <unistd.h>
#include <errno.h>

uint64_t pal_time_ms(void)
{
    struct timespec ts;

#if defined(CLOCK_MONOTONIC)
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
    {
        return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
    }
#endif
    {
        struct timeval tv;

        gettimeofday(&tv, NULL);
        return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)tv.tv_usec / 1000ULL;
    }
}

uint64_t pal_time_us(void)
{
    struct timespec ts;

#if defined(CLOCK_MONOTONIC)
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
    {
        return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
    }
#endif
    {
        struct timeval tv;

        gettimeofday(&tv, NULL);
        return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
    }
}

void pal_sleep_ms(uint32_t ms)
{
    struct timespec ts;

    ts.tv_sec  = (time_t)(ms / 1000);
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
    {
        /* interrupted by a signal: keep sleeping */
    }
}

void pal_sleep_us(uint32_t us)
{
    struct timespec ts;

    ts.tv_sec  = (time_t)(us / 1000000);
    ts.tv_nsec = (long)(us % 1000000) * 1000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
    {
    }
}

int pal_gettimeofday(pal_timeval_t *tv, void *tz)
{
    struct timeval sys_tv;

    if (tv == NULL)
    {
        return PAL_FAIL;
    }
    if (gettimeofday(&sys_tv, (struct timezone *)tz) != 0)
    {
        return PAL_FAIL;
    }
    tv->tv_sec  = (int64_t)sys_tv.tv_sec;
    tv->tv_usec = (int64_t)sys_tv.tv_usec;
    return PAL_OK;
}
