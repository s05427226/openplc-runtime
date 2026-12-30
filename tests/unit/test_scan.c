/* No loader, network or GPIO. Exercise the same generated application shim
 * and IEC function blocks as a user library with an empty location table. */
#include <plc_scan.h>
#include <time.h>
static time_t wall = 1000;
static time_t fake_wall(time_t *result)
{
    if (result) *result = wall;
    return wall;
}
#define time fake_wall
#include "app_debug_shim.c"
#undef time

const plc_dbg_cfunc_t plc_dbg_cfuncs[1] = {{0}};
const uint32_t plc_dbg_cfunc_cnt = 0;
const plc_app_var_t plc_app_vars[1] = {{0}};
const uint32_t plc_app_var_cnt = 0;

static unsigned failures;
#define CHECK(x) do { if (!(x)) { ++failures; \
    fprintf(stderr, "scan check failed at line %d\n", __LINE__); } } while (0)

static TON on;
static TP pulse;
static TOF off;
static unsigned long last_tick;
static bool input;

void config_init__(void)
{
    TON_init__(&on, 0);
    TP_init__(&pulse, 0);
    TOF_init__(&off, 0);
    on.PT.value = pulse.PT.value = off.PT.value = (TIME){0, 20000000};
}

void config_run__(unsigned long tick)
{
    last_tick = tick;
    on.IN.value = pulse.IN.value = input;
    off.IN.value = !input;
    TON_body__(&on);
    TP_body__(&pulse);
    TOF_body__(&off);
}

static void check_timers(void)
{
    plc_scan_t s;
    plc_scan_reset(&s, 1000);
    CHECK(!startPLC(0, NULL));
    input = false;
    CHECK(plc_scan_begin(&s, 500, &plc_scan_time__));
    runPLC();
    CHECK(last_tick == 1 && !on.Q.value && !pulse.Q.value && off.Q.value);

    input = true;
    CHECK(plc_scan_begin(&s, 500 + 990000, &plc_scan_time__));
    runPLC();
    CHECK(!on.Q.value && pulse.Q.value && off.Q.value);
    wall -= 300;
    CHECK(fake_wall(NULL) == 700);
    CHECK(plc_scan_begin(&s, 500 + 1009999, &plc_scan_time__));
    runPLC();
    CHECK(!on.Q.value && pulse.Q.value && off.Q.value);
    CHECK(on.ET.value.tv_sec == 0 && on.ET.value.tv_nsec == 19999000);
    CHECK(plc_scan_begin(&s, 500 + 1010000, &plc_scan_time__));
    runPLC();
    CHECK(on.Q.value && !pulse.Q.value && !off.Q.value);
    CHECK(__CURRENT_TIME.tv_sec == 1 && __CURRENT_TIME.tv_nsec == 10000000);
    CHECK(last_tick == 1010001);

    /* No elapsed wall clock or stopped time carries across a restart. */
    CHECK(!stopPLC() && !startPLC(0, NULL));
    plc_scan_reset(&s, 20000000);
    CHECK(plc_scan_begin(&s, 990000000, &plc_scan_time__));
    runPLC();
    CHECK(!on.Q.value && last_tick == 1 && !__CURRENT_TIME.tv_sec && !__CURRENT_TIME.tv_nsec);
    CHECK(plc_scan_begin(&s, 990020000, &plc_scan_time__));
    runPLC();
    CHECK(on.Q.value && last_tick == 2 && __CURRENT_TIME.tv_nsec == 20000000);
}

static void check_schedule(void)
{
    plc_scan_t s;
    plc_scan_time_t t;
    plc_scan_reset(&s, 0);
    CHECK(s.stats.period_us == PLC_CONTROL_US);
    plc_scan_reset(&s, 1001);
    CHECK(s.stats.period_us == 2);
    plc_scan_reset(&s, 20000000);
    const uint64_t base = UINT64_MAX - 5000;
    CHECK(plc_scan_begin(&s, base, &t) && t.tick == 1);
    plc_scan_end(&s, base + 18000);
    CHECK(plc_scan_delay(&s, base + 18000) == 2000);
    CHECK(!plc_scan_begin(&s, base + 19999, &t));
    CHECK(plc_scan_begin(&s, base + 20000, &t) && t.tick == 2);
    plc_scan_end(&s, base + 40000);
    CHECK(!s.stats.overruns && !s.stats.skipped);
    CHECK(plc_scan_begin(&s, base + 40000, &t) && t.tick == 3);
    plc_scan_end(&s, base + 85000);
    CHECK(s.stats.overruns == 1 && s.stats.skipped == 2);
    CHECK(plc_scan_delay(&s, base + 85000) == PLC_CONTROL_US);
    CHECK(!plc_scan_begin(&s, base + 99999, &t));
    CHECK(plc_scan_begin(&s, base + 100000, &t) && t.tick == 6);
    plc_scan_end(&s, base + 140000);
    CHECK(s.stats.overruns == 2 && s.stats.skipped == 3);
    CHECK(plc_scan_begin(&s, base + 181000, &t) && t.tick == 10);
    CHECK(t.elapsed_us == 181000 && s.stats.scans == 5 && s.stats.skipped == 5);
    CHECK(!plc_scan_begin(&s, base + 181000, &t));
}

int main(void)
{
    check_schedule();
    check_timers();
    return failures ? 1 : 0;
}
