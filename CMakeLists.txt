#############################################################################
# PLCEdge PLC Runtime Environment (plc-rte)
#
# Native (debuggable) build, e.g. with MinGW GCC on Windows:
#   cmake -S . -B build -G "MinGW Makefiles" \
#         -DCMAKE_BUILD_TYPE=Debug \
#         -DCMAKE_C_COMPILER=D:/Qt6/Tools/mingw810_32/bin/gcc.exe
#   cmake --build build
#
# Release build:
#   cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
#
# Cross build for the ARM Linux target:
#   cmake -S . -B build-arm -DCMAKE_TOOLCHAIN_FILE=cmake/arm-linux-gnueabi.cmake
#   cmake --build build-arm
#############################################################################

CMAKE_MINIMUM_REQUIRED(VERSION 3.10 FATAL_ERROR)

PROJECT(plc-rte
        VERSION 4.0.0
        DESCRIPTION "PLCEdge PLC runtime environment"
        LANGUAGES C)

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

OPTION(PLC_RTE_WERROR "Treat compiler warnings as errors" OFF)
OPTION(PLC_RTE_STATIC_RUNTIME "Statically link MinGW runtime (libgcc/winpthread)" ON)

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

#----------------------------------------------------------------------------
# Runtime sources
#
# NOTE: plc_serial.c / plc_tick.c referenced by the old qmake project have
# been removed from the source tree and nothing references them anymore.
# ainmgr.c is a standalone, currently unused module and is not built.
#----------------------------------------------------------------------------
SET(PLC_RTE_SOURCES
    entry.c
    net.c
    dbnc_flt.c
    noise_flt.c
    plc_main.c
    plc_app_default.c
    plc_backup.c
    plc_dbg.c
    plc_diag.c
    plc_file.c
    plc_hw.c
    hw_dio.c
    plc_iom.c
    plc_iom_reg.c
    plc_network.c
    plc_rtc.c
    plc_wait_tmr.c
    # nanopb based config decoding, used by plc_dbg.c (load_config)
    3rdparty/nanopb/pb_common.c
    3rdparty/nanopb/pb_decode.c
    3rdparty/nanopb/pb_encode.c
    config.pb.c
)

#----------------------------------------------------------------------------
# Target
#----------------------------------------------------------------------------
ADD_EXECUTABLE(${PROJECT_NAME} ${PLC_RTE_SOURCES})

TARGET_INCLUDE_DIRECTORIES(${PROJECT_NAME} PRIVATE
    ${PROJECT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/lib/C
    ${PROJECT_SOURCE_DIR}/3rdparty/nanopb
)

# Keep qmake provided macro for source compatibility
TARGET_COMPILE_DEFINITIONS(${PROJECT_NAME} PRIVATE
    RTE_LIBRARY_BASENAME="lib"
)

IF(WIN32)
    # The platform guards in the sources test the compiler predefined _WIN32
    # macro; nothing extra is required here.
    TARGET_COMPILE_DEFINITIONS(${PROJECT_NAME} PRIVATE
        _WIN32_WINNT=0x0501
        $<$<CONFIG:Debug>:DEBUG>
    )
ELSE()
    TARGET_COMPILE_DEFINITIONS(${PROJECT_NAME} PRIVATE
        _GNU_SOURCE
        $<$<CONFIG:Debug>:DEBUG>
    )
ENDIF()

#----------------------------------------------------------------------------
# Compiler flags
#----------------------------------------------------------------------------
TARGET_COMPILE_OPTIONS(${PROJECT_NAME} PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wextra>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wno-unused-parameter>
    $<$<AND:$<BOOL:${PLC_RTE_WERROR}>,$<C_COMPILER_ID:GNU,Clang>>:-Werror>
    # Rich debug info / no optimization in Debug
    $<$<AND:$<CONFIG:Debug>,$<C_COMPILER_ID:GNU,Clang>>:-g3>
    $<$<AND:$<CONFIG:Debug>,$<C_COMPILER_ID:GNU,Clang>>:-O0>
    $<$<AND:$<CONFIG:Release>,$<C_COMPILER_ID:GNU,Clang>>:-O2>
)

IF(MSVC)
    TARGET_COMPILE_OPTIONS(${PROJECT_NAME} PRIVATE
        /W3
        $<$<CONFIG:Debug>:/Zi>
        $<$<CONFIG:Debug>:/Od>
        $<$<CONFIG:Debug>:/Ob0>
    )
ENDIF()

#----------------------------------------------------------------------------
# Link
#----------------------------------------------------------------------------
IF(WIN32)
    # Console subsystem: printf/log output is visible and the program can be
    # launched directly under gdb / IDE debuggers.
    # ws2_32 : winsock (net.c / plc_dbg.c)
    # pthread: POSIX threads used by the debug server on MinGW-w64 (winpthread)
    TARGET_LINK_LIBRARIES(${PROJECT_NAME} PRIVATE ws2_32)
    IF(MINGW)
        TARGET_LINK_LIBRARIES(${PROJECT_NAME} PRIVATE pthread)
        TARGET_LINK_OPTIONS(${PROJECT_NAME} PRIVATE
            $<$<CONFIG:Debug>:-g3>
            $<$<BOOL:${PLC_RTE_STATIC_RUNTIME}>:-static>
            $<$<BOOL:${PLC_RTE_STATIC_RUNTIME}>:-static-libgcc>
        )
    ENDIF()
ELSE()
    TARGET_LINK_LIBRARIES(${PROJECT_NAME} PRIVATE pthread dl)
ENDIF()

# Put the binary in build/out just like the previous build tree layout
SET_TARGET_PROPERTIES(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/out"
)

#----------------------------------------------------------------------------
# Summary
#----------------------------------------------------------------------------
MESSAGE(STATUS "----------------------------------------------------------")
MESSAGE(STATUS " ${PROJECT_NAME} ${PROJECT_VERSION}")
MESSAGE(STATUS " Build type  : ${CMAKE_BUILD_TYPE}")
MESSAGE(STATUS " Compiler    : ${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}")
MESSAGE(STATUS "              ${CMAKE_C_COMPILER}")
MESSAGE(STATUS " Output      : ${PROJECT_BINARY_DIR}/out")
MESSAGE(STATUS "----------------------------------------------------------")
