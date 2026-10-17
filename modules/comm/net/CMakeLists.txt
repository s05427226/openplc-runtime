#############################################################################
# modules/comm/net - socket helper layer
#
# Thin, platform neutral wrapper around the PAL socket services (UDP/TCP
# creation, options, multicast, ICMP ping).
#############################################################################

PLC_ADD_MODULE(net
    SOURCES src/net.c
    DEPS    plc_pal plc_core)
