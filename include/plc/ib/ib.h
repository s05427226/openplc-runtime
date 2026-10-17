#ifndef _PLC_IB_H_
#define _PLC_IB_H_

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PLCIB - PLC Internal Bus
 * =========================
 *
 * PLCIB is the internal protocol between the CPU module and the IO /
 * communication modules of a station.
 *
 *   CPU module  (node 1)  master: issues requests, polls for IO images
 *   IO modules  (node 2+) slave: answer requests, report diagnostics
 *   COMM modules(node 3+) slave: exchange frames with the field bus
 *
 * Layer map
 * ---------
 *   ib_bus.c       reliable send / receive, ACK, retries, dispatch
 *   ib_codec.c     packet framing, CRC16
 *   ib_msg.c       payload layouts of the application messages
 *   ib_can_tp.c    ISO-TP segmentation on top of CAN
 *   ib_can_*.c     raw CAN access (SocketCAN / RT-Thread / loopback)
 *
 * Physical layer today: CAN.
 * The protocol above ib_transport.h is transport neutral, so upgrading to a
 * socket link means writing one ib_transport_t implementation (modules/ib_socket)
 * and nothing else - no change in the CPU, IO or comm module code.
 *
 * Minimal master side usage
 * -------------------------
 *   ib_can_if_t  *can = ib_can_loopback_if();        // or socketcan backend
 *   ib_can_tp_t   tp;
 *   ib_can_tp_init(&tp, can, IB_NODE_CPU, IB_NODE_IO);
 *
 *   ib_transport_t t = { .init = ib_can_tp_transport_init, ... };
 *   ib_bus_t bus;
 *   ib_bus_init(&bus, &t, IB_NODE_CPU);
 *
 *   ib_pkt_t req = { .dst = IB_NODE_IO, .type = IB_MSG_IO_IMAGE, ... };
 *   ib_bus_request(&bus, &req, NULL, 100);
 *
 * Minimal slave side usage
 * ------------------------
 *   ib_bus_set_handler(&bus, my_handler, ctx);
 *   for (;;) ib_bus_poll(&bus, 100);   // answers ACKs automatically
 */

#include <plc/ib/ib_proto.h>
#include <plc/ib/ib_transport.h>
#include <plc/ib/ib_bus.h>
#include <plc/ib/ib_can.h>
#include <plc/ib/ib_msg.h>

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_H_ */
