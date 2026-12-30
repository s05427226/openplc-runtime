#############################################################################
# proto/ - wire formats shared with the PLC IDE
#
#   config.proto  device configuration schema (network / serial settings)
#   config.pb.*   nanopb generated encoder / decoder
#
# nanopb itself lives in 3rdparty/nanopb and is compiled here as well so
# that the generated code and the library always match.
#############################################################################

SET(PLC_PROTO_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/config.pb.c
    ${PROJECT_SOURCE_DIR}/3rdparty/nanopb/pb_common.c
    ${PROJECT_SOURCE_DIR}/3rdparty/nanopb/pb_decode.c
    ${PROJECT_SOURCE_DIR}/3rdparty/nanopb/pb_encode.c)

PLC_ADD_LIBRARY(plc_proto
    SOURCES  ${PLC_PROTO_SOURCES}
    INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}
             ${PROJECT_SOURCE_DIR}/3rdparty/nanopb)

# Mach-O chained fixups require aligned pointers in message descriptors.
IF(APPLE)
    TARGET_COMPILE_DEFINITIONS(plc_proto PUBLIC PB_NO_PACKED_STRUCTS=1)
ENDIF()
