#ifndef DEBUG_FIXTURE_H
#define DEBUG_FIXTURE_H

#include <plc_config.h>
#include <plc/pal/pal.h>
#include <plc/plc_dbg.h>
#include <plc_runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); abort(); \
} } while (0)

enum { SAMPLE_MAX = 128 * 1024, VARIABLES = 128, TICK = 0x12345678 };
extern uint8_t sample[SAMPLE_MAX];
extern unsigned long sample_size;
extern unsigned registered, resumed;
extern plc_app_abi_t app;

void debug_fixture_init(void);
size_t make_set_v(uint8_t *request);
#endif
