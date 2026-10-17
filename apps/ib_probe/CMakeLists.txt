#############################################################################
# apps/ib_probe - internal bus diagnostic tool (master side)
#
# Talks to one module, asks for its input image, pushes an output image and
# prints what came back. Doubles as the acceptance test for the bus on a
# virtual CAN interface, see tests/linux/ib_vcan_test.sh.
#############################################################################

ADD_EXECUTABLE(ib_probe main.c)
TARGET_LINK_LIBRARIES(ib_probe PRIVATE plc_mod_ib)

SET_TARGET_PROPERTIES(ib_probe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/out")
