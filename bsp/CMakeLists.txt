#############################################################################
# bsp/ - Board Support Package
#
#   bsp/common    board independent services (jumpers, bootloader entry)
#   bsp/<board>   board specific implementation (GPIO backend)
#
# The board is selected with -DPLC_BSP=<name> (see cmake/PlcRtePlatform.cmake).
# bsp/nuc-243 targets Linux sysfs GPIO, bsp/sim is the PC simulation.
#############################################################################

SET(PLC_BSP_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/plc_hw.c)

FILE(GLOB_RECURSE PLC_BSP_BOARD_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/${PLC_BSP}/*.c)

IF(NOT PLC_BSP_BOARD_SOURCES)
    MESSAGE(FATAL_ERROR
        "No sources found for PLC_BSP='${PLC_BSP}' in bsp/${PLC_BSP}.")
ENDIF()

PLC_ADD_LIBRARY(plc_bsp
    SOURCES ${PLC_BSP_SOURCES} ${PLC_BSP_BOARD_SOURCES}
    DEPS    plc_pal plc_core)
