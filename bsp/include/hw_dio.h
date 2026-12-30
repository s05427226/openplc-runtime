#ifndef __H_HW_DIO
#define __H_HW_DIO

/*
 * Board level GPIO contract.
 *
 * The implementation lives in bsp/<board>/gpio.c:
 *   bsp/nuc-243/gpio.c - Linux sysfs GPIO
 *   bsp/sim/gpio.c     - PC simulation (no real hardware)
 *
 * This header is part of the board contract, so it is visible to every
 * layer that needs LEDs / watchdogs / the mode switch.
 */

#define SYS_RUN_LED		1
#define SYS_ERR_LED		2
#define SYS_DBG_LED		3

extern int gpio_init(void);
extern void gpio_deinit();
extern int gpio_read(int pin, int ioflag);
extern int gpio_write(int pin, int value, int ioflag);

extern void light(unsigned int no, unsigned int onlag);
extern void wd_enable(void);
extern void wd_disable(void);
extern void wd_reset(char val);
extern unsigned char get_hard_sw(void);

#endif
