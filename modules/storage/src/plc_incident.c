#include "incident.h"

#ifdef PLC_HAVE_INCIDENT
#include <plc/pal/pal_thread.h>
#include <plc/pal/pal_time.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The producer owns a slot until it publishes ready=1. The consumer
 * returns ownership with ready=0 only after the last file operation.
 * Neither side needs the runtime lock to communicate with the other. */
enum { SLOTS = 2 };
static struct {
    event_t event;
    atomic_uint ready;
} queue[SLOTS];

static incident_config_t config; /* immutable while the writer runs */
static pal_thread_t writer;
static atomic_uint closing;
static struct {
    atomic_uint bind_errors, dropped_scans, lost_triggers, ignored_edges;
    atomic_uint clock_errors, written, write_errors, full;
    atomic_uint failed_point;
} stats;

/* Only the scan owner can see application addresses and mutable history. */
static struct {
    const void *source[MAX_POINTS];
    unsigned slot, run;
    bool enabled, armed, baseline, previous, capturing;
    uint64_t last_scan_us, last_us, trigger_us;
} scan;

plc_incident_stats_t plc_incident_stats(void)
{
    return (plc_incident_stats_t){
        .bind_errors = stats.bind_errors, .dropped_scans = stats.dropped_scans,
        .lost_triggers = stats.lost_triggers, .ignored_edges = stats.ignored_edges,
        .clock_errors = stats.clock_errors, .written = stats.written,
        .write_errors = stats.write_errors, .full = stats.full
    };
}

static void report(plc_incident_stats_t *last, write_result_t error)
{
    static const char *const stages[] = { "-", "full", "mkdir", "open", "data", "rename" };
    plc_incident_stats_t s = plc_incident_stats();
    if (s.bind_errors != last->bind_errors || s.dropped_scans != last->dropped_scans ||
        s.lost_triggers != last->lost_triggers || s.ignored_edges != last->ignored_edges ||
        s.clock_errors != last->clock_errors || s.write_errors != last->write_errors ||
        s.full != last->full) {
        fprintf(stderr, "incident: bind_errors=%u last_point=%u dropped_scans=%u lost_triggers=%u "
                "ignored_edges=%u clock_errors=%u written=%u write_errors=%u last_stage=%s full=%u\n",
                s.bind_errors, atomic_load(&stats.failed_point), s.dropped_scans, s.lost_triggers,
                s.ignored_edges, s.clock_errors, s.written, s.write_errors, stages[error], s.full);
        *last = s;
    }
}

static void *write_events(void *initial)
{
    pal_thread_set_name("incident-csv");
    unsigned slot = 0;
    plc_incident_stats_t last = *(const plc_incident_stats_t *)initial;
    write_result_t error = SAVED;
    uint64_t reported = pal_time_ms();
    for (;;) {
        /* Read closing first: once it is set all publications are visible. */
        bool done = atomic_load(&closing);
        if (atomic_load_explicit(&queue[slot].ready, memory_order_acquire)) {
            event_t *event = &queue[slot].event;
            write_result_t result = incident_write(&config, event);
            switch (result) {
            case SAVED: ++stats.written; break;
            case FULL: ++stats.full; break;
            default: ++stats.write_errors; error = result; break;
            }
            event->first = event->count = 0;
            atomic_store_explicit(&queue[slot].ready, 0, memory_order_release);
            slot = (slot + 1) % SLOTS;
        } else if (done) {
            report(&last, error);
            return NULL;
        } else {
            pal_sleep_ms(5);
        }
        uint64_t now = pal_time_ms();
        if (now - reported >= 1000) {
            report(&last, error);
            reported = now;
        }
    }
}

bool plc_incident_init(void)
{
    if (scan.enabled)
        return false;
    if (!incident_config_read(&config))
        return false;
    if (!config.enabled)
        return true;

    sample_t *storage = calloc(SLOTS * config.capacity, sizeof *storage);
    if (!storage) {
        fprintf(stderr, "incident: cannot allocate event buffers\n");
        return false;
    }
    for (unsigned i = 0; i < SLOTS; ++i) {
        queue[i].event = (event_t){ .samples = storage + i * config.capacity };
        atomic_store(&queue[i].ready, 0);
    }
    atomic_store(&closing, 0);
    memset(&scan, 0, sizeof scan);
    static plc_incident_stats_t initial;
    initial = plc_incident_stats();
    if (pal_thread_create(&writer, write_events, &initial, PAL_THREAD_STACK_DEFAULT, 0) != PAL_OK) {
        free(storage);
        fprintf(stderr, "incident: cannot start writer\n");
        return false;
    }
    scan.enabled = true;
    return true;
}

bool plc_incident_shutdown(void)
{
    if (!scan.enabled)
        return true;
    plc_incident_stop();
    atomic_store(&closing, 1);
    if (pal_thread_join(&writer) != PAL_OK)
        return false;
    free(queue[0].event.samples);
    scan.enabled = false;
    return true;
}

static const void *resolve(const plc_app_abi_t *app, const point_t *p)
{
    const void *source = NULL;
    for (unsigned i = 0; i < app->l_sz; ++i) {
        plc_loc_tbl_t loc = app->l_tab[i];
        if (loc->v_type == p->area && loc->v_size == p->size && loc->proto == p->proto &&
            loc->a_size == p->length &&
            !memcmp(loc->a_data, p->address, p->length * sizeof p->address[0])) {
            if (source || !loc->v_buf)
                return NULL;
            source = loc->v_buf;
        }
    }
    return source;
}

void plc_incident_start(const plc_app_abi_t *app)
{
    if (!scan.enabled)
        return;
    ++scan.run;
    /* The runtime has validated the location table and committed the image. */
    for (unsigned i = 0; i < config.points; ++i) {
        scan.source[i] = resolve(app, &config.point[i]);
        if (!scan.source[i]) {
            stats.failed_point = i + 1;
            ++stats.bind_errors;
            memset(scan.source, 0, sizeof scan.source);
            return;
        }
    }
    scan.armed = true;
}

static void publish(bool stopped)
{
    unsigned slot = scan.slot;
    queue[slot].event.stopped = stopped;
    atomic_store_explicit(&queue[slot].ready, 1, memory_order_release);
    scan.slot = (slot + 1) % SLOTS;
    scan.capturing = false;
}

void plc_incident_stop(void)
{
    if (!scan.armed)
        return;
    if (scan.capturing) {
        publish(true);
    } else if (!atomic_load_explicit(&queue[scan.slot].ready, memory_order_acquire)) {
        event_t *event = &queue[scan.slot].event;
        event->count = event->first = 0;
    }
    scan.armed = scan.baseline = false;
    memset(scan.source, 0, sizeof scan.source);
}

static int64_t wall_time(void)
{
    pal_timeval_t tv;
    if (pal_gettimeofday(&tv, NULL) != PAL_OK || tv.tv_usec < 0 || tv.tv_usec >= 1000000 ||
        tv.tv_sec < 0 || tv.tv_sec > (INT64_MAX - tv.tv_usec) / 1000000) {
        ++stats.clock_errors;
        return -1;
    }
    return tv.tv_sec * 1000000 + tv.tv_usec;
}

void plc_incident_scan(uint64_t tick)
{
    if (!scan.armed)
        return;

    uint64_t now = pal_time_us();
    bool level = *(const uint8_t *)scan.source[config.trigger] != 0;
    bool edge = scan.baseline && level != scan.previous &&
                (config.edge == CHANGE || (config.edge == RISING) == level);
    scan.previous = level;
    /* A backwards fallback clock must not turn an unsigned subtraction
     * into an extra due sample and break the fixed capacity bound. */
    if (scan.baseline && now < scan.last_scan_us) {
        ++stats.clock_errors;
        ++stats.dropped_scans;
        if (edge)
            ++stats.lost_triggers;
        return;
    }
    scan.last_scan_us = now;
    scan.baseline = true;

    if (scan.capturing && now - scan.trigger_us > config.post_us)
        publish(false);

    if (atomic_load_explicit(&queue[scan.slot].ready, memory_order_acquire)) {
        ++stats.dropped_scans;
        if (edge)
            ++stats.lost_triggers;
        return;
    }
    event_t *e = &queue[scan.slot].event;
    if (scan.capturing && edge) {
        ++stats.ignored_edges;
        edge = false;
    }

    /* Force an edge into this scan, even between two periodic samples.
     * Restart cadence there. Never replay missed periods or copy a window. */
    if (edge || ((!e->count || now - scan.last_us >= config.period_us) &&
                 (scan.capturing || config.pre_count))) {
        unsigned index = (e->first + e->count) % config.capacity;
        sample_t *sample = &e->samples[index];
        sample->mono_us = scan.last_us = now;
        sample->tick = tick;
        sample->unix_us = wall_time();
        for (unsigned i = 0; i < config.points; ++i)
            memcpy(&sample->value[i], scan.source[i], config.point[i].bytes);
        ++e->count;
        if (edge) {
            e->trigger_index = index;
            e->run = scan.run;
            scan.capturing = true;
            scan.trigger_us = now;
        } else if (!scan.capturing && e->count > config.pre_count) {
            e->first = (e->first + 1) % config.capacity;
            --e->count;
        }
    }
    if (scan.capturing && now - scan.trigger_us >= config.post_us)
        publish(false);
}
#endif
