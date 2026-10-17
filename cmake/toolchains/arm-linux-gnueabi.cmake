# CMake toolchain file for the legacy ARM Linux (Cortex-M/Cortex-A Linux)
# PLCEdge target. The compilers must be available in PATH.
#
# Usage:
#   cmake -S . -B build-arm \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-linux-gnueabi.cmake \
#         -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-arm

SET(CMAKE_SYSTEM_NAME Linux)
SET(CMAKE_SYSTEM_PROCESSOR arm)

SET(CROSS_PREFIX "arm-none-linux-gnueabi-")

SET(CMAKE_C_COMPILER   ${CROSS_PREFIX}gcc)
SET(CMAKE_CXX_COMPILER ${CROSS_PREFIX}g++)
SET(CMAKE_ASM_COMPILER ${CROSS_PREFIX}gcc)

SET(CMAKE_OBJCOPY ${CROSS_PREFIX}objcopy CACHE FILEPATH "")
SET(CMAKE_OBJDUMP ${CROSS_PREFIX}objdump CACHE FILEPATH "")
SET(CMAKE_SIZE    ${CROSS_PREFIX}size    CACHE FILEPATH "")

# Search programs in the host environment, libs/headers only in the target one
SET(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
SET(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
SET(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
SET(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
