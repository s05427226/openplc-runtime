#ifndef PLC_SCAN_H
#define PLC_SCAN_H

#include <plc/plc_abi.h>

/* Fallback period and maximum delay between checks for control requests. */
#define PLC_CONTROL_US 3000u

typedef struct {
    uint64_t period_us;
    uint64_t scans;
    uint64_t overruns; /* scans finishing after the next scheduled slot */
    uint64_t skipped;  /* slots missed during execution or late wakeups */
} plc_scan_stats_t;

typedef struct {
    plc_scan_stats_t stats;
    uint64_t origin_us;
    uint64_t next_us; /* relative to origin, never relative to completion */
} plc_scan_t;

static inline void plc_scan_reset(plc_scan_t *s, uint64_t period_ns)
{
    *s = (plc_scan_t){0};
    /* PAL resolution is one microsecond. Round up without overflowing. */
    s->stats.period_us = period_ns ? period_ns / 1000 + (period_ns % 1000 != 0)
                                  : PLC_CONTROL_US;
}

static inline bool plc_scan_begin(plc_scan_t *s, uint64_t now, plc_scan_time_t *time)
{
    if (!s->stats.scans)
        s->origin_us = now;
    uint64_t elapsed = now - s->origin_us;
    if (elapsed < s->next_us)
        return false;

    /* A late wake executes only the most recent due slot. */
    uint64_t period = s->stats.period_us;
    uint64_t missed = (elapsed - s->next_us) / period;
    s->stats.skipped += missed;
    ++s->stats.scans;
    time->tick = s->stats.scans + s->stats.skipped;
    time->elapsed_us = elapsed;
    s->next_us += (missed + 1) * period;
    return true;
}

static inline void plc_scan_end(plc_scan_t *s, uint64_t now)
{
    uint64_t elapsed = now - s->origin_us;
    if (elapsed > s->next_us) {
        /* An exact boundary is still runnable. Never replay older slots. */
        uint64_t missed = 1 + (elapsed - s->next_us - 1) / s->stats.period_us;
        ++s->stats.overruns;
        s->stats.skipped += missed;
        s->next_us += missed * s->stats.period_us;
    }
}

static inline uint32_t plc_scan_delay(const plc_scan_t *s, uint64_t now)
{
    uint64_t elapsed = now - s->origin_us;
    if (!s->stats.scans || elapsed >= s->next_us)
        return 0;
    uint64_t remaining = s->next_us - elapsed;
    return remaining < PLC_CONTROL_US ? (uint32_t)remaining : PLC_CONTROL_US;
}

#endif
