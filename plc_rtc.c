/******************************************************************************
*                   This file contains RTC related stuff.                     *
*  You can use src/bsp/common/stm32/f2/plc_rtc.c as reference implementation. *
******************************************************************************/

/* Platform specific includes. */
/*
STM32 example:
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/pwr.h>
#include <libopencm3/stm32/rtc.h>
*/

/*****************************************************************************/
/* PLCEDGE includes. */
#include <plc_config.h>
#include <plc_rtc.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <time.h>

/* NOTE: windows.h must NOT be included in this file: its BOOL/DWORD/DATE
 * typedefs clash with the IEC types pulled in through plc_config.h (see the
 * note in iec_types_all.h). Only the single kernel32 API used to set the
 * system clock is declared here. */
typedef struct _plc_rtc_systemtime {
    unsigned short wYear;
    unsigned short wMonth;
    unsigned short wDayOfWeek;
    unsigned short wDay;
    unsigned short wHour;
    unsigned short wMinute;
    unsigned short wSecond;
    unsigned short wMilliseconds;
} plc_rtc_systemtime_t;

__declspec(dllimport) int __stdcall SetLocalTime(const plc_rtc_systemtime_t *lpSystemTime);
#else
#include <sys/time.h>
#include <linux/rtc.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#endif

/*****************************************************************************/
/* Add project specific includes here. */


/*****************************************************************************/
/* RTC failure flag. */
volatile uint8_t plc_rtc_failure = 0; //Not failed by default

/*****************************************************************************/
/*
This function is called on device reset.
It sets up all hardware needed for propper RTC work and checks RTC status.

If RTC is OK then this function must return 1, else 0.
 */
uint32_t plc_rtc_clken_and_check(void)
{
    uint32_t ret = 1; /*RTC is OK by default!*/
    /* Insert your code here. */
    return ret;
}

/*---------------------------------------------------------------------------*/
/* This function is called when we need to init/reset the RTC. */
void plc_rtc_init()
{
#ifdef _WIN32
    /* The Windows system clock already behaves as a battery-backed RTC. */
    return;
#else
    struct rtc_time rtc_tm;
    struct timeval tv;

    int rtc_fd = open("/dev/rtc0", O_RDWR);
    if (rtc_fd == -1)
    {
        printf("Open /dev/rtc0 error\n");
        return;
    }

    if (ioctl(rtc_fd, RTC_RD_TIME, &rtc_tm) == -1) {
        perror("ioctl RTC_RD_TIME!");
        close(rtc_fd);
        return;
    }

    close(rtc_fd);

    tv.tv_sec = rtc_tm.tm_sec + rtc_tm.tm_min * 60 + rtc_tm.tm_hour * 3600;
    tv.tv_usec = 0;

    if (settimeofday(&tv, NULL) == -1) {
        perror("settimeofday failed!");
        return;
    }
#endif
}

/*---------------------------------------------------------------------------*/
/* This function is called when we need to change date/time. */
void plc_rtc_dt_set(struct timeval *tv, struct timezone *tz)
{
#ifdef _WIN32
    (void)tz;
    if (tv == NULL)
        return;

    /* Set the local system clock via the CRT calendar time. */
    time_t sec = (time_t)tv->tv_sec;
    struct tm *lt = localtime(&sec);
    if (lt == NULL)
        return;

    plc_rtc_systemtime_t st;
    memset(&st, 0, sizeof(st));
    st.wYear         = (unsigned short)(lt->tm_year + 1900);
    st.wMonth        = (unsigned short)(lt->tm_mon + 1);
    st.wDay          = (unsigned short)lt->tm_mday;
    st.wHour         = (unsigned short)lt->tm_hour;
    st.wMinute       = (unsigned short)lt->tm_min;
    st.wSecond       = (unsigned short)lt->tm_sec;
    st.wMilliseconds = 0;

    SetLocalTime(&st);
#else
    if(settimeofday (tv, tz) < 0) {
        perror("Set system datatime error!");
        return;
    }

    int rtc_fd = open("/dev/rtc0", O_RDWR);
    if (rtc_fd == -1)
    {
        printf("Open /dev/rtc0 error\n");
        return;
    }

    struct rtc_time rtc_tm;
    rtc_tm.tm_sec = tv->tv_sec % 60;
    rtc_tm.tm_min = (tv->tv_sec / 60) % 60;
    rtc_tm.tm_hour = (tv->tv_sec / 3600) % 24;
    rtc_tm.tm_mday = (tv->tv_sec / 86400) % 31 + 1;
    rtc_tm.tm_mon = (tv->tv_sec / 2592000) % 12;
    rtc_tm.tm_year = (tv->tv_sec / 31536000) + 1970 - 1900;
    rtc_tm.tm_wday = 0;
    rtc_tm.tm_yday = 0;
    rtc_tm.tm_isdst = 0;

    if (ioctl(rtc_fd, RTC_SET_TIME, &rtc_tm) == -1) {
        perror("ioctl RTC_SET_TIME!");
    }
    close(rtc_fd);
#endif
}

/*---------------------------------------------------------------------------*/
/*
This function is called when we need to get current date/time.

Time is written to *time variable.
 */
void plc_rtc_dt_get(struct tm* tm_out)
{
    if (tm_out == NULL)
        return;

#ifdef _WIN32
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt != NULL)
        *tm_out = *lt;
#else
    struct rtc_time rtc_tm;

    int rtc_fd = open("/dev/rtc0", O_RDWR);
    if (rtc_fd == -1)
    {
        printf("Open /dev/rtc0 error\n");
        return;
    }

    if (ioctl(rtc_fd, RTC_RD_TIME, &rtc_tm) == -1) {
        perror("ioctl RTC_RD_TIME!");
        close(rtc_fd);
        return;
    }

    close(rtc_fd);

    tm_out->tm_hour = rtc_tm.tm_hour;
    tm_out->tm_mday = rtc_tm.tm_mday;
    tm_out->tm_mon = rtc_tm.tm_mon;
    tm_out->tm_year = rtc_tm.tm_year;
    tm_out->tm_min = rtc_tm.tm_min;
    tm_out->tm_sec = rtc_tm.tm_sec;
#endif
}

/*---------------------------------------------------------------------------*/
/*
This function is called by periodic timer interrupt handler.

It is needed to update RTC state.
*/
void _plc_rtc_poll(void)
{
    /* Insert your code here. */
}

/*---------------------------------------------------------------------------*/
/*
This function is called by Beremiz-generated code.

It works just like plc_rtc_dt_get but the output format is IEC_TIME.
*/
void plc_rtc_time_get(IEC_TIME *current_time)
{
    /* Insert your code here. */
}
