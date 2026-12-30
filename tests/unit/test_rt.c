/* Deterministic RT-Thread scheduler. A pending thread runs only at a
 * blocking wait, or synchronously at startup for the early-exit case. */
#include <rtthread.h>
#include <plc/pal/pal.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "RT check failed at line %d: %s\n", __LINE__, #expr); \
    exit(1); } } while (0)

static rt_base_t mask;
static uint32_t ticks;
rt_base_t rt_hw_interrupt_disable(void)
{
    rt_base_t saved = mask;
    mask = 1;
    return saved;
}
void rt_hw_interrupt_enable(rt_base_t saved) { mask = saved; }
uint32_t rt_tick_get(void) { return ticks; }
void rt_thread_mdelay(uint32_t ms) { if (!mask) ticks += ms * RT_TICK_PER_SECOND / 1000; }
void rt_hw_us_delay(uint32_t us) { (void)us; }

static void check_interrupts(void)
{
    pal_mutex_t lock;
    CHECK(pal_mutex_init(&lock) == PAL_OK);
    for (int level = 0; level < 2; ++level) {
        mask = level;
        pal_irq_state_t outer = pal_irq_critical_enter();
        CHECK(mask == 1);
        pal_irq_state_t inner = pal_irq_critical_enter();
        pal_irq_critical_exit(inner);
        CHECK(mask == 1);
        pal_mutex_lock(&lock);
        CHECK(mask == 1);
        pal_mutex_unlock(&lock);
        CHECK(mask == 1);
        pal_irq_critical_exit(outer);
        CHECK(mask == level);
    }
    pal_mutex_destroy(&lock);
    mask = 0;
    pal_sleep_ms(125);
    CHECK(pal_time_ms() == 125 && pal_time_us() == 125000);
}

enum { NORMAL, ALLOC_FAIL, SEM_FAIL, CREATE_FAIL, START_FAIL, WAIT_FAIL, EARLY };
static int fault, allocations, semaphores, calls;
static struct test_sem { int value; } done;
static struct test_thread {
    void (*entry)(void *);
    void *arg;
    int created, started;
} task;

void *rt_malloc(size_t size)
{
    if (fault == ALLOC_FAIL) return NULL;
    ++allocations;
    return malloc(size);
}
void rt_free(void *p) { --allocations; free(p); }
rt_sem_t rt_sem_create(const char *name, unsigned value, unsigned flags)
{
    (void)name;
    (void)flags;
    if (fault == SEM_FAIL) return NULL;
    CHECK(!semaphores && value == 0);
    ++semaphores;
    done.value = 0;
    return &done;
}
int rt_sem_delete(rt_sem_t sem)
{
    CHECK(sem == &done && !task.created);
    --semaphores;
    return RT_EOK;
}
int rt_sem_release(rt_sem_t sem)
{
    CHECK(sem == &done && semaphores && calls == 1 && !sem->value);
    ++sem->value;
    return RT_EOK;
}
static void dispatch(void)
{
    CHECK(task.started);
    task.entry(task.arg);
    task.started = task.created = 0;
}
int rt_sem_take(rt_sem_t sem, int timeout)
{
    CHECK(sem == &done && semaphores && timeout == RT_WAITING_FOREVER);
    if (fault == WAIT_FAIL) return -1;
    if (!sem->value) dispatch();
    CHECK(sem->value == 1);
    --sem->value;
    return RT_EOK;
}
rt_thread_t rt_thread_create(const char *name, void (*entry)(void *), void *arg,
                             uint32_t size, uint8_t priority, uint32_t slice)
{
    CHECK(name && size && priority && slice && !task.created);
    if (fault == CREATE_FAIL) return NULL;
    task = (struct test_thread){entry, arg, 1, 0};
    return &task;
}
int rt_thread_startup(rt_thread_t tid)
{
    CHECK(tid == &task && task.created);
    if (fault == START_FAIL) return -1;
    task.started = 1;
    if (fault == EARLY) dispatch();
    return RT_EOK;
}
int rt_thread_delete(rt_thread_t tid)
{
    CHECK(tid == &task && task.created && !task.started);
    task.created = 0;
    return RT_EOK;
}
rt_thread_t rt_thread_self(void) { return NULL; }

static void *worker(void *arg)
{
    CHECK(arg == &calls && !calls);
    ++calls;
    return NULL;
}

int main(void)
{
    check_interrupts();
    pal_thread_t thread = {0};
    for (fault = NORMAL; fault <= EARLY; ++fault) {
        calls = 0;
        int rc = pal_thread_create(&thread, worker, &calls, 0, 0);
        if (fault >= ALLOC_FAIL && fault <= START_FAIL) {
            CHECK(rc == PAL_FAIL && !calls);
        } else {
            CHECK(rc == PAL_OK && thread.handle);
            if (fault == WAIT_FAIL) {
                CHECK(pal_thread_join(&thread) == PAL_FAIL);
                CHECK(thread.handle && task.started && !calls);
                fault = NORMAL;
                CHECK(pal_thread_join(&thread) == PAL_OK);
                fault = WAIT_FAIL;
            } else {
                CHECK(pal_thread_join(&thread) == PAL_OK);
            }
            CHECK(calls == 1 && pal_thread_join(&thread) == PAL_FAIL);
        }
        CHECK(!thread.handle && !allocations && !semaphores && !task.created);
    }
    return 0;
}
