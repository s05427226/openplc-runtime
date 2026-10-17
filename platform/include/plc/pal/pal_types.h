#ifndef _PLC_PAL_TYPES_H_
#define _PLC_PAL_TYPES_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Platform Abstraction Layer - common types.
 *
 * The PAL is the ONLY part of plc-rte that is allowed to contain platform
 * specific code (win32 / posix / rt-thread / bare-metal). Every other layer
 * includes <plc/pal/pal.h> and uses these types and services.
 */

/* Boolean-ish result used by all PAL entry points. */
typedef int pal_ret_t;

#define PAL_OK      (0)
#define PAL_FAIL    (-1)
#define PAL_TRUE    (1)
#define PAL_FALSE   (0)

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_TYPES_H_ */
