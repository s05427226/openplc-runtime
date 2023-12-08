/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */

#include <stdio.h>
#include <unistd.h>
#include <iec_types_all.h>

#include <plc_config.h>

#include <plc_abi.h>
#include <plc_app_default.h>
#include <plc_backup.h>
#include <plc_dbg.h>
#include <plc_diag.h>
#include <plc_hw.h>
#include <plc_iom.h>
#include <plc_rtc.h>
#include <plc_tick.h>
#include <plc_wait_tmr.h>

bool plc_dbg_mode = false;
unsigned char plc_state = PLC_STATE_STOPED;
plc_app_abi_t *plc_curr_app = (plc_app_abi_t *)&plc_app_default;
plc_app_abi_t *PLC_APP = (plc_app_abi_t *)0;

extern bool plc_app_is_valid(void);
extern void plc_app_cstratup(void);

const tm default_date =
{
    .tm_sec  = 0,
    .tm_min  = 0,
    .tm_hour = 0,
    .tm_day  = 1,
    .tm_mon  = 3,
    .tm_year = 2016
};

const char plc_start_msg[] = "This is YAPLC! Everything is OK!";
const char plc_app_err_msg[] = "PLC app is not valid!!!";
const char plc_hw_err_msg[] = "PLC hardware is damaged!!!";

#ifndef PLC_RESET_HOOK
#define PLC_RESET_HOOK() do{}while(0)
#endif

extern plc_app_abi_t *__entry();

plc_app_abi_t * __attribute__((weak))__entry(void)
{
    printf("just for compile\n");
    return NULL;
}

int main()
{
    PLC_DISABLE_INTERRUPTS();
    setbuf(stdout, NULL);

    printf("hello world...123\n");

    plc_app_default_init();
    plc_wait_tmr_init();
    plc_jmpr_init();
    plc_boot_init();
    plc_tick_init();
    plc_iom_init();

    if (plc_iom_test_hw())
    {
        // H/W is OK, continue init...
        plc_backup_init();
        if (plc_rst_jmpr_get())
        {
            //do reset
//            PLC_RESET_HOOK();
            plc_rtc_init((tm *)&default_date);
            plc_backup_reset();
        }

        if (0 == plc_rtc_clken_and_check())
        {
            //rtc is not OK, must reset it!
            plc_rtc_init((tm *)&default_date);
        }

        PLC_APP = (plc_app_abi_t *)&plc_app_default;
        {
            plc_app_abi_t *tmp = __entry();
            if(tmp)
                PLC_APP = tmp;
        }
        if (plc_app_is_valid())
        {
            printf("hello plc...\n");
            //App code is OK, do cstartup
            plc_app_cstratup();
            //Check plc io locations
            if (plc_iom_check_and_sort())
            {
                //Everything is OK may use app code
                plc_curr_app = (plc_app_abi_t *)PLC_APP;
                uint32_t a = (uint32_t)plc_curr_app->log_msg_post;
                PLC_LOG_DBG(LOG_DEBUG, (char *)plc_start_msg, sizeof(plc_start_msg));
            }
            else
            {
                plc_diag_status |= PLC_DIAG_ERR_LOCATION; //Message is allready posted!
            }
        }
        else
        {
            plc_diag_status |= PLC_DIAG_ERR_INVALID;
            PLC_LOG_ERROR(plc_app_err_msg);
        }
    }
    else
    {
        plc_diag_status |= PLC_DIAG_ERR_HW_OTHER;
        PLC_LOG_ERROR(plc_hw_err_msg);
    }

    dbg_init();
    //TODO:
//    PLC_ENABLE_INTERRUPTS();
    if (plc_dbg_jmpr_get())
    {
        plc_dbg_mode = true;
        //Wait for debug connection, app won't be started!
        plc_state = PLC_STATE_STOPED;
    }
    else
    {
        //May start the app immediately
        plc_app_start();
    }

    while (1)
    {
        //Heart bit
        plc_tick_poll();
        plc_iom_poll();
        //App run

        if (PLC_STATE_STARTED == plc_state)
        {
            plc_iom_get();
            plc_curr_app->run();
            plc_iom_set();
        }

        usleep(3000);
    }
}
