/******************************************************************************
*                   This file contains RTC related stuff.                     *
******************************************************************************/

/*
 * The RTC is a platform service, so all hardware access is delegated to the
 * PAL (pal_rtc_init / pal_rtc_get / pal_rtc_set). What is left here is the
 * IEC 61131-3 facing part of the interface.
 */

#include <plc_config.h>
#include <plc_rtc.h>
#include <stdio.h>
#include <string.h>
#include <plc/pal/pal.h>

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
    pal_rtc_init();
}

/*---------------------------------------------------------------------------*/
/* This function is called when we need to change date/time. */
void plc_rtc_dt_set(struct timeval *tv, struct timezone *tz)
{
    (void)tz;

    if (tv == NULL)
        return;

    pal_rtc_set((int64_t)tv->tv_sec);
}

/*---------------------------------------------------------------------------*/
/*
This function is called when we need to get current date/time.

Time is written to *time variable.
 */
void plc_rtc_dt_get(struct tm* tm_out)
{
    pal_tm_t t;

    if (tm_out == NULL)
        return;

    pal_rtc_get(&t);

    tm_out->tm_sec  = t.tm_sec;
    tm_out->tm_min  = t.tm_min;
    tm_out->tm_hour = t.tm_hour;
    tm_out->tm_mday = t.tm_mday;
    tm_out->tm_mon  = t.tm_mon;
    tm_out->tm_year = t.tm_year;
    tm_out->tm_wday = t.tm_wday;
    tm_out->tm_yday = t.tm_yday;
    tm_out->tm_isdst = t.tm_isdst;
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
This function is called by generated PLC application code.

It works just like plc_rtc_dt_get but the output format is IEC_TIME.
*/
void plc_rtc_time_get(IEC_TIME *current_time)
{
    pal_timeval_t tv;

    if (current_time == NULL)
        return;

    /* The system clock is kept in sync with the hardware RTC by
     * pal_rtc_init(), so reading it gives the current wall clock. */
    if (pal_gettimeofday(&tv, NULL) == PAL_OK)
    {
        current_time->tv_sec  = (long int)tv.tv_sec;
        current_time->tv_nsec = (long int)(tv.tv_usec * 1000);
    }
    else
    {
        current_time->tv_sec  = 0;
        current_time->tv_nsec = 0;
    }
}
