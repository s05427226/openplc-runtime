/*
 * PLC program breakpoint manager (runtime side).
 *
 * The context below is the shared memory area between the debug server thread
 * and the loaded application (see plc_dbg_ctx.h). All mutation from this side
 * bumps bp_gen so the application shim can re-resolve its C function names.
 */

#include <string.h>
#include <stdbool.h>
#include <plc/plc_break.h>
#include <plc/pal/pal.h>

/* Called by the application hook while it is suspended; keeps the suspended
 * main thread from burning CPU. Safe to call from the loaded application. */
static void plc_dbg_yield_1ms(void)
{
    pal_sleep_ms(1);
}

plc_dbg_ctx_t g_plc_dbg_ctx =
{
    .magic        = PLC_DBG_CTX_MAGIC,
    .cmd          = PLC_DBG_CMD_NONE,
    .state        = PLC_DBG_ST_NO_DEBUG,
    .hit_id       = 0,
    .suspend_arm  = 0,
    .step_pending = 0,
    .attached     = 0,
    .bp_gen       = 0,
    .bp_count     = 0,
    .yield        = plc_dbg_yield_1ms,
};

plc_dbg_ctx_t *plc_dbg_ctx_get(void)
{
    return &g_plc_dbg_ctx;
}

void plc_dbg_ctrl_resume(void)
{
    /* A single-shot command; the app hook consumes it and clears cmd. */
    g_plc_dbg_ctx.cmd          = PLC_DBG_CMD_RUN;
    g_plc_dbg_ctx.step_pending = 0;
    g_plc_dbg_ctx.suspend_arm  = 0;
}

void plc_dbg_ctrl_step(void)
{
    if (PLC_DBG_ST_SUSPENDED == g_plc_dbg_ctx.state)
    {
        /* App hook is waiting: hand it the step command directly. */
        g_plc_dbg_ctx.cmd = PLC_DBG_CMD_STEP;
    }
    else
    {
        /* App is running: the next hook opportunity must break. */
        g_plc_dbg_ctx.step_pending = 1;
    }
}

void plc_dbg_ctrl_suspend(void)
{
    g_plc_dbg_ctx.suspend_arm = 1;
}

static void bp_changed(void)
{
    g_plc_dbg_ctx.bp_gen++;
}

static int bp_slot_find_free(void)
{
    if (g_plc_dbg_ctx.bp_count >= PLC_DBG_MAX_BP)
        return -1;
    return (int)g_plc_dbg_ctx.bp_count;
}

int plc_dbg_bp_add_st(uint32_t stmt_id)
{
    int slot = bp_slot_find_free();
    if (slot < 0)
        return -1;

    plc_dbg_bp_t *bp = &g_plc_dbg_ctx.bp[slot];
    memset(bp, 0, sizeof(*bp));
    bp->id      = stmt_id;
    bp->is_c    = PLC_DBG_BP_ST;
    bp->enabled = 1;

    g_plc_dbg_ctx.bp_count++;
    bp_changed();
    return 0;
}

int plc_dbg_bp_add_cfunc(const char *name, uint8_t name_len)
{
    if (NULL == name || 0 == name_len)
        return -1;
    if (name_len > PLC_DBG_BP_NAME_MAX)
        name_len = PLC_DBG_BP_NAME_MAX;

    /* Replace an existing breakpoint on the same function. */
    for (uint32_t i = 0; i < g_plc_dbg_ctx.bp_count; i++)
    {
        plc_dbg_bp_t *bp = &g_plc_dbg_ctx.bp[i];
        if (PLC_DBG_BP_CFUNC == bp->is_c && bp->name_len == name_len &&
            0 == memcmp(bp->name, name, name_len))
        {
            bp->enabled = 1;
            bp_changed();
            return 0;
        }
    }

    int slot = bp_slot_find_free();
    if (slot < 0)
        return -1;

    plc_dbg_bp_t *bp = &g_plc_dbg_ctx.bp[slot];
    memset(bp, 0, sizeof(*bp));
    bp->is_c     = PLC_DBG_BP_CFUNC;
    bp->name_len = name_len;
    memcpy(bp->name, name, name_len);
    /* enabled stays 0 until the app shim resolves the name; it then also
     * fills in id = PLC_DBG_CFUNC_FLAG | function table index. */
    bp->enabled  = 0;

    g_plc_dbg_ctx.bp_count++;
    bp_changed();
    return 0;
}

int plc_dbg_bp_del_st(uint32_t stmt_id)
{
    uint32_t w = 0;

    for (uint32_t r = 0; r < g_plc_dbg_ctx.bp_count; r++)
    {
        plc_dbg_bp_t *bp = &g_plc_dbg_ctx.bp[r];
        bool drop = (PLC_DBG_BP_ST == bp->is_c) &&
                    (PLC_DBG_BP_ALL == stmt_id || bp->id == stmt_id);
        if (!drop)
            g_plc_dbg_ctx.bp[w++] = *bp;
    }

    if (w != g_plc_dbg_ctx.bp_count)
    {
        g_plc_dbg_ctx.bp_count = w;
        bp_changed();
    }
    return 0;
}

int plc_dbg_bp_del_cfunc(const char *name, uint8_t name_len)
{
    uint32_t w = 0;

    for (uint32_t r = 0; r < g_plc_dbg_ctx.bp_count; r++)
    {
        plc_dbg_bp_t *bp = &g_plc_dbg_ctx.bp[r];
        bool drop;
        if (PLC_DBG_BP_CFUNC != bp->is_c)
        {
            drop = false;
        }
        else if (0 == name_len)
        {
            drop = true; /* clear all C function breakpoints */
        }
        else
        {
            uint8_t len = bp->name_len < name_len ? bp->name_len : name_len;
            drop = (bp->name_len == name_len) && (0 == memcmp(bp->name, name, len));
        }
        if (!drop)
            g_plc_dbg_ctx.bp[w++] = *bp;
    }

    if (w != g_plc_dbg_ctx.bp_count)
    {
        g_plc_dbg_ctx.bp_count = w;
        bp_changed();
    }
    return 0;
}
