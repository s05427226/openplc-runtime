#include <plc_config.h>       /* board overrides of IB_IOM_* land here    */

#include <plc/ib/ib_iom.h>

#include <plc/plc_abi.h>
#include <plc/plc_hw.h>
#include <plc/plc_iom.h>
#include <plc/pal/pal.h>

#include <string.h>

/*
 * Remote I/O driver (CPU side).
 *
 * The PLC scan calls get() / set() on every location; both only touch the
 * cached images under a mutex, so the scan time stays independent of the bus
 * latency. A background task performs the actual exchange once per cycle.
 */

static ib_bus_t        ib_iom_bus;
static ib_can_tp_t     ib_iom_can;
static ib_transport_t  ib_iom_tp;
static ib_can_if_t    *ib_iom_can_if;

static pal_mutex_t     ib_iom_lock;
static uint8_t         ib_iom_img_in[IB_IOM_INPUT_SZ];
static uint8_t         ib_iom_img_out[IB_IOM_OUTPUT_SZ];

static volatile bool   ib_iom_run;
static pal_thread_t    ib_iom_thread;
static bool            ib_iom_thread_up;

static ib_iom_stat_t   ib_iom_stats;

/* Local message: the driver must not depend on the IO manager's strings. */
static const char ib_iom_err_proto[] = "Remote IO location is out of range!";

/*---------------------------------------------------------------------------*/
/* Image exchange task                                                        */
/*---------------------------------------------------------------------------*/

static void ib_iom_exchange(void)
{
    ib_pkt_t          req;
    ib_pkt_t          rsp;
    ib_msg_io_image_t tx;
    ib_msg_io_image_t rx;
    int               rc;
    /* Snapshot the output image, then hand it to the peer. */
    memset(&tx, 0, sizeof(tx));
    tx.img    = IB_IMG_OUTPUT;
    tx.offset = 0;

    pal_mutex_lock(&ib_iom_lock);
    tx.len = (uint16_t)IB_IOM_OUTPUT_SZ;
    memcpy(tx.data, ib_iom_img_out, IB_IOM_OUTPUT_SZ);
    pal_mutex_unlock(&ib_iom_lock);

    memset(&req, 0, sizeof(req));
    req.dst  = IB_IOM_PEER;
    req.type = (uint8_t)IB_MSG_IO_IMAGE;
    req.len  = (uint8_t)ib_msg_pack_io_image(&tx, req.payload, sizeof(req.payload));

    rc = ib_bus_request(&ib_iom_bus, &req, &rsp, IB_IOM_TIMEOUT_MS);
    if (rc == IB_ETIME) {
        ib_iom_stats.timeouts++;
        ib_iom_stats.link_up = false;
        return;
    }
    if (rc != IB_OK) {
        ib_iom_stats.errors++;
        return;
    }
    if (rsp.type != (uint8_t)IB_MSG_IO_IMAGE) {
        ib_iom_stats.errors++;
        return;
    }
    if (ib_msg_unpack_io_image(rsp.payload, rsp.len, &rx) != IB_OK) {
        ib_iom_stats.errors++;
        return;
    }
    /* Only an input image may land in the input buffer. */
    if (rx.img != IB_IMG_INPUT) {
        ib_iom_stats.errors++;
        return;
    }

    pal_mutex_lock(&ib_iom_lock);
    if (rx.len <= IB_IOM_INPUT_SZ) {
        memcpy(ib_iom_img_in, rx.data, rx.len);
    }
    pal_mutex_unlock(&ib_iom_lock);

    ib_iom_stats.exchanges++;
    ib_iom_stats.link_up = true;
}

static void *ib_iom_task(void *arg)
{
    (void)arg;

    while (ib_iom_run) {
        uint32_t waited;

        ib_iom_exchange();

        /*
         * Keep listening until the next cycle instead of sleeping. A node
         * that is asleep cannot grant flow control, and a peer that is
         * waiting for it would stall - two nodes waiting for each other is
         * a deadlock. Polling here costs nothing and removes that risk.
         */
        for (waited = 0; waited < IB_IOM_CYCLE_MS; waited += 5) {
            (void)ib_bus_poll(&ib_iom_bus, 5);
            if (!ib_iom_run) {
                break;
            }
        }
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/
/* IOM vtable                                                                 */
/*---------------------------------------------------------------------------*/

void ib_iom_init(void)
{
    ib_iom_stats.enabled = (IB_IOM_ENABLED != 0);

    if (IB_IOM_ENABLED == 0) {
        return;
    }

    if (pal_mutex_init(&ib_iom_lock) != PAL_OK) {
        return;
    }

    /*
     * The backend is chosen per platform (see ib_can_default_if). A board
     * with a different wiring overrides IB_IOM_CAN_DEVICE in its config.
     */
    ib_iom_can_if = ib_can_default_if();
    if (ib_iom_can_if == NULL) {
        return;
    }
    if (ib_iom_can_if->open(ib_iom_can_if, IB_IOM_CAN_DEVICE,
                            IB_IOM_CAN_BITRATE) < 0) {
        return;
    }

    if (ib_can_tp_init(&ib_iom_can, ib_iom_can_if,
                       IB_IOM_NODE, IB_IOM_PEER) != IB_OK) {
        return;
    }
    (void)ib_can_tp_transport(&ib_iom_tp, &ib_iom_can);

    if (ib_bus_init(&ib_iom_bus, &ib_iom_tp, IB_IOM_NODE) != IB_OK) {
        return;
    }

    /* ib_bus_init() clears the structure, so tune it afterwards. */
    ib_iom_bus.retries     = 1;
    ib_iom_bus.ack_timeout = 100;

    /* Start the exchange task and wait for the first round trip, so that
     * test_hw() reports the real link state instead of a guess. */
    ib_iom_run = true;
    if (pal_thread_create(&ib_iom_thread, ib_iom_task, NULL,
                          PAL_THREAD_STACK_DEFAULT, 0) == PAL_OK) {
        ib_iom_thread_up = true;
    }

    for (uint32_t waited = 0; waited < IB_IOM_TIMEOUT_MS; waited += 10) {
        if (ib_iom_stats.exchanges > 0u) {
            break;
        }
        pal_sleep_ms(10);
    }
}

bool ib_iom_test_hw(void)
{
    if (IB_IOM_ENABLED == 0) {
        return true;                     /* not configured, nothing to test */
    }
    return ib_iom_stats.link_up;
}

bool ib_iom_check(uint16_t lid)
{
    if (IB_IOM_ENABLED == 0) {
        return true;
    }

    if (PLC_APP->l_tab[lid]->v_type == PLC_LT_M) {
        return true;
    }
    if (PLC_APP->l_tab[lid]->proto >= IB_IOM_INPUT_SZ) {
        PLC_LOG_ERROR(ib_iom_err_proto);
        return false;
    }
    return true;
}

void ib_iom_begin(uint16_t lid)
{
    (void)lid;
}

void ib_iom_end(uint16_t lid)
{
    (void)lid;
}

uint32_t ib_iom_sched(uint16_t lid, uint32_t tick)
{
    (void)lid;
    (void)tick;
    return 0;
}

void ib_iom_start(void) {}
void ib_iom_stop(void) {}
void ib_iom_poll(uint32_t tick) { (void)tick; }

uint32_t ib_iom_weigth(uint16_t lid)
{
    /* A %M location is PLC memory, not a point of the remote I/O: it has no
     * bus address to sort on. */
    if (PLC_APP->l_tab[lid]->v_type == PLC_LT_M) {
        return 0;
    }
    return PLC_APP->l_tab[lid]->a_data[0];
}

uint32_t ib_iom_get(uint16_t lid)
{
    uint32_t proto = PLC_APP->l_tab[lid]->proto;

    /* The input image must not be written over %M: the scan is the only
     * writer of the memory area, copying the image in would erase the values
     * the program stores there. */
    if (PLC_APP->l_tab[lid]->v_type == PLC_LT_M) {
        return 0;
    }

    if (IB_IOM_ENABLED == 0) {
        return 0;
    }

    /* The exchange task rewrites the image under this lock; without it a
     * multi byte location could tear across the update. */
    pal_mutex_lock(&ib_iom_lock);
    switch (PLC_APP->l_tab[lid]->v_size) {
    case PLC_LSZ_X:
        *(IEC_BOOL *)(PLC_APP->l_tab[lid]->v_buf) =
            (IEC_BOOL)((ib_iom_img_in[proto >> 3] >> (proto & 7u)) & 1u);
        break;
    case PLC_LSZ_B:
        *(IEC_BYTE *)(PLC_APP->l_tab[lid]->v_buf) = ib_iom_img_in[proto];
        break;
    case PLC_LSZ_W:
        *(IEC_WORD *)(PLC_APP->l_tab[lid]->v_buf) =
            *(IEC_WORD *)&ib_iom_img_in[proto];
        break;
    case PLC_LSZ_D:
        *(IEC_DWORD *)(PLC_APP->l_tab[lid]->v_buf) =
            *(IEC_DWORD *)&ib_iom_img_in[proto];
        break;
    case PLC_LSZ_L:
        *(IEC_LWORD *)(PLC_APP->l_tab[lid]->v_buf) =
            *(IEC_LWORD *)&ib_iom_img_in[proto];
        break;
    default:
        break;
    }
    pal_mutex_unlock(&ib_iom_lock);
    return 0;
}

uint32_t ib_iom_set(uint16_t lid)
{
    uint32_t proto = PLC_APP->l_tab[lid]->proto;

    /* %M is not an output of the remote I/O either */
    if (PLC_APP->l_tab[lid]->v_type == PLC_LT_M) {
        return 0;
    }

    if (IB_IOM_ENABLED == 0) {
        return 0;
    }

    /* Same lock as the exchange task's output snapshot: keeps the image the
     * task copies out consistent with what the scan is writing. */
    pal_mutex_lock(&ib_iom_lock);
    switch (PLC_APP->l_tab[lid]->v_size) {
    case PLC_LSZ_X: {
        IEC_BOOL bit = *(IEC_BOOL *)(PLC_APP->l_tab[lid]->v_buf);
        if (bit) {
            ib_iom_img_out[proto >> 3] |= (uint8_t)(1u << (proto & 7u));
        } else {
            ib_iom_img_out[proto >> 3] &= (uint8_t)~(1u << (proto & 7u));
        }
        break;
    }
    case PLC_LSZ_B:
        ib_iom_img_out[proto] = *(IEC_BYTE *)(PLC_APP->l_tab[lid]->v_buf);
        break;
    case PLC_LSZ_W:
        *(IEC_WORD *)&ib_iom_img_out[proto] =
            *(IEC_WORD *)(PLC_APP->l_tab[lid]->v_buf);
        break;
    case PLC_LSZ_D:
        *(IEC_DWORD *)&ib_iom_img_out[proto] =
            *(IEC_DWORD *)(PLC_APP->l_tab[lid]->v_buf);
        break;
    case PLC_LSZ_L:
        *(IEC_LWORD *)&ib_iom_img_out[proto] =
            *(IEC_LWORD *)(PLC_APP->l_tab[lid]->v_buf);
        break;
    default:
        break;
    }
    pal_mutex_unlock(&ib_iom_lock);
    return 0;
}

void ib_iom_stat(ib_iom_stat_t *st)
{
    if (st == NULL) {
        return;
    }
    pal_mutex_lock(&ib_iom_lock);
    *st = ib_iom_stats;
    pal_mutex_unlock(&ib_iom_lock);
}
