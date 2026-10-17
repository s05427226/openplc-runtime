#############################################################################
# modules/ib - PLC Internal Bus
#
# The protocol between the CPU module and the IO / communication modules.
# Today the physical layer is CAN, the layers above ib_transport.h are
# transport neutral so a socket link can be added as a new backend.
#
#   ib_codec.c    packet framing, CRC16
#   ib_bus.c      reliable send / receive, ACK, retries, dispatch
#   ib_msg.c      payload layouts of the application messages
#   ib_can_tp.c   ISO-TP segmentation on top of CAN
#   ib_iom.c      remote I/O driver for the PLC IO manager (CPU side)
#   ib_slave.c    bus task template for an IO / comm module (slave side)
#############################################################################

PLC_ADD_MODULE(ib
    SOURCES src/ib_codec.c
            src/ib_bus.c
            src/ib_can_tp.c
            src/ib_can_backend.c
            src/ib_can_loopback.c
            src/ib_msg.c
            src/ib_iom.c
            src/ib_slave.c
    DEPS    plc_pal plc_core)

# The remote I/O driver is inert unless a board enables it. The integration
# test turns it on so the CPU side and the slave side can talk to each other.
IF(PLC_RTE_TESTS)
    TARGET_COMPILE_DEFINITIONS(plc_mod_ib PUBLIC IB_IOM_ENABLED=1)
ENDIF()
