#############################################################################
# core/ - the PLC runtime kernel
#
# Owns everything that is inseparable from the runtime itself:
#   * the main loop and application lifecycle (plc_main.c)
#   * the default application / logging service (plc_app_default.c)
#   * the I/O manager (plc_iom.c) - dispatches to registered drivers
#   * RTC, system tick and retain memory
#   * the PLC application loader (plc_app_loader.c)
#
# core may only depend on the PAL. The two runtime service modules it calls
# into are linked explicitly below.
#############################################################################

SET(PLC_CORE_SOURCES
    src/plc_app_default.c
    src/plc_app_loader.c
    src/plc_runtime.c
    src/plc_iom.c
    src/plc_rtc.c
    src/plc_wait_tmr.c
    src/plc_backup.c)

# main() is compiled directly into the executable, not into the library.
PLC_ADD_APP_SOURCES(${CMAKE_CURRENT_SOURCE_DIR}/src/plc_main.c)

PLC_ADD_LIBRARY(plc_core
    SOURCES ${PLC_CORE_SOURCES}
    DEPS    plc_pal
            # runtime services the kernel calls into
            plc_mod_storage      # project file staging + library name
            plc_mod_netconfig)   # network interface setup
