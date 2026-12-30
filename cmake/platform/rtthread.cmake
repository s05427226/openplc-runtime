# RT-Thread specific CMake settings, included when PLC_PLATFORM=rtthread.
#
# RT-Thread is normally built with SCons (see platform/rtthread/SConscript),
# but the very same sources can also be built with CMake by pointing this
# file at an RT-Thread tree:
#
#   cmake -S . -B build-rt \
#         -DPLC_PLATFORM=rtthread -DPLC_BSP=sim \
#         -DRTTHREAD_ROOT=/path/to/rt-thread \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-none-eabi.cmake
#   cmake --build build-rt

IF(NOT RTTHREAD_ROOT)
    MESSAGE(FATAL_ERROR
        "PLC_PLATFORM=rtthread requires -DRTTHREAD_ROOT=<rt-thread source tree>.")
ENDIF()

SET(RTTHREAD_BSP_DIR "" CACHE PATH "RT-Thread BSP directory containing rtconfig.h")
SET(PLC_RTE_RTTHREAD_INCLUDE
    ${RTTHREAD_ROOT}/include
    ${RTTHREAD_ROOT}/components/finsh
    ${RTTHREAD_ROOT}/components/drivers/include
    ${RTTHREAD_BSP_DIR})
