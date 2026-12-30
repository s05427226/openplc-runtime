#ifndef _PLC_DBG_CTX_H_
#define _PLC_DBG_CTX_H_

/*
 * Shared PLC program debug context.
 *
 * The runtime owns one instance (plc_break.c). Its address is handed to the
 * loaded application at start time (see plc_app_start(), argv[1]), where the
 * debug shim (app_debug_shim.c) keeps the pointer and implements the actual
 * hooks. The debug server thread (plc_dbg.c) mutates the control fields in
 * response to client commands, the application hook consumes them.
 *
 * The scan owner holds the runtime mutex during hooks. A suspended hook
 * calls yield to let the debugger acquire it between command checks.
 */

#include <stdint.h>

#define PLC_DBG_CTX_MAGIC   0x50444247u /* "PDBG" */

/* One-shot commands written by the debug server, consumed by the app hook. */
#define PLC_DBG_CMD_NONE    0u
#define PLC_DBG_CMD_RUN     1u /* resume the suspended application            */
#define PLC_DBG_CMD_STEP    2u /* resume, breaking again at the next hook     */

/* Application debug state, reported to the debug client. */
#define PLC_DBG_ST_NO_DEBUG  0u /* application loaded without debug support   */
#define PLC_DBG_ST_RUNNING   1u
#define PLC_DBG_ST_SUSPENDED 2u /* stopped at a breakpoint / step / suspend   */

/* Breakpoint kinds. */
#define PLC_DBG_BP_ST       0u /* ST statement, id = statement index          */
#define PLC_DBG_BP_CFUNC    1u /* C function, id = PLC_DBG_CFUNC_FLAG | index into
                                  the application function table (resolved by
                                  the shim from the bp name at attach time)    */

#define PLC_DBG_CFUNC_FLAG  0x80000000u

#define PLC_DBG_BP_ALL      0xFFFFFFFFu

#define PLC_DBG_MAX_BP      32u
#define PLC_DBG_BP_NAME_MAX 48u

typedef struct
{
    uint32_t id;                /* ST statement id, or PLC_DBG_CFUNC_FLAG|idx */
    uint8_t  is_c;              /* PLC_DBG_BP_ST / PLC_DBG_BP_CFUNC           */
    uint8_t  enabled;
    uint8_t  resolved;          /* cfunc bp: name matched a function          */
    uint8_t  name_len;
    char     name[PLC_DBG_BP_NAME_MAX]; /* cfunc bp: function name            */
} plc_dbg_bp_t;

typedef struct
{
    volatile uint32_t magic;

    volatile uint32_t cmd;      /* PLC_DBG_CMD_x, cleared by the consumer     */
    volatile uint32_t state;    /* PLC_DBG_ST_x, written by the app hook      */
    volatile uint32_t hit_id;   /* id of the statement/function that hit      */

    volatile uint8_t  suspend_arm; /* break at the next hook opportunity      */
    volatile uint8_t  step_pending;
    volatile uint8_t  attached;    /* set by the app shim once it got the ctx */
    volatile uint8_t  bp_gen;      /* bumped by the server on bp table change */

    volatile uint32_t bp_count;
    plc_dbg_bp_t      bp[PLC_DBG_MAX_BP];

    void (*yield)(void);        /* called by the app while suspended          */
} plc_dbg_ctx_t;

#endif /* _PLC_DBG_CTX_H_ */
