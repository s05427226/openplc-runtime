#ifndef _PLC_BOARD_CONFIG_H_
#define _PLC_BOARD_CONFIG_H_

/*
 * PC simulation board configuration.
 *
 * A development machine has no PLC hardware: the IO counts are declared so
 * that shared code compiles, and every physical access is handled by
 * bsp/sim/gpio.c which returns safe defaults.
 */

/* PLC Inputs */
#define PLC_DI_NUM    8

/* PLC Outputs */
#define PLC_DO_NUM    6

/* Analog inputs */
#define PLC_AI_NUM    4

/* Analog outputs */
#define PLC_AO_NUM    2

/*
 * Remote I/O over the internal bus (PLCIB).
 *
 * Off by default: the PC simulation has no CAN controller, so the driver
 * would never see its peer. Turn it on together with an in process peer
 * (see modules/ib/src/ib_slave.c) to exercise the protocol on the host.
 */
/* #define IB_IOM_ENABLED   1 */
/* #define IB_IOM_NODE      1 */
/* #define IB_IOM_PEER      2 */
/* #define IB_IOM_CYCLE_MS  20 */

#endif /* _PLC_BOARD_CONFIG_H_ */
