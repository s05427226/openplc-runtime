#include <plc/ib/ib_bus.h>

#include <stdbool.h>
#include <string.h>

/*
 * PLCIB bus manager: reliable send, receive and dispatch.
 *
 * The CPU module runs a bus as master, the IO and comm modules run one as
 * slave. The only difference is who calls ib_bus_request() and who answers
 * from a handler - the code is identical on both sides.
 */

#define IB_POLL_SLICE_MS  10u

static int ib_bus_tx(ib_bus_t *bus, const ib_pkt_t *pkt)
{
    uint8_t  buf[IB_PKT_MAX];
    uint16_t len = 0;
    int      rc;

    rc = ib_pkt_encode(pkt, buf, sizeof(buf), &len);
    if (rc != IB_OK) {
        return rc;
    }

    rc = bus->tp->send(bus->tp, buf, len);
    if (rc < 0) {
        bus->tx_err++;
        return IB_EIO;
    }

    bus->tx_ok++;
    return IB_OK;
}

/* Is this packet for us? Broadcasts are always accepted. */
static bool ib_bus_is_mine(const ib_bus_t *bus, const ib_pkt_t *pkt)
{
    return (pkt->dst == bus->node) || (pkt->dst == IB_NODE_BCAST);
}

static void ib_bus_dispatch(ib_bus_t *bus, const ib_pkt_t *pkt)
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
        (void)ib_bus_tx(bus, &ack);
    }

    if (bus->handler != NULL) {
        (void)bus->handler(bus->handler_ctx, pkt);
    }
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

    return ib_bus_tx(bus, pkt);
}

int ib_bus_send(ib_bus_t *bus, ib_pkt_t *pkt)
{
    uint16_t try;
    int      rc;

    if ((bus == NULL) || (pkt == NULL)) {
        return IB_EARG;
    }

    pkt->src   = bus->node;
    pkt->seq   = bus->tx_seq;
    pkt->flags |= IB_FLAG_ACK_REQ;
    bus->tx_seq++;

    for (try = 0; try <= bus->retries; try++) {
        uint8_t  rbuf[IB_PKT_MAX];
        ib_pkt_t rsp;
        uint32_t waited = 0;

        rc = ib_bus_tx(bus, pkt);
        if (rc != IB_OK) {
            return rc;
        }

        while (waited < bus->ack_timeout) {
            uint32_t slice = (bus->ack_timeout - waited > IB_POLL_SLICE_MS)
                             ? IB_POLL_SLICE_MS
                             : (bus->ack_timeout - waited);
            int n = bus->tp->recv(bus->tp, rbuf, sizeof(rbuf), slice);

            if (n == 0) {
                waited += slice;
                continue;
            }
            if (n < 0) {
                bus->rx_err++;
                return n;
            }

            rc = ib_pkt_decode(rbuf, (uint16_t)n, &rsp);
            if (rc != IB_OK) {
                if (rc == IB_ECRC) {
                    bus->crc_err++;
                } else {
                    bus->rx_err++;
                }
                continue;
            }
            if (!ib_bus_is_mine(bus, &rsp)) {
                continue;
            }

            bus->rx_ok++;

            if ((rsp.type == (uint8_t)IB_MSG_ACK) && (rsp.len >= 1u)
                && (rsp.payload[0] == pkt->seq)) {
                return IB_OK;
            }
            /* Not our acknowledgement: hand it to the module. */
            ib_bus_dispatch(bus, &rsp);
        }

        bus->retx++;
    }

    return IB_ETIME;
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

    return ib_bus_tx(bus, rsp);
}

int ib_bus_poll(ib_bus_t *bus, uint32_t timeout_ms)
{
    uint8_t  buf[IB_PKT_MAX];
    ib_pkt_t pkt;
    int      n;
    int      rc;

    if (bus == NULL) {
        return IB_EARG;
    }

    n = bus->tp->recv(bus->tp, buf, sizeof(buf), timeout_ms);
    if (n == 0) {
        return 0;                        /* timeout, nothing to do        */
    }
    if (n < 0) {
        bus->rx_err++;
        return n;
    }

    rc = ib_pkt_decode(buf, (uint16_t)n, &pkt);
    if (rc != IB_OK) {
        if (rc == IB_ECRC) {
            bus->crc_err++;
        } else {
            bus->rx_err++;
        }
        return 0;                        /* drop the malformed packet     */
    }

    if (!ib_bus_is_mine(bus, &pkt)) {
        return 0;
    }

    bus->rx_ok++;
    bus->last_rx_seq = pkt.seq;

    ib_bus_dispatch(bus, &pkt);
    return 1;
}

int ib_bus_request(ib_bus_t *bus, ib_pkt_t *req, ib_pkt_t *resp, uint32_t timeout_ms)
{
    uint8_t  my_seq;
    uint16_t try;
    bool     check_src;
    int      rc;

    if ((bus == NULL) || (req == NULL)) {
        return IB_EARG;
    }

    req->src   = bus->node;
    req->seq   = bus->tx_seq;
    my_seq     = req->seq;
    req->flags |= IB_FLAG_ACK_REQ;
    bus->tx_seq++;

    /*
     * A unicast answer must also come from the node we asked. Sequence
     * numbers are per node and wrap at 256, so matching on the sequence
     * alone would let an unsolicited packet (a heartbeat for instance) be
     * mistaken for the response.
     */
    check_src = (req->dst != IB_NODE_BCAST);

    for (try = 0; try <= bus->retries; try++) {
        uint32_t waited = 0;

        rc = ib_bus_tx(bus, req);
        if (rc != IB_OK) {
            return rc;
        }

        while (waited < timeout_ms) {
            uint8_t  rbuf[IB_PKT_MAX];
            ib_pkt_t rsp;
            uint32_t slice = (timeout_ms - waited > IB_POLL_SLICE_MS)
                             ? IB_POLL_SLICE_MS
                             : (timeout_ms - waited);
            int n = bus->tp->recv(bus->tp, rbuf, sizeof(rbuf), slice);

            if (n == 0) {
                waited += slice;
                continue;
            }
            if (n < 0) {
                bus->rx_err++;
                return n;
            }

            rc = ib_pkt_decode(rbuf, (uint16_t)n, &rsp);
            if (rc != IB_OK) {
                if (rc == IB_ECRC) {
                    bus->crc_err++;
                } else {
                    bus->rx_err++;
                }
                continue;
            }
            if (!ib_bus_is_mine(bus, &rsp)) {
                continue;
            }

            /* The acknowledgement only confirms delivery; the application
             * response is what ends the exchange, so it is skipped here. */
            if (rsp.type == (uint8_t)IB_MSG_ACK) {
                bus->rx_ok++;
                continue;
            }

            if ((rsp.seq == my_seq) && (!check_src || (rsp.src == req->dst))) {
                bus->rx_ok++;
                if (resp != NULL) {
                    *resp = rsp;
                }
                return IB_OK;
            }

            /* Unsolicited traffic: let the module see it. */
            ib_bus_dispatch(bus, &rsp);
        }

        bus->retx++;
    }

    return IB_ETIME;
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
