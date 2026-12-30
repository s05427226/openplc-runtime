#ifndef PLC_PAL_STATIC_H
#define PLC_PAL_STATIC_H

#include <plc/plc_abi.h>

/* A BSP may provide a constant, NULL-name-terminated table at link time.
 * Names exclude paths and file extensions. Only entry is mandatory. */
typedef struct
{
    const char *name;
    plc_app_abi_t *(*entry)(void);
    const unsigned long long *period_ns;
    plc_scan_time_t *scan_time;
} pal_static_app_t;

extern const pal_static_app_t plc_static_apps[];

#endif
