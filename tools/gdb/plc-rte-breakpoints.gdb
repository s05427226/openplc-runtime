# Breakpoint set for single stepping the PLC runtime.
#
#   gdb build/out/plc-rte.exe -x tools/gdb/plc-rte-breakpoints.gdb
# or just run the launcher:
#   tools/gdb/plc-rte.cmd
#
# Every breakpoint below has been verified to resolve in the win32 build.
# Comment out what you do not need - 30 breakpoints at once is a shotgun.

# Threading settings first, so "next" stays on the thread you broke on.
source tools/gdb/plc-rte-settings.gdb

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
#   ib_can_tp_* ISO-TP segmentation on top of CAN
break ib_bus_post
break ib_bus_send
break ib_bus_request
break ib_bus_poll
break ib_bus_reply
break ib_pkt_encode
break ib_pkt_decode
break ib_can_tp_send
break ib_can_tp_recv
break ib_can_tp_wait_fc
break ib_can_tp_send_fc

# ------------------------------------------------------------------ app loading
# The loader for the downloaded PLC application.
break get_entry
break removeEntry
break get_so_file

# ------------------------------------------------------------------ module side
# These live in apps/slave_io and are only linked into that firmware, so they
# resolve when debugging a module, not the runtime:
#   break ib_slave_init
#   break ib_slave_start
#   break ib_slave_handler
#   break ib_slave_heartbeat

# ------------------------------------------------------------------ go
run

# Threading note.
#
# The runtime has three threads by the time it gets interesting: the debug
# server, the LED blinker and your thread. On a linux build you can keep the
# other two frozen while stepping with
#
#     set scheduler-locking step
#
# The MinGW native Windows target in gdb 8.1 does not implement it and
# rejects the command, so it is not set here. In practice "next" stays on
# your thread anyway, because the other two are blocked in recv() and sleep()
# and rarely get a chance to run. Use "info threads" and "thread N" when you
# need to look at them.

echo \n--- stopped, you are in control ---\n
