#include "hw_dio.h"

/*
 * PC simulation backend: there is no GPIO hardware on a development
 * machine, so every access is a safe no-op. The mode switch reports the
 * "run" position so that the debug jumper stays inactive on the PC.
 */

int gpio_export(int pin)               { (void)pin; return 0; }
int gpio_unexport(int pin)             { (void)pin; return 0; }
int gpio_direction(int pin, int dir)   { (void)pin; (void)dir; return 0; }
int gpio_write(int pin, int value, int ioflag)
{
    (void)pin; (void)value; (void)ioflag;
    return 0;
}
int gpio_read(int pin, int ioflag)
{
    (void)pin; (void)ioflag;
    return 0;
}

int gpio_init(void) { return 0; }
void gpio_deinit() { return; }

void light(unsigned int no, unsigned int onlag)
{
    (void)no;
    (void)onlag;
}

void wd_enable(void)      { return; }
void wd_disable(void)     { return; }
void wd_reset(char val)   { (void)val; }

unsigned char get_hard_sw(void)
{
    /* "Unknown/run" position: debug jumper stays inactive on the PC. */
    return 2;
}
