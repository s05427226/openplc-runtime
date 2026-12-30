#ifndef TEST_RTTHREAD_H
#define TEST_RTTHREAD_H

#include <stddef.h>
#include <stdint.h>

#define RT_NULL NULL
#define RT_EOK 0
#define RT_IPC_FLAG_FIFO 0
#define RT_WAITING_FOREVER (-1)
#define RT_TICK_PER_SECOND 1024
#define RT_NAME_MAX 16

typedef intptr_t rt_base_t;
typedef uint32_t rt_uint32_t;
typedef int rt_err_t;
typedef struct test_sem *rt_sem_t;
typedef struct test_thread *rt_thread_t;

rt_base_t rt_hw_interrupt_disable(void);
void rt_hw_interrupt_enable(rt_base_t level);
uint32_t rt_tick_get(void);
void rt_thread_mdelay(uint32_t ms);
void rt_hw_us_delay(uint32_t us);
void *rt_malloc(size_t size);
void rt_free(void *p);
rt_sem_t rt_sem_create(const char *name, unsigned value, unsigned flags);
int rt_sem_take(rt_sem_t sem, int timeout);
int rt_sem_release(rt_sem_t sem);
int rt_sem_delete(rt_sem_t sem);
rt_thread_t rt_thread_create(const char *name, void (*entry)(void *), void *arg,
                             uint32_t size, uint8_t priority, uint32_t slice);
int rt_thread_startup(rt_thread_t tid);
int rt_thread_delete(rt_thread_t tid);
rt_thread_t rt_thread_self(void);

#endif
