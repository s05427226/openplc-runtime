#include <plc/pal/pal_time.h>

/*
 * RT-Thread backend: rt_tick_get() based monotonic tick.
 *
 * RT_TICK_PER_SECOND must be configured (default 100 -> 10 ms tick).
 */

#include <rtthread.h>
#include <time.h>

uint64_t pal_time_ms(void)
{
    return (uint64_t)rt_tick_get() * 1000ULL / RT_TICK_PER_SECOND;
}

uint64_t pal_time_us(void)
{
    /* RT-Thread tick resolution is 1 ms; use the HAL high resolution counter
     * when available, otherwise fall back to the tick. */
#if defined(RT_USING_HIGHRES_TIMER)
    return (uint64_t)rt_hrtim_get() * 1000ULL;
#else
    return (uint64_t)rt_tick_get() * 1000000ULL / RT_TICK_PER_SECOND;
#endif
}

void pal_sleep_ms(uint32_t ms)
{
    rt_thread_mdelay(ms);
}

void pal_sleep_us(uint32_t us)
{
    rt_hw_us_delay(us);
}

int pal_gettimeofday(pal_timeval_t *tv, void *tz)
{
    time_t now;

    (void)tz;
    if (tv == NULL)
    {
        return PAL_FAIL;
    }
    now = time(NULL);
    if (now == (time_t)-1)
    {
        return PAL_FAIL;
    }
    tv->tv_sec  = (int64_t)now;
    tv->tv_usec = 0;
    return PAL_OK;
}
