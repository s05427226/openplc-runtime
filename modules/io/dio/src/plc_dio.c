#include <plc_dio.h>
#include <plc/plc_image.h>

#include <plc_config.h>
#include <plc/plc_abi.h>
#include <plc/plc_iom.h>
#include <plc/plc_hw.h>
#include <hw_dio.h>

/*
 * Discrete I/O driver (protocol id 0).
 *
 * The location table entries with proto 0 are mapped onto the input / output
 * memory images; physical access goes through the board GPIO layer.
 */

#define LOCAL_PROTO plc_dio

//TODO: just for test input/output using memory, may be need to operate real io
#define PLC_INPUT_LEN 1024
uint8_t PLC_INPUT_START_ADDR[PLC_INPUT_LEN] = {
    0,
};
#define PLC_OUTPUT_LEN 1024
uint8_t PLC_OUTPUT_START_ADDR[PLC_OUTPUT_LEN] = {
    0,
};
#define PLC_MEMORY_LEN 2048
uint8_t PLC_MEMORY_START_ADDR[PLC_MEMORY_LEN] = {
    0,
};

uint8_t *g_u8_input_data;
uint8_t *g_u8_output_data;
uint8_t *g_u8_memory_data;

static bool gpio_ready;

void plc_dio_init(void)
{
    //TODO:
    g_u8_input_data = (uint8_t *) PLC_INPUT_START_ADDR;
    g_u8_output_data = (uint8_t *) PLC_OUTPUT_START_ADDR;
    g_u8_memory_data = (uint8_t *) PLC_MEMORY_START_ADDR;

    gpio_ready = gpio_init() == 0;
}

bool plc_dio_test_hw(void)
{
    return gpio_ready;
}

bool plc_dio_check_and_sort(void)
{
    //TODO:
    return true;
}

void plc_dio_tick(void) {}

static bool dio_address(plc_loc_tbl_t loc, plc_image_address_t *address)
{
    uint32_t size = loc->v_type == PLC_LT_I ? PLC_INPUT_MEMORY_SIZE : PLC_OUTPUT_MEMORY_SIZE;
    if (loc->proto != 0 || !plc_image_address(loc, size, address))
        return false;
    uint32_t pins = loc->v_type == PLC_LT_I ? PLC_DI_NUM : PLC_DO_NUM;
    return address->width || plc_image_order(*address) < pins;
}

uint32_t plc_dio_get(uint16_t i)
{
    plc_loc_tbl_t loc = plc_curr_app->l_tab[i];
    plc_image_address_t address;
    if (!gpio_ready || loc->v_type != PLC_LT_I || !dio_address(loc, &address))
        return 1;
    if (!address.width) {
        int value = gpio_read(plc_image_order(address), 1);
        if (value != 0 && value != 1)
            return 1;
        IEC_BOOL bit = (IEC_BOOL)value;
        plc_image_write(g_u8_input_data, address, &bit);
    }
    plc_image_read(g_u8_input_data, address, loc->v_buf);
    return 0;
}

uint32_t plc_dio_set(uint16_t i)
{
    plc_loc_tbl_t loc = plc_curr_app->l_tab[i];
    plc_image_address_t address;
    if (!gpio_ready || loc->v_type != PLC_LT_Q || !dio_address(loc, &address))
        return 1;
    if (!address.width && gpio_write(plc_image_order(address),
                                     !!*(IEC_BOOL *)loc->v_buf, 1) != 0)
        return 1;
    plc_image_write(g_u8_output_data, address, loc->v_buf);
    return 0;
}

void plc_dio_start(void) {}
void plc_dio_stop(void) {}
void plc_dio_poll(uint32_t tick) { (void)tick; }
void plc_dio_end(uint16_t lid) { (void)lid; }

void plc_dio_begin(uint16_t lid)
{
    (void) lid;
}

uint32_t plc_dio_sched(uint16_t lid, uint32_t tick)
{
    (void) lid;
    (void) tick;
    return 0;
}

bool plc_dio_check(uint16_t lid)
{
    plc_image_address_t address;
    return dio_address(PLC_APP->l_tab[lid], &address);
}

uint32_t plc_dio_weigth(uint16_t lid)
{
    plc_image_address_t address;
    return dio_address(PLC_APP->l_tab[lid], &address) ? plc_image_order(address) : 0;
}
