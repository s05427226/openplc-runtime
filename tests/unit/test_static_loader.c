#include <plc/pal/pal_static.h>
#include <plc_runtime.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Static loader check failed at line %d: %s\n", __LINE__, #expr); \
    return 1; } } while (0)

static plc_app_abi_t legacy, timed;
static unsigned calls;
static plc_scan_time_t clock_data;
static const unsigned long long period = 20000000;
static plc_app_abi_t *first(void) { ++calls; return &legacy; }
static plc_app_abi_t *second(void) { ++calls; return &timed; }

const pal_static_app_t plc_static_apps[] = {
    {"userapp", first, NULL, NULL},
    {"timed", second, &period, &clock_data},
    {"broken", NULL, NULL, NULL},
    {0}
};

int main(void)
{
    pal_dl_t candidate = {0};
    CHECK(pal_dl_sym(&candidate, "__entry") == NULL);
    CHECK(!get_entry(&candidate, "missing.rbl"));
    CHECK(!get_entry(&candidate, "broken.elf"));
    CHECK(!get_entry(&candidate, "userapp-old.rbl"));
    CHECK(!candidate.handle && !calls);
    CHECK(get_entry(&candidate, "userapp.rbl") == &legacy && calls == 1);
    CHECK(pal_dl_sym(&candidate, NULL) == NULL);
    plc_app_activate(&candidate);
    CHECK(!candidate.handle && get_app_sym("common_ticktime__") == NULL);
    CHECK(get_app_sym("plc_scan_time__") == NULL);
    CHECK(get_app_sym("unknown") == NULL);
    CHECK(get_entry(&candidate, "dir/timed.elf") == &timed && calls == 2);
    CHECK(get_app_sym("plc_scan_time__") == NULL);
    plc_app_activate(&candidate);
    CHECK(get_app_sym("common_ticktime__") == &period);
    CHECK(get_app_sym("plc_scan_time__") == &clock_data);
    CHECK(get_app_sym("__entry_extra") == NULL);
    CHECK(pal_dl_open(&candidate, "userapp") == PAL_OK);
    pal_dl_close(&candidate);
    CHECK(!candidate.handle && !pal_dl_sym(&candidate, "__entry"));
    return 0;
}
