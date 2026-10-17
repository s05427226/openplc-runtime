#############################################################################
# modules/io/dio - discrete I/O driver (IOM protocol 0)
#############################################################################

PLC_ADD_MODULE(dio
    SOURCES src/plc_dio.c
    DEPS    plc_pal plc_core)
