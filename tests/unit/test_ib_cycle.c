/* Controlled bus replies exercise the real scan registry and IB worker. */
#include "io_fixture.h"
#include <plc/pal/pal.h>

static pal_mutex_t gate;
enum reply_mode { GOOD, SHORT, TIMEOUT, HOLD };
static enum reply_mode mode;
static bool blocked, stopped;
static unsigned requests, writes_seen, mixed;
static uint8_t incoming = 1, outgoing;
static uint8_t i0, i1, q0, q1;
static const uint32_t addr[] = {0, 1};
static plc_loc_dsc_t points[] = {
    { &i0, PLC_LT_I, PLC_LSZ_B, 1, addr,     IB_IOM_PROTO },
    { &i1, PLC_LT_I, PLC_LSZ_B, 1, addr + 1, IB_IOM_PROTO },
    { &q0, PLC_LT_Q, PLC_LSZ_B, 1, addr,     IB_IOM_PROTO },
    { &q1, PLC_LT_Q, PLC_LSZ_B, 1, addr + 1, IB_IOM_PROTO }
};

int ib_bus_init(ib_bus_t *bus, ib_transport_t *tp, uint8_t node)
{
    return IB_OK;
}

void ib_bus_close(ib_bus_t *bus) {}

int ib_bus_poll(ib_bus_t *bus, uint32_t ms)
{
    pal_sleep_ms(ms);
    return 0;
}

int ib_bus_request(ib_bus_t *bus, ib_pkt_t *req, ib_pkt_t *rsp, uint32_t timeout)
{
    ib_msg_io_image_t tx;
    if (ib_msg_unpack_io_image(req->payload, req->len, &tx) != IB_OK)
        return IB_EFMT;
    pal_mutex_lock(&gate);
    ++requests;
    if (tx.len) {
        ++writes_seen;
        if (tx.len != IB_IOM_OUTPUT_SZ || tx.data[0] != tx.data[1])
            ++mixed;
        outgoing = tx.data[0];
    }
    while (mode == HOLD) {
        blocked = true;
        pal_mutex_unlock(&gate);
        pal_sleep_ms(1);
        pal_mutex_lock(&gate);
    }
    blocked = false;
    enum reply_mode status = mode;
    uint8_t value = incoming;
    pal_mutex_unlock(&gate);
    if (status == TIMEOUT)
        return IB_ETIME;
    ib_msg_io_image_t rx = { .img = IB_IMG_INPUT, .len = IB_IOM_INPUT_SZ };
    if (status == SHORT)
        --rx.len;
    rx.data[0] = rx.data[1] = value;
    rsp->type = IB_MSG_IO_IMAGE;
    rsp->len = (uint8_t)ib_msg_pack_io_image(&rx, rsp->payload, sizeof rsp->payload);
    return IB_OK;
}

static void change_reply(enum reply_mode status, uint8_t value)
{
    pal_mutex_lock(&gate);
    mode = status;
    incoming = value;
    pal_mutex_unlock(&gate);
}

static void wait_reply(enum reply_mode status)
{
    ib_iom_stat_t before, now;
    ib_iom_stat(&before);
    uint64_t start = pal_time_ms();
    do {
        pal_sleep_ms(1);
        ib_iom_stat(&now);
        pal_mutex_lock(&gate);
        bool held = blocked;
        pal_mutex_unlock(&gate);
        if ((status == GOOD && now.exchanges >= before.exchanges + 2) ||
            (status == SHORT && now.errors > before.errors) ||
            (status == TIMEOUT && now.timeouts > before.timeouts) ||
            (status == HOLD && held))
            return;
    } while (pal_time_ms() - start < 1500);
    EXPECT(false);
}

static void check_images(void)
{
    EXPECT(plc_iom_start());
    ib_iom_latch();
    EXPECT(!ib_iom_get(0) && i0 == 1);
    change_reply(GOOD, 2);
    wait_reply(GOOD);
    EXPECT(!ib_iom_get(1) && i1 == 1);
    EXPECT(plc_iom_get() && i0 == 2 && i1 == 2);
    q0 = q1 = 3;
    EXPECT(plc_iom_set());
    wait_reply(GOOD);
    q0 = q1 = 4;
    EXPECT(!ib_iom_set(2));
    wait_reply(GOOD);
    pal_mutex_lock(&gate);
    EXPECT(outgoing == 3 && !mixed);
    pal_mutex_unlock(&gate);
    EXPECT(!ib_iom_set(3) && ib_iom_publish());
    wait_reply(GOOD);
    q0 = 5;
    points[3].a_size = 0;
    EXPECT(!plc_iom_set());
    points[3].a_size = 1;
    wait_reply(GOOD);
    pal_mutex_lock(&gate);
    EXPECT(outgoing == 4 && !mixed);
    pal_mutex_unlock(&gate);
}

static void check_link(void)
{
    change_reply(SHORT, 5);
    wait_reply(SHORT);
    EXPECT(!plc_iom_get() && i0 == 2 && i1 == 2);
    change_reply(GOOD, 6);
    wait_reply(GOOD);
    EXPECT(plc_iom_get() && i0 == 6 && i1 == 6);
    change_reply(TIMEOUT, 7);
    wait_reply(TIMEOUT);
    EXPECT(!plc_iom_get() && !plc_iom_set());
    change_reply(GOOD, 8);
    wait_reply(GOOD);
    EXPECT(plc_iom_get() && i0 == 8 && i1 == 8);
    change_reply(HOLD, 9);
    wait_reply(HOLD);
    pal_sleep_ms(IB_IOM_TIMEOUT_MS + 10);
    EXPECT(!plc_iom_get() && i0 == 8 && i1 == 8);
    ib_iom_stat_t st;
    ib_iom_stat(&st);
    EXPECT(!st.link_up && st.errors && st.timeouts);
}

static void *stop_owner(void *arg)
{
    plc_iom_stop();
    pal_mutex_lock(&gate);
    stopped = true;
    pal_mutex_unlock(&gate);
    return NULL;
}

static void check_stop(void)
{
    pal_thread_t owner;
    if (pal_thread_create(&owner, stop_owner, NULL, 0, 0) != PAL_OK) {
        EXPECT(false);
        change_reply(GOOD, 10);
        return;
    }
    pal_sleep_ms(20);
    pal_mutex_lock(&gate);
    EXPECT(blocked && !stopped);
    pal_mutex_unlock(&gate);
    change_reply(GOOD, 10);
    EXPECT(pal_thread_join(&owner) == PAL_OK);
    pal_mutex_lock(&gate);
    unsigned count = requests, sent = writes_seen;
    EXPECT(stopped);
    pal_mutex_unlock(&gate);
    pal_sleep_ms(30);
    pal_mutex_lock(&gate);
    EXPECT(requests == count);
    pal_mutex_unlock(&gate);
    change_reply(TIMEOUT, 11);
    EXPECT(!plc_iom_start());
    change_reply(GOOD, 12);
    EXPECT(plc_iom_start());
    wait_reply(GOOD);
    pal_mutex_lock(&gate);
    EXPECT(writes_seen == sent);
    pal_mutex_unlock(&gate);
    EXPECT(plc_iom_get() && i0 == 12 && i1 == 12);
    q0 = q1 = 13;
    EXPECT(plc_iom_set());
    wait_reply(GOOD);
    pal_mutex_lock(&gate);
    EXPECT(outgoing == 13 && !mixed);
    pal_mutex_unlock(&gate);
    plc_iom_stop();
}

int main(void)
{
    if (pal_mutex_init(&gate) != PAL_OK)
        return 2;
    plc_iom_init();
    EXPECT(map_locations(points, 4));
    check_images();
    check_link();
    check_stop();
    EXPECT(ib_iom_shutdown());
    pal_mutex_destroy(&gate);
    return failures ? 1 : 0;
}
