# Debugger settings for single stepping the PLC runtime.
#
# Sourced by plc-rte-breakpoints.gdb, which is loaded by the launcher:
#   tools/gdb/plc-rte.cmd        (Windows)
#   tools/gdb/plc-rte.sh         (linux / macOS)
#
# There is deliberately no .gdbinit in the project root: gdb declines to
# auto-load one unless the directory is in auto-load safe-path, and a warning
# on every start is worse than no file at all.
#
# Only target independent settings belong here. "set scheduler-locking" needs
# a running program, and the MinGW native Windows target does not implement
# it either - see the note at the end of plc-rte-breakpoints.gdb.

# Step by source lines, not machine instructions.
set step-mode off

# Intel flavour disassembly reads better for this audience.
set disassembly-flavor intel

# Confirm nothing destructive, and never block on a pager.
set confirm off
set pagination off

# Larger history.
set history size 10000

# Pretty printing for the IEC types and the protocol structures.
set print pretty on
