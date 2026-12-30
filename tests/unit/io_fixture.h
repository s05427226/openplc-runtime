#ifndef IO_FIXTURE_H
#define IO_FIXTURE_H

#include <plc_config.h>
#include <plc/plc_iom.h>
#include <plc/plc_hw.h>
#include <plc/ib/ib_iom.h>
#include <stdio.h>
#include <string.h>

extern unsigned failures, can_requests;
extern int init_result, reads, writes, input_pin, output_pin, read_value, write_result;
extern plc_app_abi_t app;

#define EXPECT(expr) do { if (!(expr)) { \
    fprintf(stderr, "failed at line %d: %s\n", __LINE__, #expr); ++failures; \
} } while (0)

bool map_locations(plc_loc_dsc_t *locations, unsigned count);
void reset_gpio(void);

#endif
