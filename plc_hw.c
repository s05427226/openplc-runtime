
/******************************************************************************
*          This file contains Boot pin and Jumpers related stuff.             *
******************************************************************************/

/* Standard includes */
#include <stdbool.h>
#include <stdio.h>

/*****************************************************************************/
/* Platform specific includes */

/* STM32 example
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/timer.h>

#include <libopencm3/cm3/cortex.h>
#include <libopencm3/cm3/nvic.h>
#include <libopencm3/cm3/scb.h>
*/

/*****************************************************************************/
/* YAPLC includes */
#include <plc_abi.h>
#include <plc_config.h>
#include <plc_dbg.h>
#include <plc_hw.h>
#include <plc_iom.h>
#include <plc_wait_tmr.h>
#include <hw_dio.h>

uint16_t digital_out = 0;

uint8_t *g_u8InputData;
uint8_t *g_u8OutputData;
uint8_t *g_u8MemoryData;

uint8_t g_u8Resetflag = 0;

/*****************************************************************************/
/* Jumper related stuff. */

/*---------------------------------------------------------------------------*/
/*
This function is used to setup reset and debug jumpers at device reset.
*/
void plc_jmpr_init(void)
{
    /* Insert your code here. */
}

/*---------------------------------------------------------------------------*/
/* Get debug jumper */
bool plc_dbg_jmpr_get(void)
{
    /* Insert your code here. */
    return false; /*Default*/
}

/*---------------------------------------------------------------------------*/
/* Get reset jumper */
bool plc_rst_jmpr_get(void)
{
    /* Insert your code here. */
    return false; /*Default*/
}

/*****************************************************************************/
/* Boot mode related stuff */

/*---------------------------------------------------------------------------*/
/*
This function is used to setup the device bootloader at the device reset.
*/
void plc_boot_init(void)
{
    /* Insert your code here. */
}

/*---------------------------------------------------------------------------*/
/*
This function is used to enter boot mode.

Ir must transfer the controll to the bootloader.

The bootloader must restart RTE after softPLC load.
*/
void plc_boot_mode_enter(void)
{
    /* Insert your code here. */
}

/******************************************************************************
* Deprecated stuff. Will be removed at YAPLC-3.0.0 release.                   *
* Discrete and Analog IO is handled by IO manager, see plc_iom.c/h for details*
******************************************************************************/
/*---------------------------------------------------------------------------*/
bool plc_get_din(uint32_t i)
{
    return gpio_read(i);
}

/*---------------------------------------------------------------------------*/
bool plc_get_dout(uint32_t i)
{
    return false;
}

/*---------------------------------------------------------------------------*/
void plc_set_dout(uint32_t i, bool val)
{
    gpio_write(i, val);
}

/*---------------------------------------------------------------------------*/
uint32_t plc_get_ain(uint32_t i)
{
    (void) i;
    return 0;
}

/*---------------------------------------------------------------------------*/
void plc_set_aout(uint32_t i, uint32_t val)
{
    (void) i;
    (void) val;
}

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

void plc_dio_init(void)
{
    //TODO:
    g_u8InputData = (uint8_t *) PLC_INPUT_START_ADDR;
    g_u8OutputData = (uint8_t *) PLC_OUTPUT_START_ADDR;
    g_u8MemoryData = (uint8_t *) PLC_MEMORY_START_ADDR;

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

void plc_dio_get(uint16_t i)
{
    uint32_t proto = 0, v_size = 0, a_data = 0;

    proto = plc_iom.l_tab[i]->proto;              //plc_curr_app->l_tab[i]->proto;
    v_size = plc_iom.l_tab[i]->v_size;            //plc_curr_app->l_tab[i]->v_size;
    a_data = (*(plc_iom.l_tab[i]->a_data)) & 0x7; //(*(plc_curr_app->l_tab[i]->a_data))&0x7;

    switch (v_size) {
    case PLC_LSZ_X: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            *(IEC_BOOL *) (plc_curr_app->l_tab[i]->v_buf) = (g_u8InputData[proto] >> a_data) & 0x1;
        }
        break;
    }
    case PLC_LSZ_B: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            *(IEC_BYTE *) (plc_curr_app->l_tab[i]->v_buf) = g_u8InputData[proto];
        }
        break;
    }
    case PLC_LSZ_W: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_WORD))) {
        } else {
            *(IEC_WORD *) (plc_curr_app->l_tab[i]->v_buf) = *(
                IEC_WORD *) (&g_u8InputData[proto * sizeof(IEC_WORD)]);
        }
        break;
    }
    case PLC_LSZ_D: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_DWORD))) {
        } else {
            *(IEC_DWORD *) (plc_curr_app->l_tab[i]->v_buf) = *(
                IEC_DWORD *) (&g_u8InputData[proto * sizeof(IEC_DWORD)]);
        }
        break;
    }
    case PLC_LSZ_L: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_LWORD))) {
        } else {
            *(IEC_LWORD *) (plc_curr_app->l_tab[i]->v_buf) = *(
                IEC_LWORD *) (&g_u8InputData[proto * sizeof(IEC_LWORD)]);
        }
        break;
    }
    default:
        break;
    }
}

void plc_dio_set(uint16_t i)
{
    uint32_t proto = 0, v_size = 0, a_data = 0;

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
                g_u8OutputData[proto] |= bit << a_data;
            else
                g_u8OutputData[proto] &= ~(1 << a_data);
            plc_set_dout(i, bit);
        }
        break;
    }
    case PLC_LSZ_B: {
        if (proto >= PLC_INPUT_MEMORY_SIZE) {
        } else {
            g_u8OutputData[proto] = *(IEC_BYTE *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    case PLC_LSZ_W: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_WORD))) {
        } else {
            g_u8OutputData[proto * sizeof(IEC_WORD)] = *(IEC_WORD *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    case PLC_LSZ_D: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_DWORD))) {
        } else {
            g_u8OutputData[proto * sizeof(IEC_DWORD)] = *(
                IEC_DWORD *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    case PLC_LSZ_L: {
        if (proto >= (PLC_INPUT_MEMORY_SIZE / sizeof(IEC_LWORD))) {
        } else {
            g_u8OutputData[proto * sizeof(IEC_LWORD)] = *(
                IEC_LWORD *) (plc_curr_app->l_tab[i]->v_buf);
        }
        break;
    }
    default:
        break;
    }
}

void plc_dio_start(void) {}
void plc_dio_stop(void) {}
void plc_dio_poll(void) {}
void plc_dio_end(void) {}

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

uint32_t plc_dio_check(uint16_t lid)
{
    (void) lid;
    return true;
}

uint32_t plc_dio_weigth(uint16_t lid)
{
    return PLC_APP->l_tab[lid]->a_data[0];
}
