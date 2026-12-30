#include <plc/ib/ib_slave.h>

#include <plc/pal/pal.h>

#include <string.h>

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

static int ib_slave_handler(void *ctx, const ib_pkt_t *pkt)
{
    (void)ctx;

    if (pkt->type == (uint8_t)IB_MSG_CMD) {
        ib_msg_cmd_t c;

        if (ib_msg_unpack_cmd(pkt->payload, pkt->len, &c) == IB_OK) {
            if (ib_slave_cmd != NULL) {
                ib_slave_cmd(c.cmd, c.arg, ib_slave_cmd_ctx);
            }
        }
        return 0;
    }

    if (pkt->type != (uint8_t)IB_MSG_IO_IMAGE) {
        return 0;
    }

    {
        ib_msg_io_image_t m;

        if (ib_msg_unpack_io_image(pkt->payload, pkt->len, &m) != IB_OK) {
            return 0;
        }
        if (m.img != IB_IMG_OUTPUT) {
            return 0;                    /* we only serve output requests  */
        }

        /* What the CPU wrote is our output image. */
        pal_mutex_lock(&ib_slave_lock);
        if (m.len <= IB_SLAVE_OUTPUT_SZ) {
            memcpy(ib_slave_img_out, m.data, m.len);
        }
        pal_mutex_unlock(&ib_slave_lock);

        /* Answer with our input image. */
        {
            ib_msg_io_image_t r;
            ib_pkt_t          rsp;

            memset(&r, 0, sizeof(r));
            r.img    = IB_IMG_INPUT;
            r.offset = 0;

            pal_mutex_lock(&ib_slave_lock);
            r.len = (uint16_t)IB_SLAVE_INPUT_SZ;
            memcpy(r.data, ib_slave_img_in, IB_SLAVE_INPUT_SZ);
            pal_mutex_unlock(&ib_slave_lock);

            memset(&rsp, 0, sizeof(rsp));
            rsp.type = (uint8_t)IB_MSG_IO_IMAGE;
            rsp.len  = (uint8_t)ib_msg_pack_io_image(&r, rsp.payload,
                                                    sizeof(rsp.payload));
            return ib_bus_reply(&ib_slave_bus, pkt, &rsp);
        }
    }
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
    hb.fw_major  = ib_slave_fw[0];
    hb.fw_minor  = ib_slave_fw[1];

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

        if (pal_time_ms() >= next_hb) {
            ib_slave_heartbeat();
            next_hb = pal_time_ms() + IB_SLAVE_HEARTBEAT_MS;
        }
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/
/* Public API                                                                 */
/*---------------------------------------------------------------------------*/

int ib_slave_init(ib_can_if_t *can, uint8_t node)
{
    if (pal_mutex_init(&ib_slave_lock) != PAL_OK) {
        return IB_EIO;
    }

    ib_slave_can_if = (can != NULL) ? can : ib_can_default_if();
    if (ib_slave_can_if == NULL) {
        return IB_EIO;
    }
    (void)ib_slave_can_if->open(ib_slave_can_if, IB_IOM_CAN_DEVICE,
                                IB_IOM_CAN_BITRATE);

    if (ib_can_tp_init(&ib_slave_can, ib_slave_can_if, node,
                       IB_SLAVE_PEER) != IB_OK) {
        return IB_EIO;
    }
    (void)ib_can_tp_transport(&ib_slave_tp, &ib_slave_can);

    if (ib_bus_init(&ib_slave_bus, &ib_slave_tp, node) != IB_OK) {
        return IB_EIO;
    }

    /* ib_bus_init() resets the structure, so tune it afterwards - the same
     * order as the master side in ib_iom_init(). */
    ib_slave_bus.retries     = 1;
    ib_slave_bus.ack_timeout = 100;

    (void)ib_bus_set_handler(&ib_slave_bus, ib_slave_handler, NULL);

    return IB_OK;
}

int ib_slave_start(void)
{
    if (ib_slave_up) {
        return IB_OK;
    }

    slave_set_running(true);
    if (pal_thread_create(&ib_slave_thread, ib_slave_task, NULL,
                          PAL_THREAD_STACK_DEFAULT, 0) != PAL_OK) {
        slave_set_running(false);
        return IB_EIO;
    }
    ib_slave_up = true;
    return IB_OK;
}

void ib_slave_stop(void)
{
    if (!ib_slave_up) {
        return;
    }
    slave_set_running(false);
    pal_thread_join(&ib_slave_thread);
    ib_slave_up = false;
}

void ib_slave_set_input(const uint8_t *buf, uint16_t len)
{
    if ((buf == NULL) || (len > IB_SLAVE_INPUT_SZ)) {
        return;
    }
    pal_mutex_lock(&ib_slave_lock);
    memcpy(ib_slave_img_in, buf, len);
    pal_mutex_unlock(&ib_slave_lock);
}

void ib_slave_get_output(uint8_t *buf, uint16_t len)
{
    if ((buf == NULL) || (len > IB_SLAVE_OUTPUT_SZ)) {
        return;
    }
    pal_mutex_lock(&ib_slave_lock);
    memcpy(buf, ib_slave_img_out, len);
    pal_mutex_unlock(&ib_slave_lock);
}

void ib_slave_set_cmd_handler(ib_slave_cmd_fn fn, void *ctx)
{
    ib_slave_cmd     = fn;
    ib_slave_cmd_ctx = ctx;
}

void ib_slave_set_version(uint8_t major, uint8_t minor)
{
    ib_slave_fw[0] = major;
    ib_slave_fw[1] = minor;
}
