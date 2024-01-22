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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <net.h>

#define USE_DBG_SOCKET

int g_fd = -1;
int g_client = -1;

#ifndef USE_DBG_SOCKET
#include <termios.h>

/*****************************************************************************/
/* Platform specific includes */

/*****************************************************************************/
/* YAPLC includes */
#include <plc_config.h>
#include <plc_dbg.h>      /*See this file for dbg_fifo API.*/


/*****************************************************************************/
/* This function is used to setup the debug serial port at the device reset. */
void dbg_serial_init(void)
{
    #define UART_NAME       "/dev/ttyS0"
    if(g_fd >= 0)
        return;

    g_fd = open(UART_NAME, O_RDWR | O_NOCTTY | O_NDELAY);

    if(g_fd == -1) {
        perror("dbg can't open serial");
        return;
    }

    struct termios options;
    tcgetattr(g_fd, &options);
    cfsetispeed(&options, B115200);
    cfsetospeed(&options, B115200);
    options.c_cflag |= (CLOCAL | CREAD);
    options.c_cflag &= ~PARENB;
    options.c_cflag &= ~CSTOPB;
    options.c_cflag &= ~CSIZE;
    options.c_cflag |= CS8;
    tcsetattr(g_fd, TCSANOW, &options);
}

/*---------------------------------------------------------------------------*/
/* This function is used to write data to usart_tx_buf. */
int dbg_serial_write(unsigned char *d, unsigned short n)
{
    int res = 0;
    PLC_DISABLE_INTERRUPTS();
    if(g_fd)
        res = write(g_fd, d, n);

    PLC_ENABLE_INTERRUPTS();
    return res; /*Return number of bytes written.*/
}

/* This function is used to read data from usart_rx_buf. */
int dbg_serial_read(unsigned char *d, unsigned short n)
{
    int res = 0;
    PLC_DISABLE_INTERRUPTS();
    if(g_fd)
        res = read(g_fd, d, n);
    PLC_ENABLE_INTERRUPTS();
    return res; /*Return number of bytes red.*/
}

#else

/*****************************************************************************/
/* YAPLC includes */
#include <plc_config.h>
#include <plc_dbg.h>      /*See this file for dbg_fifo API.*/


/*****************************************************************************/
/* This function is used to setup the debug serial port at the device reset. */
void dbg_srv_init(void)
{
    g_fd = CreateTcpSvrSocket(NULL, 6666);
    if(g_fd)
    {
        printf("Create socket on 6666 success.\n");
    }
}

/*---------------------------------------------------------------------------*/
/* This function is used to write data to usart_tx_buf. */
int dbg_srv_write(unsigned char *d, unsigned short n)
{
    int res = 0;
    PLC_DISABLE_INTERRUPTS();

    if(g_client > 0)
        res = TcpSend(g_client, d, n, 0);

    PLC_ENABLE_INTERRUPTS();
    return res; /*Return number of bytes written.*/
}

/* This function is used to read data from usart_rx_buf. */
int dbg_srv_read(unsigned char *d, unsigned short n)
{
    int res = 0;
    PLC_DISABLE_INTERRUPTS();

    if(g_client > 0)
        res = TcpRecv(g_client, d, n, 0);

    PLC_ENABLE_INTERRUPTS();

//    if(res > 0)
//    {
//        for(int i=0; i<n; i++)
//            printf("%0x ", d[i]);
//        printf("\n");
//    }
    return res; /*Return number of bytes red.*/
}


#endif
