#include <plc/pal/pal_rtc.h>
#include <plc/pal/pal_time.h>

#include <time.h>

/*
 * win32 backend: the Windows system clock is the RTC.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void pal_rtc_init(void)
{
    /* The battery backed system clock is already running. */
}

static void _from_systemtime(const SYSTEMTIME *st, pal_tm_t *tm)
{
    tm->tm_year = st->wYear - 1900;
    tm->tm_mon  = st->wMonth - 1;
    tm->tm_mday = st->wDay;
    tm->tm_hour = st->wHour;
    tm->tm_min  = st->wMinute;
    tm->tm_sec  = st->wSecond;
    tm->tm_wday = st->wDayOfWeek;
    tm->tm_yday = 0;
    tm->tm_isdst = -1;
}

void pal_rtc_get(pal_tm_t *tm)
{
    SYSTEMTIME st;

    if (tm == NULL)
    {
        return;
    }
    GetLocalTime(&st);
    _from_systemtime(&st, tm);
}

void pal_rtc_set(int64_t seconds_since_epoch)
{
    pal_timeval_t tv;
    struct tm    *lt;
    SYSTEMTIME    st;
    time_t        secs = (time_t)seconds_since_epoch;

    tv.tv_sec  = (int64_t)secs;
    tv.tv_usec = 0;

    /* Convert to calendar time using the local time zone. */
    lt = localtime(&secs);
    if (lt == NULL)
    {
        return;
    }

    memset(&st, 0, sizeof(st));
    st.wYear         = (WORD)(lt->tm_year + 1900);
    st.wMonth        = (WORD)(lt->tm_mon + 1);
    st.wDayOfWeek    = (WORD)lt->tm_wday;
    st.wDay          = (WORD)lt->tm_mday;
    st.wHour         = (WORD)lt->tm_hour;
    st.wMinute       = (WORD)lt->tm_min;
    st.wSecond       = (WORD)lt->tm_sec;
    st.wMilliseconds = 0;

    SetLocalTime(&st);
    (void)tv;
}
