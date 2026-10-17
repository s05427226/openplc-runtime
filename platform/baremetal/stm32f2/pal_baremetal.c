#include <plc/pal/pal.h>

/*
 * Bare-metal backend (STM32F2 / libopencm3, no OS).
 *
 * This is the reference for a Cortex-M target. Only the services that really
 * touch the CPU are implemented here; everything the PLC does not need on a
 * bare-metal target returns a "not supported" error so that the rest of the
 * runtime links unchanged.
 */

#include <libopencm3/cm3/nvic.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/gpio.h>

/*-------------------------------------------------------------------- irq */
void pal_irq_disable(void)
{
    __asm volatile ("cpsid i" ::: "memory");
}

void pal_irq_enable(void)
{
    __asm volatile ("cpsie i" ::: "memory");
}

static uint32_t _primask;

void pal_irq_critical_enter(void)
{
    __asm volatile ("mrs %0, primask\n cpsid i" : "=r"(_primask) :: "memory");
}

void pal_irq_critical_exit(void)
{
    __asm volatile ("msr primask, %0" :: "r"(_primask) : "memory");
}

/*------------------------------------------------------------------- time */
/*
 * SysTick is configured for a 1 ms tick (see plc_tick_setup() in the BSP).
 * pal_time_ms() therefore is the millisecond system tick.
 */
volatile uint32_t plc_bm_systick = 0;

void plc_bm_systick_isr(void)
{
    plc_bm_systick++;
}

uint64_t pal_time_ms(void)
{
    return (uint64_t)plc_bm_systick;
}

uint64_t pal_time_us(void)
{
    return (uint64_t)plc_bm_systick * 1000ULL;
}

void pal_sleep_ms(uint32_t ms)
{
    uint32_t start = plc_bm_systick;

    while ((plc_bm_systick - start) < ms)
    {
        __asm volatile ("wfi");
    }
}

void pal_sleep_us(uint32_t us)
{
    /* Busy wait, calibrated for a 120 MHz core. */
    volatile uint32_t n = us * 30;

    while (n--)
    {
    }
}

int pal_gettimeofday(pal_timeval_t *tv, void *tz)
{
    (void)tz;
    if (tv == NULL)
    {
        return PAL_FAIL;
    }
    tv->tv_sec  = 0;
    tv->tv_usec = 0;
    return PAL_OK;
}

/*----------------------------------------------------------------- thread */
int pal_thread_create(pal_thread_t *thread,
                      pal_thread_fn_t entry,
                      void *arg,
                      uint32_t stack_size,
                      uint8_t priority)
{
    /* A bare-metal target runs the PLC in the main loop. */
    (void)thread;
    (void)entry;
    (void)arg;
    (void)stack_size;
    (void)priority;
    return PAL_FAIL;
}

int pal_thread_join(pal_thread_t *thread)
{
    (void)thread;
    return PAL_FAIL;
}

void pal_thread_set_name(const char *name)
{
    (void)name;
}

uint32_t pal_get_pid(void)
{
    return 0;
}

/*----------------------------------------------------------------- socket */
int pal_sock_init(void)
{
    return PAL_FAIL;
}

void pal_sock_cleanup(void)
{
}

int pal_sock_open(int type)
{
    (void)type;
    return PAL_SOCKET_INVALID;
}

int pal_sock_close(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_bind(int fd, const pal_sockaddr_t *addr)
{
    (void)fd;
    (void)addr;
    return PAL_FAIL;
}

int pal_sock_connect(int fd, const pal_sockaddr_t *addr)
{
    (void)fd;
    (void)addr;
    return PAL_FAIL;
}

int pal_sock_accept(int fd, pal_sockaddr_t *peer)
{
    (void)fd;
    (void)peer;
    return PAL_SOCKET_INVALID;
}

int pal_sock_send(int fd, const void *buf, uint32_t len)
{
    (void)fd;
    (void)buf;
    (void)len;
    return PAL_FAIL;
}

int pal_sock_sendto(int fd, const void *buf, uint32_t len, const pal_sockaddr_t *to)
{
    (void)fd;
    (void)buf;
    (void)len;
    (void)to;
    return PAL_FAIL;
}

int pal_sock_recv(int fd, void *buf, uint32_t len)
{
    (void)fd;
    (void)buf;
    (void)len;
    return PAL_FAIL;
}

int pal_sock_recvfrom(int fd, void *buf, uint32_t len, pal_sockaddr_t *from)
{
    (void)fd;
    (void)buf;
    (void)len;
    (void)from;
    return PAL_FAIL;
}

int pal_sock_setsockopt_int(int fd, int level, int option, int value)
{
    (void)fd;
    (void)level;
    (void)option;
    (void)value;
    return PAL_FAIL;
}

int pal_sock_set_rcvtimeo_ms(int fd, uint32_t ms)
{
    (void)fd;
    (void)ms;
    return PAL_FAIL;
}

int pal_sock_set_sndtimeo_ms(int fd, uint32_t ms)
{
    (void)fd;
    (void)ms;
    return PAL_FAIL;
}

int pal_sock_bind_device(int fd, const char *ifname)
{
    (void)fd;
    (void)ifname;
    return PAL_FAIL;
}

int pal_sock_set_keepalive(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_join_multicast(int fd, const char *src_addr, const char *mcast_addr)
{
    (void)fd;
    (void)src_addr;
    (void)mcast_addr;
    return PAL_FAIL;
}

int pal_sock_set_multicast_if(int fd, pal_in_addr_t iface)
{
    (void)fd;
    (void)iface;
    return PAL_FAIL;
}

int pal_sock_set_multicast_ttl(int fd, uint8_t ttl)
{
    (void)fd;
    (void)ttl;
    return PAL_FAIL;
}

int pal_sock_set_broadcast(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_set_nodelay(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_set_sndbuf(int fd, int size)
{
    (void)fd;
    (void)size;
    return PAL_FAIL;
}

int pal_sock_set_rcvbuf(int fd, int size)
{
    (void)fd;
    (void)size;
    return PAL_FAIL;
}

int pal_sock_set_reuseaddr(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_errno(void)
{
    return -1;
}

const char *pal_sock_strerror(int err)
{
    (void)err;
    return "no socket stack";
}

pal_in_addr_t pal_inet_addr(const char *cp)
{
    (void)cp;
    return 0;
}

void pal_inet_ntoa(pal_in_addr_t addr, char *out, uint32_t outsz)
{
    (void)addr;
    if (out != NULL && outsz > 0)
    {
        out[0] = 0;
    }
}

/*--------------------------------------------------------------------- dl */
int pal_dl_open(pal_dl_t *lib, const char *filename)
{
    (void)lib;
    (void)filename;
    return PAL_FAIL;
}

void *pal_dl_sym(pal_dl_t *lib, const char *symbol)
{
    (void)lib;
    (void)symbol;
    return NULL;
}

void pal_dl_close(pal_dl_t *lib)
{
    (void)lib;
}

const char *pal_dl_error(void)
{
    return "static link only";
}

/*------------------------------------------------------------------- file */
const char *pal_lib_ext(void)
{
    return ".elf";
}

int pal_ftruncate(FILE *fp, long len)
{
    (void)fp;
    (void)len;
    return PAL_FAIL;
}

int pal_mkdir(const char *path)
{
    (void)path;
    return PAL_FAIL;
}

int pal_remove(const char *path)
{
    (void)path;
    return PAL_FAIL;
}

int pal_rename(const char *from, const char *to)
{
    (void)from;
    (void)to;
    return PAL_FAIL;
}

/*-------------------------------------------------------------------- rtc */
void pal_rtc_init(void)
{
}

void pal_rtc_get(pal_tm_t *tm)
{
    if (tm != NULL)
    {
        tm->tm_sec  = 0;
        tm->tm_min  = 0;
        tm->tm_hour = 0;
        tm->tm_mday = 1;
        tm->tm_mon  = 0;
        tm->tm_year = 70;
    }
}

void pal_rtc_set(int64_t seconds_since_epoch)
{
    (void)seconds_since_epoch;
}
