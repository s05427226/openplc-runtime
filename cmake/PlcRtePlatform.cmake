#############################################################################
# PLCEdge PLC Runtime Environment (plc-rte)
#
# Platform / BSP selection and global build settings.
#
# PLC_PLATFORM : win32 | linux | posix | rtthread | baremetal   (auto detected)
# PLC_BSP      : sim   | nuc-243 | <custom board>       (auto detected)
#
# Native (debuggable) build with MinGW GCC on Windows:
#   cmake -S . -B build -G "MinGW Makefiles" \
#         -DCMAKE_BUILD_TYPE=Debug \
#         -DCMAKE_C_COMPILER=D:/Qt6/Tools/mingw810_32/bin/gcc.exe
#   cmake --build build
#
# Cross build for the ARM Linux target:
#   cmake -S . -B build-arm \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-linux-gnueabi.cmake
#   cmake --build build-arm
#############################################################################

#----------------------------------------------------------------------------
# Platform selection
#----------------------------------------------------------------------------
SET(PLC_RTE_PLATFORMS win32 linux posix rtthread baremetal)
SET(PLC_RTE_BSPS       sim nuc-243)

IF(NOT PLC_PLATFORM)
    IF(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        SET(PLC_PLATFORM "win32")
    ELSEIF(CMAKE_SYSTEM_NAME STREQUAL "RT-Thread")
        SET(PLC_PLATFORM "rtthread")
    ELSEIF(CMAKE_SYSTEM_NAME STREQUAL "Generic")
        SET(PLC_PLATFORM "baremetal")
    ELSEIF(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        SET(PLC_PLATFORM "posix")
    ELSE()
        SET(PLC_PLATFORM "linux")
    ENDIF()
ENDIF()

IF(NOT PLC_PLATFORM IN_LIST PLC_RTE_PLATFORMS)
    MESSAGE(FATAL_ERROR
        "Unsupported PLC_PLATFORM '${PLC_PLATFORM}'.\n"
        "Supported: ${PLC_RTE_PLATFORMS}")
ENDIF()

#----------------------------------------------------------------------------
# Board (BSP) selection
#----------------------------------------------------------------------------
IF(NOT PLC_BSP)
    IF(PLC_PLATFORM STREQUAL "win32" OR PLC_PLATFORM STREQUAL "rtthread" OR
       PLC_PLATFORM STREQUAL "posix")
        SET(PLC_BSP "sim")
    ELSE()
        SET(PLC_BSP "nuc-243")
    ENDIF()
ENDIF()

IF(NOT PLC_BSP IN_LIST PLC_RTE_BSPS)
    MESSAGE(FATAL_ERROR
        "Unsupported PLC_BSP '${PLC_BSP}'.\n"
        "Supported: ${PLC_RTE_BSPS}")
ENDIF()

MESSAGE(STATUS "PLC platform   : ${PLC_PLATFORM}")
MESSAGE(STATUS "PLC board (BSP): ${PLC_BSP}")

# Platform specific build settings (include paths, external roots, ...)
IF(PLC_PLATFORM STREQUAL "rtthread")
    INCLUDE(${PROJECT_SOURCE_DIR}/cmake/platform/rtthread.cmake)
ENDIF()

# Canonical platform macros. These are the ONLY platform symbols the rest of
# the source tree is allowed to test.
ADD_DEFINITIONS(-DPLC_PLATFORM_${PLC_PLATFORM}=1)

#----------------------------------------------------------------------------
# Global build settings
#----------------------------------------------------------------------------
SET(CMAKE_C_STANDARD 99)
SET(CMAKE_C_STANDARD_REQUIRED ON)
SET(CMAKE_C_EXTENSIONS OFF)

# Always emit compile_commands.json (clangd / IDE integration)
SET(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to Debug when using a single-config generator (MinGW Makefiles, ...)
IF(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    SET(CMAKE_BUILD_TYPE "Debug" CACHE STRING
        "Build type: Debug Release RelWithDebInfo MinSizeRel" FORCE)
ENDIF()

# The ancient toolchain shipped in release/mingw (GCC 4.6) cannot build this
# codebase reliably and ships without a debugger. Fail early with a clear
# message instead of producing obscure errors.
IF(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND CMAKE_C_COMPILER_VERSION VERSION_LESS "5.0")
    MESSAGE(FATAL_ERROR
        "GCC >= 5.0 with GDB is required for the debuggable build "
        "(found ${CMAKE_C_COMPILER_VERSION} at ${CMAKE_C_COMPILER}).\n"
        "Point CMake at a modern MinGW, e.g.:\n"
        "  -DCMAKE_C_COMPILER=D:/Qt6/Tools/mingw810_32/bin/gcc.exe")
ENDIF()

# Generated configuration header (config/ -> build dir)
SET(PLC_RTE_GEN_INCLUDE_DIR ${CMAKE_BINARY_DIR}/gen/include)

# Convenience function used by every module: default warning set + C99.
FUNCTION(PLC_RTE_APPLY_DEFAULT_FLAGS target)
    IF(MSVC)
        TARGET_COMPILE_OPTIONS(${target} PRIVATE /W3)
    ELSE()
        TARGET_COMPILE_OPTIONS(${target} PRIVATE
            -Wall -Wextra -Wno-unused-parameter
            $<$<CONFIG:Debug>:-g3>
            $<$<CONFIG:Debug>:-O0>
            $<$<CONFIG:Release>:-O2>
        )
    ENDIF()
ENDFUNCTION()
