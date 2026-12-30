#include <plc/ib/ib_slave.h>

#include <plc/pal/pal.h>

#include <string.h>
#include "ib_ranges.h"

#if IB_SLAVE_INPUT_SZ > IB_IO_IMAGE_DATA_MAX || IB_SLAVE_OUTPUT_SZ > IB_IO_IMAGE_DATA_MAX
#error "Remote I/O requires a single complete image in each direction"
#endif

/*
 * Slave side of the internal bus - the IO / communication module firmware.
 *
 * One task polls the bus, answers image requests and commands, and sends a
 * heartbeat. The module's own I/O code publishes its input image and reads
 * the output image; this task never touches the hardware.
 */

static ib_bus_t        ib_slave_bus;
static ib_can_tp_t     ib_slave_can;
static ib_transport_t  ib_slave_tp;
static ib_can_if_t    *ib_slave_can_if;
static bool owns_can;

static pal_mutex_t     ib_slave_lock;
static uint8_t         ib_slave_img_in[IB_SLAVE_INPUT_SZ];
static uint8_t         ib_slave_img_out[IB_SLAVE_OUTPUT_SZ];

static bool            ib_slave_run;
static pal_thread_t    ib_slave_thread;
static bool            ib_slave_up;

static ib_slave_cmd_fn ib_slave_cmd;
static void           *ib_slave_cmd_ctx;

static uint8_t         ib_slave_fw[2] = { 1, 0 };

/*---------------------------------------------------------------------------*/
/* Request handling                                                           */
/*---------------------------------------------------------------------------*/

static int serve_ranges(const ib_pkt_t *pkt)
{
    const uint8_t *p = pkt->payload;
    if (pkt->len < IB_RANGE_HEADER || p[0] > IB_RANGE_MAX || p[1] > IB_RANGE_MAX ||
        p[2] != (p[1] ? sizeof ib_slave_img_out : 0))
        return IB_EFMT;
    unsigned header = ib_ranges_header_size(p);
    if (pkt->len < header)
        return IB_EFMT;
    const uint8_t *inputs = p + IB_RANGE_HEADER;
    const uint8_t *outputs = inputs + 2u * p[0];
    int bytes = ib_ranges_size(outputs, p[1], sizeof ib_slave_img_out);
    if (bytes < 0 || header + bytes != pkt->len ||
        ib_ranges_size(inputs, p[0], sizeof ib_slave_img_in) < 0)
        return IB_EFMT;

    ib_pkt_t rsp = { .type = IB_MSG_IO_RANGES };
    memcpy(rsp.payload, p, header);
    rsp.payload[0] |= IB_RANGE_REPLY;
    pal_mutex_lock(&ib_slave_lock);
    if (p[1])
        ib_ranges_scatter(ib_slave_img_out, sizeof ib_slave_img_out, p + header, outputs, p[1]);
    rsp.len = (uint8_t)(header + ib_ranges_gather(rsp.payload + header,
                                                 ib_slave_img_in, inputs, p[0]));
    pal_mutex_unlock(&ib_slave_lock);
    return ib_bus_reply(&ib_slave_bus, pkt, &rsp);
}

static int ib_slave_handler(void *ctx, const ib_pkt_t *pkt)
{
    (void)ctx;

    if (pkt->type == (uint8_t)IB_MSG_CMD) {
        ib_msg_cmd_t c;

        if (ib_msg_unpack_cmd(pkt->payload, pkt->len, &c) == IB_OK) {
            pal_mutex_lock(&ib_slave_lock);
            ib_slave_cmd_fn handler = ib_slave_cmd;
            void *arg = ib_slave_cmd_ctx;
            pal_mutex_unlock(&ib_slave_lock);
            if (handler)
                handler(c.cmd, c.arg, arg);
        }
        return 0;
    }

    if (pkt->type == IB_MSG_IO_RANGES)
        return serve_ranges(pkt);

    if (pkt->type != (uint8_t)IB_MSG_IO_IMAGE) {
        return 0;
    }

    ib_msg_io_image_t m;
    if (ib_msg_unpack_io_image(pkt->payload, pkt->len, &m) != IB_OK ||
        m.img != IB_IMG_OUTPUT || m.offset || m.len > sizeof ib_slave_img_out)
        return IB_EFMT;
    bool probe = m.flags == IB_IO_IMG_F_PROBE;
    if ((probe && m.len) || (!probe && (m.flags & (IB_IO_IMG_F_PROBE | IB_IO_IMG_F_RANGES))))
        return IB_EFMT;

    /* Legacy writes (including the probe utility's short write) start at
     * zero. An empty OUTPUT never changes any part of the output image. */
    pal_mutex_lock(&ib_slave_lock);
    if (m.len)
        memcpy(ib_slave_img_out, m.data, m.len);
    m.img = IB_IMG_INPUT;
    m.flags = probe ? IB_IO_IMG_F_RANGES : 0;
    m.len = sizeof ib_slave_img_in;
    memcpy(m.data, ib_slave_img_in, m.len);
    pal_mutex_unlock(&ib_slave_lock);

    ib_pkt_t rsp = { .type = IB_MSG_IO_IMAGE };
    rsp.len = (uint8_t)ib_msg_pack_io_image(&m, rsp.payload, sizeof rsp.payload);
    return ib_bus_reply(&ib_slave_bus, pkt, &rsp);
}

/*
 * The heartbeat is addressed to the master, not broadcast. A broadcast has no
 * single receiver to grant flow control, so it would either have to skip
 * segmentation or block the sender - and a sender that blocks cannot answer
 * the requests it is supposed to serve. Every slave reports to its master,
 * which is the topology the internal bus uses anyway.
 */
static void ib_slave_heartbeat(void)
{
    ib_pkt_t           pkt;
    ib_msg_heartbeat_t hb;

    hb.uptime_ms = (uint32_t)pal_time_ms();
    hb.state     = IB_STATE_RUN;
    pal_mutex_lock(&ib_slave_lock);
    hb.fw_major = ib_slave_fw[0];
    hb.fw_minor = ib_slave_fw[1];
    pal_mutex_unlock(&ib_slave_lock);

    memset(&pkt, 0, sizeof(pkt));
    pkt.dst  = IB_SLAVE_PEER;
    pkt.type = (uint8_t)IB_MSG_HEARTBEAT;
    pkt.len  = (uint8_t)ib_msg_pack_heartbeat(&hb, pkt.payload,
                                              sizeof(pkt.payload));
    (void)ib_bus_post(&ib_slave_bus, &pkt);
}

static void slave_set_running(bool running)
{
    pal_mutex_lock(&ib_slave_lock);
    ib_slave_run = running;
    pal_mutex_unlock(&ib_slave_lock);
}

static bool slave_running(void)
{
    pal_mutex_lock(&ib_slave_lock);
    bool running = ib_slave_run;
    pal_mutex_unlock(&ib_slave_lock);
    return running;
}

static void *ib_slave_task(void *arg)
{
    uint64_t next_hb = 0;

    (void)arg;

    while (slave_running()) {
        (void)ib_bus_poll(&ib_slave_bus, 10);

        if (slave_running() && pal_time_ms() >= next_hb) {
            ib_slave_heartbeat();
            next_hb = pal_time_ms() + IB_SLAVE_HEARTBEAT_MS;
        }
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/
/* Public API                                                                 */
/*---------------------------------------------------------------------------*/

static int slave_init(ib_can_if_t *borrowed, const char *device,
                      uint32_t bitrate, uint8_t node)
{
    if (ib_slave_can_if || node >= IB_NODE_BCAST || (!borrowed && !device))
        return IB_EARG;
    if (pal_mutex_init(&ib_slave_lock) != PAL_OK)
        return IB_EIO;

    ib_can_if_t *can = borrowed ? borrowed : ib_can_default_if();
    if (!can || !can->send || !can->recv)
        goto fail;
    if (!borrowed && (!can->open || !can->close ||
                      can->open(can, device, bitrate) < 0))
        goto fail;

    if (ib_can_tp_init(&ib_slave_can, can, node, IB_SLAVE_PEER) != IB_OK ||
        ib_can_tp_transport(&ib_slave_tp, &ib_slave_can) != IB_OK ||
        ib_bus_init(&ib_slave_bus, &ib_slave_tp, node) != IB_OK)
        goto close;
    if (ib_bus_set_handler(&ib_slave_bus, ib_slave_handler, NULL) != IB_OK) {
        ib_bus_close(&ib_slave_bus);
        goto close;
    }

    ib_slave_bus.retries = 1;
    ib_slave_bus.ack_timeout = 100;
    memset(ib_slave_img_in, 0, sizeof ib_slave_img_in);
    memset(ib_slave_img_out, 0, sizeof ib_slave_img_out);
    ib_slave_can_if = can;
    owns_can = !borrowed;
    return IB_OK;

close:
    if (!borrowed)
        can->close(can);
fail:
    pal_mutex_destroy(&ib_slave_lock);
    return IB_EIO;
}

int ib_slave_init(ib_can_if_t *can, uint8_t node)
{
    return slave_init(can, IB_IOM_CAN_DEVICE, IB_IOM_CAN_BITRATE, node);
}

int ib_slave_init_device(const char *device, uint32_t bitrate, uint8_t node)
{
    return slave_init(NULL, device, bitrate, node);
}

int ib_slave_start(void)
{
    if (!ib_slave_can_if)
        return IB_EARG;
    if (ib_slave_up)
        return slave_running() ? IB_OK : IB_EIO;

    slave_set_running(true);
    if (pal_thread_create(&ib_slave_thread, ib_slave_task, NULL,
                          PAL_THREAD_STACK_DEFAULT, 0) != PAL_OK) {
        slave_set_running(false);
        ib_slave_shutdown();
        return IB_EIO;
    }
    ib_slave_up = true;
    return IB_OK;
}

int ib_slave_stop(void)
{
    if (!ib_slave_up)
        return IB_OK;

    slave_set_running(false);
    if (pal_thread_join(&ib_slave_thread) != PAL_OK)
        return IB_EIO;
    ib_slave_up = false;
    return IB_OK;
}

int ib_slave_shutdown(void)
{
    if (!ib_slave_can_if)
        return IB_OK;
    if (ib_slave_stop() != IB_OK)
        return IB_EIO;
    ib_bus_close(&ib_slave_bus);
    if (owns_can)
        ib_slave_can_if->close(ib_slave_can_if);
    ib_slave_can_if = NULL;
    ib_slave_cmd = NULL;
    ib_slave_cmd_ctx = NULL;
    ib_slave_fw[0] = 1;
    ib_slave_fw[1] = 0;
    pal_mutex_destroy(&ib_slave_lock);
    return IB_OK;
}

void ib_slave_set_input(const uint8_t *buf, uint16_t len)
{
    if (!ib_slave_can_if || !buf || len > IB_SLAVE_INPUT_SZ) {
        return;
    }
    pal_mutex_lock(&ib_slave_lock);
    memcpy(ib_slave_img_in, buf, len);
    pal_mutex_unlock(&ib_slave_lock);
}

void ib_slave_get_output(uint8_t *buf, uint16_t len)
{
    if (!ib_slave_can_if || !buf || len > IB_SLAVE_OUTPUT_SZ) {
        return;
    }
    pal_mutex_lock(&ib_slave_lock);
    memcpy(buf, ib_slave_img_out, len);
    pal_mutex_unlock(&ib_slave_lock);
}

void ib_slave_set_cmd_handler(ib_slave_cmd_fn fn, void *ctx)
{
    if (!ib_slave_can_if)
        return;
    pal_mutex_lock(&ib_slave_lock);
    ib_slave_cmd = fn;
    ib_slave_cmd_ctx = ctx;
    pal_mutex_unlock(&ib_slave_lock);
}

void ib_slave_set_version(uint8_t major, uint8_t minor)
{
    if (!ib_slave_can_if)
        return;
    pal_mutex_lock(&ib_slave_lock);
    ib_slave_fw[0] = major;
    ib_slave_fw[1] = minor;
    pal_mutex_unlock(&ib_slave_lock);
}
