QT -= core

QMAKE_CFLAGS += -std=c99
# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

HEADERS += \
    dbnc_flt.h \
    lib/C/accessor.h \
    lib/C/iec_std_FB.h \
    lib/C/iec_std_FB_no_ENENO.h \
    lib/C/iec_std_functions.h \
    lib/C/iec_std_lib.h \
    lib/C/iec_types.h \
    lib/C/iec_types_all.h \
    net.h \
    noise_flt.h \
    plc_abi.h \
    plc_app_default.h \
    plc_backup.h \
    plc_config.h \
    plc_dbg.h \
    plc_diag.h \
    plc_glue_dbg.h \
    plc_hw.h \
    plc_iom.h \
    plc_rtc.h \
    plc_tick.h \
    plc_wait_tmr.h

SOURCES += \
    dbnc_flt.c \
    net.c \
    noise_flt.c \
    plc_app_default.c \
    plc_backup.c \
    plc_dbg.c \
    plc_diag.c \
    plc_glue_dbg.c \
    plc_glue_rte.c \
    plc_hw.c \
    plc_iom.c \
    plc_iom_reg.c \
    plc_main.c \
    plc_rtc.c \
    plc_serial.c \
    plc_tick.c \
    plc_wait_tmr.c

INCLUDEPATH += lib/C

LIBS += D:\Qt\Qt5.14.2\Tools\mingw730_32\i686-w64-mingw32\lib\libws2_32.a
LIBS += -LE:\auto\pyqt5-beremiz\plc-rte -lexample
