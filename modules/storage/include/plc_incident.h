#ifndef PLC_INCIDENT_H
#define PLC_INCIDENT_H

#include <plc/plc_abi.h>

#ifdef PLC_HAVE_INCIDENT
typedef struct {
    unsigned bind_errors, dropped_scans, lost_triggers, ignored_edges;
    unsigned clock_errors, written, write_errors, full;
} plc_incident_stats_t;

/* Single owner. Init precedes the first runtime cycle. Shutdown is for
 * hosts that can join the writer after all scanning has ceased. */
bool plc_incident_init(void);
bool plc_incident_shutdown(void);
plc_incident_stats_t plc_incident_stats(void);

/* Scan boundary only. No storage calls or waits. */
void plc_incident_start(const plc_app_abi_t *app);
void plc_incident_scan(uint64_t tick);
void plc_incident_stop(void);
#else
static inline bool plc_incident_init(void) { return true; }
static inline void plc_incident_start(const plc_app_abi_t *app) { (void)app; }
static inline void plc_incident_scan(uint64_t tick) { (void)tick; }
static inline void plc_incident_stop(void) {}
#endif
#endif
