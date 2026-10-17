#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <dbnc_flt.h>
#include <noise_flt.h>

/*
 * Host side unit tests for the platform independent filter algorithms.
 * They run on the development machine, no PLC hardware required.
 */

static int failures = 0;

#define CHECK(cond)                                            \
    do {                                                       \
        if (!(cond)) {                                         \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                        \
        }                                                      \
    } while (0)

static void test_dbnc_flt(void)
{
    dbnc_flt_t f;
    uint32_t   tick = 0;

    dbnc_flt_init(&f);
    CHECK(dbnc_flt_get(&f) == false);

    /* A short spike must be filtered out. */
    dbnc_flt_poll(&f, ++tick, true);
    dbnc_flt_poll(&f, ++tick, false);
    CHECK(dbnc_flt_get(&f) == false);

    /* A stable signal longer than the threshold must pass. */
    for (tick = 0; tick < 10; tick++)
    {
        dbnc_flt_poll(&f, tick + 10, true);
    }
    CHECK(dbnc_flt_get(&f) == true);

    /* And drop again when the input goes low for long enough. */
    for (tick = 0; tick < 20; tick++)
    {
        dbnc_flt_poll(&f, tick + 30, false);
    }
    CHECK(dbnc_flt_get(&f) == false);
}

static void test_noise_flt(void)
{
    noise_flt_t f;
    uint16_t    buf[NOISE_FLT_BUFSZ];

    noise_flt_init(&f, 5, 100);

    noise_flt_write(&f, 100);
    noise_flt_write(&f, 100);
    noise_flt_write(&f, 100);
    noise_flt_write(&f, 100);
    noise_flt_write(&f, 100);
    CHECK(noise_flt_median(&f, buf) == 100);
    CHECK(noise_flt_ave(&f) == 100);

    /* One outlier must not move the median. */
    noise_flt_write(&f, 5000);
    CHECK(noise_flt_median(&f, buf) == 100);
}

int main(void)
{
    test_dbnc_flt();
    test_noise_flt();

    if (failures != 0)
    {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all filter tests passed\n");
    return 0;
}
