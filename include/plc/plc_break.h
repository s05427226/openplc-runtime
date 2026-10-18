#ifndef _PLC_BREAK_H_
#define _PLC_BREAK_H_

/*
 * PLC program breakpoint manager (runtime side).
 *
 * Owns the shared debug context handed to the loaded application. The debug
 * protocol handler (plc_dbg.c) calls into this module; the application side
 * (app_debug_shim.c) accesses the context directly through the pointer it
 * received at start time.
 */

#include <plc/plc_dbg_ctx.h>

/* Get the runtime-owned debug context (never NULL). */
plc_dbg_ctx_t *plc_dbg_ctx_get(void);

/* One-shot control commands from the debug client. */
void plc_dbg_ctrl_resume(void);
void plc_dbg_ctrl_step(void);
void plc_dbg_ctrl_suspend(void);

/* Breakpoint table manipulation. Return 0 on success, -1 on error. */
int  plc_dbg_bp_add_st(uint32_t stmt_id);
int  plc_dbg_bp_add_cfunc(const char *name, uint8_t name_len);
int  plc_dbg_bp_del_st(uint32_t stmt_id);   /* PLC_DBG_BP_ALL clears all ST bps */
int  plc_dbg_bp_del_cfunc(const char *name, uint8_t name_len); /* len 0 = all C bps */

#endif /* _PLC_BREAK_H_ */
