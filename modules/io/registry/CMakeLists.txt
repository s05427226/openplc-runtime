#############################################################################
# modules/io/registry - the IOM driver registry
#
# The single place that knows which I/O drivers exist. Adding a driver means
# adding one PLC_IOM_RECORD() line here (and the matching case in
# mid_from_pid()).
#
#   0 = plc_dio   local discrete I/O
#   1 = ib_iom    remote I/O over the internal bus (PLCIB)
#############################################################################

PLC_ADD_MODULE(io_registry
    SOURCES src/plc_iom_reg.c
    DEPS    plc_pal plc_core plc_mod_dio plc_mod_ib)
