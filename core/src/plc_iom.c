#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#include <plc_config.h>
#include <plc/plc_abi.h>
#include <plc_app_default.h>
#include <plc/plc_iom.h>

plc_iom_t plc_iom;

/*Insertion sort*/
static void _plc_loc_sort(uint16_t start, uint16_t end)
{
    int32_t       i, j;
    uint32_t      p_weigth;
    plc_loc_tbl_t p_loc;

    for (i=start; i < end; i++)
    {
        p_weigth = PLC_APP->w_tab[i];
        p_loc    = PLC_APP->l_tab[i];

        for (j = i-1; (j >= start) && (PLC_APP->w_tab[j] > p_weigth); j--)
        {
            PLC_APP->w_tab[j+1] = PLC_APP->w_tab[j];
            PLC_APP->l_tab[j+1] = PLC_APP->l_tab[j];
        }
        PLC_APP->w_tab[++j] = p_weigth;
        PLC_APP->l_tab[ j ] = p_loc;
    }
}
//Sort locations with the same protocol used
static uint32_t _plc_proto_sort(uint16_t l_begin, uint16_t l_end)
{
    int32_t i;
    uint16_t proto;
    uint8_t j;

    proto = PLC_APP->l_tab[l_begin]->proto;

    for (i = l_begin+1; i < l_end; i++)
    {
        if (proto != PLC_APP->l_tab[i]->proto)
        {
            l_end = i;
            break;
        }
    }

    _plc_loc_sort(l_begin, l_end);

    if (PLC_LT_M == PLC_APP->l_tab[l_begin]->v_type)
    {
        /* %M locations hold the number of the location where the drivers look
         * for a protocol id, and only some of those numbers happen to name
         * one: the memory area is served by no driver at all, so this chunk
         * is sorted but never registered with one. */
        return l_end;
    }
    //Register location chunk with the same proto
    j = mid_from_pid(proto);
    plc_iom_registry[j].begin(l_begin);
    plc_iom_registry[j].end(l_end);

    return l_end;
}
//Sort locations of the same type
static void _plc_type_sort(uint16_t l_begin, uint16_t l_end)
{
    while (l_begin < l_end)
    {
        l_begin = _plc_proto_sort(l_begin, l_end);
    }
}

void plc_iom_init(void)
{
    int32_t i;

    plc_iom.l_tab = NULL;
    plc_iom.m_begin = 0;
    plc_iom.m_end   = 0;
    plc_iom.tflg    = false;
    plc_iom.tick    = 0;

    for (i = 0; i < plc_iom_reg_sz; i++)
    {
        plc_iom_registry[i].init();
    }
}

void plc_iom_tick(void)
{
    plc_iom.tflg = true;
    plc_iom.tick++;
}

bool plc_iom_test_hw(void)
{
    uint8_t j;
    for (j = 0; j < plc_iom_reg_sz; j++)
    {
        if (false == plc_iom_registry[j].test_hw())
        {
            return false;
        }
    }
    return true;
}

static char print_buf[128];
static const char print_lt[] = {'I', 'M', 'Q'};
static const char print_sz[] = {'X', 'B', 'W', 'D', 'L'};

void plc_iom_check_print(uint16_t i)
{
    int cnt;
    cnt = sprintf(
              print_buf,
              "Checking: %%%c%c%d",
              print_lt[PLC_APP->l_tab[i]->v_type],
              print_sz[PLC_APP->l_tab[i]->v_size],
              (int)PLC_APP->l_tab[i]->proto
         );
    if (PLC_APP->l_tab[i]->a_size)
    {
        uint16_t j;
        for (j = 0; j < PLC_APP->l_tab[i]->a_size; j++)
        {
            cnt += sprintf(print_buf + cnt, ".%d", (int)PLC_APP->l_tab[i]->a_data[j]);
            //Overflow check
            if (cnt >= 115)
            {
                //Maximum print length is 12bytes
                print_buf[115] = 0;
                cnt = 114;
                break;
            }
        }
    }
    //Must use default app here
    PLC_LOG_DBG(LOG_DEBUG, (char *)print_buf, cnt+1);
}

void plc_iom_errno_print(uint16_t errno)
{
    int cnt;
    cnt = sprintf(print_buf, "Error: %d!", errno);
    PLC_LOG_DBG(LOG_CRITICAL, (char *)print_buf, cnt+1);
}

static const char plc_iom_err_proto[]   = "IO protocol is not supported!";

bool plc_iom_check_and_sort(void)
{
    if (!PLC_APP || (PLC_APP->l_sz && (!PLC_APP->l_tab || !PLC_APP->w_tab)))
        return false;

    uint16_t n = PLC_APP->l_sz;
    for (uint16_t i = 0; i < n; ++i)
    {
        plc_loc_tbl_t loc = PLC_APP->l_tab[i];
        if (!loc || loc->v_type > PLC_LT_Q || loc->v_size > PLC_LSZ_L ||
            (loc->a_size && !loc->a_data))
            return false;

        /* Memory belongs to the application, independent of its protocol. */
        uint8_t driver = 0;
        if (loc->v_type != PLC_LT_M)
        {
            driver = mid_from_pid(loc->proto);
            if (driver >= plc_iom_reg_sz)
            {
                plc_iom_check_print(i);
                PLC_LOG_ERROR(plc_iom_err_proto);
                return false;
            }
            if (!loc->v_buf || !plc_iom_registry[driver].check(i))
                return false;
        }
        PLC_APP->w_tab[i] = ((uint32_t)loc->v_type << 8) | driver;
    }

    _plc_loc_sort(0, n);
    for (uint16_t i = 0; i < n; ++i)
    {
        plc_loc_tbl_t loc = PLC_APP->l_tab[i];
        plc_iom_check_print(i);
        PLC_APP->w_tab[i] = loc->v_type == PLC_LT_M ? 0 :
            plc_iom_registry[mid_from_pid(loc->proto)].weigth(i);
    }

    /* I, M and Q are half-open ranges, including when a range is empty. */
    uint16_t first_m = 0;
    while (first_m < n && PLC_APP->l_tab[first_m]->v_type == PLC_LT_I)
        ++first_m;
    uint16_t first_q = first_m;
    while (first_q < n && PLC_APP->l_tab[first_q]->v_type == PLC_LT_M)
        ++first_q;

    _plc_type_sort(0, first_m);
    _plc_type_sort(first_m, first_q);
    _plc_type_sort(first_q, n);
    for (uint16_t i = 0; i < n; ++i)
        PLC_APP->w_tab[i] = 0;
    plc_iom.m_begin = first_m;
    plc_iom.m_end = first_q;
    plc_iom.l_tab = PLC_APP->l_tab;
    return true;
}

static bool transfer_locations(uint16_t begin, uint16_t end, uint8_t direction)
{
    bool ok = true;
    plc_app_abi_t *app = plc_curr_app;
    if (!app || begin > end || end > app->l_sz || (end && app->l_tab != plc_iom.l_tab))
        return false;

    for (uint16_t i = begin; i < end; ++i)
    {
        plc_loc_tbl_t loc = app->l_tab[i];
        uint8_t driver = mid_from_pid(loc->proto);
        if (loc->v_type != direction || driver >= plc_iom_reg_sz)
            return false;
        uint32_t error = direction == PLC_LT_I ? plc_iom_registry[driver].get(i)
                                               : plc_iom_registry[driver].set(i);
        app->w_tab[i] += error;
        if (error)
            ok = false;
    }
    return ok;
}

bool plc_iom_get(void)
{
    for (uint8_t j = 0; j < plc_iom_reg_sz; ++j)
        if (plc_iom_registry[j].latch)
            plc_iom_registry[j].latch();
    return transfer_locations(0, plc_iom.m_begin, PLC_LT_I);
}

bool plc_iom_set(void)
{
    if (!plc_curr_app || !transfer_locations(plc_iom.m_end, plc_curr_app->l_sz, PLC_LT_Q))
        return false;
    for (uint8_t j = 0; j < plc_iom_reg_sz; ++j)
        if (plc_iom_registry[j].publish && !plc_iom_registry[j].publish())
            return false;
    return true;
}

bool plc_iom_start(void)
{
    uint8_t j;
    for (j = 0; j < plc_iom_reg_sz; j++)
    {
        plc_iom_registry[j].start();
    }
    if (plc_iom_test_hw())
        return true;
    plc_iom_stop();
    return false;
}

void plc_iom_poll(void)
{
    int32_t i, o_end, tick;
    uint8_t j;

    PLC_DISABLE_INTERRUPTS();
    tick = plc_iom.tick;

    if (plc_iom.tflg)
    {
        plc_iom.tflg = false;
        //TODO:
//        PLC_ENABLE_INTERRUPTS();
        /*I/O scheduling is done on tick*/
        o_end = plc_curr_app->l_sz;

        for (i = 0; i < o_end; i++)
        {
            if (PLC_LT_M == plc_curr_app->l_tab[i]->v_type)
            {
                /* No driver schedules the memory area */
                continue;
            }
            j = mid_from_pid(plc_curr_app->l_tab[i]->proto);
            plc_curr_app->w_tab[i] += plc_iom_registry[j].sched(i, tick);
        }
    }
    else
    {
        //TODO:
//        PLC_ENABLE_INTERRUPTS();
    }
    /*I/O polling is done always*/
    for (j = 0; j < plc_iom_reg_sz; j++)
    {
        plc_iom_registry[j].poll(tick);
    }
}

void plc_iom_stop(void)
{
    uint8_t j;
    for (j = 0; j < plc_iom_reg_sz; j++)
    {
        plc_iom_registry[j].stop();
    }
}

const char     plc_iom_err_sz[]    = "Wrong variable size!";
const uint32_t plc_iom_err_sz_sz   = sizeof(plc_iom_err_sz);
