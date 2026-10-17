#############################################################################
# modules/storage - project / application file staging
#
# Implements the contract declared in modules/storage/include/plc_file.h.
#############################################################################

PLC_ADD_MODULE(storage
    SOURCES src/plc_file.c
    DEPS    plc_pal plc_core)
