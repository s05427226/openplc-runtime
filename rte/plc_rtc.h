/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */
#ifndef APPLICATIONS_PLC_RTC_H_
#define APPLICATIONS_PLC_RTC_H_

typedef struct {
    int tm_sec;         /* Seconds. [0-60] (1 leap second) */
    int tm_min;         /* Minutes. [0-59] */
    int tm_hour;            /* Hours.   [0-23] */
    int tm_day;         /* Day.     [1-31] */
    int tm_mon;         /* Month.   [0-11] */
    int tm_year;            /* Year */
} tm;

#include <iec_types_all.h>

extern volatile uint8_t plc_rtc_failure;

//For internal usage
void _plc_rtc_poll(void);

uint32_t plc_rtc_clken_and_check(void);

void  plc_rtc_init(tm* time);
void  plc_rtc_dt_set(tm* time);
void  plc_rtc_dt_get(tm* time);
void  plc_rtc_time_get(IEC_TIME *curent_time);


#endif /* APPLICATIONS_PLC_RTC_H_ */
