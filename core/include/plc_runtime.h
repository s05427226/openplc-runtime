#ifndef PLC_RUNTIME_H
#define PLC_RUNTIME_H

#include <plc/plc_abi.h>
#include <plc/pal/pal_dl.h>

/* Initialization and application transitions belong to the scan owner. */
bool plc_runtime_init(void);
bool plc_app_boot(void);
void plc_runtime_cycle(void);
void plc_runtime_stop_after_scan(bool debug);

/* The single debug connection holds this lock while accessing the ABI or
 * the breakpoint context. Requests release it while waiting for the owner. */
void plc_runtime_lock(void);
void plc_runtime_unlock(void);
bool plc_runtime_request(uint8_t command);

plc_app_abi_t *get_entry(pal_dl_t *candidate, const char *filename);
void plc_app_activate(pal_dl_t *candidate);
void *get_app_sym(const char *name);

#endif
