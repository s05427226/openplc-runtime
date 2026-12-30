#include <plc/pal/pal_rtc.h>

/*
 * POSIX backend: the battery backed hardware RTC (/dev/rtc0) is the source
 * of truth. The system clock is synced from it at startup so that
 * localtime()/gettimeofday() report the same wall clock. When no hardware
 * RTC node is present (desktop Linux, containers) the system clock is used
 * unchanged.
 */

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/time.h>
#include <sys/ioctl.h>

#if defined(__linux__)
#include <linux/rtc.h>
#define PLC_PAL_HAS_HW_RTC 1
#endif

#if PLC_PAL_HAS_HW_RTC
#define PLC_RTC_DEVICE "/dev/rtc0"

static int _rtc_open(void)
{
    return open(PLC_RTC_DEVICE, O_RDWR);
}
#endif

void pal_rtc_init(void)
{
#if PLC_PAL_HAS_HW_RTC
    struct rtc_time rtc_tm;
    struct timeval  tv;
    int             fd;

    fd = _rtc_open();
    if (fd < 0)
    {
        /* No hardware RTC available: keep the system clock. */
        return;
    }

    if (ioctl(fd, RTC_RD_TIME, &rtc_tm) < 0)
    {
        close(fd);
        return;
    }
    close(fd);

    /* Feed the hardware RTC time into the system clock (UTC based). */
    tv.tv_sec  = rtc_tm.tm_sec + rtc_tm.tm_min * 60 + rtc_tm.tm_hour * 3600;
    tv.tv_usec = 0;
    (void)settimeofday(&tv, NULL);
#endif
}

void pal_rtc_get(pal_tm_t *tm)
{
#if PLC_PAL_HAS_HW_RTC
    struct rtc_time rtc_tm;
    int             fd;
#endif
    time_t          now;
    struct tm      *lt;

    if (tm == NULL)
    {
        return;
    }

#if PLC_PAL_HAS_HW_RTC
    fd = _rtc_open();
    if (fd >= 0)
    {
        if (ioctl(fd, RTC_RD_TIME, &rtc_tm) == 0)
        {
            close(fd);
            tm->tm_sec  = rtc_tm.tm_sec;
            tm->tm_min  = rtc_tm.tm_min;
            tm->tm_hour = rtc_tm.tm_hour;
            tm->tm_mday = rtc_tm.tm_mday;
            tm->tm_mon  = rtc_tm.tm_mon;
            tm->tm_year = rtc_tm.tm_year;
            tm->tm_wday = rtc_tm.tm_wday;
            tm->tm_yday = rtc_tm.tm_yday;
            tm->tm_isdst = rtc_tm.tm_isdst;
            return;
        }
        close(fd);
    }
#endif

    now = time(NULL);
    lt  = localtime(&now);
    if (lt != NULL)
    {
        *tm = *(pal_tm_t *)lt;
    }
    else
    {
        memset(tm, 0, sizeof(*tm));
    }
}

void pal_rtc_set(int64_t seconds_since_epoch)
{
    struct timeval tv;

    tv.tv_sec  = (long)seconds_since_epoch;
    tv.tv_usec = 0;

    if (settimeofday(&tv, NULL) < 0)
    {
        return;
    }

#if PLC_PAL_HAS_HW_RTC
    {
        struct rtc_time rtc_tm;
        int             fd;
        int64_t         s = seconds_since_epoch;

        fd = _rtc_open();
        if (fd < 0)
        {
            return;
        }

        rtc_tm.tm_sec  = (int)(s % 60);
        rtc_tm.tm_min  = (int)((s / 60) % 60);
        rtc_tm.tm_hour = (int)((s / 3600) % 24);
        rtc_tm.tm_mday = (int)((s / 86400) % 31 + 1);
        rtc_tm.tm_mon  = (int)((s / 2592000) % 12);
        rtc_tm.tm_year = (int)((s / 31536000) + 1970 - 1900);
        rtc_tm.tm_wday = 0;
        rtc_tm.tm_yday = 0;
        rtc_tm.tm_isdst = 0;

        if (ioctl(fd, RTC_SET_TIME, &rtc_tm) < 0)
        {
            /* Hardware RTC may be read only: the system clock is still set. */
        }
        close(fd);
    }
#endif
}
