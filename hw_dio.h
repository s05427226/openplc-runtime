#ifndef __H_HW_DIO
#define __H_HW_DIO

#define SYS_RUN_LED		1
#define SYS_ERR_LED		2
#define SYS_DBG_LED		3

extern void gpio_init();
extern void gpio_deinit();
extern int gpio_read(int pin, int ioflag);
extern int gpio_write(int pin, int value, int ioflag);

extern void light(unsigned int no, unsigned int onlag);
extern void wd_enable(void);
extern void wd_disable(void);
extern void wd_reset(char val);
extern unsigned char get_hard_sw(void);

#endif
