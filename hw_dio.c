#include <stdio.h>
#include <string.h>  /* required for memcpy() */
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>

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
int gpio_write(int pin, int value)
{
    char values_str[] = "01";
    char path[64];
    int fd;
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

int gpio_read(int pin)
{
    char path[64];
    char value_str[3];
    int fd;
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
        printf("gpio_init di\n");
        gpio_export(DI_PIN[i]);
        gpio_direction(DI_PIN[i], 0);
    }

    for(i=0; i<do_num; i++)
    {
        printf("gpio_init do\n");
        gpio_export(DO_PIN[i]);
        gpio_direction(DO_PIN[i], 1);
    }
}

void gpio_deinit()
{
    int i=0;
    for(i=0; i<di_num; i++)
        gpio_unexport(DI_PIN[i]);

    for(i=0; i<do_num; i++)
        gpio_unexport(DO_PIN[i]);
}
