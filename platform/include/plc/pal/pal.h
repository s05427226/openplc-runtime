#ifndef _PLC_PAL_H_
#define _PLC_PAL_H_

/*
 * Umbrella header for the Platform Abstraction Layer.
 *
 * Include <plc/pal/pal.h> instead of reaching for <windows.h>,
 * <pthread.h>, <dlfcn.h>, <sys/socket.h> ... directly.
 */

#include <plc/pal/pal_types.h>
#include <plc/pal/pal_irq.h>
#include <plc/pal/pal_time.h>
#include <plc/pal/pal_thread.h>
#include <plc/pal/pal_mutex.h>
#include <plc/pal/pal_yield.h>
#include <plc/pal/pal_socket.h>
#include <plc/pal/pal_dl.h>
#include <plc/pal/pal_file.h>
#include <plc/pal/pal_mem.h>
#include <plc/pal/pal_rtc.h>

#endif /* _PLC_PAL_H_ */
