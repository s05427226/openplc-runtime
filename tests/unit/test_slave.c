#include <plc/ib/ib_slave.h>
#include <plc/pal/pal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Slave check failed at line %d: %s\n", __LINE__, #expr); \
    exit(1); } } while (0)

enum { OK, LOCK, BACKEND, OPEN, SEGMENT, TRANSPORT, BUS, HANDLER, CREATE, JOIN };
static int fault, locks, buses, opened, workers;
static unsigned opens, closes, lookups;
static const char *expected_device;
static uint32_t expected_bitrate;
static pal_mutex_t gate;
static ib_bus_t *slave;
static ib_pkt_t reply;
static unsigned callbacks;
static bool held, joining;

int slave_mutex_init(pal_mutex_t *mutex)
{
    CHECK(!locks);
    if (fault == LOCK) return PAL_FAIL;
    ++locks;
    return pal_mutex_init(mutex);
}

void slave_mutex_destroy(pal_mutex_t *mutex)
{
    CHECK(locks && !workers && !buses && !opened);
    --locks;
    pal_mutex_destroy(mutex);
}

int slave_thread_create(pal_thread_t *thread, pal_thread_fn_t fn, void *ctx,
                        uint32_t size, uint8_t priority)
{
    CHECK(locks && buses && !workers);
    if (fault == CREATE) return PAL_FAIL;
    ++workers;
    return pal_thread_create(thread, fn, ctx, size, priority);
}

int slave_thread_join(pal_thread_t *thread)
{
    CHECK(workers == 1);
    if (fault == JOIN) return PAL_FAIL;
    pal_mutex_lock(&gate);
    joining = true;
    pal_mutex_unlock(&gate);
    CHECK(pal_thread_join(thread) == PAL_OK);
    --workers;
    return PAL_OK;
}

static int open_can(ib_can_if_t *can, const char *device, uint32_t bitrate)
{
    CHECK(!opened && !can->ctx && !strcmp(device, expected_device));
    CHECK(bitrate == expected_bitrate);
    ++opens;
    if (fault == OPEN) return IB_EIO;
    ++opened;
    can->ctx = can;
    return 1;
}

static void close_can(ib_can_if_t *can)
{
    CHECK(opened && can->ctx == can && !buses && !workers && locks);
    can->ctx = NULL;
    --opened;
    ++closes;
}

static int send_frame(ib_can_if_t *can, const ib_can_frame_t *frame)
{
    (void)can; (void)frame;
    return 1;
}

static int recv_frame(ib_can_if_t *can, ib_can_frame_t *frame, uint32_t ms)
{
    (void)can; (void)frame; (void)ms;
    return 0;
}

static ib_can_if_t backend = {"mock", open_can, send_frame, recv_frame, close_can, NULL};

ib_can_if_t *ib_can_default_if(void)
{
    ++lookups;
    return fault == BACKEND ? NULL : &backend;
}

int ib_can_tp_init(ib_can_tp_t *tp, ib_can_if_t *can, uint8_t node, uint8_t peer)
{
    CHECK(can->ctx == can && node == IB_SLAVE_NODE && peer == IB_SLAVE_PEER);
    tp->can = can;
    return fault == SEGMENT ? IB_EIO : IB_OK;
}

int ib_can_tp_transport(ib_transport_t *t, ib_can_tp_t *tp)
{
    t->ctx = tp;
    return fault == TRANSPORT ? IB_EIO : IB_OK;
}

int ib_bus_init(ib_bus_t *bus, ib_transport_t *tp, uint8_t node)
{
    CHECK(node == IB_SLAVE_NODE && !buses);
    if (fault == BUS) return IB_EIO;
    ++buses;
    bus->tp = tp;
    return IB_OK;
}

int ib_bus_set_handler(ib_bus_t *bus, ib_handler_fn fn, void *ctx)
{
    slave = bus;
    bus->handler = fn;
    bus->handler_ctx = ctx;
    return fault == HANDLER ? IB_EIO : IB_OK;
}

void ib_bus_close(ib_bus_t *bus)
{
    CHECK(bus->tp && !workers && buses == 1);
    --buses;
    bus->tp = NULL;
}

int ib_bus_reply(ib_bus_t *bus, const ib_pkt_t *req, ib_pkt_t *rsp)
{
    (void)bus; (void)req;
    reply = *rsp;
    return IB_OK;
}

int ib_bus_post(ib_bus_t *bus, ib_pkt_t *pkt)
{
    CHECK(bus->tp && pkt->type == IB_MSG_HEARTBEAT);
    return IB_OK;
}

int ib_bus_poll(ib_bus_t *bus, uint32_t timeout)
{
    (void)timeout;
    ib_pkt_t cmd = {.type = IB_MSG_CMD, .len = 2, .payload = {IB_CMD_START, 7}};
    pal_sleep_ms(1);
    return bus->handler(bus->handler_ctx, &cmd);
}

static void command(uint8_t cmd, uint8_t arg, void *ctx)
{
    CHECK(ctx == &callbacks && cmd == IB_CMD_START && arg == 7);
    pal_mutex_lock(&gate);
    ++callbacks;
    while (held) {
        pal_mutex_unlock(&gate);
        pal_sleep_ms(1);
        pal_mutex_lock(&gate);
    }
    pal_mutex_unlock(&gate);
}

static unsigned count(void)
{
    pal_mutex_lock(&gate);
    unsigned n = callbacks;
    pal_mutex_unlock(&gate);
    return n;
}

static void wait_callback(unsigned previous)
{
    uint64_t start = pal_time_ms();
    while (count() == previous && pal_time_ms() - start < 1000)
        pal_sleep_ms(1);
    CHECK(count() > previous);
}

static void *release_callback(void *unused)
{
    (void)unused;
    pal_mutex_lock(&gate);
    while (!joining) {
        pal_mutex_unlock(&gate);
        pal_sleep_ms(1);
        pal_mutex_lock(&gate);
    }
    held = false;
    pal_mutex_unlock(&gate);
    return NULL;
}

static void check_images(void)
{
    /* Invoke the registered handler synchronously, before starting a worker. */
    ib_pkt_t old = { .type = IB_MSG_IO_IMAGE };
    ib_msg_io_image_t image = { .img = IB_IMG_OUTPUT, .len = 2, .data = {17, 42} };
    uint8_t output[IB_SLAVE_OUTPUT_SZ];
    uint8_t input[IB_SLAVE_INPUT_SZ] = {0};
    input[127] = 91;
    ib_slave_set_input(input, sizeof input);
#define DELIVER(packet) slave->handler(slave->handler_ctx, &(packet))
#define PACK() old.len = (uint8_t)ib_msg_pack_io_image(&image, old.payload, sizeof old.payload)
    PACK();
    CHECK(DELIVER(old) == IB_OK);
    CHECK(reply.type == IB_MSG_IO_IMAGE && reply.len == sizeof input + 6 &&
          !reply.payload[1] && reply.payload[6 + 127] == 91);
    image.flags = IB_IO_IMG_F_PROBE;
    image.data[0] = 88;
    PACK();
    CHECK(DELIVER(old) == IB_EFMT);
    image.len = 0;
    PACK();
    CHECK(DELIVER(old) == IB_OK && reply.payload[1] == IB_IO_IMG_F_RANGES);

    ib_pkt_t req = { .type = IB_MSG_IO_RANGES, .len = 11,
        .payload = {1, 2, IB_SLAVE_OUTPUT_SZ, 127, 1, 0, 1, 127, 1, 55, 66} };
    ib_pkt_t bad = req;
    --bad.len;
    CHECK(DELIVER(bad) == IB_EFMT);
    bad = req;
    bad.payload[7] = 0;   /* overlapping writes */
    CHECK(DELIVER(bad) == IB_EFMT);
    bad = req;
    bad.payload[7] = 128; /* second write outside Q */
    CHECK(DELIVER(bad) == IB_EFMT);
    bad = req;
    bad.payload[4] = 2;   /* invalid I must also prevent writing Q */
    CHECK(DELIVER(bad) == IB_EFMT);
    bad = req;
    bad.payload[0] = 0x81;
    CHECK(DELIVER(bad) == IB_EFMT);
    bad = req;
    --bad.payload[2];
    CHECK(DELIVER(bad) == IB_EFMT);
    ib_slave_get_output(output, sizeof output);
    CHECK(output[0] == 17 && output[1] == 42 && !output[127]);
    CHECK(DELIVER(req) == IB_OK && reply.type == IB_MSG_IO_RANGES);
    CHECK(reply.len == 10 && reply.payload[0] == 0x81 && reply.payload[9] == 91);
    ib_slave_get_output(output, sizeof output);
    CHECK(output[0] == 55 && !output[1] && output[127] == 66);
#undef PACK
#undef DELIVER
}

static void clean(void)
{
    CHECK(ib_slave_shutdown() == IB_OK && ib_slave_stop() == IB_OK);
    CHECK(!locks && !workers && !opened && !buses);
    CHECK(ib_slave_start() != IB_OK);
}

int main(void)
{
    CHECK(pal_mutex_init(&gate) == PAL_OK);
    clean();
    CHECK(ib_slave_init_device(NULL, 0, IB_SLAVE_NODE) == IB_EARG);
    CHECK(ib_slave_init(NULL, IB_NODE_BCAST) == IB_EARG);
    CHECK(!lookups);
    expected_device = "mock-3";
    expected_bitrate = 125000;
    for (fault = LOCK; fault <= CREATE; ++fault) {
        opens = closes = 0;
        int rc = ib_slave_init_device(expected_device, expected_bitrate, IB_SLAVE_NODE);
        if (fault == CREATE) {
            CHECK(rc == IB_OK);
            rc = ib_slave_start();
        }
        CHECK(rc != IB_OK);
        CHECK(opens == (unsigned)(fault >= OPEN));
        CHECK(closes == (unsigned)(fault > OPEN));
        CHECK(!locks && !workers && !opened && !buses);
        clean();
    }

    fault = OK;
    opens = closes = lookups = 0;
    CHECK(ib_slave_init_device(expected_device, expected_bitrate, IB_SLAVE_NODE) == IB_OK);
    CHECK(ib_slave_init(NULL, IB_SLAVE_NODE) != IB_OK);
    CHECK(opens == 1 && lookups == 1);
    check_images();
    ib_slave_set_cmd_handler(command, &callbacks);
    held = true;
    CHECK(ib_slave_start() == IB_OK && ib_slave_start() == IB_OK);
    wait_callback(0);
    pal_thread_t helper;
    CHECK(pal_thread_create(&helper, release_callback, NULL, 0, 0) == PAL_OK);
    CHECK(ib_slave_stop() == IB_OK && count() == 1);
    CHECK(pal_thread_join(&helper) == PAL_OK);
    for (int i = 0; i < 5; ++i) {
        unsigned before = count();
        CHECK(ib_slave_start() == IB_OK);
        wait_callback(before);
        CHECK(ib_slave_stop() == IB_OK && !workers && !closes);
        unsigned stopped = count();
        pal_sleep_ms(5);
        CHECK(count() == stopped);
    }

    CHECK(ib_slave_start() == IB_OK);
    fault = JOIN;
    CHECK(ib_slave_shutdown() == IB_EIO);
    CHECK(ib_slave_start() != IB_OK && workers && buses && opened && locks);
    fault = OK;
    clean();
    CHECK(opens == 1 && closes == 1);

    ib_can_if_t borrowed = backend;
    borrowed.ctx = &borrowed;
    fault = HANDLER;
    CHECK(ib_slave_init(&borrowed, IB_SLAVE_NODE) != IB_OK);
    clean();
    fault = OK;
    CHECK(ib_slave_init(&borrowed, IB_SLAVE_NODE) == IB_OK);
    CHECK(ib_slave_start() == IB_OK);
    clean();
    CHECK(borrowed.ctx == &borrowed && lookups == 1 && opens == closes);

    expected_device = IB_IOM_CAN_DEVICE;
    expected_bitrate = IB_IOM_CAN_BITRATE;
    CHECK(ib_slave_init(NULL, IB_SLAVE_NODE) == IB_OK);
    clean();
    CHECK(opens == 2 && closes == 2);
    pal_mutex_destroy(&gate);
    return 0;
}
