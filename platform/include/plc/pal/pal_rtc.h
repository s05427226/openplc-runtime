#ifndef _PLC_PAL_RTC_H_
#define _PLC_PAL_RTC_H_

#include <plc/pal/pal_types.h>
#include <plc/pal/pal_time.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL real time clock.
 *
 * Bare-metal / Linux targets read the battery backed RTC (/dev/rtc0) and
 * keep the system clock in sync with it; on Windows the system clock IS the
 * RTC; on RT-Thread the RTC device (rtc.c) is used. The runtime only needs
 * "give me the calendar time" and "set the calendar time".
 */

/* Broken down calendar time, platform neutral definition. */
typedef struct
{
    int tm_sec;
    int tm_min;
    int tm_hour;
    int tm_mday;
    int tm_mon;
    int tm_year;
    int tm_wday;
    int tm_yday;
    int tm_isdst;
} pal_tm_t;

/* Called once at startup, before the first pal_rtc_get(). */
void pal_rtc_init(void);

/* Read the current calendar time. */
void pal_rtc_get(pal_tm_t *tm_out);

/* Set the calendar time from seconds since the Epoch. */
void pal_rtc_set(int64_t seconds_since_epoch);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_RTC_H_ */
