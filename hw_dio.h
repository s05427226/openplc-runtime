#ifndef __H_HW_DIO
#define __H_HW_DIO

extern void gpio_init();
extern void gpio_deinit();
extern int gpio_read(int pin);
extern int gpio_write(int pin, int value);

#endif
