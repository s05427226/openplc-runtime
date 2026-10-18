#############################################################################
# modules/debug - Beremiz debug / download protocol server
#
# Runs in its own thread (see PLC_ADD_MODULE) and speaks the protocol
# declared in include/plc/plc_dbg.h. Device configuration is decoded with
# nanopb from proto/config.pb.h.
#############################################################################

PLC_ADD_MODULE(debug
    SOURCES src/plc_dbg.c src/plc_break.c
    DEPS    plc_pal plc_core plc_mod_net plc_mod_storage plc_proto)

