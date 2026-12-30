#include "io_fixture.h"
#include <plc_dio.h>

static void check_partitions(void)
{
    static const uint32_t input = 5, output = 3;
    IEC_BOOL i = 0, q = 1, m = 1;
    const plc_loc_dsc_t points[] = {
        { &q, PLC_LT_Q, PLC_LSZ_X, 1, &output, 0 },
        { &m, PLC_LT_M, PLC_LSZ_X, 0, NULL, 99 },
        { &i, PLC_LT_I, PLC_LSZ_X, 1, &input, 0 }
    };
    /* Start with I alone and follow full tables with shorter ones. */
    const unsigned masks[] = {4, 7, 0, 7, 4, 6, 3, 1, 5, 2, 0};
    for (unsigned k = 0; k < sizeof masks / sizeof masks[0]; ++k) {
        plc_loc_dsc_t loc[3];
        unsigned mask = masks[k], n = 0;
        for (unsigned p = 0; p < 3; ++p)
            if (mask & (1u << p))
                loc[n++] = points[p];
        reset_gpio();
        EXPECT(map_locations(loc, n));
        EXPECT(plc_iom.m_begin == !!(mask & 4));
        EXPECT(plc_iom.m_end == !!(mask & 4) + !!(mask & 2));
        /* Do not dereference stale table bounds in a failing implementation. */
        if (plc_iom.m_end > n || plc_iom.m_begin > n)
            continue;
        i = 0;
        plc_iom_get();
        EXPECT(reads == !!(mask & 4) && writes == 0);
        if (mask & 4)
            EXPECT(input_pin == 5 && i == 1);
        plc_iom_set();
        EXPECT(writes == !!(mask & 1) && reads == !!(mask & 4));
        if (mask & 1)
            EXPECT(output_pin == 3);
        EXPECT(m == 1 && q == 1);
    }
}

static void check_images(void)
{
    uint32_t address[] = {2, 3};
    uint8_t source[16], result[16];
    for (unsigned k = 0; k < sizeof source; ++k)
        source[k] = 0x31 + k;
    for (unsigned size = PLC_LSZ_B, width = 1; size <= PLC_LSZ_L; ++size, width *= 2) {
        plc_loc_dsc_t points[] = {
            { source + width, PLC_LT_Q, size, 1, address + 1, 0 },
            { result, PLC_LT_I, size, 1, address, 0 },
            { source, PLC_LT_Q, size, 1, address, 0 },
            { result + width, PLC_LT_I, size, 1, address + 1, 0 }
        };
        memset(result, 0, sizeof result);
        memset(g_u8_output_data, 0xa5, PLC_OUTPUT_MEMORY_SIZE);
        memcpy(g_u8_input_data + 2 * width, source, 2 * width);
        EXPECT(map_locations(points, 4));
        plc_iom_get();
        plc_iom_set();
        EXPECT(memcmp(result, source, 2 * width) == 0);
        EXPECT(memcmp(g_u8_output_data + 2 * width, source, 2 * width) == 0);
        EXPECT(g_u8_output_data[2 * width - 1] == 0xa5);
        EXPECT(g_u8_output_data[4 * width] == 0xa5);
    }
}

static void check_validation(void)
{
    uint64_t value = 0;
    uint32_t address[] = {0, 8};
    plc_loc_dsc_t loc = { &value, PLC_LT_Q, PLC_LSZ_X, 1, address, 0 };
    address[0] = PLC_DO_NUM;
    EXPECT(!map_locations(&loc, 1));
    loc.v_type = PLC_LT_I;
    address[0] = PLC_DI_NUM;
    EXPECT(!map_locations(&loc, 1));
    loc.a_size = 2;
    address[0] = 0;
    EXPECT(!map_locations(&loc, 1));
    loc.a_size = 1;
    loc.v_size = PLC_LSZ_L;
    address[0] = PLC_INPUT_MEMORY_SIZE / 8 - 1;
    EXPECT(map_locations(&loc, 1));
    address[0]++;
    EXPECT(!map_locations(&loc, 1));
    address[0] = UINT32_MAX;
    EXPECT(!map_locations(&loc, 1));
    address[0] = 0;
    loc.v_size = PLC_LSZ_L + 1;
    EXPECT(!map_locations(&loc, 1));
    loc.v_size = PLC_LSZ_B;
    loc.a_size = 0;
    EXPECT(!map_locations(&loc, 1));
    loc.a_size = 1;
    loc.a_data = NULL;
    EXPECT(!map_locations(&loc, 1));
    loc.a_data = address;
    loc.proto = IB_IOM_PROTO;
    EXPECT(!map_locations(&loc, 1));
}

static void check_faults(void)
{
    uint32_t addr = 0;
    IEC_BOOL input = 0, output = 1;
    plc_loc_dsc_t loc[] = {
        { &input, PLC_LT_I, PLC_LSZ_X, 1, &addr, 0 },
        { &output, PLC_LT_Q, PLC_LSZ_X, 1, &addr, 0 }
    };
    reset_gpio();
    EXPECT(map_locations(loc, 2));
    read_value = write_result = -1;
    g_u8_output_data[0] = 0;
    EXPECT(!plc_iom_get());
    EXPECT(!plc_iom_set());
    EXPECT(input == 0 && app.w_tab[0] != 0);
    EXPECT(g_u8_output_data[0] == 0 && app.w_tab[1] != 0);
    reset_gpio();
    EXPECT(plc_iom_get() && input == 1);
    EXPECT(plc_iom_set() && g_u8_output_data[0] == 1);
    read_value = -1;
    write_result = -1;
    output = 0;
    EXPECT(!plc_iom_get() && input == 1);
    EXPECT(!plc_iom_set() && g_u8_output_data[0] == 1);
    read_value = 0;
    EXPECT(plc_iom_get() && input == 0);
}

int main(void)
{
    init_result = -1;
    plc_iom_init();
    EXPECT(!plc_iom_test_hw());
    init_result = 0;
    plc_iom_init();
    EXPECT(plc_iom_test_hw());
    check_partitions();
    check_images();
    check_validation();
    check_faults();
    ib_iom_stat_t stats;
    ib_iom_stat(&stats);
    EXPECT(!stats.enabled && !stats.in_flight && !stats.exchanges);
    EXPECT(can_requests == 0);
    return failures ? 1 : 0;
}
