#include <stdio.h>

#include <plc/pal/pal.h>

#include <plc_config.h>

#include <plc/plc_abi.h>
#include <plc_app_default.h>
#include <plc_backup.h>
#include <plc/plc_dbg.h>
#include <plc/plc_diag.h>
#include <plc/plc_hw.h>
#include <plc/plc_iom.h>
#include <plc_rtc.h>
#include <plc/plc_network.h>
#include <plc_file.h>

unsigned char plc_state = PLC_STATE_STOPED;
/* plc_curr_app and PLC_APP live in plc_app_default.c, see the note there. */

extern bool plc_app_is_valid(void);
extern void plc_app_cstratup(void);

const char plc_start_msg[] = "This is PLCEdge! Everything is OK!";
const char plc_app_err_msg[] = "PLC app is not valid!!!";
const char plc_hw_err_msg[] = "PLC hardware is damaged!!!";

#ifndef PLC_RESET_HOOK
#define PLC_RESET_HOOK() do{}while(0)
#endif

/*
 * load_pb() is supposed to load the optional protobuf device configuration
 * (network/serial settings, see config.proto / config.pb.c). That feature is
 * not wired up in this runtime, so provide a weak no-op: a real implementation
 * linked into the firmware will automatically override it.
 */
#if defined(__GNUC__)
__attribute__((weak))
#endif
void load_pb(void)
{
    return;
}

int main()
{
    PLC_DISABLE_INTERRUPTS();
    setbuf(stdout, NULL);

    plc_app_default_init();
    plc_jmpr_init();
    plc_boot_init();
    plc_iom_init();
    plc_rtc_init();

    if (plc_iom_test_hw())
    {
        // H/W is OK, continue init...
        plc_backup_init();
        if (plc_rst_jmpr_get())
        {
            //do reset
//            PLC_RESET_HOOK();
            plc_backup_reset();
        }

        if (0 == plc_rtc_clken_and_check())
        {
            //rtc is not OK, must reset it!
        }

        plc_app_abi_t *tmp = (plc_app_abi_t *) get_entry();
        if(tmp)
        {
            PLC_APP = tmp;
            if (plc_app_is_valid())
            {
                //App code is OK, do cstartup
                plc_app_cstratup();
                //Check plc io locations
                if (plc_iom_check_and_sort())
                {
                    //Everything is OK may use app code
                    plc_curr_app = (plc_app_abi_t *)PLC_APP;
                    PLC_LOG_DBG(LOG_DEBUG, (char *)plc_start_msg, sizeof(plc_start_msg));
                }
                else
                {
                    set_plc_diag_flag(PLC_DIAG_ERR_LOCATION, 1);//Message is allready posted!
                }
            }
            else
            {
                set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
                PLC_LOG_ERROR(plc_app_err_msg);
            }
        }
        else
        {
            set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
            PLC_LOG_ERROR(plc_app_err_msg);
        }
    }
    else
    {
        set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, 1);
        PLC_LOG_ERROR(plc_hw_err_msg);
    }

    dbg_init();
    led_init(NULL);

    if (plc_dbg_jmpr_get())
    {
        set_dbg_mode(true);
        //Wait for debug connection, app won't be started!
        plc_state = PLC_STATE_STOPED;
        set_network("eth0", MAKE_IP(192, 168, 1, 88), MAKE_IP(255, 255, 255, 0), MAKE_IP(192, 168, 1, 1));
    }
    else
    {
        //load pb config file
        load_pb();

        //May start the app immediately
        plc_app_start();
    }

    bool prev_dbg_mode = is_in_dbg_mode();

    while (1)
    {
        set_dbg_mode(plc_dbg_jmpr_get());

        /* Cache the debug mode once per scan instead of re-reading it three
         * times; a mechanical jumper only changes between scans anyway. */
        bool dbg_mode = is_in_dbg_mode();
        if (prev_dbg_mode != dbg_mode)
        {
            prev_dbg_mode = dbg_mode;
            if (dbg_mode)
                plc_app_stop();
            else
                plc_app_start();
            continue;
        }

        if (PLC_STATE_STARTED == plc_state)
        {
            //Heart bit
            plc_iom_poll();
            //App run

            if (!plc_iom_get())
                set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, 1);
            plc_curr_app->run();
            if (!plc_iom_set())
                set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, 1);
        }

        pal_sleep_ms(3);
    }
}
