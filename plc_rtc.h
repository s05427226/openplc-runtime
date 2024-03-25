#ifndef _PLC_RTC_H_
#define _PLC_RTC_H_

#include <time.h>
#include <sys/time.h>
#include <iec_types_all.h>

extern volatile uint8_t plc_rtc_failure;

//For internal usage
void _plc_rtc_poll(void);

uint32_t plc_rtc_clken_and_check(void);

void  plc_rtc_init();
void  plc_rtc_dt_set(struct timeval *time, struct timezone *tz);
void  plc_rtc_dt_get(struct tm* time);
void  plc_rtc_time_get(IEC_TIME *curent_time);


#endif /* _PLC_RTC_H_ */
