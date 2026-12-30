#include <plc/ib/ib.h>

#include <plc/pal/pal.h>

#include <stdio.h>
#include <string.h>

/*
 * PLCIB end to end test.
 *
 * Two nodes (a CPU master and an IO slave) are connected through the in
 * memory CAN channel, exactly like two modules on a real bus. The slave runs
 * in its own thread and only ever polls, the master issues requests - the
 * same shape as the real system, and no PLC hardware is needed.
 */

#define IB_NODE_CPU  1u
#define IB_NODE_IO   2u

static int failures = 0;

#define CHECK(cond)                                                   \
    do {                                                              \
        if (!(cond)) {                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            failures++;                                               \
        }                                                             \
    } while (0)

/*---------------------------------------------------------------------------*/
/* Test fixtures                                                              */
/*---------------------------------------------------------------------------*/

static ib_bus_t       cpu_bus;
static ib_bus_t       io_bus;
static ib_transport_t cpu_tp;
static ib_transport_t io_tp;
static ib_can_tp_t    cpu_can;
static ib_can_tp_t    io_can;

static pal_mutex_t io_lock;
static bool io_run;

static uint8_t io_image[64];

/* Set when the slave saw a broadcast, used by test_bus_broadcast(). */
static bool io_bcast_seen;

/*---------------------------------------------------------------------------*/
/* Slave side: answers an IO image request with the input image               */
/*---------------------------------------------------------------------------*/

static int io_handler(void *ctx, const ib_pkt_t *pkt)
{
    ib_msg_io_image_t m;
    ib_pkt_t          rsp;

    (void)ctx;

    if (pkt->dst == IB_NODE_BCAST) {
        pal_mutex_lock(&io_lock);
        io_bcast_seen = true;
        pal_mutex_unlock(&io_lock);
        return 0;
    }
    if (pkt->type != (uint8_t)IB_MSG_IO_IMAGE) {
        return 0;
    }
    if (ib_msg_unpack_io_image(pkt->payload, pkt->len, &m) != IB_OK) {
        return 0;
    }

    /* Echo the image back, flagged as the last chunk. */
    m.flags = IB_IO_IMG_F_LAST;
    memset(&rsp, 0, sizeof(rsp));
    rsp.type = (uint8_t)IB_MSG_IO_IMAGE;
    rsp.len  = (uint8_t)ib_msg_pack_io_image(&m, rsp.payload, sizeof(rsp.payload));

    return ib_bus_reply(&io_bus, pkt, &rsp);
}

/* Hold each sender after putting its first FF on the real loopback.
 * Neither side can read until both FFs are on the wire. */
static int (*send_raw)(ib_can_if_t *, const ib_can_frame_t *);
static unsigned first_frames, heartbeats;
static int heartbeat_rc;

static int cross_first_frames(ib_can_if_t *can, const ib_can_frame_t *frame)
{
    int rc = send_raw(can, frame);
    if ((frame->data[0] >> 4) != 1)
        return rc;
    uint64_t start = pal_time_ms();
    pal_mutex_lock(&io_lock);
    if (first_frames < 2)
        ++first_frames;
    while (first_frames < 2 && pal_time_ms() - start < 150) {
        pal_mutex_unlock(&io_lock);
        pal_yield();
        pal_mutex_lock(&io_lock);
    }
    bool crossed = first_frames == 2;
    pal_mutex_unlock(&io_lock);
    return crossed ? rc : IB_ETIME;
}

static int receive_heartbeat(void *ctx, const ib_pkt_t *pkt)
{
    ib_msg_heartbeat_t hb;
    if (pkt->type == IB_MSG_HEARTBEAT && pkt->seq == 0 &&
        ib_msg_unpack_heartbeat(pkt->payload, pkt->len, &hb) == IB_OK &&
        hb.state == IB_STATE_RUN && hb.uptime_ms == 123)
        ++heartbeats;
    return 0;
}

static void *io_task(void *arg)
{
    (void)arg;
    ib_msg_heartbeat_t hb = { .uptime_ms = 123, .state = IB_STATE_RUN };
    ib_pkt_t pkt = { .dst = IB_NODE_CPU, .type = IB_MSG_HEARTBEAT };
    pkt.len = (uint8_t)ib_msg_pack_heartbeat(&hb, pkt.payload, sizeof pkt.payload);
    heartbeat_rc = ib_bus_post(&io_bus, &pkt);

    pal_mutex_lock(&io_lock);
    while (io_run) {
        pal_mutex_unlock(&io_lock);
        (void)ib_bus_poll(&io_bus, 10);
        pal_mutex_lock(&io_lock);
    }
    pal_mutex_unlock(&io_lock);
    return NULL;
}

/*---------------------------------------------------------------------------*/
/* Raw ISO-TP receiver task, used by the multi frame test                     */
/*---------------------------------------------------------------------------*/

typedef struct
{
    ib_can_tp_t *tp;
    uint8_t     *buf;
    uint16_t     cap;
    volatile int len;
} ib_tp_rx_arg_t;

static void *ib_tp_rx_task(void *arg)
{
    ib_tp_rx_arg_t *a = (ib_tp_rx_arg_t *)arg;

    a->len = ib_can_tp_recv(a->tp, a->buf, a->cap, 2000);
    return NULL;
}

/*---------------------------------------------------------------------------*/
/* Tests                                                                      */
/*---------------------------------------------------------------------------*/

static void test_crc16(void)
{
    /* CRC16/CCITT-FALSE of "123456789" is 0x29B1. */
    const uint8_t *s = (const uint8_t *)"123456789";

    CHECK(ib_crc16(s, 9) == 0x29B1u);
}

static void test_codec_roundtrip(void)
{
    ib_pkt_t tx;
    ib_pkt_t rx;
    uint8_t  buf[IB_PKT_MAX];
    uint16_t len = 0;
    int      rc;

    memset(&tx, 0, sizeof(tx));
    tx.src  = IB_NODE_CPU;
    tx.dst  = IB_NODE_IO;
    tx.type = (uint8_t)IB_MSG_CONFIG;
    tx.seq  = 0x42;
    tx.len  = 4;
    tx.payload[0] = 0xDE;
    tx.payload[1] = 0xAD;
    tx.payload[2] = 0xBE;
    tx.payload[3] = 0xEF;

    rc = ib_pkt_encode(&tx, buf, sizeof(buf), &len);
    CHECK(rc == IB_OK);
    CHECK(len == (IB_HDR_LEN + 4 + IB_CRC_LEN));

    rc = ib_pkt_decode(buf, len, &rx);
    CHECK(rc == IB_OK);
    CHECK(rx.src == IB_NODE_CPU);
    CHECK(rx.dst == IB_NODE_IO);
    CHECK(rx.type == (uint8_t)IB_MSG_CONFIG);
    CHECK(rx.seq == 0x42);
    CHECK(rx.len == 4);
    CHECK(memcmp(rx.payload, tx.payload, 4) == 0);
}

static void test_codec_detects_corruption(void)
{
    ib_pkt_t tx;
    ib_pkt_t rx;
    uint8_t  buf[IB_PKT_MAX];
    uint16_t len = 0;

    memset(&tx, 0, sizeof(tx));
    tx.src  = IB_NODE_CPU;
    tx.dst  = IB_NODE_IO;
    tx.type = (uint8_t)IB_MSG_HEARTBEAT;
    tx.len  = 8;
    for (uint16_t i = 0; i < 8; i++) {
        tx.payload[i] = (uint8_t)i;
    }

    CHECK(ib_pkt_encode(&tx, buf, sizeof(buf), &len) == IB_OK);

    /* Flip a bit in the payload: the CRC must catch it. */
    buf[IB_HDR_LEN + 3] ^= 0x01u;
    CHECK(ib_pkt_decode(buf, len, &rx) == IB_ECRC);

    /* Wrong magic. */
    buf[IB_HDR_LEN + 3] ^= 0x01u;
    buf[0] = 0x56u;
    CHECK(ib_pkt_decode(buf, len, &rx) == IB_EFMT);

    /* Truncated packet. */
    buf[0] = (uint8_t)IB_MAGIC;
    CHECK(ib_pkt_decode(buf, (uint16_t)(len - 1u), &rx) == IB_EFMT);

    /* Wrong version. */
    buf[1] = 0x99u;
    CHECK(ib_pkt_decode(buf, len, &rx) == IB_EFMT);
}

static void test_can_tp_single_and_multi_frame(void)
{
    uint8_t       small[4] = { 0x01, 0x02, 0x03, 0x04 };
    static uint8_t large[200];
    uint8_t       rx[256];
    int           n;

    /* A buffer of 4 bytes fits into one single frame. */
    n = ib_can_tp_send(&cpu_can, small, sizeof(small));
    CHECK(n == 4);
    n = ib_can_tp_recv(&io_can, rx, sizeof(rx), 200);
    CHECK(n == 4);
    CHECK(memcmp(rx, small, 4) == 0);

    /* 200 bytes need a first frame plus consecutive frames. The receiver has
     * to run concurrently, because the sender waits for its flow control. */
    {
        ib_tp_rx_arg_t arg;
        pal_thread_t   rx_thread;

        for (uint16_t i = 0; i < sizeof(large); i++) {
            large[i] = (uint8_t)(i & 0xFFu);
        }

        arg.tp  = &cpu_can;               /* the other end of the link     */
        arg.buf = rx;
        arg.cap = sizeof(rx);
        arg.len = -1;

        CHECK(pal_thread_create(&rx_thread, ib_tp_rx_task, &arg,
                                PAL_THREAD_STACK_DEFAULT, 0) == PAL_OK);
        pal_sleep_ms(5);

        n = ib_can_tp_send(&io_can, large, sizeof(large));
        CHECK(n == (int)sizeof(large));

        CHECK(pal_thread_join(&rx_thread) == PAL_OK);

        CHECK(arg.len == (int)sizeof(large));
        if (arg.len == (int)sizeof(large)) {
            CHECK(memcmp(rx, large, sizeof(large)) == 0);
        }
    }

    /* A buffer larger than the reassembly buffer must be refused. */
    n = ib_can_tp_send(&cpu_can, large, (uint16_t)(IB_CAN_TP_BUF_MAX + 1u));
    CHECK(n == IB_ESIZE);

    /* Nothing pending any more: the next receive must time out. */
    n = ib_can_tp_recv(&io_can, rx, sizeof(rx), 20);
    CHECK(n == 0);
}

static void test_can_id(void)
{
    uint32_t id = IB_CAN_ID(IB_NODE_CPU, IB_NODE_IO);

    CHECK(IB_CAN_ID_GET_SRC(id) == IB_NODE_CPU);
    CHECK(IB_CAN_ID_GET_DST(id) == IB_NODE_IO);
    CHECK((id & 0x80000000u) == 0u);
}

static void test_msg_helpers(void)
{
    ib_msg_heartbeat_t hb;
    ib_msg_diag_t      dg;
    ib_msg_config_t    cfg;
    ib_msg_cmd_t       cmd;
    ib_msg_ack_t       ack;
    uint8_t            buf[64];
    int                n;

    hb.uptime_ms = 0x01020304u;
    hb.state = IB_STATE_RUN;
    hb.fw_major = 4; hb.fw_minor = 0;
    n = ib_msg_pack_heartbeat(&hb, buf, sizeof(buf));
    CHECK(n == 7);
    CHECK(ib_msg_unpack_heartbeat(buf, (uint16_t)n, &hb) == IB_OK);
    CHECK(hb.uptime_ms == 0x01020304u);
    CHECK(hb.state == IB_STATE_RUN);

    dg.code = 0x0102;
    dg.severity = 3;
    dg.len = 4;
    memcpy(dg.text, "overt", 4);
    n = ib_msg_pack_diag(&dg, buf, sizeof(buf));
    CHECK(n == 8);
    CHECK(ib_msg_unpack_diag(buf, (uint16_t)n, &dg) == IB_OK);
    CHECK(dg.code == 0x0102);
    CHECK(memcmp(dg.text, "overt", 4) == 0);

    cfg.key = IB_CFG_KEY_CAN_BITRATE;
    cfg.len = 4;
    cfg.value[0] = 0; cfg.value[1] = 0; cfg.value[2] = 0x1D; cfg.value[3] = 0x4C;
    n = ib_msg_pack_config(&cfg, buf, sizeof(buf));
    CHECK(n == 6);
    CHECK(ib_msg_unpack_config(buf, (uint16_t)n, &cfg) == IB_OK);
    CHECK(cfg.key == IB_CFG_KEY_CAN_BITRATE);
    CHECK(cfg.len == 4);

    cmd.cmd = IB_CMD_RESET;
    cmd.arg = 1;
    n = ib_msg_pack_cmd(&cmd, buf, sizeof(buf));
    CHECK(n == 2);
    CHECK(ib_msg_unpack_cmd(buf, (uint16_t)n, &cmd) == IB_OK);
    CHECK(cmd.cmd == IB_CMD_RESET);

    ack.ack_seq = 0x7F;
    ack.status  = 0;
    n = ib_msg_pack_ack(&ack, buf, sizeof(buf));
    CHECK(n == 2);
    CHECK(ib_msg_unpack_ack(buf, (uint16_t)n, &ack) == IB_OK);
    CHECK(ack.ack_seq == 0x7F);

    CHECK(strcmp(ib_msg_type_name(IB_MSG_IO_IMAGE), "io-image") == 0);
    CHECK(strcmp(ib_msg_type_name(0x7F), "unknown") == 0);
}

/*---------------------------------------------------------------------------*/
/* Bus level: the CPU asks the IO module for its input image                  */
/*---------------------------------------------------------------------------*/

static void test_bus_request_response(void)
{
    ib_pkt_t          req;
    ib_pkt_t          rsp;
    ib_msg_io_image_t tx_img;
    ib_msg_io_image_t rx_img;
    int               rc;

    for (uint16_t i = 0; i < 32; i++) {
        io_image[i] = (uint8_t)(0x40u + i);
    }

    memset(&tx_img, 0, sizeof(tx_img));
    tx_img.img    = IB_IMG_INPUT;
    tx_img.offset = 0;
    tx_img.len    = 32;
    memcpy(tx_img.data, io_image, 32);

    memset(&req, 0, sizeof(req));
    req.dst  = IB_NODE_IO;
    req.type = (uint8_t)IB_MSG_IO_IMAGE;
    req.len  = (uint8_t)ib_msg_pack_io_image(&tx_img, req.payload, sizeof(req.payload));

    rc = ib_bus_request(&cpu_bus, &req, &rsp, 500);
    CHECK(rc == IB_OK);

    if (rc == IB_OK) {
        CHECK(rsp.type == (uint8_t)IB_MSG_IO_IMAGE);
        CHECK(rsp.src == IB_NODE_IO);

        rc = ib_msg_unpack_io_image(rsp.payload, rsp.len, &rx_img);
        CHECK(rc == IB_OK);
        CHECK(rx_img.len == 32);
        CHECK(rx_img.offset == 0);
        CHECK((rx_img.flags & IB_IO_IMG_F_LAST) != 0u);
        CHECK(memcmp(rx_img.data, io_image, 32) == 0);
    }
}

/*---------------------------------------------------------------------------*/
/* Bus level: reliable send, and giving up when nobody answers                */
/*---------------------------------------------------------------------------*/

static void test_bus_send_acknowledged(void)
{
    ib_pkt_t pkt;
    int      rc;

    memset(&pkt, 0, sizeof(pkt));
    pkt.dst  = IB_NODE_IO;
    pkt.type = (uint8_t)IB_MSG_CMD;
    pkt.len  = 2;
    pkt.payload[0] = IB_CMD_START;
    pkt.payload[1] = 0;

    rc = ib_bus_send(&cpu_bus, &pkt);
    CHECK(rc == IB_OK);
}

static void test_bus_send_timeout(void)
{
    ib_pkt_t pkt;
    int      rc;

    cpu_bus.retries     = 1;
    cpu_bus.ack_timeout = 20;

    memset(&pkt, 0, sizeof(pkt));
    pkt.dst  = 0x0Eu;                    /* nobody at this address        */
    pkt.type = (uint8_t)IB_MSG_CMD;
    pkt.len  = 2;
    pkt.payload[0] = IB_CMD_STOP;

    rc = ib_bus_send(&cpu_bus, &pkt);
    CHECK(rc == IB_ETIME);
    CHECK(cpu_bus.retx >= 1u);

    cpu_bus.retries     = 3;
    cpu_bus.ack_timeout = 100;
}

static void test_bus_broadcast(void)
{
    ib_pkt_t pkt;
    int      rc;

    memset(&pkt, 0, sizeof(pkt));
    pkt.dst  = IB_NODE_BCAST;
    pkt.type = (uint8_t)IB_MSG_CMD;
    pkt.len  = 2;
    pkt.payload[0] = IB_CMD_STOP;
    pkt.payload[1] = 0;

    rc = ib_bus_post(&cpu_bus, &pkt);
    CHECK(rc == IB_OK);

    /* The slave task must see it even though it was not addressed to it. */
    uint64_t start = pal_time_ms();
    bool seen;
    do {
        pal_mutex_lock(&io_lock);
        seen = io_bcast_seen;
        pal_mutex_unlock(&io_lock);
        if (!seen)
            pal_sleep_ms(1);
    } while (!seen && pal_time_ms() - start < 500);
    CHECK(seen);
}

int main(void)
{
    pal_thread_t io_thread;

    /* Two endpoints on the in memory CAN channel, one per module. */
    ib_can_if_t *cpu_can_if = ib_can_loopback_if();
    ib_can_if_t *io_can_if  = ib_can_loopback_if();

    CHECK(cpu_can_if != NULL);
    CHECK(io_can_if != NULL);

    CHECK(ib_can_tp_init(&cpu_can, cpu_can_if, IB_NODE_CPU, IB_NODE_IO) == IB_OK);
    CHECK(ib_can_tp_init(&io_can,  io_can_if,  IB_NODE_IO,  IB_NODE_CPU) == IB_OK);

    CHECK(ib_can_tp_transport(&cpu_tp, &cpu_can) == IB_OK);
    CHECK(ib_can_tp_transport(&io_tp,  &io_can)  == IB_OK);

    CHECK(ib_bus_init(&cpu_bus, &cpu_tp, IB_NODE_CPU) == IB_OK);
    CHECK(ib_bus_init(&io_bus,  &io_tp,  IB_NODE_IO)  == IB_OK);

    CHECK(ib_bus_set_handler(&io_bus, io_handler, NULL) == IB_OK);

    test_crc16();
    test_codec_roundtrip();
    test_codec_detects_corruption();
    test_can_tp_single_and_multi_frame();
    test_can_id();
    test_msg_helpers();

    /* Start the slave task, then exercise the bus. */
    if (pal_mutex_init(&io_lock) != PAL_OK)
        return 1;
    send_raw = cpu_can_if->send;
    CHECK(send_raw == io_can_if->send);
    io_can_if->send = cpu_can_if->send = cross_first_frames;
    CHECK(ib_bus_set_handler(&cpu_bus, receive_heartbeat, NULL) == IB_OK);
    io_run = true;
    if (pal_thread_create(&io_thread, io_task, NULL,
                          PAL_THREAD_STACK_DEFAULT, 0) != PAL_OK) {
        printf("cannot start the IO task\n");
        return 1;
    }

    test_bus_request_response();
    CHECK(heartbeats == 1 && cpu_bus.retx == 0);
    test_bus_send_acknowledged();
    test_bus_broadcast();
    test_bus_send_timeout();

    pal_mutex_lock(&io_lock);
    io_run = false;
    pal_mutex_unlock(&io_lock);
    CHECK(pal_thread_join(&io_thread) == PAL_OK);
    CHECK(heartbeat_rc == IB_OK && first_frames == 2);
    io_can_if->send = cpu_can_if->send = send_raw;
    pal_mutex_destroy(&io_lock);

    ib_bus_close(&cpu_bus);
    ib_bus_close(&io_bus);
    cpu_can_if->close(cpu_can_if);
    io_can_if->close(io_can_if);

    if (failures != 0) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all PLCIB tests passed\n");
    return 0;
}
