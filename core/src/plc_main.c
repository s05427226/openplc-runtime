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
#include <plc_runtime.h>
#include <plc_incident.h>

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
    setbuf(stdout, NULL);

    plc_app_default_init();
    if (!plc_runtime_init())
        return 1;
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

        if (plc_app_boot())
            PLC_LOG_DBG(LOG_DEBUG, (char *)plc_start_msg, sizeof(plc_start_msg));
        else
            PLC_LOG_ERROR(plc_app_err_msg);
    }
    else
    {
        set_plc_diag_flag(PLC_DIAG_ERR_HW_OTHER, 1);
        PLC_LOG_ERROR(plc_hw_err_msg);
    }

    if (plc_dbg_jmpr_get())
        set_network("eth0", MAKE_IP(192, 168, 1, 88), MAKE_IP(255, 255, 255, 0),
                    MAKE_IP(192, 168, 1, 1));
    else
        load_pb();

    /* Optional storage is initialized before the first cycle, never on START. */
    plc_incident_init();
    /* Sample the jumper and finish any cold start before accepting commands. */
    plc_runtime_cycle();
    dbg_init();
    led_init(NULL);
    while (1)
    {
        uint32_t delay = plc_runtime_cycle();
        if (delay >= 1000)
            pal_sleep_ms(delay / 1000);
        else if (delay)
            pal_sleep_us(delay);
    }
}
