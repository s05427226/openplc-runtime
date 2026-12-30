#ifndef _PLC_IB_SLAVE_H_
#define _PLC_IB_SLAVE_H_

#include <stdbool.h>
#include <stdint.h>

#include <plc/ib/ib.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Slave side of the internal bus - the template for an IO or communication
 * module firmware.
 *
 * The module owns its own task which polls the bus and
 *   - answers IB_MSG_IO_IMAGE and negotiated IB_MSG_IO_RANGES requests
 *   - stores the output image the CPU sent
 *   - answers IB_MSG_CMD (start / stop / reset)
 *   - sends a heartbeat once a second
 *
 * The module's own I/O code feeds the input image through
 * ib_slave_set_input() and reads the output image with ib_slave_get_output();
 * the bus task never touches the hardware directly.
 */

#ifndef IB_SLAVE_NODE
#define IB_SLAVE_NODE       2
#endif
#ifndef IB_SLAVE_PEER
#define IB_SLAVE_PEER       1        /* the CPU module, our master        */
#endif

/* CAN controller and bitrate, same knobs as the CPU side driver. */
#ifndef IB_IOM_CAN_DEVICE
#define IB_IOM_CAN_DEVICE "can0"
#endif
#ifndef IB_IOM_CAN_BITRATE
#define IB_IOM_CAN_BITRATE 250000
#endif

#ifndef IB_SLAVE_INPUT_SZ
#define IB_SLAVE_INPUT_SZ   128
#endif
#ifndef IB_SLAVE_OUTPUT_SZ
#define IB_SLAVE_OUTPUT_SZ  128
#endif
#ifndef IB_SLAVE_HEARTBEAT_MS
#define IB_SLAVE_HEARTBEAT_MS 1000
#endif

/* Command handler, invoked for IB_MSG_CMD. */
typedef void (*ib_slave_cmd_fn)(uint8_t cmd, uint8_t arg, void *ctx);

/* One owner serializes init/start/stop/shutdown outside callbacks. Pass an
 * already-open CAN interface to borrow it until shutdown. NULL selects an
 * owned backend with the defaults above. Never share it with another bus.
 * Finish external image access before shutdown or a new initialization. */
int ib_slave_init(ib_can_if_t *can, uint8_t node);
/* Open the platform backend once using these settings. */
int ib_slave_init_device(const char *device, uint32_t bitrate, uint8_t node);

/* A failed thread creation releases the initialization. Stop waits for
 * callbacks and retains the bus for restart. Shutdown also releases the
 * bus, owned interface and mutex. Retry a failed join before reuse. */
int ib_slave_start(void);
int ib_slave_stop(void);
int ib_slave_shutdown(void);

/* Publish the input image the CPU will read. */
void ib_slave_set_input(const uint8_t *buf, uint16_t len);

/* Read the output image the CPU wrote. */
void ib_slave_get_output(uint8_t *buf, uint16_t len);

/* Register after init. Keep the context alive until stop returns IB_OK. */
void ib_slave_set_cmd_handler(ib_slave_cmd_fn fn, void *ctx);

/* Firmware version reported in the heartbeat. */
void ib_slave_set_version(uint8_t major, uint8_t minor);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_SLAVE_H_ */
