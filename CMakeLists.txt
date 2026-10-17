#############################################################################
# PLCEdge PLC Runtime Environment (plc-rte)
#
# Layered, cross platform build:
#
#   app (this file)   -> the final executable
#   core/             -> runtime kernel (main loop, I/O manager, app loader)
#   modules/          -> functional modules (io, comm, diag, debug, storage)
#   bsp/              -> board support package
#   platform/         -> Platform Abstraction Layer (win32/posix/rt-thread/bare)
#   proto/ 3rdparty/  -> wire formats and third party code
#
# Native (debuggable) build, e.g. with MinGW GCC on Windows:
#   cmake -S . -B build -G "MinGW Makefiles" \
#         -DCMAKE_BUILD_TYPE=Debug \
#         -DCMAKE_C_COMPILER=D:/Qt6/Tools/mingw810_32/bin/gcc.exe
#   cmake --build build
#
# Release build:
#   cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-release
#
# Cross build for the ARM Linux target:
#   cmake -S . -B build-arm \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-linux-gnueabi.cmake
#   cmake --build build-arm
#
# RT-Thread target (native SCons build of the very same sources):
#   copy plc-rte into the RT-Thread tree and enable PKG_USING_PLC_RTE,
#   see platform/rtthread/SConscript - or build with CMake:
#   cmake -S . -B build-rt -DPLC_PLATFORM=rtthread -DRTTHREAD_ROOT=<rt-thread>
#   cmake --build build-rt
#############################################################################

CMAKE_MINIMUM_REQUIRED(VERSION 3.10 FATAL_ERROR)

PROJECT(plc-rte
        VERSION 4.0.0
        DESCRIPTION "PLCEdge PLC runtime environment"
        LANGUAGES C)

#----------------------------------------------------------------------------
# Options
#----------------------------------------------------------------------------
OPTION(PLC_RTE_WERROR          "Treat compiler warnings as errors" OFF)
OPTION(PLC_RTE_STATIC_RUNTIME  "Statically link the MinGW runtime (libgcc/winpthread)" ON)
OPTION(PLC_RTE_TESTS           "Build the host side unit tests" OFF)
OPTION(PLC_RTE_ENABLE_AIO      "Build the analog input manager module" OFF)

#----------------------------------------------------------------------------
# Platform / board selection and global settings
#----------------------------------------------------------------------------
INCLUDE(${PROJECT_SOURCE_DIR}/cmake/PlcRtePlatform.cmake)
INCLUDE(${PROJECT_SOURCE_DIR}/cmake/PlcRteModule.cmake)

# Global include paths, inherited by every subdirectory.
INCLUDE_DIRECTORIES(
    ${PROJECT_SOURCE_DIR}/include        # cross layer contracts (plc_abi.h, ...)
    ${PROJECT_SOURCE_DIR}/bsp/include    # board contract (hw_dio.h)
    ${PROJECT_SOURCE_DIR}/lib/C          # IEC 61131-3 types (matiec output)
    ${PROJECT_SOURCE_DIR}/3rdparty/nanopb
    ${PLC_RTE_GEN_INCLUDE_DIR})

# Keep the qmake provided macro for source compatibility
ADD_DEFINITIONS(-DRTE_LIBRARY_BASENAME="lib")

#----------------------------------------------------------------------------
# Generated headers
#----------------------------------------------------------------------------
CONFIGURE_FILE(
    ${PROJECT_SOURCE_DIR}/include/plc/plc_version.h.in
    ${PLC_RTE_GEN_INCLUDE_DIR}/plc/plc_version.h)

IF(PLC_BSP STREQUAL "sim")
    SET(PLC_BOARD_CONFIG_HEADER "plc_board_config.h")
    CONFIGURE_FILE(
        ${PROJECT_SOURCE_DIR}/config/sim/plc_board_config.h
        ${PLC_RTE_GEN_INCLUDE_DIR}/plc_board_config.h COPYONLY)
ELSE()
    SET(PLC_BOARD_CONFIG_HEADER "plc_board_config.h")
    CONFIGURE_FILE(
        ${PROJECT_SOURCE_DIR}/config/${PLC_BSP}/plc_board_config.h
        ${PLC_RTE_GEN_INCLUDE_DIR}/plc_board_config.h COPYONLY)
ENDIF()

CONFIGURE_FILE(
    ${PROJECT_SOURCE_DIR}/config/templates/plc_config.h.in
    ${PLC_RTE_GEN_INCLUDE_DIR}/plc_config.h)

#----------------------------------------------------------------------------
# Layers (order matters: dependencies are declared before their users)
#----------------------------------------------------------------------------
ADD_SUBDIRECTORY(platform)   # plc_pal
ADD_SUBDIRECTORY(proto)      # plc_proto
ADD_SUBDIRECTORY(core)       # plc_core + main()
ADD_SUBDIRECTORY(modules)    # plc_mod_*
ADD_SUBDIRECTORY(bsp)        # plc_bsp
ADD_SUBDIRECTORY(apps)       # standalone programs (module firmwares)

#----------------------------------------------------------------------------
# Final target
#----------------------------------------------------------------------------
# Now that every layer has been added, validate the dependency graph.
PLC_RTE_VERIFY_LAYERS()

GET_PROPERTY(PLC_RTE_APP_SOURCES_ GLOBAL PROPERTY PLC_RTE_APP_SOURCES)
GET_PROPERTY(PLC_RTE_ALL_LIBS_  GLOBAL PROPERTY PLC_RTE_ALL_LIBS)

IF(NOT PLC_RTE_APP_SOURCES_)
    MESSAGE(FATAL_ERROR "No application sources registered (main() is missing).")
ENDIF()

ADD_EXECUTABLE(${PROJECT_NAME} ${PLC_RTE_APP_SOURCES_})
TARGET_INCLUDE_DIRECTORIES(${PROJECT_NAME} PRIVATE ${PLC_RTE_GEN_INCLUDE_DIR})
TARGET_LINK_LIBRARIES(${PROJECT_NAME} PRIVATE ${PLC_RTE_ALL_LIBS_})

# Same warnings and debug settings as the libraries: main() lives here, and
# single stepping it needs -g3 -O0 just as much as any module does.
PLC_RTE_APPLY_DEFAULT_FLAGS(${PROJECT_NAME})

IF(WIN32)
    # Console subsystem: printf/log output is visible and the program can be
    # launched directly under gdb / IDE debuggers.
    IF(MINGW)
        SET_TARGET_PROPERTIES(${PROJECT_NAME} PROPERTIES LINK_FLAGS "-mconsole")
        IF(PLC_RTE_STATIC_RUNTIME)
            SET_TARGET_PROPERTIES(${PROJECT_NAME} PROPERTIES
                LINK_FLAGS "-mconsole -static -static-libgcc")
        ENDIF()
    ENDIF()
ENDIF()

# Put the binary in build/out just like the previous build tree layout
SET_TARGET_PROPERTIES(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/out")

#----------------------------------------------------------------------------
# Tests (host only)
#----------------------------------------------------------------------------
IF(PLC_RTE_TESTS)
    ENABLE_TESTING()
    ADD_SUBDIRECTORY(tests)
ENDIF()

#----------------------------------------------------------------------------
# Summary
#----------------------------------------------------------------------------
MESSAGE(STATUS "----------------------------------------------------------")
MESSAGE(STATUS " ${PROJECT_NAME} ${PROJECT_VERSION}")
MESSAGE(STATUS " Platform    : ${PLC_PLATFORM}")
MESSAGE(STATUS " Board       : ${PLC_BSP}")
MESSAGE(STATUS " Build type  : ${CMAKE_BUILD_TYPE}")
MESSAGE(STATUS " Compiler    : ${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}")
MESSAGE(STATUS "              ${CMAKE_C_COMPILER}")
MESSAGE(STATUS " Modules     : ${PLC_RTE_ALL_LIBS_}")
MESSAGE(STATUS " Output      : ${PROJECT_BINARY_DIR}/out")
MESSAGE(STATUS "----------------------------------------------------------")
