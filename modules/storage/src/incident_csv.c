#include "incident.h"

#ifdef PLC_HAVE_INCIDENT
#include <plc/pal/pal_file.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <string.h>

_Static_assert(sizeof(float) == 4 && sizeof(double) == 8, "IEC scalar sizes");

/* Restrict text fields to the CSV-safe grammar checked by the parser.
 * The writer never changes the process-wide numeric locale. */
static bool format_value(char out[32], value_type_t type, const value_t *v)
{
    int n;
    switch (type) {
    case T_BOOL:  n = snprintf(out, 32, "%d", v->u8 != 0); break;
    case T_SINT:  n = snprintf(out, 32, "%d", v->i8); break;
    case T_USINT: n = snprintf(out, 32, "%u", (unsigned)v->u8); break;
    case T_INT:   n = snprintf(out, 32, "%d", v->i16); break;
    case T_UINT:  n = snprintf(out, 32, "%u", (unsigned)v->u16); break;
    case T_DINT:  n = snprintf(out, 32, "%" PRId32, v->i32); break;
    case T_UDINT: n = snprintf(out, 32, "%" PRIu32, v->u32); break;
    case T_LINT:  n = snprintf(out, 32, "%" PRId64, v->i64); break;
    case T_ULINT: n = snprintf(out, 32, "%" PRIu64, v->u64); break;
    case T_REAL:
    case T_LREAL: {
        double d = type == T_REAL ? v->real : v->lreal;
        if (!isfinite(d)) {
            strcpy(out, isnan(d) ? "nan" : d < 0 ? "-inf" : "inf");
            return true;
        }
        n = snprintf(out, 32, "%.*g", type == T_REAL ? 9 : 17, d);
        if (n <= 0 || n >= 32)
            return false;
        char *comma = strchr(out, ',');
        if (comma)
            *comma = '.';
        break;
    }
    default: return false;
    }
    return n > 0 && n < 32 && out[strspn(out, "0123456789.eE+-")] == 0;
}

static bool write_csv(FILE *f, const incident_config_t *c, const event_t *e, unsigned slot)
{
    static const char *const edges[] = { "rising", "falling", "change" };
    const sample_t *trigger = &e->samples[e->trigger_index];
    if (fputs("version,event_id,trigger,edge,unix_us,offset_us,sample_index,scan_tick,"
              "point,type,value,quality,end_reason\r\n", f) < 0)
        return false;

    unsigned index = 0;
    for (unsigned i = 0; i < e->count; ++i) {
        const sample_t *s = &e->samples[(e->first + i) % c->capacity];
        /* Old samples can still be in the ring after delayed scans. */
        if (s->mono_us < trigger->mono_us && trigger->mono_us - s->mono_us > c->pre_us)
            continue;
        int64_t offset = s->mono_us < trigger->mono_us
            ? -(int64_t)(trigger->mono_us - s->mono_us)
            : (int64_t)(s->mono_us - trigger->mono_us);
        char timestamp[24] = "";
        if (s->unix_us >= 0)
            snprintf(timestamp, sizeof timestamp, "%" PRId64, s->unix_us);
        for (unsigned j = 0; j < c->points; ++j) {
            const point_t *p = &c->point[j];
            char value[32];
            if (!format_value(value, p->type, &s->value[j]) ||
                fprintf(f, "1,v1-%02u-%u-%" PRIu64 "-%" PRIu64 ",%s,%s,%s,%" PRId64
                        ",%u,%" PRIu64 ",%s,%s,%s,unknown,%s\r\n",
                        slot, e->run, trigger->tick, trigger->mono_us,
                        c->point[c->trigger].name, edges[c->edge], timestamp, offset,
                        index, s->tick, p->name, p->type_name, value,
                        e->stopped ? "stop" : "window") < 0)
                return false;
        }
        ++index;
    }
    return !ferror(f);
}

write_result_t incident_write(const incident_config_t *c, const event_t *e)
{
    /* mkdir reserves a fresh directory atomically. Existing slots, including
     * incomplete events from a previous process, are never opened or removed. */
    if (pal_mkdir("incidents") != PAL_OK && errno != EEXIST)
        return DIRECTORY_ERROR;
    for (unsigned slot = 1; slot <= c->max_events; ++slot) {
        char dir[48], tmp[64], path[64];
        snprintf(dir, sizeof dir, "incidents/incident-v1-%02u", slot);
        if (pal_mkdir(dir) != PAL_OK) {
            if (errno == EEXIST)
                continue;
            return DIRECTORY_ERROR;
        }
        snprintf(tmp, sizeof tmp, "%s/event.csv.part", dir);
        snprintf(path, sizeof path, "%s/event.csv", dir);
        FILE *f = fopen(tmp, "wb");
        if (!f)
            return OPEN_ERROR;
        bool ok = write_csv(f, c, e, slot);
        if (fflush(f) || ferror(f))
            ok = false;
        if (fclose(f) || !ok)
            return DATA_ERROR;
        return pal_rename(tmp, path) == PAL_OK ? SAVED : PUBLISH_ERROR;
    }
    return FULL;
}
#endif
