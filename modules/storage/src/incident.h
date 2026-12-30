#ifndef INCIDENT_H
#define INCIDENT_H

#ifdef PLC_HAVE_INCIDENT
#include <plc_incident.h>

enum { MAX_POINTS = 16, MAX_SAMPLES = 2048, MAX_ADDR = 8, NAME_SIZE = 49 };
typedef enum { RISING, FALLING, CHANGE } edge_t;
typedef enum {
    T_BOOL, T_SINT, T_USINT, T_INT, T_UINT, T_DINT, T_UDINT, T_LINT, T_ULINT,
    T_REAL, T_LREAL
} value_type_t;

typedef struct {
    char name[NAME_SIZE], type_name[8];
    value_type_t type;
    uint8_t area, size, bytes;
    uint16_t proto, length;
    uint32_t address[MAX_ADDR];
} point_t;

typedef struct {
    bool enabled;
    uint64_t period_us, pre_us, post_us;
    unsigned pre_count, capacity, max_events, points, trigger;
    edge_t edge;
    point_t point[MAX_POINTS];
} incident_config_t;

typedef union {
    int8_t i8;
    uint8_t u8;
    int16_t i16;
    uint16_t u16;
    int32_t i32;
    uint32_t u32;
    int64_t i64;
    uint64_t u64;
    float real;
    double lreal;
} value_t;

typedef struct {
    uint64_t mono_us, tick;
    int64_t unix_us; /* -1 if unavailable */
    value_t value[MAX_POINTS];
} sample_t;

/* A rolling pre-window, then the trigger and post-window in that same
 * ring. Only one side of the queue owns a given event at a time. */
typedef struct {
    sample_t *samples;
    unsigned first, count, trigger_index, run;
    bool stopped;
} event_t;

typedef enum { SAVED, FULL, DIRECTORY_ERROR, OPEN_ERROR, DATA_ERROR, PUBLISH_ERROR } write_result_t;
bool incident_config_read(incident_config_t *config);
write_result_t incident_write(const incident_config_t *config, const event_t *event);
#endif
#endif
