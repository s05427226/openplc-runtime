#include <plc_config.h>
#include <plc/ib/ib_iom.h>
#include <plc/plc_iom.h>
#include <plc/plc_image.h>
#include <plc/pal/pal.h>
#include <string.h>
#include "ib_deadline.h"

#if IB_IOM_INPUT_SZ > IB_IO_IMAGE_DATA_MAX || IB_IOM_OUTPUT_SZ > IB_IO_IMAGE_DATA_MAX
#error "Remote I/O requires a single complete image in each direction"
#endif

static ib_bus_t bus;
static ib_can_tp_t can_tp;
static ib_transport_t transport;
static ib_can_if_t *can_if;
static pal_thread_t worker;
static pal_mutex_t lock;
static bool initialized;

/* The scan owner is the only user of these buffers and the location table. */
static uint8_t scan_input[IB_IOM_INPUT_SZ], scan_output[IB_IOM_OUTPUT_SZ];
static bool input_valid, has_outputs;

/* Shared with the bus worker, always accessed under lock. */
static uint8_t input[IB_IOM_INPUT_SZ], output[IB_IOM_OUTPUT_SZ];
static bool active, busy, exiting, published;
static uint64_t last_reply;
static ib_iom_stat_t stats;
static const char ib_iom_err_proto[] = "Remote IO is disabled or the location is invalid";

static void invalidate(void)
{
    stats.link_up = false;
    published = false;
}

static void expire(void)
{
    if (stats.link_up && pal_time_ms() - last_reply >= IB_IOM_TIMEOUT_MS)
        invalidate();
}

static int exchange(const ib_msg_io_image_t *tx, ib_msg_io_image_t *rx)
{
    ib_pkt_t req = {0}, rsp;
    req.dst = IB_IOM_PEER;
    req.type = IB_MSG_IO_IMAGE;
    req.len = (uint8_t)ib_msg_pack_io_image(tx, req.payload, sizeof req.payload);
    int rc = ib_bus_request(&bus, &req, &rsp, IB_IOM_TIMEOUT_MS);
    if (rc != IB_OK)
        return rc;
    if (rsp.type != IB_MSG_IO_IMAGE ||
        ib_msg_unpack_io_image(rsp.payload, rsp.len, rx) != IB_OK ||
        rx->img != IB_IMG_INPUT || rx->offset != 0 || rx->len != sizeof input)
        return IB_EFMT;
    return IB_OK;
}

static void *ib_iom_task(void *arg)
{
    (void)arg;
    pal_mutex_lock(&lock);
    while (!exiting) {
        if (!active) {
            pal_mutex_unlock(&lock);
            pal_sleep_ms(2);
            pal_mutex_lock(&lock);
            continue;
        }

        /* Before the first complete Q image, request only the peer's inputs.
         * A zero-length OUTPUT leaves its physical outputs untouched. */
        ib_msg_io_image_t tx = { .img = IB_IMG_OUTPUT }, rx;
        expire();
        if (published) {
            tx.len = sizeof output;
            memcpy(tx.data, output, sizeof output);
        }
        busy = true;
        stats.in_flight = true;
        pal_mutex_unlock(&lock);
        int rc = exchange(&tx, &rx);
        pal_mutex_lock(&lock);
        stats.in_flight = false;
        if (rc == IB_OK) {
            ++stats.exchanges;
            if (active) {
                memcpy(input, rx.data, sizeof input);
                last_reply = pal_time_ms();
                stats.link_up = true;
            }
        } else {
            if (rc == IB_ETIME)
                ++stats.timeouts;
            else
                ++stats.errors;
            invalidate();
        }
        /* A background packet need not consume the whole poll window.
         * Check stop between polls, including when the bus stays busy. */
        uint64_t end = pal_time_ms() + IB_IOM_CYCLE_MS;
        uint32_t left;
        while (active && (left = ib_remaining(end)) != 0) {
            pal_mutex_unlock(&lock);
            ib_bus_poll(&bus, left < 5 ? left : 5);
            pal_mutex_lock(&lock);
        }
        busy = false;
    }
    pal_mutex_unlock(&lock);
    return NULL;
}

void ib_iom_init(void)
{
    if (!IB_IOM_ENABLED || initialized || pal_mutex_init(&lock) != PAL_OK)
        return;
    can_if = ib_can_default_if();
    if (!can_if || !can_if->open || !can_if->close || !can_if->send || !can_if->recv ||
        can_if->open(can_if, IB_IOM_CAN_DEVICE, IB_IOM_CAN_BITRATE) < 0)
        goto fail;
    if (ib_can_tp_init(&can_tp, can_if, IB_IOM_NODE, IB_IOM_PEER) != IB_OK ||
        ib_can_tp_transport(&transport, &can_tp) != IB_OK ||
        ib_bus_init(&bus, &transport, IB_IOM_NODE) != IB_OK)
        goto close;
    bus.retries = 1;
    bus.ack_timeout = 100;
    stats = (ib_iom_stat_t){ .enabled = true };
    exiting = false;
    if (pal_thread_create(&worker, ib_iom_task, NULL, PAL_THREAD_STACK_DEFAULT, 0) != PAL_OK) {
        ib_bus_close(&bus);
        goto close;
    }
    initialized = true;
    return;

close:
    can_if->close(can_if);
fail:
    pal_mutex_destroy(&lock);
}

bool ib_iom_test_hw(void)
{
    if (!initialized)
        return !IB_IOM_ENABLED;
    pal_mutex_lock(&lock);
    expire();
    bool ok = !exiting && (!active || stats.link_up);
    pal_mutex_unlock(&lock);
    return ok;
}

void ib_iom_start(void)
{
    if (!initialized || exiting)
        return;
    bool mapped = false;
    has_outputs = false;
    for (uint16_t i = 0; i < PLC_APP->l_sz; ++i) {
        plc_loc_tbl_t loc = PLC_APP->l_tab[i];
        if (loc->proto == IB_IOM_PROTO && loc->v_type != PLC_LT_M) {
            mapped = true;
            has_outputs |= loc->v_type == PLC_LT_Q;
        }
    }
    if (!mapped)
        return;

    pal_mutex_lock(&lock);
    if (active) {
        pal_mutex_unlock(&lock);
        return;
    }
    pal_mutex_unlock(&lock);
    /* While stopped a peer may have begun a segmented heartbeat and be
     * waiting for flow control. Finish receiving it before our first send. */
    ib_bus_poll(&bus, 5);
    memset(scan_output, 0, sizeof scan_output);
    pal_mutex_lock(&lock);
    active = true;
    pal_mutex_unlock(&lock);
    uint64_t start = pal_time_ms();
    while (!ib_iom_test_hw() && pal_time_ms() - start < IB_IOM_TIMEOUT_MS)
        pal_sleep_ms(1);
}

void ib_iom_stop(void)
{
    if (!initialized)
        return;
    pal_mutex_lock(&lock);
    active = false;
    invalidate();
    while (busy) {
        pal_mutex_unlock(&lock);
        pal_sleep_ms(1);
        pal_mutex_lock(&lock);
    }
    pal_mutex_unlock(&lock);
    input_valid = has_outputs = false;
}

bool ib_iom_shutdown(void)
{
    if (!initialized)
        return true;
    ib_iom_stop();
    pal_mutex_lock(&lock);
    exiting = true;
    pal_mutex_unlock(&lock);
    if (pal_thread_join(&worker) != PAL_OK)
        return false;
    ib_bus_close(&bus);
    can_if->close(can_if);
    pal_mutex_destroy(&lock);
    initialized = false;
    return true;
}

void ib_iom_latch(void)
{
    if (!initialized)
        return;
    pal_mutex_lock(&lock);
    expire();
    input_valid = stats.link_up;
    if (input_valid)
        memcpy(scan_input, input, sizeof scan_input);
    pal_mutex_unlock(&lock);
}

bool ib_iom_publish(void)
{
    if (!has_outputs)
        return true;
    pal_mutex_lock(&lock);
    expire();
    bool ok = active && stats.link_up;
    if (ok) {
        memcpy(output, scan_output, sizeof output);
        published = true;
    }
    pal_mutex_unlock(&lock);
    return ok;
}

static bool ib_address(plc_loc_tbl_t loc, plc_image_address_t *address)
{
    uint32_t bytes = loc->v_type == PLC_LT_I ? IB_IOM_INPUT_SZ : IB_IOM_OUTPUT_SZ;
    return IB_IOM_ENABLED && loc->proto == IB_IOM_PROTO &&
           plc_image_address(loc, bytes, address);
}

bool ib_iom_check(uint16_t lid)
{
    plc_image_address_t address;
    if (!ib_address(PLC_APP->l_tab[lid], &address)) {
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

void ib_iom_poll(uint32_t tick) { (void)tick; }

uint32_t ib_iom_weigth(uint16_t lid)
{
    plc_image_address_t address;
    return ib_address(PLC_APP->l_tab[lid], &address) ? plc_image_order(address) : 0;
}

uint32_t ib_iom_get(uint16_t lid)
{
    plc_loc_tbl_t loc = plc_curr_app->l_tab[lid];
    plc_image_address_t address;
    if (!input_valid || loc->v_type != PLC_LT_I || !ib_address(loc, &address))
        return 1;
    plc_image_read(scan_input, address, loc->v_buf);
    return 0;
}

uint32_t ib_iom_set(uint16_t lid)
{
    plc_loc_tbl_t loc = plc_curr_app->l_tab[lid];
    plc_image_address_t address;
    if (!has_outputs || loc->v_type != PLC_LT_Q || !ib_address(loc, &address))
        return 1;
    plc_image_write(scan_output, address, loc->v_buf);
    return 0;
}

void ib_iom_stat(ib_iom_stat_t *st)
{
    if (!st)
        return;
    if (!initialized) {
        *st = (ib_iom_stat_t){0};
        return;
    }
    pal_mutex_lock(&lock);
    expire();
    *st = stats;
    pal_mutex_unlock(&lock);
}
