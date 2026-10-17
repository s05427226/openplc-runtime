#include <plc/pal/pal_rtc.h>

/*
 * RT-Thread backend: the "rtc" device driver.
 */

#include <rtthread.h>
#include <rtdevice.h>

void pal_rtc_init(void)
{
    rt_device_t rtc = rt_device_find("rtc");

    if (rtc != RT_NULL)
    {
        rt_device_open(rtc, RT_DEVICE_OFLAG_RDWR);
    }
}

void pal_rtc_get(pal_tm_t *tm)
{
    rt_device_t rtc = rt_device_find("rtc");

    if (tm == NULL)
    {
        return;
    }
    rt_memset(tm, 0, sizeof(*tm));

    if (rtc != RT_NULL && rt_device_read(rtc, 0, tm, sizeof(*tm)) == sizeof(*tm))
    {
        return;
    }

    /* Fall back to the software clock. */
    {
        time_t now = time(NULL);
        struct tm *lt = localtime(&now);

        if (lt != NULL)
        {
            *tm = *(pal_tm_t *)lt;
        }
    }
}

void pal_rtc_set(int64_t seconds_since_epoch)
{
    rt_device_t rtc = rt_device_find("rtc");

    if (rtc != RT_NULL)
    {
        rt_device_control(rtc, RT_DEVICE_CTRL_RTC_SET_TIME,
                          (void *)(intptr_t)seconds_since_epoch);
    }
    /* The software clock is updated by the caller (rtc_update) if needed. */
}
