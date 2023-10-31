/******************************************************************************
*           This file contains debug serial port related stuff                *
*You can use src/bsp/common/stm32/f2/plc_serial.c as reference implementation.*
*                                                                             *
*    Debug serial port is used to connect PLC with Host which is running IDE. *
* We use full duplex serial link for the debug. Two FIFOs are used to transfer*
* the data in each direction.                                                 *
*                                                                             *
*    This file should be used as Low level part of PLC side debuger. I must   *
* contain debug UART driver with the following API.                           *
******************************************************************************/

/*****************************************************************************/
/* Platform specific includes */

#include <rtthread.h>
#include <board.h>
#include <rtdevice.h>

static rt_device_t serial1 = NULL;

/*****************************************************************************/
/* YAPLC includes */
#include <plc_config.h>
#include <plc_dbg.h>      /*See this file for dbg_fifo API.*/

/*  FIFOS or TX and RX */
static dbg_fifo_t usart_rx_buf, usart_tx_buf;

/*****************************************************************************/
/* This function is used to setup the debug serial port at the device reset. */
void dbg_serial_init(void)
{
#define UART_NAME       "uart1"
    dbg_fifo_flush(&usart_rx_buf);
    dbg_fifo_flush(&usart_tx_buf);

    serial1 = rt_device_find(UART_NAME);
    if(serial1)
    {
        struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
        rt_device_control(serial1, RT_DEVICE_CTRL_CONFIG, &config);
        rt_err_t err = rt_device_open(serial1, RT_DEVICE_OFLAG_RDWR | RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_STREAM);
        if(err)
        {
            err = 1;
        }
    }
}

/*---------------------------------------------------------------------------*/
/* This function is used to write data to usart_tx_buf. */
int dbg_serial_write(unsigned char *d, unsigned short n)
{
    int res = 0;
    PLC_DISABLE_INTERRUPTS();
    if(serial1)
        res = rt_device_write(serial1, 0, d, n);

    PLC_ENABLE_INTERRUPTS();
    return res; /*Return number of bytes written.*/
}

/* This function is used to read data from usart_rx_buf. */
int dbg_serial_read(unsigned char *d, unsigned short n)
{
    int res = 0;
    PLC_DISABLE_INTERRUPTS();
    if(serial1)
        res = rt_device_read(serial1, 0, d, n);
    PLC_ENABLE_INTERRUPTS();
    return res; /*Return number of bytes red.*/
}
