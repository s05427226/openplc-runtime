# CMake toolchain file for the bare-metal (RT-Thread / no-OS) Cortex-M build.
#
# Usage:
#   cmake -S . -B build-m4 \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-none-eabi.cmake \
#         -DPLC_PLATFORM=baremetal -DPLC_BSP=nuc-243
#   cmake --build build-m4
#
# The cross toolchain must be available in PATH (or edit CROSS_PREFIX below).

SET(CROSS_PREFIX "arm-none-eabi-")

SET(CMAKE_SYSTEM_NAME Generic)
SET(CMAKE_SYSTEM_PROCESSOR arm)

SET(CMAKE_C_COMPILER   ${CROSS_PREFIX}gcc)
SET(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Newlib nano / no hosted C library: only the syscalls we implement exist.
ADD_DEFINITIONS(-DPLC_BAREMETAL=1)
