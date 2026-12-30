#include <plc_runtime.h>
#include <plc_app_default.h>
#include <plc_file.h>
#include <plc_incident.h>
#include <plc_config.h>
#include <plc/pal/pal.h>
#include <plc/plc_break.h>
#include <plc/plc_dbg.h>
#include <plc/plc_diag.h>
#include <plc/plc_hw.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

uint8_t plc_state = PLC_STATE_STOPED;
static pal_mutex_t boundary;
static bool debug_mode, sampled, in_scan, stop_after_scan, program_debug;
static uint8_t pending;
static bool result;
static plc_scan_t schedule;
static plc_scan_time_t *app_time;

void plc_runtime_lock(void)   { pal_mutex_lock(&boundary); }
void plc_runtime_unlock(void) { pal_mutex_unlock(&boundary); }

bool is_in_dbg_mode(void)
{
    plc_runtime_lock();
    bool mode = debug_mode || program_debug;
    plc_runtime_unlock();
    return mode;
}

/* The hook runs on the scan thread and yields only while suspended. Keep
 * ownership of the scan, but allow the client to inspect it or request a
 * stop. Detaching also prevents a second breakpoint in the same run. */
static void hook_yield(void)
{
    plc_dbg_ctx_t *ctx = plc_dbg_ctx_get();
    if (!in_scan) {
        /* Initialization cannot wait for the client that requested START. */
        ctx->cmd = PLC_DBG_CMD_RUN;
        return;
    }
    plc_runtime_unlock();
    pal_sleep_ms(1);
    plc_runtime_lock();
    if (pending || plc_dbg_jmpr_get()) {
        ctx->attached = 0;
        plc_dbg_ctrl_resume();
    }
}

bool plc_runtime_init(void)
{
    if (pal_mutex_init(&boundary) != PAL_OK)
        return false;
    plc_dbg_ctx_get()->yield = hook_yield;
    return true;
}

static void detach(void)
{
    plc_dbg_ctx_t *ctx = plc_dbg_ctx_get();
    ctx->attached = ctx->suspend_arm = ctx->step_pending = 0;
    ctx->cmd = PLC_DBG_CMD_NONE;
    ctx->state = PLC_DBG_ST_NO_DEBUG;
    ctx->hit_id = 0;
}

/* A C function index is local to the loaded image, even for the same name. */
static void reset_bindings(void)
{
    plc_dbg_ctx_t *ctx = plc_dbg_ctx_get();
    for (uint32_t i = 0; i < ctx->bp_count; ++i) {
        if (ctx->bp[i].is_c == PLC_DBG_BP_CFUNC) {
            ctx->bp[i].resolved = ctx->bp[i].enabled = 0;
            ctx->bp[i].id = 0;
        }
    }
    ++ctx->bp_gen;
}

plc_scan_stats_t plc_runtime_stats(void)
{
    plc_runtime_lock();
    plc_scan_stats_t stats = schedule.stats;
    plc_runtime_unlock();
    return stats;
}

/* Only resolve symbols against the successfully activated library. */
static void start_schedule(void)
{
    const unsigned long long *period = get_app_sym("common_ticktime__");
    app_time = get_app_sym("plc_scan_time__");
    plc_scan_reset(&schedule, period ? *period : 0);
    plc_incident_start(plc_curr_app);
}

static bool start_callback(plc_app_abi_t *app)
{
    char arg[16 + 2 * sizeof(uintptr_t)];
    char *argv[] = { (char *)"plc_app", arg, NULL };
    snprintf(arg, sizeof arg, "--dbg-ctx=0x%" PRIxPTR, (uintptr_t)plc_dbg_ctx_get());
    if (app->start(2, argv) != 0) {
        detach();
        set_plc_diag_flag(PLC_DIAG_ERR_APP_CRIT, true);
        return false;
    }
    set_plc_diag_flag(PLC_DIAG_ERR_APP_CRIT, false);
    return true;
}

static bool plc_app_start(void)
{
    if (plc_state == PLC_STATE_STARTED)
        return true;
    if (debug_mode || plc_curr_app == &plc_app_default || !plc_iom_test_hw())
        return false;
    if (!start_callback(plc_curr_app))
        return false;
    if (!plc_iom_start()) {
        detach();
        plc_curr_app->stop();
        set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, true);
        return false;
    }
    start_schedule();
    program_debug = false;
    plc_state = PLC_STATE_STARTED;
    return true;
}

static bool plc_app_stop(void)
{
    if (plc_state == PLC_STATE_STOPED)
        return true;
    plc_incident_stop();
    plc_iom_stop();
    detach();
    bool ok = plc_curr_app->stop() == 0;
    app_time = NULL;
    plc_state = PLC_STATE_STOPED;
    if (!ok)
        set_plc_diag_flag(PLC_DIAG_ERR_APP_CRIT, true);
    return ok;
}

/* No scan or debugger may see the candidate's partitions before commit.
 * The registry uses PLC_APP for checking, and plc_curr_app for transfers. */
static bool install(bool download)
{
    pal_dl_t lib = {0};
    char filename[40], previous[40];
    bool resume = !debug_mode && plc_state == PLC_STATE_STARTED;
#if defined(PLC_PLATFORM_rtthread) || defined(PLC_PLATFORM_baremetal)
    /* A downloaded file cannot replace code linked into the firmware. */
    if (download)
        goto abort;
#endif
    if (!plc_app_stop())
        goto abort;

    get_so_file(previous);
    if (download) {
        if (!plc_file_stage(filename))
            goto abort;
    } else {
        strcpy(filename, previous);
    }

    plc_app_abi_t *app = get_entry(&lib, filename);
    if (!plc_app_is_valid(app) || app == plc_curr_app) {
        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, true);
        goto abort;
    }
    plc_app_cstartup(app);
    PLC_APP = app;
    plc_loc_tbl_t *old_table = plc_iom.l_tab;
    uint16_t old_begin = plc_iom.m_begin, old_end = plc_iom.m_end;
    if (!plc_iom_check_and_sort()) {
        set_plc_diag_flag(PLC_DIAG_ERR_LOCATION, true);
        goto restore;
    }
    if (download) {
        /* Never enable field I/O for a stopped download. Exercise the
         * candidate's startup before acknowledging it, then keep it stopped. */
        reset_bindings();
        if (!plc_iom_test_hw() || !start_callback(app))
            goto restore;
        if (!resume) {
            detach();
            if (app->stop() != 0) {
                set_plc_diag_flag(PLC_DIAG_ERR_APP_CRIT, true);
                goto restore;
            }
        }
        if (resume && !plc_iom_start()) {
            detach();
            app->stop();
            set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, true);
            goto restore;
        }
        if (!plc_file_commit()) {
            if (resume) {
                plc_iom_stop();
                detach();
                app->stop();
            }
            goto restore;
        }
    }

    plc_curr_app = app;
    plc_app_activate(&lib);
    if (download && strlen(previous) > 32)
        pal_remove(previous);
    set_plc_diag_flag(PLC_DIAG_ERR_INVALID, false);
    set_plc_diag_flag(PLC_DIAG_ERR_LOCATION, false);
    if (resume) {
        start_schedule();
        plc_state = PLC_STATE_STARTED;
    }
    return true;

restore:
    reset_bindings();
    PLC_APP = plc_curr_app;
    plc_iom.l_tab = old_table;
    plc_iom.m_begin = old_begin;
    plc_iom.m_end = old_end;
abort:
    if (lib.handle)
        pal_dl_close(&lib);
    if (download)
        plc_file_abort();
    return false;
}

bool plc_app_boot(void)
{
    return install(false);
}

/* Exactly one debug connection owns this synchronous mailbox. The socket
 * thread never runs a lifecycle callback or closes a loaded library. */
bool plc_runtime_request(uint8_t command)
{
    if (command == DBG_CMD_START && plc_state == PLC_STATE_STARTED)
        return true;
    pending = command;
    while (pending) {
        plc_runtime_unlock();
        pal_sleep_ms(1);
        plc_runtime_lock();
    }
    return result;
}

/* Called by the diagnostic output driver inside plc_iom_set(). */
void plc_runtime_stop_after_scan(bool debug)
{
    stop_after_scan = true;
    program_debug |= debug;
}

uint32_t plc_runtime_cycle(void)
{
    plc_scan_time_t time;
    plc_runtime_lock();
    bool mode = plc_dbg_jmpr_get();
    bool changed = !sampled || mode != debug_mode;
    sampled = true;
    debug_mode = mode;
    if (mode && plc_state == PLC_STATE_STARTED)
        plc_app_stop();
    if (pending) {
        switch (pending) {
        case DBG_CMD_START: result = plc_app_start(); break;
        case DBG_CMD_STOP: result = plc_app_stop(); break;
        case DBG_CMD_DOWNLOAD_STATUS: result = install(true); break;
        default: result = false; break;
        }
        pending = 0;
    } else if (changed) {
        if (!mode)
            plc_app_start();
    } else if (plc_state == PLC_STATE_STARTED &&
               plc_scan_begin(&schedule, pal_time_us(), &time)) {
        in_scan = true;
        plc_iom_tick();
        plc_iom_poll();
        if (!plc_iom_get())
            set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, true);
        if (app_time)
            *app_time = time;
        plc_curr_app->run();
        if (!plc_iom_set())
            set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, true);
        plc_incident_scan(time.tick);
        plc_scan_end(&schedule, pal_time_us());
        in_scan = false;
        if (stop_after_scan) {
            stop_after_scan = false;
            plc_app_stop();
        }
    }
    uint32_t delay = plc_state == PLC_STATE_STARTED
        ? plc_scan_delay(&schedule, pal_time_us()) : PLC_CONTROL_US;
    plc_runtime_unlock();
    return delay;
}
