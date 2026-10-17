#############################################################################
# apps/slave_io - IO module firmware template
#
# A complete minimal firmware for an IO module on the internal bus. See the
# header comment in main.c for what to replace.
#
#   ./slave_io --node 2 --device can0 --bitrate 250000
#############################################################################

ADD_EXECUTABLE(slave_io main.c)
TARGET_LINK_LIBRARIES(slave_io PRIVATE plc_mod_ib)

SET_TARGET_PROPERTIES(slave_io PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/out")
