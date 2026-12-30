#include <plc/ib/ib_bus.h>
#include "ib_deadline.h"

#include <stdbool.h>
#include <string.h>

/*
 * PLCIB bus manager: reliable send, receive and dispatch.
 *
 * The CPU module runs a bus as master, the IO and comm modules run one as
 * slave. The only difference is who calls ib_bus_request() and who answers
 * from a handler - the code is identical on both sides.
 */

static int ib_bus_tx(ib_bus_t *bus, const ib_pkt_t *pkt, const uint64_t *end)
{
    uint8_t  buf[IB_PKT_MAX];
    uint16_t len = 0;
    int      rc;

    rc = ib_pkt_encode(pkt, buf, sizeof(buf), &len);
    if (rc != IB_OK) {
        return rc;
    }

    if (end && !ib_remaining(*end))
        return IB_ETIME;
    ib_transport_t *tp = bus->tp;
    rc = end && tp->send_until ? tp->send_until(tp, buf, len, *end)
                               : tp->send(tp, buf, len);
    if (rc < 0) {
        bus->tx_err++;
        return rc == IB_ETIME ? IB_ETIME : IB_EIO;
    }
    bus->tx_ok++;
    return end && !ib_remaining(*end) ? IB_ETIME : IB_OK;
}

/* Is this packet for us? Broadcasts are always accepted. */
static bool ib_bus_is_mine(const ib_bus_t *bus, const ib_pkt_t *pkt)
{
    return (pkt->dst == bus->node) || (pkt->dst == IB_NODE_BCAST);
}

static void ib_bus_dispatch(ib_bus_t *bus, const ib_pkt_t *pkt,
                            const uint64_t *end, bool polling)
{
    /* Automatic acknowledgement, so the peer can stay simple. */
    if ((pkt->flags & IB_FLAG_ACK_REQ) != 0u) {
        ib_pkt_t ack;

        memset(&ack, 0, sizeof(ack));
        ack.src  = bus->node;
        ack.dst  = pkt->src;
        ack.type = (uint8_t)IB_MSG_ACK;
        ack.seq  = bus->tx_seq++;
        ack.len  = 2;
        ack.payload[0] = pkt->seq;
        ack.payload[1] = 0;
        (void)ib_bus_tx(bus, &ack, end);
    }

    if (bus->handler && (polling || !end || ib_remaining(*end)))
        (void)bus->handler(bus->handler_ctx, pkt);
}

int ib_bus_init(ib_bus_t *bus, ib_transport_t *tp, uint8_t node)
{
    if ((bus == NULL) || (tp == NULL)) {
        return IB_EARG;
    }
    if (node > IB_NODE_MAX) {
        return IB_EARG;
    }
    if ((tp->send == NULL) || (tp->recv == NULL)) {
        return IB_EARG;
    }

    memset(bus, 0, sizeof(*bus));
    bus->tp          = tp;
    bus->node        = node;
    bus->retries     = 3;
    bus->ack_timeout = 100;
    bus->tx_seq      = 0;

    if (tp->init != NULL) {
        return tp->init(tp, node);
    }
    return IB_OK;
}

int ib_bus_set_handler(ib_bus_t *bus, ib_handler_fn fn, void *ctx)
{
    if (bus == NULL) {
        return IB_EARG;
    }
    bus->handler     = fn;
    bus->handler_ctx = ctx;
    return IB_OK;
}

int ib_bus_post(ib_bus_t *bus, ib_pkt_t *pkt)
{
    if ((bus == NULL) || (pkt == NULL)) {
        return IB_EARG;
    }

    pkt->src = bus->node;
    pkt->seq = bus->tx_seq++;

    return ib_bus_tx(bus, pkt, NULL);
}

int ib_bus_reply(ib_bus_t *bus, const ib_pkt_t *req, ib_pkt_t *rsp)
{
    if ((bus == NULL) || (req == NULL) || (rsp == NULL)) {
        return IB_EARG;
    }

    rsp->src  = bus->node;
    rsp->dst  = req->src;
    rsp->seq  = req->seq;                /* echo: the requester correlates  */
    rsp->flags &= (uint8_t)~IB_FLAG_ACK_REQ;

    return ib_bus_tx(bus, rsp, NULL);
}

/* One receive for polling or a reliable exchange. Invalid, unrelated and
 * empty reads all return to the same deadline, including handler time. */
static int receive_one(ib_bus_t *bus, ib_pkt_t *pkt, const uint64_t *end,
                       uint32_t timeout_ms)
{
    uint8_t buf[IB_PKT_MAX];
    ib_transport_t *tp = bus->tp;
    if (end) {
        timeout_ms = ib_remaining(*end);
        if (!timeout_ms)
            return 0;
    }
    int n = end && tp->recv_until ? tp->recv_until(tp, buf, sizeof buf, *end)
                                  : tp->recv(tp, buf, sizeof buf, timeout_ms);
    if (end && !ib_remaining(*end))
        return 0;
    if (n < 0) {
        ++bus->rx_err;
        return n;
    }
    if (!n)
        return 0;

    int rc = ib_pkt_decode(buf, (uint16_t)n, pkt);
    if (rc != IB_OK) {
        if (rc == IB_ECRC)
            ++bus->crc_err;
        else
            ++bus->rx_err;
        return 0;
    }
    if (!ib_bus_is_mine(bus, pkt))
        return 0;
    ++bus->rx_ok;
    return 1;
}

int ib_bus_poll(ib_bus_t *bus, uint32_t timeout_ms)
{
    if (!bus)
        return IB_EARG;
    uint64_t deadline = pal_time_ms() + timeout_ms;
    const uint64_t *end = timeout_ms != UINT32_MAX ? &deadline : NULL;
    ib_pkt_t pkt;
    /* A polling window limits waiting for input. Deliver a frame already
     * removed from the device even on the last clock tick of that window. */
    int rc = receive_one(bus, &pkt, NULL, timeout_ms);
    if (rc <= 0)
        return rc;
    bus->last_rx_seq = pkt.seq;
    ib_bus_dispatch(bus, &pkt, end, true);
    return 1;
}

static int exchange(ib_bus_t *bus, ib_pkt_t *req, ib_pkt_t *resp,
                    uint32_t timeout_ms, bool ack_only)
{
    if (!bus || !req)
        return IB_EARG;
    if (!timeout_ms)
        return IB_ETIME;

    uint64_t deadline = pal_time_ms() + timeout_ms;
    req->src = bus->node;
    req->seq = bus->tx_seq++;
    if (!ack_only && req->type == IB_MSG_IO_RANGES)
        req->flags &= (uint8_t)~IB_FLAG_ACK_REQ;
    else
        req->flags |= IB_FLAG_ACK_REQ;
    uint32_t attempts = (uint32_t)bus->retries + 1;
    for (uint32_t i = 0; i < attempts; ++i) {
        uint64_t now = pal_time_ms();
        uint32_t left = ib_remaining_at(deadline, now);
        if (!left)
            break;
        uint64_t end = now + 1 + (left - 1) / (attempts - i);
        if (i)
            ++bus->retx;
        int rc = ib_bus_tx(bus, req, &end);
        if (rc == IB_ETIME)
            continue;
        if (rc != IB_OK)
            return rc;

        while (ib_remaining(end)) {
            ib_pkt_t pkt;
            rc = receive_one(bus, &pkt, &end, 0);
            if (rc == IB_ETIME)
                break;
            if (rc < 0)
                return rc;
            if (!rc || !ib_remaining(end))
                continue;

            bool peer = req->dst == IB_NODE_BCAST || pkt.src == req->dst;
            if (pkt.type == IB_MSG_ACK) {
                if (ack_only && peer && pkt.len && pkt.payload[0] == req->seq)
                    return IB_OK;
                continue;
            }
        if (!ack_only && peer && pkt.seq == req->seq && pkt.type == req->type) {
                if (resp)
                    *resp = pkt;
                return IB_OK;
            }
            ib_bus_dispatch(bus, &pkt, &end, false);
        }
    }
    return IB_ETIME;
}

int ib_bus_send(ib_bus_t *bus, ib_pkt_t *pkt)
{
    return bus ? exchange(bus, pkt, NULL, bus->ack_timeout, true) : IB_EARG;
}

int ib_bus_request(ib_bus_t *bus, ib_pkt_t *req, ib_pkt_t *resp, uint32_t timeout_ms)
{
    return exchange(bus, req, resp, timeout_ms, false);
}

void ib_bus_close(ib_bus_t *bus)
{
    if ((bus == NULL) || (bus->tp == NULL)) {
        return;
    }
    if (bus->tp->close != NULL) {
        bus->tp->close(bus->tp);
    }
    bus->tp = NULL;
}
