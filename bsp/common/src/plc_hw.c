#include <stdbool.h>
#include <stdio.h>

/*
 * Board level hardware services.
 *
 * The concrete implementation is board specific: on a PC simulation the
 * functions below stay stubs, on a real target they drive the boot pin and
 * read the jumpers through the GPIO layer (bsp/include/hw_dio.h).
 */

#include <plc/plc_abi.h>
#include <plc_config.h>
#include <plc/plc_dbg.h>
#include <plc/plc_hw.h>
#include <plc/plc_iom.h>
#include <hw_dio.h>

uint8_t *g_u8_input_data;
uint8_t *g_u8_output_data;
uint8_t *g_u8_memory_data;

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
    return get_hard_sw() == 1;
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

It must transfer the controll to the bootloader.

The bootloader must restart RTE after softPLC load.
*/
void plc_boot_mode_enter(void)
{
    /* Insert your code here. */
}

/******************************************************************************
* Deprecated stuff. Will be removed at PLCEDGE-3.0.0 release.                   *
* Discrete and Analog IO is handled by IO manager, see plc_iom.c/h for details*
******************************************************************************/
/*---------------------------------------------------------------------------*/
bool plc_get_din(uint32_t i)
{
    return gpio_read(i, 1);
}

/*---------------------------------------------------------------------------*/
bool plc_get_dout(uint32_t i)
{
    return false;
}

/*---------------------------------------------------------------------------*/
void plc_set_dout(uint32_t i, bool val)
{
    gpio_write(i, val, 1);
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
