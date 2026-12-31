#include "incident.h"

#ifdef PLC_HAVE_INCIDENT
#include <errno.h>
#include <stdio.h>
#include <string.h>

static const struct {
    const char *name;
    value_type_t type;
    uint8_t size, bytes;
} types[] = {
    {"BOOL",  T_BOOL,  PLC_LSZ_X, 1},
    {"SINT",  T_SINT,  PLC_LSZ_B, 1}, {"USINT", T_USINT, PLC_LSZ_B, 1},
    {"BYTE",  T_USINT, PLC_LSZ_B, 1},
    {"INT",   T_INT,   PLC_LSZ_W, 2}, {"UINT",  T_UINT,  PLC_LSZ_W, 2},
    {"WORD",  T_UINT,  PLC_LSZ_W, 2},
    {"DINT",  T_DINT,  PLC_LSZ_D, 4}, {"UDINT", T_UDINT, PLC_LSZ_D, 4},
    {"DWORD", T_UDINT, PLC_LSZ_D, 4}, {"REAL",  T_REAL,  PLC_LSZ_D, 4},
    {"LINT",  T_LINT,  PLC_LSZ_L, 8}, {"ULINT", T_ULINT, PLC_LSZ_L, 8},
    {"LWORD", T_ULINT, PLC_LSZ_L, 8}, {"LREAL", T_LREAL, PLC_LSZ_L, 8}
};

/* Consume a nonempty decimal field, including its exact delimiter. */
static bool number(const char **cursor, char delimiter, uint32_t limit, uint32_t *out)
{
    const char *s = *cursor;
    uint32_t n = 0;
    while (*s >= '0' && *s <= '9') {
        unsigned digit = *s++ - '0';
        if (n > (UINT32_MAX - digit) / 10)
            return false;
        n = n * 10 + digit;
    }
    if (s == *cursor || *s != delimiter || n > limit)
        return false;
    *out = n;
    *cursor = s + 1;
    return true;
}

static bool identifier(const char *s)
{
    static const char letters[] = "_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    return *s && strchr(letters, *s) && strlen(s) < NAME_SIZE &&
           s[strspn(s, "_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.0123456789")] == 0;
}

static bool address(point_t *p, const char *s)
{
    /* Match plc_iom_check_print's %<area><width><protocol>.<address>... */
    static const char areas[] = "IMQ";
    if (strlen(s) < 5 || s[0] != '%' || !strchr(areas, s[1]) ||
        s[2] != "XBWDL"[p->size])
        return false;
    p->area = (uint8_t)(strchr(areas, s[1]) - areas);
    s += 3;
    uint32_t proto;
    if (!number(&s, '.', UINT16_MAX, &proto))
        return false;
    p->proto = (uint16_t)proto;
    for (;;) {
        char sep = strchr(s, '.') ? '.' : 0;
        if (p->length == MAX_ADDR || !number(&s, sep, UINT32_MAX, &p->address[p->length]))
            return false;
        ++p->length;
        if (!sep)
            return true;
    }
}

static bool add_point(incident_config_t *c, char *s)
{
    char *type = strchr(s, ',');
    if (c->points == MAX_POINTS || !type)
        return false;
    *type++ = 0;
    char *addr = strchr(type, ',');
    if (!addr || !identifier(s))
        return false;
    *addr++ = 0;
    point_t *p = &c->point[c->points];
    for (size_t i = 0; i < sizeof types / sizeof types[0]; ++i) {
        if (strcmp(type, types[i].name) == 0) {
            p->type = types[i].type;
            p->size = types[i].size;
            p->bytes = types[i].bytes;
            strcpy(p->type_name, type);
            break;
        }
    }
    if (!p->bytes || !address(p, addr))
        return false;
    for (unsigned i = 0; i < c->points; ++i) {
        const point_t *q = &c->point[i];
        if (!strcmp(q->name, s) ||
            (p->area == q->area && p->size == q->size && p->proto == q->proto &&
             p->length == q->length && !memcmp(p->address, q->address, sizeof p->address)))
            return false;
    }
    strcpy(p->name, s);
    ++c->points;
    return true;
}

static bool parse(incident_config_t *c, char *text, unsigned *line)
{
    enum { VERSION, ENABLED, PERIOD, PRE, POST, LIMIT, TRIGGER, KEYS };
    static const char *const keys[KEYS] = {
        "version", "enabled", "period_ms", "pre_ms", "post_ms", "max_events", "trigger"
    };
    char *field[KEYS] = {0};
    while (*text) {
        ++*line;
        char *key = text;
        char *end = strchr(text, '\n');
        if (end) {
            text = end + 1;
            if (end != key && end[-1] == '\r')
                --end;
            *end = 0;
        } else {
            text += strlen(text);
        }
        if (!*key || *key == '#')
            continue;
        char *value = strchr(key, '=');
        if (!value || !value[1])
            return false;
        *value++ = 0;
        if (!strcmp(key, "point")) {
            if (!add_point(c, value))
                return false;
            continue;
        }
        unsigned k = 0;
        while (k < KEYS && strcmp(keys[k], key))
            ++k;
        if (k == KEYS || field[k])
            return false;
        field[k] = value;
    }

    *line = 0; /* cross-field validation */
    if (!field[VERSION] || strcmp(field[VERSION], "1") || !field[ENABLED] ||
        (strcmp(field[ENABLED], "0") && strcmp(field[ENABLED], "1")))
        return false;
    c->enabled = field[ENABLED][0] == '1';
    if (!c->enabled && !c->points && !field[PERIOD] && !field[PRE] &&
        !field[POST] && !field[LIMIT] && !field[TRIGGER])
        return true;

    uint32_t ms[LIMIT + 1];
    for (unsigned k = PERIOD; k <= LIMIT; ++k) {
        const char *s = field[k];
        if (!s || !number(&s, 0, k == LIMIT ? 32 : 3600000, &ms[k]))
            return false;
    }
    if (!ms[PERIOD] || !ms[LIMIT] || !field[TRIGGER])
        return false;
    c->period_us = ms[PERIOD] * 1000ULL;
    c->pre_us = ms[PRE] * 1000ULL;
    c->post_us = ms[POST] * 1000ULL;
    c->max_events = ms[LIMIT];
    /* An off-cadence edge can follow a normal sample almost immediately. */
    c->pre_count = (ms[PRE] + ms[PERIOD] - 1) / ms[PERIOD];
    c->capacity = c->pre_count + 1 + ms[POST] / ms[PERIOD];
    if (c->capacity > MAX_SAMPLES)
        return false;

    char *edge = strchr(field[TRIGGER], ',');
    if (!edge)
        return false;
    *edge++ = 0;
    if (!strcmp(edge, "rising")) c->edge = RISING;
    else if (!strcmp(edge, "falling")) c->edge = FALLING;
    else if (!strcmp(edge, "change")) c->edge = CHANGE;
    else return false;
    for (unsigned i = 0; i < c->points; ++i) {
        if (!strcmp(field[TRIGGER], c->point[i].name)) {
            c->trigger = i;
            return c->point[i].type == T_BOOL;
        }
    }
    return false;
}

bool incident_config_read(incident_config_t *config)
{
    *config = (incident_config_t){0};
    FILE *f = fopen("incident.conf", "rb");
    if (!f) {
        if (errno == ENOENT)
            return true;
        perror("incident.conf");
        return false;
    }
    char input[4097];
    size_t n = fread(input, 1, sizeof input, f);
    bool ok = !ferror(f) && n < sizeof input && !memchr(input, 0, n);
    if (fclose(f) || !ok) {
        fprintf(stderr, "incident.conf: read error, embedded NUL or over 4096 bytes\n");
        return false;
    }
    input[n] = 0;
    unsigned line = 0;
    if (!parse(config, input, &line)) {
        if (line)
            fprintf(stderr, "incident.conf: invalid entry at line %u\n", line);
        else
            fprintf(stderr, "incident.conf: invalid settings, capacity or trigger\n");
        return false;
    }
    return true;
}
#endif
