#ifndef _PLC_PAL_TIME_H_
#define _PLC_PAL_TIME_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL time services.
 *
 *   pal_time_ms()     monotonic millisecond tick (never goes backwards)
 *   pal_sleep_ms()    sleep with millisecond granularity
 *   pal_gettimeofday()wall clock, used for log timestamps
 */

/* Wall clock value, platform neutral definition. */
typedef struct
{
    int64_t tv_sec;
    int64_t tv_usec;
} pal_timeval_t;

/* Monotonic milliseconds since an arbitrary (but fixed) point in time. */
uint64_t pal_time_ms(void);

/* Microsecond monotonic tick - for fine grained profiling. */
uint64_t pal_time_us(void);

/* Sleep for at least the given number of milliseconds. */
void pal_sleep_ms(uint32_t ms);

/* Sleep for the given number of microseconds (best effort). */
void pal_sleep_us(uint32_t us);

/* Wall clock. Returns PAL_OK on success. */
int pal_gettimeofday(pal_timeval_t *tv, void *tz);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_TIME_H_ */
