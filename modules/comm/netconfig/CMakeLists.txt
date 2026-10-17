#############################################################################
# modules/comm/netconfig - network interface configuration
#############################################################################

PLC_ADD_MODULE(netconfig
    SOURCES src/plc_network.c
    DEPS    plc_pal plc_core)
