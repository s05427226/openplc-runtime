#!/usr/bin/env bash
# ===========================================================================
#  Single step debug launcher for the PLC runtime (linux / macOS).
#
#      tools/gdb/plc-rte.sh [extra gdb arguments...]
#
#  Inside gdb, the commands you will use most:
#      next / step      step over / step into
#      continue         run to the next breakpoint
#      Ctrl-C           interrupt a running program
#      bt               backtrace        info locals / info args
#      print X          evaluate an expression
#      info threads     all threads      thread N   switch thread
#      finish           run until the current function returns
# ===========================================================================

set -eu

GDB=${GDB:-gdb}
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"

command -v "$GDB" >/dev/null || { echo "gdb not found"; exit 1; }

cd "$ROOT"

if [ ! -x build/out/plc-rte ]; then
    echo "build/out/plc-rte not found, configure and build first:"
    echo "  cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DPLC_PLATFORM=linux"
    echo "  cmake --build build"
    exit 1
fi

# The breakpoint script carries everything gdb needs, including the settings,
# so .gdbinit auto-loading is not required (gdb declines it unless the
# directory is in auto-load safe-path).
# The breakpoint script no longer ends with "run" (so the same file can be
# used by the VS Code F5 config). Launch it here with an explicit "run".
exec "$GDB" -q \
    -x tools/gdb/plc-rte-breakpoints.gdb \
    "$@" \
    build/out/plc-rte \
    -ex run
