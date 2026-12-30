#include "io_fixture.h"
#include <hw_dio.h>

unsigned failures;
int reads, writes, input_pin, output_pin, read_value, write_result;
plc_app_abi_t app;
plc_app_abi_t *PLC_APP = &app;
plc_app_abi_t *plc_curr_app = &app;

static int log_event(uint8_t level, char *text, uint32_t length)
{
    (void)level;
    (void)text;
    (void)length;
    return 0;
}

bool map_locations(plc_loc_dsc_t *locations, unsigned count)
{
    static plc_loc_tbl_t table[32];
    static uint32_t weights[32];
    if (count > 32)
        return false;
    for (unsigned i = 0; i < count; ++i)
        table[i] = &locations[i];
    app.log_msg_post = log_event;
    app.l_tab = count ? table : NULL;
    app.w_tab = count ? weights : NULL;
    app.l_sz = count;
    return plc_iom_check_and_sort();
}

void reset_gpio(void)
{
    reads = writes = 0;
    input_pin = output_pin = -1;
    read_value = 1;
    write_result = 0;
}

void gpio_init(void) {}

int gpio_read(int pin, int io)
{
    EXPECT(io == 1);
    ++reads;
    input_pin = pin;
    return read_value;
}

int gpio_write(int pin, int value, int io)
{
    (void)value;
    EXPECT(io == 1);
    ++writes;
    output_pin = pin;
    return write_result;
}

void plc_set_dout(uint32_t pin, bool value)
{
    gpio_write(pin, value, 1);
}

/* Resolve both ends here, without pulling the device backend from the archive. */
ib_can_if_t *ib_can_default_if(void)
{
    return ib_can_loopback_if();
}
