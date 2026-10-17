#############################################################################
# modules/io/aio - analog input manager (SPI ADC)
#
# Not built by default: enable with -DPLC_RTE_ENABLE_AIO=ON.
# NOTE: this module still contains platform specific code (#ifdef _WIN32)
#       and is scheduled for porting to the PAL, like modules/comm/net was.
#############################################################################

OPTION(PLC_RTE_ENABLE_AIO "Build the analog input manager module" OFF)

IF(PLC_RTE_ENABLE_AIO)
    PLC_ADD_MODULE(aio
        SOURCES src/ainmgr.c
        DEPS    plc_pal plc_core)
ELSE()
    MESSAGE(STATUS "Skipping module 'aio' (PLC_RTE_ENABLE_AIO=OFF)")
ENDIF()
