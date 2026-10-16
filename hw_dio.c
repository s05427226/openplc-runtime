#include <stdio.h>
#include <string.h>  /* required for memcpy() */
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>

#include "hw_dio.h"
#include "plc_abi.h"

#ifdef _WIN32
/*----------------------------------------------------------------------------
 * Windows/native build: no sysfs GPIO. Provide safe no-op stubs so the
 * runtime can be used (and debugged) on a development machine. The real
 * implementations below target Linux /sys/class/gpio.
 *--------------------------------------------------------------------------*/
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

void gpio_init()   { return; }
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
#else

#define GPIO_SWT_D1     200	//PG.8
#define GPIO_SWT_D2     199	//PG.7

#define GPIO_WDT_E      289	//PJ.1
#define GPIO_WDT_F      290	//PJ.2

#define	GPIO_LED_R      142	//PE.14
#define	GPIO_LED_F      143	//PE.15
#define	GPIO_LED_D      170	//PF.10

const short DI_PIN[] = {
    174,	//PF.14
    265,	//PI.9
    239,	//PH.15
    264,	//PI.8
    256,	//PI.0
    263,	//PI.7
    257,	//PI.1
    262,	//PI.6
    258,	//PI.2
    261,	//PI.5
    259,	//PI.3
    260,	//PI.4
};
static int di_num = sizeof(DI_PIN) / sizeof(DI_PIN[0]);

const short DO_PIN[] = {
    139,	//PE.11
    130,	//PE.2
    133,	//PE.5
    134,	//PE.6
    135,	//PE.7
    132,	//PE.4
    131,	//PE.3
    136,	//PE.8
    137,	//PE.9
    138,	//PE.10
};
static int do_num = sizeof(DO_PIN) / sizeof(DO_PIN[0]);

int gpio_export(int pin)
{
    char buffer[64];
    int len;
    int fd;
    fd = open("/sys/class/gpio/export", O_WRONLY);
    if (fd < 0) {
        fprintf(stderr, "Failed to open export for writing!\n");
        return(-1);
    }
    len = snprintf(buffer, sizeof(buffer), "%d", pin);
    if (write(fd, buffer, len) < 0) {
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

int gpio_unexport(int pin)
{
    char buffer[64];
    int len;
    int fd;

    fd = open("/sys/class/gpio/unexport", O_WRONLY);
    if (fd < 0) {
        fprintf(stderr, "Failed to open unexport for writing!\n");
        return -1;
    }

    len = snprintf(buffer, sizeof(buffer), "%d", pin);
    if (write(fd, buffer, len) < 0) {
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

//dir: 0-->IN, 1-->OUT
int gpio_direction(int pin, int dir)
{
    char dir_str[] = "in\0out";
    char path[64];
    int fd;
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/direction", pin);
    fd = open(path, O_WRONLY);
    if (fd < 0) {
        fprintf(stderr, "Failed to open gpio direction for writing!\n");
        return -1;
    }
    if (write(fd, &dir_str[dir == 0 ? 0 : 3], dir == 0 ? 2 : 3) < 0) {
        fprintf(stderr, "Failed to set direction!\n");
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

//value: 0-->LOW, 1-->HIGH
int gpio_write(int pin, int value, int ioflag)
{
    char values_str[] = "01";
    char path[64];
    int fd;
    if(ioflag)
        pin = DO_PIN[pin];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", pin);
    fd = open(path, O_WRONLY);
    if (fd < 0) {
        fprintf(stderr, "Failed to open gpio%d value for writing!\n", pin);
        return -1;
    }
    if (write(fd, &values_str[value == 0 ? 0 : 1], 1) < 0) {
        fprintf(stderr, "Failed to write value!\n");
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

int gpio_read(int pin, int ioflag)
{
    char path[64];
    char value_str[3];
    int fd;
    if(ioflag)
        pin = DI_PIN[pin];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", pin);
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "Failed to open gpio value for reading!\n");
        return -1;
    }
    if (read(fd, value_str, 3) < 0) {
        fprintf(stderr, "Failed to read value!\n");
        close(fd);
        return -1;
    }
    close(fd);
    return (atoi(value_str));
}

void gpio_init()
{
    int i=0;
    for(i=0; i<di_num; i++)
    {
        gpio_export(DI_PIN[i]);
        gpio_direction(DI_PIN[i], 0);
    }

    for(i=0; i<do_num; i++)
    {
        gpio_export(DO_PIN[i]);
        gpio_direction(DO_PIN[i], 1);
    }

    gpio_export(GPIO_LED_R);
    gpio_direction(GPIO_LED_R, 1);
    gpio_write(GPIO_LED_R, 1, 0);

    gpio_export(GPIO_LED_F);
    gpio_direction(GPIO_LED_F, 1);
    gpio_write(GPIO_LED_F, 1, 0);

    gpio_export(GPIO_LED_D);
    gpio_direction(GPIO_LED_D, 1);
    gpio_write(GPIO_LED_D, 1, 0);

    gpio_export(GPIO_SWT_D1);
    gpio_direction(GPIO_SWT_D1, 0);

    gpio_export(GPIO_SWT_D2);
    gpio_direction(GPIO_SWT_D2, 0);

//    gpio_export(GPIO_WDT_E);
//    gpio_direction(GPIO_WDT_E, 1);
//    gpio_write(GPIO_WDT_E, 1, 0);

//    gpio_export(GPIO_WDT_F);
//    gpio_direction(GPIO_WDT_F, 1);
//    gpio_write(GPIO_WDT_F, 1, 0);
}

void gpio_deinit()
{
    int i=0;

    gpio_unexport(GPIO_LED_R);
    gpio_unexport(GPIO_LED_F);
    gpio_unexport(GPIO_LED_D);
    gpio_unexport(GPIO_SWT_D1);
    gpio_unexport(GPIO_SWT_D2);
    gpio_unexport(GPIO_WDT_E);
    gpio_unexport(GPIO_WDT_F);

    for(i=0; i<di_num; i++)
        gpio_unexport(DI_PIN[i]);

    for(i=0; i<do_num; i++)
        gpio_unexport(DO_PIN[i]);
}

void light(unsigned int no, unsigned int onlag)
{
    int tmp=!onlag;

    switch (no)
    {
    case SYS_RUN_LED:
        gpio_write(GPIO_LED_R, tmp, 0);
        break;
    case SYS_ERR_LED:
        gpio_write(GPIO_LED_F, tmp, 0);
        break;
    case SYS_DBG_LED:
        gpio_write(GPIO_LED_D, tmp, 0);
        break;
    default:
        break;
    }
}

void wd_enable(void)
{
    gpio_write(GPIO_WDT_E, 0, 0);
}

void wd_disable(void)
{
    gpio_write(GPIO_WDT_E, 1, 0);
}

void wd_reset(char val)
{
    gpio_write(GPIO_WDT_F, val, 0);
}

unsigned char get_hard_sw(void)
{
    char ret1,ret2;
    ret1=gpio_read(GPIO_SWT_D1, 0);
    ret2=gpio_read(GPIO_SWT_D2, 0);

    if((ret1==0)&&(ret2==1))
        return 0;
    else if((ret1==1)&&(ret2==0))
        return 1;
    else
        return 2;
}
#endif /* _WIN32 */
