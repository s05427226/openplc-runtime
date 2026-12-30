#include <plc_config.h>
#include <plc/ib/ib_iom.h>
#include <plc/plc_iom.h>
#include <plc/plc_image.h>
#include <plc/pal/pal.h>
#include <string.h>
#include "ib_deadline.h"
#include "ib_ranges.h"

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
static bool active, busy, exiting, published, ranged;
static ib_ranges_t inputs, outputs;
static uint64_t last_reply;
static ib_iom_stat_t stats;
static const char ib_iom_err_proto[] = "Remote IO is disabled or the location is invalid";

static void invalidate(void)
{
    stats.link_up = false;
    published = false;
    ranged = false;
}

static void expire(void)
{
    if (stats.link_up && pal_time_ms() - last_reply >= IB_IOM_TIMEOUT_MS)
        invalidate();
}

/* The registry sorts each direction by bit address. Merge overlaps and
 * adjacent bytes. When a ninth span would be needed, absorb the smallest
 * gap, keeping high isolated addresses cheap and the wire size bounded. */
static void add_location(ib_ranges_t *map, plc_image_address_t a)
{
    unsigned end = a.byte + (a.width ? a.width : 1u);
    uint8_t *p = map->pairs;
    unsigned n = 2u * map->count;
    if (n && a.byte <= p[n - 2] + p[n - 1]) {
        if (end > p[n - 2] + p[n - 1])
            p[n - 1] = (uint8_t)(end - p[n - 2]);
        return;
    }
    if (map->count == IB_RANGE_MAX) {
        unsigned smallest = a.byte - p[n - 2] - p[n - 1], merge = n;
        for (unsigned i = 2; i < n; i += 2) {
            unsigned gap = p[i] - p[i - 2] - p[i - 1];
            if (gap < smallest) {
                smallest = gap;
                merge = i;
            }
        }
        if (merge == n) {
            p[n - 1] = (uint8_t)(end - p[n - 2]);
            return;
        }
        p[merge - 1] = (uint8_t)(p[merge] + p[merge + 1] - p[merge - 2]);
        memmove(p + merge, p + merge + 2, n - merge - 2);
        n -= 2;
        --map->count;
    }
    p[n] = (uint8_t)a.byte;
    p[n + 1] = (uint8_t)(end - a.byte);
    ++map->count;
}

/* Called under lock. Only the copy in req travels across the unlocked bus
 * wait. The first request after every invalidation is always read-only. */
static void prepare_request(ib_pkt_t *req)
{
    req->dst = IB_IOM_PEER;
    if (!ranged) {
        ib_msg_io_image_t tx = { .img = IB_IMG_OUTPUT };
        if (!stats.link_up)
            tx.flags = IB_IO_IMG_F_PROBE;
        else if (published) {
            tx.len = sizeof output;
            memcpy(tx.data, output, sizeof output);
        }
        req->type = IB_MSG_IO_IMAGE;
        req->len = (uint8_t)ib_msg_pack_io_image(&tx, req->payload, sizeof req->payload);
        return;
    }

    req->type = IB_MSG_IO_RANGES;
    uint8_t *p = req->payload;
    p[0] = inputs.count;
    p[1] = published ? outputs.count : 0;
    p[2] = published ? sizeof output : 0;
    memcpy(p + IB_RANGE_HEADER, inputs.pairs, 2u * p[0]);
    memcpy(p + IB_RANGE_HEADER + 2u * p[0], outputs.pairs, 2u * p[1]);
    unsigned header = ib_ranges_header_size(p);
    req->len = (uint8_t)(header + ib_ranges_gather(p + header, output, outputs.pairs, p[1]));
}

static int accept_reply(const ib_pkt_t *req, const ib_pkt_t *rsp)
{
    if (rsp->type != req->type)
        return IB_EFMT;
    if (req->type == IB_MSG_IO_RANGES) {
        unsigned header = ib_ranges_header_size(req->payload);
        int size = ib_ranges_size(inputs.pairs, inputs.count, sizeof input);
        if (size < 0 || rsp->len != header + size ||
            rsp->payload[0] != (inputs.count | IB_RANGE_REPLY) ||
            memcmp(rsp->payload + 1, req->payload + 1, header - 1))
            return IB_EFMT;
        ib_ranges_scatter(input, sizeof input, rsp->payload + header, inputs.pairs, inputs.count);
        return IB_OK;
    }
    ib_msg_io_image_t rx;
    if (ib_msg_unpack_io_image(rsp->payload, rsp->len, &rx) != IB_OK ||
        rx.img != IB_IMG_INPUT || rx.offset || rx.len != sizeof input)
        return IB_EFMT;
    ranged = req->payload[1] == IB_IO_IMG_F_PROBE && rx.flags == IB_IO_IMG_F_RANGES;
    memcpy(input, rx.data, sizeof input);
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

        ib_pkt_t req = {0}, rsp;
        expire();
        prepare_request(&req);
        busy = true;
        stats.in_flight = true;
        pal_mutex_unlock(&lock);
        int rc = ib_bus_request(&bus, &req, &rsp, IB_IOM_TIMEOUT_MS);
        pal_mutex_lock(&lock);
        stats.in_flight = false;
        if (rc == IB_OK && active) {
            /* A concurrent scan may have expired the link during this
             * wait. Only a fresh read-only probe may bring it back up. */
            expire();
            bool probe = req.type == IB_MSG_IO_IMAGE && req.payload[1] == IB_IO_IMG_F_PROBE;
            rc = (stats.link_up || probe) ? accept_reply(&req, &rsp) : IB_ETIME;
        }
        if (rc == IB_OK) {
            ++stats.exchanges;
            if (active) {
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
    pal_mutex_lock(&lock);
    if (active) {
        pal_mutex_unlock(&lock);
        return;
    }
    inputs.count = outputs.count = 0;
    for (uint16_t i = 0; i < PLC_APP->l_sz; ++i) {
        plc_loc_tbl_t loc = PLC_APP->l_tab[i];
        if (loc->proto != IB_IOM_PROTO || loc->v_type == PLC_LT_M)
            continue;
        plc_image_address_t a;
        bool in = loc->v_type == PLC_LT_I;
        if (plc_image_address(loc, in ? sizeof input : sizeof output, &a))
            add_location(in ? &inputs : &outputs, a);
    }
    has_outputs = outputs.count != 0;
    invalidate();
    pal_mutex_unlock(&lock);
    if (!inputs.count && !has_outputs)
        return;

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
