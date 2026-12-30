#ifndef _PLC_IB_IOM_H_
#define _PLC_IB_IOM_H_

#include <stdbool.h>
#include <stdint.h>

#include <plc/ib/ib.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Remote I/O driver for the PLC IO manager.
 *
 * A location whose protocol id is IB_IOM_PROTO is not served by local
 * hardware but by a peer module over the internal bus (PLCIB). The driver
 * keeps a cached copy of the input and output images and a background task
 * exchanges them with the peer, so get() / set() inside the PLC scan stay
 * short and never block on the bus.
 *
 * Exchange, once per cycle:
 *   CPU -> IO module   IB_MSG_IO_IMAGE, img = OUTPUT, the output image
 *   IO module -> CPU   IB_MSG_IO_IMAGE, img = INPUT,  the input image
 *
 * One round trip per cycle in each direction, which is the minimum a
 * master/slave bus allows.
 */

/* Protocol id of the remote I/O locations (see modules/io/registry). */
#define IB_IOM_PROTO  1u

/*---------------------------------------------------------------------------*/
/* Configuration, override in config/<board>/plc_board_config.h               */
/*---------------------------------------------------------------------------*/
#ifndef IB_IOM_ENABLED
#define IB_IOM_ENABLED   0        /* 0 = driver present but inactive        */
#endif
#ifndef IB_IOM_NODE
#define IB_IOM_NODE      1        /* this node, the CPU module              */
#endif
#ifndef IB_IOM_PEER
#define IB_IOM_PEER      2        /* the remote I/O module                  */
#endif
#ifndef IB_IOM_CYCLE_MS
#define IB_IOM_CYCLE_MS  20       /* image exchange period                  */
#endif
#ifndef IB_IOM_TIMEOUT_MS
#define IB_IOM_TIMEOUT_MS 500     /* one exchange may take this long        */
#endif
#ifndef IB_IOM_INPUT_SZ
#define IB_IOM_INPUT_SZ  128
#endif
#ifndef IB_IOM_OUTPUT_SZ
#define IB_IOM_OUTPUT_SZ 128
#endif

/*
 * CAN controller and bitrate. The backend itself is chosen per platform:
 *   linux      SocketCAN, device is e.g. "can0" (or "vcan0" for testing)
 *   rt-thread  the RT-Thread CAN device, e.g. "can1"
 *   win32      no controller exists, the in memory channel is used
 *
 * On SocketCAN the bitrate is normally configured with
 *   ip link set can0 type can bitrate 250000
 * so the value here is only a hint passed to the backend.
 */
#ifndef IB_IOM_CAN_DEVICE
#define IB_IOM_CAN_DEVICE "can0"
#endif
#ifndef IB_IOM_CAN_BITRATE
#define IB_IOM_CAN_BITRATE 250000
#endif

/*---------------------------------------------------------------------------*/
/* IOM vtable - register with PLC_IOM_RECORD(ib_iom)                          */
/*---------------------------------------------------------------------------*/
extern void     ib_iom_init   (void);
extern bool     ib_iom_test_hw(void);
extern bool     ib_iom_check  (uint16_t lid);
extern void     ib_iom_begin  (uint16_t lid);
extern void     ib_iom_end    (uint16_t lid);
extern uint32_t ib_iom_sched  (uint16_t lid, uint32_t tick);
extern void     ib_iom_start  (void);
extern void     ib_iom_poll   (uint32_t tick);
/* Stop drains in-flight work without sending a final value. Shutdown also
 * joins the worker and closes the bus, and requires exclusive lifecycle access. */
extern void     ib_iom_stop   (void);
bool ib_iom_shutdown(void);
void ib_iom_latch(void);
bool ib_iom_publish(void);
extern uint32_t ib_iom_weigth (uint16_t lid);
extern uint32_t ib_iom_get    (uint16_t lid);
extern uint32_t ib_iom_set    (uint16_t lid);

/*---------------------------------------------------------------------------*/
/* Diagnostics                                                                */
/*---------------------------------------------------------------------------*/
typedef struct
{
    bool     enabled;      /* IB_IOM_ENABLED                                */
    bool     link_up;      /* at least one exchange completed               */
    uint32_t exchanges;    /* completed image exchanges                     */
    uint32_t timeouts;     /* exchanges that did not complete               */
    uint32_t errors;       /* malformed or rejected answers                 */
    bool     in_flight;    /* worker is inside an exchange, including retries */
} ib_iom_stat_t;

void ib_iom_stat(ib_iom_stat_t *st);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_IOM_H_ */
