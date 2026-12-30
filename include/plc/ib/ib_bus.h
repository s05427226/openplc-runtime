#ifndef _PLC_IB_BUS_H_
#define _PLC_IB_BUS_H_

#include <plc/ib/ib_proto.h>
#include <plc/ib/ib_transport.h>
#include <plc/plc_export.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PLCIB bus manager.
 *
 * Sits on top of a transport and provides the three services the CPU and IO
 * modules actually need:
 *
 *   ib_bus_post()     fire and forget send
 *   ib_bus_poll()     receive and dispatch to a handler
 *   ib_bus_request()  reliable request / response with retries
 *
 * Every node runs one ib_bus_t. The CPU module is the master: it issues
 * requests and polls. The IO / comm modules are slaves: they poll and answer.
 */

/* Called for every packet addressed to this node (or broadcast). */
typedef int (*ib_handler_fn)(void *ctx, const ib_pkt_t *pkt);

typedef struct
{
    ib_transport_t *tp;
    uint8_t         node;

    uint8_t  tx_seq;        /* next sequence number to use              */
    uint8_t  last_rx_seq;   /* sequence number of the last valid packet */

    uint16_t retries;       /* retransmissions per reliable send        */
    uint32_t ack_timeout;   /* ms for a complete reliable send */

    /* Statistics, useful for the diagnostic module. */
    uint32_t tx_ok;
    uint32_t rx_ok;
    uint32_t tx_err;
    uint32_t rx_err;
    uint32_t crc_err;
    uint32_t retx;

    ib_handler_fn handler;
    void         *handler_ctx;
} ib_bus_t;

/* Attach a bus to a transport and set this node's id. */
PUBLIC int ib_bus_init(ib_bus_t *bus, ib_transport_t *tp, uint8_t node);

/* Register the handler invoked by ib_bus_poll(). */
PUBLIC int ib_bus_set_handler(ib_bus_t *bus, ib_handler_fn fn, void *ctx);

/*
 * Fire and forget send. No ACK is expected, seq is filled in automatically.
 * Returns IB_OK or a negative error.
 */
PUBLIC int ib_bus_post(ib_bus_t *bus, ib_pkt_t *pkt);

/*
 * Reliable send always requests an ACK. ack_timeout covers all sends and
 * waits together. Each attempt gets ceil(remaining ms / attempts left).
 * Zero budget returns IB_ETIME without sending. retx counts actual retries.
 * Blocking callbacks cannot be preempted. Late results are discarded.
 */
PUBLIC int ib_bus_send(ib_bus_t *bus, ib_pkt_t *pkt);

/*
 * Answer a request. The response echoes the sequence number of the request,
 * which is what lets the requester correlate the two, and is sent to the
 * requester. Use this from a handler instead of ib_bus_post().
 */
PUBLIC int ib_bus_reply(ib_bus_t *bus, const ib_pkt_t *req, ib_pkt_t *rsp);

/*
 * Receive one packet and dispatch it. Incoming packets with IB_FLAG_ACK_REQ
 * are acknowledged within the remaining poll budget before the handler runs.
 * A packet already read at the boundary is delivered to the handler. The
 * handler itself (including any synchronous reply) must cooperate. Returns 1
 * when a packet was handled, 0 on timeout, negative on error.
 */
PUBLIC int ib_bus_poll(ib_bus_t *bus, uint32_t timeout_ms);

/*
 * timeout_ms is the total budget including retries, as for ib_bus_send.
 * Reliable request / response. Requests a separate ACK except for negotiated
 * IO_RANGES, where the matching input reply confirms receipt. The caller
 * waits for a reply from the peer with the same sequence and type.
 * Unrelated messages such as heartbeats go to the handler. The response is
 * copied to resp when resp is not NULL. Returns IB_OK, IB_ETIME or a
 * negative error.
 */
PUBLIC int ib_bus_request(ib_bus_t *bus,
                          ib_pkt_t *req,
                          ib_pkt_t *resp,
                          uint32_t timeout_ms);

/* Detach from the transport. */
PUBLIC void ib_bus_close(ib_bus_t *bus);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_BUS_H_ */
