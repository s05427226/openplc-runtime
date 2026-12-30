#include <plc/ib/ib_iom.h>
#include <plc/ib/ib_slave.h>

#include "io_fixture.h"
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

#define IB_TEST_NODE_IO   2u

static IEC_BOOL in0, in2, out0, out2;
static uint8_t wide_in[8], wide_out[8] = { 0x31, 0x42, 0x53, 0x64, 0x75, 0x86, 0x97, 0xa8 };
static const uint32_t addr[] = { 0, 2, 3 };
static plc_loc_dsc_t loc[] = {
    { &in2,  PLC_LT_I, PLC_LSZ_X, 1, addr + 1, IB_IOM_PROTO },
    { &in0,  PLC_LT_I, PLC_LSZ_X, 1, addr,     IB_IOM_PROTO },
    { &out2, PLC_LT_Q, PLC_LSZ_X, 1, addr + 1, IB_IOM_PROTO },
    { &out0, PLC_LT_Q, PLC_LSZ_X, 1, addr,     IB_IOM_PROTO },
    { wide_in, PLC_LT_I, PLC_LSZ_L, 1, addr + 2, IB_IOM_PROTO },
    { wide_out, PLC_LT_Q, PLC_LSZ_L, 1, addr + 2, IB_IOM_PROTO }
};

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
    memcpy(slave_in + 24, wide_out, sizeof wide_out);
    slave_in[0] = 0x01u;                  /* %IB0.0 is set                 */
    ib_slave_set_input(slave_in, sizeof(slave_in));

    /* The CPU side driver starts and waits for the first exchange. */
    uint32_t index = IB_IOM_OUTPUT_SZ / sizeof(IEC_LWORD);
    plc_loc_dsc_t edge = { wide_out, PLC_LT_Q, PLC_LSZ_L, 1, &index, IB_IOM_PROTO };
    EXPECT(!map_locations(&edge, 1));
    --index;
    EXPECT(map_locations(&edge, 1));
    index = UINT32_MAX;
    EXPECT(!map_locations(&edge, 1));
    EXPECT(map_locations(loc, sizeof loc / sizeof loc[0]));
    EXPECT(ib_iom_test_hw());
    pal_sleep_ms(60);
    ib_iom_stat(&st);
    EXPECT(st.exchanges == 0 && !st.link_up);
    EXPECT(plc_iom_start());

    /* Let a few cycles run. */
    for (waited = 0; waited < 600u; waited += 10) {
        ib_iom_stat(&st);
        if (st.exchanges >= 5u) {
            break;
        }
        pal_sleep_ms(10);
    }

    ib_iom_stat(&st);
    EXPECT(st.link_up);
    EXPECT(st.exchanges >= 3u);
    EXPECT(st.timeouts == 0u);
    EXPECT(st.errors == 0u);

    /* The CPU must see the IO module's input bit. */
    in0 = 0;
    plc_iom_get();
    EXPECT(in0 == 1 && in2 == 0);
    EXPECT(memcmp(wide_in, wide_out, sizeof wide_in) == 0);

    /* What the CPU writes must reach the IO module. */
    out0 = 1;
    plc_iom_set();

    for (waited = 0; waited < 200u; waited += 10) {
        ib_slave_get_output(slave_out, sizeof(slave_out));
        if (slave_out[0] == 1 && memcmp(slave_out + 24, wide_out, sizeof wide_out) == 0) {
            break;
        }
        pal_sleep_ms(10);
    }
    ib_slave_get_output(slave_out, sizeof(slave_out));

    /* And back the other way. */
    EXPECT(slave_out[0] == 1);
    EXPECT(memcmp(slave_out + 24, wide_out, sizeof wide_out) == 0);
    out0 = 0;
    out2 = 1;
    plc_iom_set();
    slave_in[0] = 0x04u;
    ib_slave_set_input(slave_in, sizeof(slave_in));
    for (waited = 0; waited < 200u; waited += 10) {
        in0 = 1;
        plc_iom_get();
        ib_slave_get_output(slave_out, sizeof slave_out);
        if (in0 == 0 && in2 == 1 && slave_out[0] == 4) {
            break;
        }
        pal_sleep_ms(10);
    }
    in0 = 1;
    plc_iom_get();
    EXPECT(in0 == 0 && in2 == 1);
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(slave_out[0] == 4);

    plc_iom_stop();
    ib_iom_stat(&st);
    uint32_t stopped = st.exchanges;
    EXPECT(!st.link_up);
    pal_sleep_ms(90);
    ib_iom_stat(&st);
    EXPECT(st.exchanges == stopped);
    EXPECT(!plc_iom_get() && in2 == 1);
    out0 = 1;
    out2 = 0;
    EXPECT(!plc_iom_set());
    plc_iom_start();
    pal_sleep_ms(60);
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(slave_out[0] == 4);
    EXPECT(plc_iom_set());
    pal_sleep_ms(70);
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(slave_out[0] == 1);
    plc_iom_stop();
}

/* Stop the loopback peer after a successful handshake. The real master
 * must drain its outstanding segmented request, including the retry. */
static void wait_refresh(void)
{
    ib_iom_stat_t before, after;
    ib_iom_stat(&before);
    uint64_t start = pal_time_ms();
    do {
        pal_sleep_ms(2);
        ib_iom_stat(&after);
    } while (after.exchanges < before.exchanges + 2 && pal_time_ms() - start < 1000);
    EXPECT(after.link_up && after.exchanges >= before.exchanges + 2);
    EXPECT(before.errors == after.errors && before.timeouts == after.timeouts);
}

static void check_remap(void)
{
    /* Full 128 bytes, sent as sixteen adjacent LWORDs in each direction. */
    uint8_t in[128] = {0}, out[128];
    plc_loc_dsc_t all[32];
    uint32_t index[16];
    for (unsigned i = 0; i < 128; ++i) {
        slave_in[i] = (uint8_t)(255 - i);
        out[i] = (uint8_t)(i + 1);
    }
    for (unsigned i = 0; i < 16; ++i) {
        index[i] = i;
        all[2*i] = (plc_loc_dsc_t){in + 8*i, PLC_LT_I, PLC_LSZ_L, 1, index+i, IB_IOM_PROTO};
        all[2*i+1] = (plc_loc_dsc_t){out + 8*i, PLC_LT_Q, PLC_LSZ_L, 1, index+i, IB_IOM_PROTO};
    }
    ib_slave_set_input(slave_in, sizeof slave_in);
    EXPECT(map_locations(all, 32) && plc_iom_start());
    EXPECT(plc_iom_set());
    wait_refresh();
    EXPECT(plc_iom_get() && !memcmp(in, slave_in, sizeof in));
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(!memcmp(out, slave_out, sizeof out));
    plc_iom_stop();

    /* Read-only exchanges, including a fresh capability probe, preserve Q. */
    const uint32_t bit[] = {127, 7};
    plc_loc_dsc_t high[] = {
        { &in0,  PLC_LT_I, PLC_LSZ_X, 2, bit, IB_IOM_PROTO },
        { &out0, PLC_LT_Q, PLC_LSZ_X, 2, bit, IB_IOM_PROTO }
    };
    EXPECT(map_locations(high, 1) && plc_iom_start());
    slave_in[127] = 0;
    ib_slave_set_input(slave_in, sizeof slave_in);
    EXPECT(plc_iom_set());
    wait_refresh();
    EXPECT(plc_iom_get() && !in0);
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(!memcmp(out, slave_out, sizeof out));
    plc_iom_stop();

    /* Q-only table, including a zero-valued first publication. */
    EXPECT(map_locations(high + 1, 1) && plc_iom_start());
    wait_refresh();
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(!memcmp(out, slave_out, sizeof out));
    out0 = 0;
    EXPECT(plc_iom_set());
    wait_refresh();
    memset(out, 0, sizeof out);
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(!memcmp(out, slave_out, sizeof out));
    out0 = 1;
    EXPECT(plc_iom_set());
    wait_refresh();
    out[127] = 0x80;
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(!memcmp(out, slave_out, sizeof out));
    plc_iom_stop();

    /* Opposite address orders, more than eight runs and disjoint holes. */
    const uint32_t sparse[] = {127, 103, 90, 72, 59, 45, 33, 20, 18, 9, 0};
    memset(out, 0, sizeof out);
    for (unsigned i = 0; i < 11; ++i) {
        unsigned j = sparse[i];
        in[j] = 0;
        out[j] = (uint8_t)(42 + i);
        all[2*i] = (plc_loc_dsc_t){in+j, PLC_LT_I, PLC_LSZ_B, 1, sparse+i, IB_IOM_PROTO};
        all[2*i+1] = (plc_loc_dsc_t){out+j, PLC_LT_Q, PLC_LSZ_B, 1, sparse+i, IB_IOM_PROTO};
    }
    EXPECT(map_locations(all, 22) && plc_iom_start());
    EXPECT(plc_iom_set());
    wait_refresh();
    EXPECT(plc_iom_get());
    for (unsigned i = 0; i < 11; ++i)
        EXPECT(in[sparse[i]] == slave_in[sparse[i]]);
    ib_slave_get_output(slave_out, sizeof slave_out);
    EXPECT(!memcmp(out, slave_out, sizeof out));
    plc_iom_stop();
    EXPECT(map_locations(loc, sizeof loc / sizeof loc[0]));
}

static void check_drain(void)
{
    ib_iom_stat_t before, after;
    EXPECT(ib_slave_stop() == IB_OK);
    uint64_t start = pal_time_ms();
    do {
        pal_sleep_ms(2);
        ib_iom_stat(&before);
    } while (!before.in_flight && pal_time_ms() - start < 1000);
    EXPECT(before.in_flight);
    start = pal_time_ms();
    plc_iom_stop();
    /* Allow host scheduling jitter. The exact limits use the virtual clock. */
    EXPECT(pal_time_ms() - start < IB_IOM_TIMEOUT_MS + 250);
    ib_iom_stat(&after);
    EXPECT(!after.in_flight && !after.link_up);
    EXPECT(after.timeouts == before.timeouts + 1);
    pal_sleep_ms(IB_IOM_CYCLE_MS * 2);
    ib_iom_stat(&before);
    EXPECT(!before.in_flight && before.exchanges == after.exchanges &&
           before.timeouts == after.timeouts && before.errors == after.errors);
}

int main(void)
{

    /* The IO module comes up first and takes the first bus endpoint. */
    ib_can_if_t *peer = ib_can_loopback_if();
    if (!peer || ib_slave_init(peer, IB_TEST_NODE_IO) != IB_OK)
        return 1;
    ib_slave_set_cmd_handler(slave_on_cmd, NULL);
    plc_iom_init();
    EXPECT(can_requests == 1);
    EXPECT(ib_slave_start() == IB_OK);

    test_image_exchange();
    check_remap();

    EXPECT(ib_iom_shutdown());
    EXPECT(ib_iom_shutdown());
    ib_iom_init();
    EXPECT(plc_iom_start());
    EXPECT(plc_iom_get());
    check_drain();
    EXPECT(ib_iom_shutdown());
    EXPECT(ib_slave_shutdown() == IB_OK);
    EXPECT(can_requests == 2);
    EXPECT(peer->ctx != NULL);
    peer->close(peer);

    if (failures != 0) {
        printf("%u check(s) failed\n", failures);
        return 1;
    }
    printf("all PLCIB integration tests passed\n");
    return 0;
}
