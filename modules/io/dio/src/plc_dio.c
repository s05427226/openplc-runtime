#include <plc_dio.h>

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

void plc_dio_init(void)
{
    //TODO:
    g_u8_input_data = (uint8_t *) PLC_INPUT_START_ADDR;
    g_u8_output_data = (uint8_t *) PLC_OUTPUT_START_ADDR;
    g_u8_memory_data = (uint8_t *) PLC_MEMORY_START_ADDR;

    gpio_init();
}

bool plc_dio_test_hw(void)
{
    //TODO:
    return true;
}

bool plc_dio_check_and_sort(void)
{
    //TODO:
    return true;
}

void plc_dio_tick(void) {}

uint32_t plc_dio_get(uint16_t i)
{
    uint32_t proto = 0, v_size = 0, a_data = 0;

    /* %M locations are PLC memory: the input image must not be copied over
     * them, and they carry no GPIO address to read. */
    if (plc_iom.l_tab[i]->v_type == PLC_LT_M) {
        return 0;
    }

    proto = plc_iom.l_tab[i]->proto;              //plc_curr_app->l_tab[i]->proto;
    v_size = plc_iom.l_tab[i]->v_size;            //plc_curr_app->l_tab[i]->v_size;
    a_data = (*(plc_iom.l_tab[i]->a_data)) & 0x7; //(*(plc_curr_app->l_tab[i]->a_data))&0x7;

    switch (v_size) {
    case PLC_LSZ_X: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            *(IEC_BOOL *) (plc_curr_app->l_tab[i]->v_buf) = gpio_read(i, 1);
        }
        break;
    }
    case PLC_LSZ_B: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            *(IEC_BYTE *) (plc_curr_app->l_tab[i]->v_buf) = g_u8_input_data[proto];
        }
        break;
    }
    case PLC_LSZ_W: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_WORD))) {
        } else {
            *(IEC_WORD *) (plc_curr_app->l_tab[i]->v_buf) = *(IEC_WORD *) (&g_u8_input_data[proto * sizeof(IEC_WORD)]);
        }
        break;
    }
    case PLC_LSZ_D: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_DWORD))) {
        } else {
            *(IEC_DWORD *) (plc_curr_app->l_tab[i]->v_buf) = *(IEC_DWORD *) (&g_u8_input_data[proto * sizeof(IEC_DWORD)]);
        }
        break;
    }
    case PLC_LSZ_L: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_LWORD))) {
        } else {
            *(IEC_LWORD *) (plc_curr_app->l_tab[i]->v_buf) = *(IEC_LWORD *) (&g_u8_input_data[proto * sizeof(IEC_LWORD)]);
        }
        break;
    }
    default:
        break;
    }
    return 0;
}

uint32_t plc_dio_set(uint16_t i)
{
    uint32_t proto = 0, v_size = 0, a_data = 0;

    /* %M is neither an input nor an output of the local I/O */
    if (plc_curr_app->l_tab[i]->v_type == PLC_LT_M) {
        return 0;
    }

    proto = plc_curr_app->l_tab[i]->proto;
    v_size = plc_curr_app->l_tab[i]->v_size;
    a_data = (*(plc_curr_app->l_tab[i]->a_data)) & 0x7;

    switch (v_size) {
    case PLC_LSZ_X: {
        IEC_BOOL bit = 0;

        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            bit = (*(IEC_BOOL *) (plc_curr_app->l_tab[i]->v_buf));
            if (bit)
                g_u8_output_data[proto] |= bit << a_data;
            else
                g_u8_output_data[proto] &= ~(1 << a_data);
            plc_set_dout(i, bit);
        }
        break;
    }
    case PLC_LSZ_B: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            g_u8_output_data[proto] = *(IEC_BYTE *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    case PLC_LSZ_W: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            g_u8_output_data[proto * sizeof(IEC_WORD)] = *(IEC_WORD *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    case PLC_LSZ_D: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            g_u8_output_data[proto * sizeof(IEC_DWORD)] = *(IEC_DWORD *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    case PLC_LSZ_L: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            g_u8_output_data[proto * sizeof(IEC_LWORD)] = *(IEC_LWORD *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    default:
        break;
    }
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
    (void) lid;
    return true;
}

uint32_t plc_dio_weigth(uint16_t lid)
{
    /* %M has no GPIO address */
    if (PLC_APP->l_tab[lid]->v_type == PLC_LT_M) {
        return 0;
    }
    return PLC_APP->l_tab[lid]->a_data[0];
}
