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

#endif /* _PLC_BOARD_CONFIG_H_ */
