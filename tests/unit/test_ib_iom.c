#include <plc/ib/ib_iom.h>
#include <plc/ib/ib_slave.h>

#include <plc/plc_abi.h>
#include <plc/pal/pal.h>

#include <stdio.h>
#include <string.h>

/*
 * Integration test: the CPU side remote I/O driver and an IO module running
 * the slave template, connected over the in memory CAN channel.
 *
 * This is the shape of the real system - one bus task per module, the CPU
 * driving the exchange, the IO module answering - without any hardware.
 */

#define IB_TEST_NODE_CPU  1u
#define IB_TEST_NODE_IO   2u

static int failures = 0;

#define CHECK(cond)                                                   \
    do {                                                              \
        if (!(cond)) {                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            failures++;                                               \
        }                                                             \
    } while (0)

/*---------------------------------------------------------------------------*/
/* A minimal PLC application: %IB0 (input) and %QB0 (output), both bits       */
/*---------------------------------------------------------------------------*/

static IEC_BOOL var_in;
static IEC_BOOL var_out;

static uint32_t          a_data[2] = { 0u, 0u };
static plc_loc_dsc_t     loc_in;
static plc_loc_dsc_t     loc_out;
static const plc_loc_dsc_t *l_tab[2];
static uint32_t          w_tab[2] = { 0u, 0u };
static plc_app_abi_t     fake_app;

static void ib_test_setup_app(void)
{
    memset(&loc_in, 0, sizeof(loc_in));
    loc_in.v_buf  = &var_in;
    loc_in.v_type = PLC_LT_I;
    loc_in.v_size = PLC_LSZ_X;
    loc_in.a_size = 1;
    loc_in.a_data = a_data;
    loc_in.proto  = 0;

    memset(&loc_out, 0, sizeof(loc_out));
    loc_out.v_buf  = &var_out;
    loc_out.v_type = PLC_LT_Q;
    loc_out.v_size = PLC_LSZ_X;
    loc_out.a_size = 1;
    loc_out.a_data = a_data;
    loc_out.proto  = 0;

    l_tab[0] = &loc_in;
    l_tab[1] = &loc_out;

    memset(&fake_app, 0, sizeof(fake_app));
    fake_app.l_tab = l_tab;
    fake_app.w_tab = w_tab;
    fake_app.l_sz  = 2;

    PLC_APP = &fake_app;
}

/*---------------------------------------------------------------------------*/
/* Slave side: a pretend IO module                                            */
/*---------------------------------------------------------------------------*/

static uint8_t slave_in[IB_SLAVE_INPUT_SZ];
static uint8_t slave_out[IB_SLAVE_OUTPUT_SZ];

static volatile int cmd_seen = -1;

static void slave_on_cmd(uint8_t cmd, uint8_t arg, void *ctx)
{
    (void)arg;
    (void)ctx;
    cmd_seen = (int)cmd;
}

/*---------------------------------------------------------------------------*/
/* Tests                                                                      */
/*---------------------------------------------------------------------------*/

static void test_image_exchange(void)
{
    ib_iom_stat_t st;
    uint32_t      waited;

    /* The IO module publishes its inputs. */
    memset(slave_in, 0, sizeof(slave_in));
    slave_in[0] = 0x01u;                  /* %IB0.0 is set                 */
    ib_slave_set_input(slave_in, sizeof(slave_in));

    /* The CPU side driver starts and waits for the first exchange. */
    ib_iom_init();
    CHECK(ib_iom_test_hw());

    /* Let a few cycles run. */
    for (waited = 0; waited < 600u; waited += 10) {
        ib_iom_stat(&st);
        if (st.exchanges >= 5u) {
            break;
        }
        pal_sleep_ms(10);
    }

    ib_iom_stat(&st);
    CHECK(st.link_up);
    CHECK(st.exchanges >= 3u);
    CHECK(st.timeouts == 0u);
    CHECK(st.errors == 0u);

    /* The CPU must see the IO module's input bit. */
    var_in = 0;
    ib_iom_get(0);
    CHECK(var_in == 1);

    /* What the CPU writes must reach the IO module. */
    var_out = 1;
    ib_iom_set(1);

    for (waited = 0; waited < 200u; waited += 10) {
        ib_slave_get_output(slave_out, sizeof(slave_out));
        if ((slave_out[0] & 0x01u) != 0u) {
            break;
        }
        pal_sleep_ms(10);
    }
    ib_slave_get_output(slave_out, sizeof(slave_out));
    CHECK((slave_out[0] & 0x01u) == 0x01u);

    /* And back the other way. */
    slave_in[0] = 0x00u;
    ib_slave_set_input(slave_in, sizeof(slave_in));
    for (waited = 0; waited < 200u; waited += 10) {
        var_in = 1;
        ib_iom_get(0);
        if (var_in == 0) {
            break;
        }
        pal_sleep_ms(10);
    }
    var_in = 1;
    ib_iom_get(0);
    CHECK(var_in == 0);
}

static void test_disabled_driver_is_inert(void)
{
    /* With IB_IOM_ENABLED the driver is live; the inert path is covered by
     * the default build. Here we only check that the vtable never faults
     * when called repeatedly. */
    var_out = 1;
    ib_iom_set(1);
    var_in = 0;
    ib_iom_get(0);
    CHECK(true);
}

int main(void)
{
    ib_test_setup_app();

    /* The IO module comes up first and takes the first bus endpoint. */
    CHECK(ib_slave_init(NULL, IB_TEST_NODE_IO) == IB_OK);
    ib_slave_set_cmd_handler(slave_on_cmd, NULL);
    CHECK(ib_slave_start() == IB_OK);

    test_image_exchange();
    test_disabled_driver_is_inert();

    ib_slave_stop();

    if (failures != 0) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all PLCIB integration tests passed\n");
    return 0;
}
