#############################################################################
# modules/diag - diagnostics: status flags, LED indication, cycle time
#
# Implements the contract declared in include/plc/plc_diag.h.
#############################################################################

PLC_ADD_MODULE(diag
    SOURCES src/plc_diag.c
    DEPS    plc_pal plc_core)
