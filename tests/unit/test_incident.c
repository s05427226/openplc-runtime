/* Offline scan integration. The application, clocks and I/O are synthetic.
 * A private directory and real PAL writer exercise the on-disk contract. */
#include <plc_incident.h>
#include <plc_app_default.h>
#include <plc_runtime.h>
#include <plc/pal/pal.h>
#include <plc/plc_dbg.h>
#include <plc/ib/ib_can.h>
#include <stdatomic.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#define rmdir _rmdir
#else
#include <unistd.h>
#endif

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "incident test failed at line %d: %s\n", __LINE__, #x); \
    exit(1); } } while (0)
#define HEAD "version=1\nenabled=1\n"
#define SETTINGS "period_ms=10\npre_ms=20\npost_ms=20\nmax_events=8\n"
#define ONE "point=Trip,BOOL,%MX0.0\ntrigger=Trip,rising\n"
#define INSTANT HEAD "period_ms=1\npre_ms=0\npost_ms=0\nmax_events=8\n" ONE
#define CSV(n) "incidents/incident-v1-0" #n "/event.csv"

static uint64_t now;
static unsigned wall_calls, runs;
static bool jumper, bad_wall, fail_rename;
static atomic_uint hold_writer, waiting;
static uint8_t trip, other_trip, level;
static int16_t speed;
static float pressure;
static plc_app_abi_t app;
static uint32_t addresses[] = {0, 1, 2}, weights[4];
static plc_loc_dsc_t locations[] = {
    { &pressure, PLC_LT_M, PLC_LSZ_D, 1, &addresses[2], 0 },
    { &trip, PLC_LT_M, PLC_LSZ_X, 1, &addresses[0], 0 },
    { &speed, PLC_LT_M, PLC_LSZ_W, 1, &addresses[1], 0 }
};
static plc_loc_tbl_t table[] = { locations, locations + 1, locations + 2, locations + 1 };

uint64_t incident_now(void) { return now; }
int incident_wall(pal_timeval_t *tv, void *tz)
{
    (void)tz;
    ++wall_calls;
    tv->tv_sec = 1700000000 + now / 1000000;
    tv->tv_usec = now % 1000000;
    return bad_wall ? PAL_FAIL : PAL_OK;
}
int incident_rename(const char *from, const char *to)
{
    if (hold_writer) {
        waiting = 1;
        while (hold_writer)
            pal_sleep_ms(1);
    }
    return fail_rename ? PAL_FAIL : pal_rename(from, to);
}
bool plc_dbg_jmpr_get(void) { return jumper; }
int gpio_init(void) { return 0; }
int gpio_read(int pin, int io) { abort(); }
int gpio_write(int pin, int value, int io) { abort(); }
ib_can_if_t *ib_can_default_if(void) { return ib_can_loopback_if(); }
void set_plc_diag_flag(uint32_t flag, bool on) { CHECK(!on); }
void *get_app_sym(const char *name)
{
    static unsigned long long period = 1000000;
    return strcmp(name, "common_ticktime__") ? NULL : &period;
}
plc_app_abi_t *get_entry(pal_dl_t *lib, const char *name) { abort(); }
void plc_app_activate(pal_dl_t *lib) { abort(); }
static int start(int argc, char **argv) { return 0; }
static int stop(void) { return 0; }
static void run(void)
{
    ++runs;
    *(uint8_t *)locations[1].v_buf = level;
    speed = (int16_t)((int)(now / 1000) - 60);
    pressure = (float)(now / 1000) + 0.25f;
}

static void begin(void)
{
    jumper = false;
    plc_runtime_cycle();
    CHECK(plc_state == PLC_STATE_STARTED);
}
static void end(void)
{
    jumper = true;
    plc_runtime_cycle();
    CHECK(plc_state == PLC_STATE_STOPED);
}
static void step(unsigned ms, bool high)
{
    unsigned before = runs;
    now = ms * 1000ULL;
    level = high;
    plc_runtime_cycle();
    CHECK(runs == before + 1);
}

static void put(const char *path, const char *s, size_t n)
{
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(s, 1, n, f) == n && fclose(f) == 0);
}
static void configure(const char *text)
{
    put("incident.conf", text, strlen(text));
}
static void read_file(const char *path, char *buf, size_t capacity)
{
    FILE *f = fopen(path, "rb");
    CHECK(f);
    size_t n = fread(buf, 1, capacity, f);
    CHECK(n < capacity && !ferror(f) && !fclose(f));
    buf[n] = 0;
}

static void disabled_and_invalid(void)
{
    CHECK(plc_incident_init()); /* missing */
    begin(); step(0, false); step(1, true); end();
    CHECK(plc_incident_shutdown());
    configure("version=1\r\nenabled=0\r\n");
    CHECK(plc_incident_init());
    begin(); step(2, false); step(3, true); end();
    CHECK(plc_incident_shutdown());
    const char *bad[] = {
        "", "version=2\nenabled=0\n", HEAD, HEAD SETTINGS, HEAD ONE,
        HEAD SETTINGS ONE "unexpected=1\n", HEAD SETTINGS ONE "version=1\n",
        HEAD SETTINGS ONE "point=Trip,BOOL,%MX0.1\n",
        HEAD SETTINGS ONE "point=Alias,BOOL,%MX0.0\n",
        HEAD SETTINGS ONE "point=Speed,INT,%MD0.1\n",
        HEAD SETTINGS ONE "point==formula,INT,%MW0.1\n",
        HEAD SETTINGS ONE "point=X,REAL,%MD65536.1\n",
        HEAD SETTINGS ONE "point=X,REAL,%MD0.4294967296\n",
        HEAD SETTINGS ONE "point=X,REAL,%MD0.1.2.3.4.5.6.7.8.9\n",
        HEAD SETTINGS ONE "point=X,REAL,%MD0.1.\n",
        HEAD SETTINGS "point=Trip,INT,%MW0.1\ntrigger=Trip,rising\n",
        HEAD SETTINGS "point=X,BOOL,%MX0.0\ntrigger=Trip,rising\n",
        HEAD SETTINGS "point=Trip,BOOL,%MX0.0\ntrigger=Trip,high\n",
        HEAD ONE "period_ms=0\npre_ms=1\npost_ms=1\nmax_events=1",
        HEAD ONE "period_ms=1\npre_ms=2047\npost_ms=1\nmax_events=1",
        HEAD ONE "period_ms=1\npre_ms=-1\npost_ms=1\nmax_events=1",
        HEAD ONE "period_ms=1\npre_ms=0\npost_ms=1x\nmax_events=1",
        HEAD ONE "period_ms=1\npre_ms=0\npost_ms=0\nmax_events=33",
        HEAD ONE "period_ms=4294967297\npre_ms=0\npost_ms=1\nmax_events=1"
    };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        configure(bad[i]);
        CHECK(!plc_incident_init());
    }
    char large[4097];
    memset(large, '#', sizeof large);
    put("incident.conf", large, sizeof large);
    CHECK(!plc_incident_init());
    put("incident.conf", INSTANT, sizeof INSTANT); /* embedded NUL */
    CHECK(!plc_incident_init());
    strcpy(large, INSTANT);
    for (int i = 1; i <= 16; ++i) {
        size_t used = strlen(large);
        snprintf(large + used, sizeof large - used, "point=P%d,BOOL,%%MX0.%d\n", i, i);
    }
    configure(large);
    CHECK(!plc_incident_init());
    begin(); step(4, false); step(5, true); end();
    CHECK(!wall_calls && plc_incident_shutdown());
    CHECK(!fopen(CSV(1), "rb"));
}

static void example(const char *example_dir, bool emit)
{
    char path[1024], data[4097], expected[4097];
    snprintf(path, sizeof path, "%s/incident.conf.example", example_dir);
    read_file(path, data, sizeof data);
    configure(data);
    CHECK(plc_incident_init());
    begin();
    for (unsigned i = 0; i <= 50; i += 10)
        step(i, i == 50); /* ring has wrapped, exact left boundary at 30 */
    step(55, false);
    step(56, true); /* ignored rising edge */
    step(60, true);
    step(70, false); /* inclusive right boundary */
    step(80, false);
    end();
    CHECK(plc_incident_shutdown());
    plc_incident_stats_t s = plc_incident_stats();
    CHECK(s.written == 1 && s.ignored_edges == 1 && !s.write_errors && !s.dropped_scans);
    read_file(CSV(1), data, sizeof data);
    CHECK(strstr(data, ",-20000,0,31,Trip,BOOL,0,unknown,window\r\n"));
    CHECK(strstr(data, ",0,2,51,Speed,INT,-10,unknown,window\r\n"));
    CHECK(strstr(data, ",20000,4,71,Pressure,REAL,70.25,unknown,window\r\n"));
    if (!emit) {
        snprintf(path, sizeof path, "%s/event.csv", example_dir);
        read_file(path, expected, sizeof expected);
        CHECK(!strcmp(data, expected));
    }
}

static void lifecycle(void)
{
    configure(HEAD SETTINGS ONE);
    CHECK(plc_incident_init());
    locations[1].proto = 7; /* missing exact location */
    begin(); step(90, false); step(91, true); end();
    locations[1].proto = 0;
    app.l_sz = 4; /* ambiguous */
    CHECK(plc_iom_check_and_sort());
    begin(); step(92, false); step(93, true); end();
    app.l_sz = 3;
    CHECK(plc_iom_check_and_sort());
    CHECK(plc_incident_stats().bind_errors == 2);

    begin();
    step(100, true); /* first level is a baseline */
    step(110, false);
    step(120, false);
    step(135, true); /* off cadence, only 120 is inside the pre-window */
    step(140, false);
    step(145, false);
    end(); /* truncate active window */
    locations[1].v_buf = &other_trip;
    begin();
    step(150, false);
    bad_wall = true;
    step(151, true); /* forced even though 10 ms have not elapsed */
    bad_wall = false;
    step(175, true); /* too late, not part of this event */
    end();
    CHECK(plc_incident_shutdown());
    locations[1].v_buf = &trip;
    char data[4096];
    read_file(CSV(2), data, sizeof data);
    CHECK(strstr(data, ",-15000,0,21,Trip,BOOL,0,unknown,stop\r\n"));
    CHECK(strstr(data, ",0,1,36,Trip,BOOL,1,unknown,stop\r\n"));
    CHECK(strstr(data, ",10000,2,46,Trip,BOOL,0,unknown,stop\r\n"));
    CHECK(!strstr(data, ",-25000,"));
    read_file(CSV(3), data, sizeof data);
    CHECK(strstr(data, ",-1000,0,1,Trip,BOOL,0,unknown,window\r\n"));
    CHECK(strstr(data, ",rising,,0,1,2,Trip,BOOL,1,unknown,window\r\n"));
    CHECK(!strstr(data, ",24000,") && plc_incident_stats().clock_errors == 1);
}

static void blocked_writer(void)
{
    unsigned before = plc_incident_stats().dropped_scans;
    configure(INSTANT);
    hold_writer = 1;
    CHECK(plc_incident_init());
    begin();
    step(200, false);
    step(201, true);
    uint64_t deadline = pal_time_ms() + 2000;
    while (!waiting && pal_time_ms() < deadline)
        pal_sleep_ms(1);
    CHECK(waiting);
    step(202, false);
    step(203, true);
    step(204, false);
    step(205, true);
    end();
    CHECK(plc_incident_stats().lost_triggers == 1);
    CHECK(plc_incident_stats().dropped_scans == before + 2);
    hold_writer = 0;
    CHECK(plc_incident_shutdown());
    CHECK(plc_incident_stats().written == 5);
}

static void output_failures(void)
{
    fail_rename = true;
    CHECK(plc_incident_init());
    begin(); step(300, false); step(301, true); end();
    CHECK(plc_incident_shutdown());
    CHECK(plc_incident_stats().write_errors == 1 && !fopen(CSV(6), "rb"));
    fail_rename = false;
    put("incidents/incident-v1-07", "kept", 4);
    configure(HEAD "period_ms=10\npre_ms=0\npost_ms=0\nmax_events=8\n"
              "point=Trip,BOOL,%MX0.0\ntrigger=Trip,falling\n");
    CHECK(plc_incident_init());
    begin(); step(310, true); step(311, false); step(312, true); step(313, false); end();
    CHECK(plc_incident_shutdown());
    plc_incident_stats_t s = plc_incident_stats();
    CHECK(s.written == 6 && s.full == 1 && s.write_errors == 1);
    char data[4096];
    read_file(CSV(8), data, sizeof data);
    CHECK(strstr(data, ",falling,1700000000311000,0,0,2,Trip,BOOL,0,unknown,window\r\n"));
    read_file("incidents/incident-v1-07", data, sizeof data);
    CHECK(!strcmp(data, "kept"));
    read_file(CSV(1), data, sizeof data);
    CHECK(strstr(data, ",20000,4,71,Pressure,REAL,70.25,unknown,window\r\n"));
}

static void maximum_window(void)
{
    /* Real directory failure, then exactly 16 points and 2048 frames. */
    put("incidents", "kept", 4);
    configure(INSTANT);
    CHECK(plc_incident_init());
    begin(); step(320, false); step(321, true); end();
    CHECK(plc_incident_shutdown());
    CHECK(plc_incident_stats().write_errors == 2);
    char buf[1024];
    read_file("incidents", buf, sizeof buf);
    CHECK(!strcmp(buf, "kept") && !remove("incidents"));

    const struct {
        const char *type;
        unsigned size;
        void *data;
        const char *expected;
    } values[] = {
        {"BOOL",  PLC_LSZ_X, &trip, "0"},
        {"SINT",  PLC_LSZ_B, &(int8_t){INT8_MIN}, "-128"},
        {"USINT", PLC_LSZ_B, &(uint8_t){UINT8_MAX}, "255"},
        {"BYTE",  PLC_LSZ_B, &(uint8_t){7}, "7"},
        {"INT",   PLC_LSZ_W, &(int16_t){INT16_MIN}, "-32768"},
        {"UINT",  PLC_LSZ_W, &(uint16_t){UINT16_MAX}, "65535"},
        {"WORD",  PLC_LSZ_W, &(uint16_t){19}, "19"},
        {"DINT",  PLC_LSZ_D, &(int32_t){INT32_MIN}, "-2147483648"},
        {"UDINT", PLC_LSZ_D, &(uint32_t){UINT32_MAX}, "4294967295"},
        {"DWORD", PLC_LSZ_D, &(uint32_t){21}, "21"},
        {"REAL",  PLC_LSZ_D, &(float){-0.25f}, "-0.25"},
        {"LINT",  PLC_LSZ_L, &(int64_t){INT64_MIN}, "-9223372036854775808"},
        {"ULINT", PLC_LSZ_L, &(uint64_t){UINT64_MAX}, "18446744073709551615"},
        {"LWORD", PLC_LSZ_L, &(uint64_t){42}, "42"},
        {"LREAL", PLC_LSZ_L, &(double){0.125}, "0.125"},
        {"LREAL", PLC_LSZ_L, &(double){-INFINITY}, "-inf"}
    };
    strcpy(buf, HEAD "period_ms=1\npre_ms=1023\npost_ms=1024\nmax_events=1\ntrigger=P0,change\n");
    plc_loc_tbl_t all[16];
    plc_loc_dsc_t item[16];
    uint32_t addr[16], weight[16];
    for (unsigned i = 0; i < 16; ++i) {
        addr[i] = i;
        item[i] = (plc_loc_dsc_t){values[i].data, PLC_LT_M, values[i].size, 1, &addr[i], 0};
        all[i] = &item[i];
        size_t used = strlen(buf);
        snprintf(buf + used, sizeof buf - used, "point=P%u,%s,%%M%c0.%u\n",
                 i, values[i].type, "XBWDL"[values[i].size], i);
    }
    app.l_tab = all;
    app.w_tab = weight;
    app.l_sz = 16;
    CHECK(plc_iom_check_and_sort());
    configure(buf);
    CHECK(plc_incident_init());
    begin();
    for (unsigned ms = 400; ms <= 3624; ++ms)
        step(ms, ms >= 2600);
    end();
    CHECK(plc_incident_shutdown());
    FILE *f = fopen(CSV(1), "rb");
    CHECK(f && fgets(buf, sizeof buf, f));
    unsigned rows = 0;
    while (fgets(buf, sizeof buf, f)) {
        unsigned i = rows % 16;
        if (rows < 16) {
            char suffix[96];
            snprintf(suffix, sizeof suffix, ",-1023000,0,1178,P%u,%s,%s,unknown,window\r\n",
                     i, values[i].type, values[i].expected);
            CHECK(strstr(buf, suffix));
        }
        if (rows == 1023 * 16)
            CHECK(strstr(buf, ",0,1023,2201,P0,BOOL,1,unknown,window\r\n"));
        if (rows == 2048 * 16 - 1)
            CHECK(strstr(buf, ",1024000,2047,3225,P15,LREAL,-inf,unknown,window\r\n"));
        ++rows;
    }
    CHECK(rows == 2048 * 16 && !ferror(f) && !fclose(f));
    CHECK(!remove("incident.conf") && !remove(CSV(1)) && !rmdir("incidents/incident-v1-01"));
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 || (argc == 3 && !strcmp(argv[2], "--example")));
    bool emit = argc == 3;
    char dir[64];
    snprintf(dir, sizeof dir, "incident-test-%u", (unsigned)pal_get_pid());
    CHECK(pal_mkdir(dir) == PAL_OK && !chdir(dir));
    CHECK(plc_runtime_init());
    plc_iom_init();
    app = plc_app_default;
    app.l_sz = 3;
    app.l_tab = table;
    app.w_tab = weights;
    app.run = run;
    app.start = start;
    app.stop = stop;
    PLC_APP = plc_curr_app = &app;
    CHECK(plc_iom_check_and_sort());
    if (!emit)
        disabled_and_invalid();
    example(argv[1], emit);
    if (emit) {
        printf("%s/" CSV(1) "\n", dir);
        return 0;
    }
    lifecycle();
    blocked_writer();
    output_failures();
    CHECK(!remove("incident.conf"));
    for (unsigned i = 1; i <= 8; ++i) {
        char path[80];
        if (i == 7) {
            CHECK(!remove("incidents/incident-v1-07"));
            continue;
        }
        snprintf(path, sizeof path, "incidents/incident-v1-%02u/event.csv%s",
                 i, i == 6 ? ".part" : "");
        CHECK(!remove(path));
        *strrchr(path, '/') = 0;
        CHECK(!rmdir(path));
    }
    CHECK(!rmdir("incidents"));
    maximum_window();
    CHECK(!rmdir("incidents") && !chdir("..") && !rmdir(dir));
    return 0;
}
