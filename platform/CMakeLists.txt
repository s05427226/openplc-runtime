#############################################################################
# platform/ - Platform Abstraction Layer
#
# Builds the "plc_pal" static library. The concrete backend is selected by
# PLC_PLATFORM (see cmake/PlcRtePlatform.cmake):
#
#   win32      -> platform/win32
#   linux     -> platform/linux + platform/posix
#   posix     -> platform/posix (simulation)
#   rtthread   -> platform/rtthread
#   baremetal  -> platform/baremetal
#
# Everything else in the project links against plc_pal only.
#############################################################################

SET(PLC_PAL_PLATFORM_DIR
    ${CMAKE_CURRENT_SOURCE_DIR}/${PLC_PLATFORM})

IF(NOT EXISTS ${PLC_PAL_PLATFORM_DIR})
    MESSAGE(FATAL_ERROR
        "No PAL backend for PLC_PLATFORM='${PLC_PLATFORM}' "
        "(expected ${PLC_PAL_PLATFORM_DIR}).")
ENDIF()

FILE(GLOB_RECURSE PLC_PAL_SOURCES ${PLC_PAL_PLATFORM_DIR}/*.c)

IF(PLC_PLATFORM STREQUAL "linux")
    FILE(GLOB PLC_POSIX_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/posix/*.c)
    LIST(APPEND PLC_PAL_SOURCES ${PLC_POSIX_SOURCES})
ENDIF()

IF(PLC_PLATFORM STREQUAL "rtthread" OR PLC_PLATFORM STREQUAL "baremetal")
    LIST(APPEND PLC_PAL_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/static/pal_dl_static.c)
    SET(PLC_STATIC_APP_SOURCE "" CACHE FILEPATH "Board application registry source")
    IF(PLC_STATIC_APP_SOURCE)
        LIST(APPEND PLC_PAL_SOURCES ${PLC_STATIC_APP_SOURCE})
        SET_SOURCE_FILES_PROPERTIES(static/pal_dl_static.c PROPERTIES
            COMPILE_DEFINITIONS PLC_STATIC_APPS=1)
    ENDIF()
ENDIF()

PLC_ADD_LIBRARY(plc_pal
    SOURCES  ${PLC_PAL_SOURCES}
    INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/include)

IF(PLC_PLATFORM STREQUAL "win32")
    # ws2_32 : winsock (modules/comm/net)
    # winmm  : timeBeginPeriod / timeGetDevCaps, the runtime polls with
    #          millisecond granularity and the default 15.6 ms Windows timer
    #          resolution would make every Sleep(1) take 15 ms
    TARGET_LINK_LIBRARIES(plc_pal PUBLIC ws2_32 winmm)
ELSEIF(PLC_PLATFORM STREQUAL "linux")
    TARGET_COMPILE_DEFINITIONS(plc_pal PUBLIC _DEFAULT_SOURCE _POSIX_C_SOURCE=200809L)
    TARGET_LINK_LIBRARIES(plc_pal PUBLIC pthread dl rt)
ELSEIF(PLC_PLATFORM STREQUAL "posix")
    FIND_PACKAGE(Threads REQUIRED)
    TARGET_LINK_LIBRARIES(plc_pal PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
    IF(APPLE)
        TARGET_COMPILE_DEFINITIONS(plc_pal PUBLIC _DARWIN_C_SOURCE)
    ELSE()
        TARGET_COMPILE_DEFINITIONS(plc_pal PUBLIC _DEFAULT_SOURCE _POSIX_C_SOURCE=200809L)
    ENDIF()
ELSEIF(PLC_PLATFORM STREQUAL "baremetal")
    TARGET_INCLUDE_DIRECTORIES(plc_pal PUBLIC ${PLC_RTE_LIBOPENCM3_DIR}/include)
    TARGET_LINK_LIBRARIES(plc_pal PUBLIC opencm3_stm32f2)
ELSEIF(PLC_PLATFORM STREQUAL "rtthread")
    TARGET_INCLUDE_DIRECTORIES(plc_pal PRIVATE ${PLC_RTE_RTTHREAD_INCLUDE})
ENDIF()
