#include <plc/ib/ib_can.h>

#include <string.h>
#include "ib_deadline.h"

/*
 * ISO 15765-2 style segmentation for PLCIB over CAN.
 *
 * A CAN data frame carries 8 bytes, a PLCIB packet is at least 9, so every
 * transfer is split. The layout is the well known one, which keeps the bus
 * readable in a CAN trace and lets a standard analyser decode it:
 *
 *   SF  0x0N              single frame,  N bytes of payload (1..7)
 *   FF  0x1L L            first frame,   12 bit length + 6 bytes
 *   CF  0x2N              consecutive,  sequence 0..15 + 7 bytes
 *   FC  0x30 [BS] [ST]    flow control from the receiver
 *
 * Flow control is what keeps a fast sender from overrunning the receiver:
 * the receiver advertises a block size (BS) of consecutive frames it accepts
 * before it wants to see another FC. With BS = 0 the sender would blast the
 * whole transfer without pausing.
 *
 * Both receive paths use the same reassembly state. The caller's deadline
 * includes time spent receiving peer data and sending reverse grants.
 */

#define IB_PCI_SF   0x0u
#define IB_PCI_FF   0x1u
#define IB_PCI_CF   0x2u
#define IB_PCI_FC   0x3u

#define IB_FC_CTS   0x0u   /* clear to send                             */
#define IB_FC_WAIT  0x1u   /* receiver busy, sender must wait           */
#define IB_FC_OVFL  0x2u   /* buffer overflow, transfer aborted         */

/* Block size we advertise: CFs accepted before the next flow control. */
#define IB_TP_BLOCK_SIZE   0x08u
#define IB_TP_STMIN        0x00u  /* no minimum separation between frames */
#define IB_TP_FC_TIMEOUT   200u   /* ms to wait for the peer's FC         */

static int ib_can_tp_put(ib_can_tp_t *tp, const ib_can_frame_t *f)
{
    if (tp->can->send(tp->can, f) < 0) {
        return IB_EIO;
    }
    tp->tx_frames++;
    return IB_OK;
}

/* Send our flow control frame to the peer. */
static int ib_can_tp_send_fc(ib_can_tp_t *tp)
{
    ib_can_frame_t f;

    memset(&f, 0, sizeof(f));
    f.id    = tp->tx_id;
    f.flags = IB_CAN_F_EFF;
    f.dlc   = 3;
    f.data[0] = (uint8_t)((IB_PCI_FC << 4) | IB_FC_CTS);
    f.data[1] = tp->fc_bs_tx;
    f.data[2] = IB_TP_STMIN;

    return ib_can_tp_put(tp, &f);
}

enum { FRAME_READY = 1, FRAME_SKIP };

/* One raw reader per endpoint, shared by both wait loops. Preserve a late
 * data frame in order, but never carry an expired CTS into a new send. */
static int read_frame(ib_can_tp_t *tp, ib_can_frame_t *f, uint32_t wait,
                      const uint64_t *end, bool strict)
{
    if (tp->pending) {
        *f = tp->pending_frame;
        tp->pending = false;
    } else {
        int rc = tp->can->recv(tp->can, f, wait);
        if (rc <= 0)
            return rc ? IB_EIO : 0;
    }
    if (end) {
        uint64_t now = pal_time_ms();
        if (!ib_remaining_at(*end, now) && (strict || now != *end)) {
            if (f->id == tp->rx_id && f->dlc && (f->data[0] >> 4) != IB_PCI_FC) {
                tp->pending_frame = *f;
                tp->pending = true;
            }
            return 0;
        }
    }
    if (f->id != tp->rx_id)
        return FRAME_SKIP;
    if (!f->dlc || f->dlc > IB_CAN_MAX_DLC || (f->flags & IB_CAN_F_RTR)) {
        ++tp->rx_dropped;
        return FRAME_SKIP;
    }
    ++tp->rx_frames;
    return FRAME_READY;
}

static int enqueue(ib_can_tp_t *tp, const uint8_t *data, uint16_t len)
{
    if (tp->count == IB_CAN_TP_INBOX) {
        ++tp->rx_dropped;
        return IB_OK;
    }
    unsigned tail = (tp->head + tp->count) % IB_CAN_TP_INBOX;
    memcpy(tp->inbox[tail].data, data, len);
    tp->inbox[tail].len = len;
    ++tp->count;
    return IB_OK;
}

static int receive_data(ib_can_tp_t *tp, const ib_can_frame_t *f)
{
    int rc;
    uint16_t l;
    uint8_t pci = (uint8_t)(f->data[0] >> 4);

    switch (pci) {
    case IB_PCI_SF:
        l = (uint16_t)(f->data[0] & 0x0Fu);
        if ((l == 0u) || ((uint16_t)(l + 1u) > f->dlc)) {
            tp->rx_dropped++;
            return IB_OK;
        }
        return enqueue(tp, &f->data[1], l);

    case IB_PCI_FF:
        if (f->dlc < 8u) {
            tp->rx_dropped++;
            return IB_OK;
        }
        l = (uint16_t)(((uint16_t)(f->data[0] & 0x0Fu) << 8) | f->data[1]);
        if ((l <= 7u) || (l > IB_CAN_TP_BUF_MAX)) {
            tp->rx_dropped++;
            return IB_OK;
        }
        memcpy(tp->rx_buf, &f->data[2], 6);
        tp->rx_len      = l;
        tp->rx_pos      = 6;
        tp->rx_sn       = 1;
        tp->rx_block    = 0;
        tp->rx_active   = true;

        rc = ib_can_tp_send_fc(tp);
        if (rc != IB_OK) {
            tp->rx_active = false;
            return rc;
        }
        return IB_OK;

    case IB_PCI_CF:
        if (!tp->rx_active) {
            tp->rx_dropped++;
            return IB_OK;
        }
        if ((uint8_t)(f->data[0] & 0x0Fu) != tp->rx_sn) {
            /* Out of order: drop the whole transfer and resynchronise. */
            tp->rx_active = false;
            tp->rx_dropped++;
            return IB_OK;
        }
        l = (uint16_t)(tp->rx_len - tp->rx_pos);
        if (l > 7u) {
            l = 7u;
        }
        if ((uint16_t)(l + 1u) > f->dlc) {
            tp->rx_active = false;
            tp->rx_dropped++;
            return IB_OK;
        }
        memcpy(&tp->rx_buf[tp->rx_pos], &f->data[1], l);
        tp->rx_pos = (uint16_t)(tp->rx_pos + l);
        tp->rx_sn  = (uint8_t)((tp->rx_sn + 1u) & 0x0Fu);
        tp->rx_block++;

        /* Tell the sender we are ready for the next block. */
        if ((tp->rx_pos < tp->rx_len)
            && (tp->fc_bs_tx != 0u)
            && (tp->rx_block >= tp->fc_bs_tx)) {
            tp->rx_block = 0;
            rc = ib_can_tp_send_fc(tp);
            if (rc != IB_OK) {
                tp->rx_active = false;
                return rc;
            }
            return IB_OK;
        }

        if (tp->rx_pos < tp->rx_len) {
            return IB_OK;
        }

        tp->rx_active = false;
        return enqueue(tp, tp->rx_buf, tp->rx_len);

    case IB_PCI_FC:
    default:
        /* We only send flow control, never expect it while receiving. */
        tp->rx_dropped++;
        return IB_OK;
    }
}

/* Wait for the receiver's flow control, honouring WAIT. */
static int ib_can_tp_wait_fc(ib_can_tp_t *tp, uint64_t end)
{
    ib_can_frame_t f;
    uint64_t now = pal_time_ms();
    if (tp->fc_timeout < ib_remaining_at(end, now))
        end = now + tp->fc_timeout;

    for (;;) {
        uint32_t left = ib_remaining(end);
        if (!left)
            return IB_ETIME;
        int rc = read_frame(tp, &f, left, &end, true);
        if (rc <= 0)
            return rc ? rc : IB_ETIME;
        if (rc == FRAME_SKIP)
            continue;
        if ((f.data[0] >> 4) != IB_PCI_FC) {
            rc = receive_data(tp, &f);
            if (rc != IB_OK)
                return rc;
            continue;
        }

        switch (f.data[0] & 0x0Fu) {
        case IB_FC_CTS:
            tp->fc_bs_rx = (f.dlc > 1) ? f.data[1] : 0u;
            tp->fc_stmin = (f.dlc > 2) ? f.data[2] : 0u;
            return IB_OK;
        case IB_FC_WAIT:
            continue;                    /* keep waiting                 */
        case IB_FC_OVFL:
        default:
            return IB_EFMT;
        }
    }
}

int ib_can_tp_init(ib_can_tp_t *tp, ib_can_if_t *can, uint8_t node, uint8_t peer)
{
    if ((tp == NULL) || (can == NULL)) {
        return IB_EARG;
    }

    memset(tp, 0, sizeof(*tp));
    tp->can          = can;
    tp->tx_id        = IB_CAN_ID(node, peer);
    tp->rx_id        = IB_CAN_ID(peer, node);
    tp->fc_bs_tx     = IB_TP_BLOCK_SIZE;
    tp->fc_bs_rx     = IB_TP_BLOCK_SIZE;
    tp->fc_stmin     = IB_TP_STMIN;
    tp->fc_timeout   = IB_TP_FC_TIMEOUT;

    return IB_OK;
}

static int send_until(ib_can_tp_t *tp, const uint8_t *buf, uint16_t len, uint64_t end)
{
    ib_can_frame_t f;
    uint16_t       pos;
    uint8_t        sn;
    uint8_t        in_block;
    int            rc;

    if ((tp == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (len > IB_CAN_TP_BUF_MAX) {
        return IB_ESIZE;
    }
    if (len == 0) {
        return IB_EARG;
    }

    if (!ib_remaining(end))
        return IB_ETIME;
    memset(&f, 0, sizeof(f));
    f.id    = tp->tx_id;
    f.flags = IB_CAN_F_EFF;

    if (len <= 7u) {
        f.dlc     = (uint8_t)(1u + len);
        f.data[0] = (uint8_t)((IB_PCI_SF << 4) | len);
        memcpy(&f.data[1], buf, len);
        rc = ib_can_tp_put(tp, &f);
        if (rc != IB_OK)
            return rc;
        return ib_remaining(end) ? (int)len : IB_ETIME;
    }

    /* First frame: 12 bit length followed by the first 6 bytes. */
    f.dlc     = 8;
    f.data[0] = (uint8_t)((IB_PCI_FF << 4) | ((len >> 8) & 0x0Fu));
    f.data[1] = (uint8_t)(len & 0xFFu);
    memcpy(&f.data[2], buf, 6);

    rc = ib_can_tp_put(tp, &f);
    if (rc != IB_OK) {
        return rc;
    }

    rc = ib_can_tp_wait_fc(tp, end);
    if (rc != IB_OK) {
        return rc;
    }

    /* Consecutive frames, pausing for flow control every block. */
    pos      = 6;
    sn       = 1;
    in_block = 0;
    while (pos < len) {
        uint16_t chunk = (uint16_t)(len - pos);
        if (chunk > 7u) {
            chunk = 7u;
        }

        f.dlc     = (uint8_t)(1u + chunk);
        f.data[0] = (uint8_t)((IB_PCI_CF << 4) | (sn & 0x0Fu));
        memcpy(&f.data[1], &buf[pos], chunk);

        if (!ib_remaining(end))
            return IB_ETIME;
        rc = ib_can_tp_put(tp, &f);
        if (rc != IB_OK) {
            return rc;
        }

        pos += chunk;
        sn  = (uint8_t)((sn + 1u) & 0x0Fu);
        in_block++;

        if ((pos < len) && (tp->fc_bs_rx != 0u) && (in_block >= tp->fc_bs_rx)) {
            rc = ib_can_tp_wait_fc(tp, end);
            if (rc != IB_OK) {
                return rc;
            }
            in_block = 0;
        }
    }

    return ib_remaining(end) ? (int)len : IB_ETIME;
}

int ib_can_tp_send(ib_can_tp_t *tp, const uint8_t *buf, uint16_t len)
{
    if (!tp)
        return IB_EARG;
    return send_until(tp, buf, len, pal_time_ms() + tp->fc_timeout);
}

static int recv_until(ib_can_tp_t *tp, uint8_t *buf, uint16_t cap,
                      const uint64_t *end, uint32_t timeout_ms)
{
    ib_can_frame_t f;

    if ((tp == NULL) || (buf == NULL)) {
        return IB_EARG;
    }

    /* Pollers retain a partial packet between calls. Consume the last frame
     * already returned by the device before checking the next wait. For a
     * reliable exchange, the enclosing absolute deadline is strict. */
    bool strict = end != NULL;
    uint64_t window;
    if (!strict && timeout_ms && timeout_ms != UINT32_MAX) {
        window = pal_time_ms() + timeout_ms;
        end = &window;
    }
    bool polled = false;
    while (true) {
        if (end && (strict || !tp->count)) {
            timeout_ms = ib_remaining(*end);
            if (!timeout_ms)
                return 0;
        }
        if (tp->count) {
            unsigned head = tp->head;
            uint16_t len = tp->inbox[head].len;
            tp->head = (head + 1u) % IB_CAN_TP_INBOX;
            --tp->count;
            if (len > cap)
                return IB_ESIZE;
            memcpy(buf, tp->inbox[head].data, len);
            return len;
        }
        if (!timeout_ms && polled)
            return 0;
        polled = true;
        int rc = read_frame(tp, &f, timeout_ms, end, strict);
        if (rc <= 0)
            return rc;
        if (rc == FRAME_SKIP)
            continue;
        rc = receive_data(tp, &f);
        if (rc != IB_OK)
            return rc;
    }
}

int ib_can_tp_recv(ib_can_tp_t *tp, uint8_t *buf, uint16_t cap, uint32_t timeout_ms)
{
    return recv_until(tp, buf, cap, NULL, timeout_ms);
}

void ib_can_tp_reset(ib_can_tp_t *tp)
{
    if (tp == NULL) {
        return;
    }
    tp->head = tp->count = 0;
    tp->pending   = false;
    tp->rx_active = false;
    tp->tx_active = false;
    tp->rx_len    = 0;
    tp->rx_pos    = 0;
    tp->rx_sn     = 0;
    tp->tx_sn     = 0;
    tp->rx_block  = 0;
}

/*---------------------------------------------------------------------------*/
/* ib_transport_t adapter                                                     */
/*---------------------------------------------------------------------------*/

static int ib_can_tp_tinit(ib_transport_t *t, uint8_t node)
{
    (void)t;
    (void)node;
    return IB_OK;
}

static int ib_can_tp_tsend(ib_transport_t *t, const uint8_t *buf, uint16_t len)
{
    return ib_can_tp_send(t->ctx, buf, len);
}

static int ib_can_tp_tsend_until(ib_transport_t *t, const uint8_t *buf,
                                 uint16_t len, uint64_t end)
{
    return send_until(t->ctx, buf, len, end);
}

static int ib_can_tp_trecv_until(ib_transport_t *t, uint8_t *buf,
                                 uint16_t cap, uint64_t end)
{
    return recv_until(t->ctx, buf, cap, &end, 0);
}

static int ib_can_tp_trecv(ib_transport_t *t, uint8_t *buf, uint16_t cap,
                           uint32_t timeout_ms)
{
    return ib_can_tp_recv((ib_can_tp_t *)t->ctx, buf, cap, timeout_ms);
}

static void ib_can_tp_tclose(ib_transport_t *t)
{
    ib_can_tp_reset((ib_can_tp_t *)t->ctx);
}

int ib_can_tp_transport(ib_transport_t *t, ib_can_tp_t *tp)
{
    if ((t == NULL) || (tp == NULL)) {
        return IB_EARG;
    }

    t->name  = "can-iso-tp";
    t->init  = ib_can_tp_tinit;
    t->send  = ib_can_tp_tsend;
    t->recv  = ib_can_tp_trecv;
    t->close = ib_can_tp_tclose;
    t->ctx   = tp;
    t->send_until = ib_can_tp_tsend_until;
    t->recv_until = ib_can_tp_trecv_until;

    return IB_OK;
}
