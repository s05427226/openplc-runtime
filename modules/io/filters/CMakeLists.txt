#############################################################################
# modules/io/filters - input filters used by the analog / discrete drivers
#
# Pure algorithms, no platform dependency, unit tested on the host.
#############################################################################

PLC_ADD_MODULE(io_filters
    SOURCES src/dbnc_flt.c src/noise_flt.c
    DEPS    plc_pal plc_core)
