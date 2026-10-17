#############################################################################
# modules/ib - PLC Internal Bus
#
# The protocol between the CPU module and the IO / communication modules.
# Today the physical layer is CAN, the layers above ib_transport.h are
# transport neutral so a socket link can be added as a new backend.
#############################################################################

PLC_ADD_MODULE(ib
    SOURCES src/ib_codec.c
            src/ib_bus.c
            src/ib_can_tp.c
            src/ib_can_loopback.c
            src/ib_msg.c
    DEPS    plc_pal plc_core)
