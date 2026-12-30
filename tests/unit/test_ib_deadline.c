/* Virtual monotonic clock. All inputs are bounded scripts, so the old
 * empty-read accounting can be tested with a process timeout. */
#include <plc/ib/ib_bus.h>
#include <plc/ib/ib_can.h>
#include <plc/pal/pal_time.h>
#include <stdio.h>
#include <string.h>

static unsigned failures;
#define CHECK(x) do { if (!(x)) { ++failures; \
    fprintf(stderr, "deadline check failed at line %d\n", __LINE__); } } while (0)

static uint64_t now;
uint64_t pal_time_ms(void) { return now; }

static unsigned sent, reads, background, handled;
static uint32_t waits[32], send_cost, reply_cost, handler_cost;
static uint64_t sent_at[8];
static bool want_ack, lose_first;
static uint8_t seq;

static int send_packet(ib_transport_t *tp, const uint8_t *buf, uint16_t len)
{
    ib_pkt_t req;
    CHECK(!ib_pkt_decode(buf, len, &req));
    if (!sent) seq = req.seq;
    CHECK(seq == req.seq);
    if (sent < 8) sent_at[sent] = now;
    ++sent;
    now += send_cost;
    return len;
}

static int recv_packet(ib_transport_t *tp, uint8_t *buf, uint16_t cap, uint32_t ms)
{
    ib_pkt_t pkt = { .src = 2, .dst = 1, .seq = seq, .type = IB_MSG_IO_IMAGE };
    if (reads < 32) waits[reads] = ms;
    ++reads;
    if (lose_first && sent == 1) {
        now += ms;
        return 0;
    }
    if (background) {
        --background;
        pkt.type = IB_MSG_HEARTBEAT;
        /* A peer's heartbeat counter can coincide with our request. */
        now += ms < 3 ? ms : 3;
    } else if (reply_cost) {
        now += reply_cost; /* can deliberately return late */
        if (want_ack) {
            pkt.type = IB_MSG_ACK;
            pkt.len = 1;
            pkt.payload[0] = seq;
        }
    } else {
        now += ms;
        return 0;
    }
    uint16_t n;
    CHECK(!ib_pkt_encode(&pkt, buf, cap, &n));
    return n;
}

static int handle(void *ctx, const ib_pkt_t *pkt)
{
    ++handled;
    now += handler_cost;
    return IB_OK;
}

static void reset(void)
{
    now = sent = reads = background = handled = 0;
    send_cost = reply_cost = handler_cost = 0;
    memset(waits, 0, sizeof waits);
    lose_first = false;
}

static void check_bus(bool ack)
{
    ib_transport_t transport = { .send = send_packet, .recv = recv_packet };
    ib_bus_t bus;
    ib_pkt_t req = { .dst = 2, .type = IB_MSG_IO_IMAGE }, rsp;
    want_ack = ack;
    CHECK(!ib_bus_init(&bus, &transport, 1));
    CHECK(!ib_bus_set_handler(&bus, handle, NULL));
    bus.retries = 0;
    bus.ack_timeout = 20;
#define EXCHANGE() (ack ? ib_bus_send(&bus, &req) : ib_bus_request(&bus, &req, &rsp, bus.ack_timeout))
    reset();
    send_cost = 2;
    background = 8;
    handler_cost = 1;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(now == 20 && sent == 1 && reads == 5 && handled == 4);
    CHECK(waits[0] == 18 && waits[1] == 14 && waits[4] == 2);
    CHECK(bus.retx == 0);

    reset();
    now = UINT64_MAX - 4;
    bus.retries = 2;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(sent == 3 && reads == 3 && now == 15);
    CHECK(sent_at[1] == 2 && sent_at[2] == 9);
    CHECK(waits[0] == 7 && waits[1] == 7 && waits[2] == 6 && bus.retx == 2);

    reset();
    bus.retries = 1;
    lose_first = true;
    reply_cost = 5;
    CHECK(EXCHANGE() == IB_OK);
    CHECK(now == 15 && sent == 2 && reads == 2 && bus.retx == 3);

    reset();
    bus.retries = 0;
    send_cost = 4;
    reply_cost = 15;
    CHECK(EXCHANGE() == IB_OK);
    CHECK(now == 19 && reads == 1 && waits[0] == 16);
    if (!ack) CHECK(rsp.type == IB_MSG_IO_IMAGE && rsp.seq == req.seq);

    reset();
    background = 1;
    reply_cost = 2;
    CHECK(EXCHANGE() == IB_OK);
    CHECK(handled == 1 && reads == 2 && now == 5);
    if (!ack) CHECK(rsp.type == IB_MSG_IO_IMAGE && rsp.seq == req.seq);
    reset();
    reply_cost = 20;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(now == 20 && sent == 1 && reads == 1);

    reset();
    send_cost = 25; /* legacy callback cannot be interrupted */
    bus.retries = 1;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(now == 25 && sent == 1 && !reads);
    reset();
    background = 1;
    handler_cost = 30;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(now == 33 && sent == 1 && reads == 1 && handled == 1);

    reset();
    bus.ack_timeout = 0;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(!sent && !reads);
    reset();
    bus.ack_timeout = 2;
    bus.retries = UINT16_MAX;
    CHECK(EXCHANGE() == IB_ETIME);
    CHECK(sent == 2 && now == 2);
#undef EXCHANGE
}

static ib_can_tp_t can_tp;
static unsigned grants;
static const uint8_t *script;
static unsigned count;

static int send_frame(ib_can_if_t *can, const ib_can_frame_t *frame)
{
    if (frame->data[0] == 0x30)
        ++grants;
    ++sent;
    now += send_cost;
    return 1;
}

static int recv_frame(ib_can_if_t *can, ib_can_frame_t *frame, uint32_t ms)
{
    unsigned i = reads++;
    if (i < 32) waits[i] = ms;
    if (i >= count || (ms && ms < 3)) {
        now += ms;
        return 0;
    }
    if (ms) now += 3 + reply_cost;
    memset(frame, 0, sizeof *frame);
    frame->id = script[i] ? can_tp.rx_id : 0;
    frame->dlc = 8;
    frame->data[0] = script[i];
    frame->data[1] = script[i] == 0x10 ? 15 : 1;
    return 1;
}

#define SCRIPT(...) do { static const uint8_t frames[] = { __VA_ARGS__ }; \
    reset(); grants = 0; script = frames; count = sizeof frames; ib_can_tp_reset(&can_tp); } while (0)

static void check_can(void)
{
    ib_can_if_t can = { .send = send_frame, .recv = recv_frame };
    ib_transport_t tp;
    ib_bus_t bus;
    ib_pkt_t req = { .dst = 2, .type = IB_MSG_IO_IMAGE, .len = 16 };
    uint8_t buf[32] = {0};
    CHECK(!ib_can_tp_init(&can_tp, &can, 1, 2));
    CHECK(!ib_can_tp_transport(&tp, &can_tp));
    CHECK(!ib_bus_init(&bus, &tp, 1));
    bus.retries = 0;

    SCRIPT(0, 0x10, 0x21, 0x22);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 10) == 0);
    CHECK(now == 10 && sent == 1 && waits[1] == 7 && waits[3] == 1);
    SCRIPT(0, 0x10, 0x21, 0x22);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 13) == 15);
    CHECK(now == 12 && waits[3] == 4);
    /* The last frame at the poll boundary belongs to its packet. */
    SCRIPT(0x10, 0x21, 0x22);
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 6));
    CHECK(can_tp.rx_active && can_tp.rx_pos == 13 && reads == 2);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 3) == 15);
    CHECK(!can_tp.rx_active && reads == 3);
    SCRIPT(0x01);
    reply_cost = 1;
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 3));
    CHECK(now == 4 && reads == 1 && can_tp.pending);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 3) == 1);
    CHECK(now == 4 && reads == 1 && !can_tp.pending);
    SCRIPT(0, 0, 0x01);
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 0));
    CHECK(reads == 1 && now == 0);
    SCRIPT(0x01);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 0) == 1);

    SCRIPT(0, 0x31, 0x30, 0x30);
    can_tp.fc_timeout = 8;
    CHECK(ib_can_tp_send(&can_tp, buf, 15) == IB_ETIME);
    CHECK(now == 8 && reads == 3 && sent == 1 && waits[2] == 2);

    /* FC waits, repeated blocks and the response share one transaction. */
    SCRIPT(0x31, 0x30, 0x30, 0x30);
    can_tp.fc_timeout = 200;
    send_cost = 1;
    CHECK(ib_bus_request(&bus, &req, NULL, 10) == IB_ETIME);
    CHECK(now == 10 && sent == 2 && waits[0] == 9 && waits[2] == 2);
    SCRIPT(0x30, 0x30, 0x30);
    CHECK(ib_bus_request(&bus, &req, NULL, 20) == IB_ETIME);
    CHECK(now == 20 && sent == 4 && reads == 4 && waits[3] == 11);

    /* Crossed FFs. The first two grants from the peer allow one CF each.
     * Its reply finishes during our second FC wait. */
    SCRIPT(0x10, 0x30, 0x21, 0x22, 0x30);
    can_tp.fc_bs_tx = 1;
    CHECK(ib_can_tp_send(&can_tp, buf, 15) == 15);
    CHECK(grants == 2 && sent == 5 && reads == 5 && now == 15);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 0) == 15);
    CHECK(reads == 5 && buf[6] == 1 && buf[13] == 1);

    /* A poll, FC wait and another poll can own different pieces. */
    SCRIPT(0x10, 0x21, 0x30, 0x22);
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 0));
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == 8);
    CHECK(grants == 2 && can_tp.rx_active && can_tp.rx_pos == 13);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 0) == 15);

    /* Lost FC must time out without losing the opposite packet or
     * restarting the original budget for each background frame. */
    SCRIPT(0x10, 0x21, 0x22, 0x31, 0x31);
    can_tp.fc_timeout = 14;
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == IB_ETIME);
    CHECK(now == 14 && grants == 2 && waits[4] == 2);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 0) == 15);
    SCRIPT(0x10, 0x23, 0x30, 0x10, 0x21, 0x22);
    can_tp.fc_timeout = 200;
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == 8 && !can_tp.rx_active);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 10) == 15);

    /* Preserve the oldest packets on overflow. Reset drains the inbox. */
    SCRIPT(0x01, 0x02, 0x03, 0x30);
    uint32_t dropped = can_tp.rx_dropped;
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == 8);
    CHECK(can_tp.rx_dropped == dropped + 1);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 0) == 1);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 0) == 2);
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 0));

    SCRIPT(0x10, 0x30, 0x21, 0x22, 0x30);
    reply_cost = 1;
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 3) && can_tp.pending);
    CHECK(ib_can_tp_send(&can_tp, buf, 15) == 15 && grants == 2);
    ib_can_tp_reset(&can_tp);
    CHECK(!ib_can_tp_recv(&can_tp, buf, sizeof buf, 0));

    /* A device can return a peer FF just as our strict send expires. Do
     * not extend the send or lose the FF. Expired CTS is never reused. */
    SCRIPT(0x10, 0x21, 0x22);
    can_tp.fc_timeout = 3;
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == IB_ETIME);
    CHECK(now == 3 && can_tp.pending && !grants);
    CHECK(ib_can_tp_recv(&can_tp, buf, sizeof buf, 7) == 15 && grants == 2);
    SCRIPT(0x30);
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == IB_ETIME && !can_tp.pending);
    CHECK(ib_can_tp_send(&can_tp, buf, 8) == IB_ETIME && sent == 2);
}

int main(void)
{
    check_bus(false);
    check_bus(true);
    check_can();
    return failures ? 1 : 0;
}
