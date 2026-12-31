/* Empty I/O registry and synthetic app. No boot, device or library loading. */
#include "debug_fixture.h"
#include <plc/plc_diag.h>
#include <plc/plc_network.h>
#include <plc/plc_iom.h>
#include <plc_app_default.h>

const plc_io_metods_t plc_iom_registry[1] = {{0}};
const uint8_t plc_iom_reg_sz = 0;
uint8_t mid_from_pid(uint16_t proto) { abort(); }
plc_app_abi_t app;
uint8_t sample[SAMPLE_MAX];
unsigned long sample_size;
unsigned registered, resumed;
static uint32_t variable;

int set_network(const char *name, int32_t ip, int32_t mask, int32_t gw) { abort(); }
void plc_rtc_dt_set(struct timeval *tv, struct timezone *tz) { abort(); }
void plc_boot_mode_enter(void) { abort(); }
void plc_backup_invalidate(void) { abort(); }
void set_plc_diag_flag(uint32_t flag, bool on) { REQUIRE(!on); }
bool plc_dbg_jmpr_get(void) { return false; }
plc_app_abi_t *get_entry(pal_dl_t *lib, const char *path) { abort(); }
void plc_app_activate(pal_dl_t *lib) { abort(); }

static const void *variable_ptr(uint32_t idx, uint8_t *size)
{
    *size = sizeof variable;
    return idx == 7 ? &variable : NULL;
}

void *get_app_sym(const char *name)
{
    return !strcmp(name, "dbg_var_ptr") ? (void *)variable_ptr : NULL;
}

static int get_data(unsigned long *tick, unsigned long *size, void **data)
{
    *tick = TICK;
    *size = sample_size;
    *data = sample;
    return sample_size > SAMPLE_MAX;
}

static void reset(void) { registered = 0; }
static void resume(void) { ++resumed; }

static void register_var(int idx, void *force)
{
    REQUIRE(idx == (int)registered++);
    REQUIRE((force != NULL) == (idx % 2));
    if (force) {
        int value;
        memcpy(&value, force, 4);
        REQUIRE(value == idx);
    }
}

/* Mixed subscriptions and four-byte forces followed by an ordering fence. */
size_t make_set_v(uint8_t *request)
{
    request[0] = DBG_CMD_SET_V;
    uint32_t len = VARIABLES * 7;
    memcpy(request + 1, &len, 4);
    size_t pos = 5;
    for (int i = 0; i < VARIABLES; ++i) {
        memcpy(request + pos, &i, 4);
        pos += 4;
        request[pos++] = i % 2 ? 4 : 0;
        if (i % 2) {
            memcpy(request + pos, &i, 4);
            pos += 4;
        }
    }
    request[pos++] = DBG_CMD_IDLE;
    return pos;
}

void debug_fixture_init(void)
{
    REQUIRE(plc_runtime_init());
    plc_iom_init();
    for (size_t i = 0; i < sizeof sample; ++i)
        sample[i] = (uint8_t)(i * 17 + i / 256);
    app = plc_app_default;
    app.dbg_data_get = get_data;
    app.dbg_vars_reset = reset;
    app.dbg_var_register = register_var;
    app.dbg_resume = resume;
    plc_curr_app = PLC_APP = &app;
    plc_runtime_cycle();
    REQUIRE(plc_state == PLC_STATE_STARTED);
}
