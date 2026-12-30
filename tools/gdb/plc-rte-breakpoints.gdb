# Breakpoint set for single stepping the PLC runtime.
#
# Usage:
#   CLI with the launcher (it appends "-ex run" for you):
#       tools/gdb/plc-rte.cmd
#       tools/gdb/plc-rte.sh
#   CLI without the launcher:
#       gdb build/out/plc-rte.exe -x tools/gdb/plc-rte-breakpoints.gdb -ex run
#   VS Code (F5): loaded automatically by .vscode/launch.json via autorun.
#
# The settings are inlined (no external source) so this file works from any
# working directory - the IDE launches gdb from build/out, the launcher from
# the project root.
#
# Every breakpoint below was verified to resolve in the win32 build. The
# ib_can_tp_* (ISO-TP/CAN) functions do not resolve because they are not
# linked into the runtime build; they are commented out below, which is
# expected.
#
# Threading note: the runtime runs three threads by the time it is
# interesting - the debug server, the LED blinker and your thread. On a linux
# build you can freeze the others while stepping with "set scheduler-locking
# step"; the MinGW native Windows target in gdb 8.1 does not implement that
# command, so it is not set here. In practice "next" stays on your thread
# anyway, because the other two are blocked in recv() and sleep().

# ------------------------------------------------------------------ settings
set step-mode off
set disassembly-flavor intel
set confirm off
set pagination off
set history size 10000
set print pretty on

# ------------------------------------------------------------------ lifecycle
# Entry point of the runtime.
break main

# The application is loaded and started here; everything interesting happens
# after these return.
break plc_app_default_init
break plc_app_start

# ------------------------------------------------------------------ IO manager
# Sorts the location table and hands each protocol its locations.
break plc_iom_init
break plc_iom_check_and_sort
break plc_iom_get
break plc_iom_set
break plc_iom_poll

# ------------------------------------------------------------------ drivers
# Local discrete I/O (modules/io/dio).
break plc_dio_init
break plc_dio_get
break plc_dio_set

# Remote I/O over the internal bus. Only compiled in when a board sets
# IB_IOM_ENABLED, but the symbols are always present.
break ib_iom_init
break ib_iom_exchange
break ib_iom_test_hw

# ------------------------------------------------------------------ internal bus
# One breakpoint per layer, so a bus problem can be localised in a single run:
#   ib_bus_*    reliable send / receive, ACK, retries
#   ib_pkt_*    framing and CRC
break ib_bus_post
break ib_bus_send
break ib_bus_request
break ib_bus_poll
break ib_bus_reply
break ib_pkt_encode
break ib_pkt_decode

# ISO-TP over CAN (ib_can_tp_*) is not linked into this runtime build, so
# these breakpoints do not resolve and GDB warns on startup. Uncomment when
# the CAN transport is enabled in the build:
#   break ib_can_tp_send
#   break ib_can_tp_recv
#   break ib_can_tp_wait_fc
#   break ib_can_tp_send_fc

# ------------------------------------------------------------------ app loading
# The loader for the downloaded PLC application.
break get_entry
break plc_app_activate
break get_so_file

# ------------------------------------------------------------------ module side
# These live in apps/slave_io and are only linked into that firmware, so they
# resolve when debugging a module, not the runtime:
#   break ib_slave_init
#   break ib_slave_start
#   break ib_slave_handler
#   break ib_slave_heartbeat

# (No "run" here on purpose: the launcher and VS Code issue run themselves.)
