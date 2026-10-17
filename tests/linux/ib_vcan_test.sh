#!/usr/bin/env bash
#
# Acceptance test for the internal bus on a virtual CAN interface.
#
# Runs an IO module (apps/slave_io) and a master probe (apps/ib_probe) as two
# separate processes over vcan0, which is exactly how the real hardware is
# wired - two modules, one bus, no shared memory.
#
#   tests/linux/ib_vcan_test.sh
#
# Requires linux with SocketCAN and the vcan module:
#   sudo modprobe vcan

set -u

VCAN=${VCAN:-vcan0}
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${OUT:-$HERE/build/out}"
NODE_IO=${NODE_IO:-2}
NODE_CPU=${NODE_CPU:-1}
LOG="${TMPDIR:-/tmp}/ib_vcan_test"

fail() { echo "FAIL: $*"; exit 1; }

command -v ip >/dev/null || fail "iproute2 (ip) not found"

# ---------------------------------------------------------------- virtual bus
if ! ip link show "$VCAN" >/dev/null 2>&1; then
    echo "creating $VCAN"
    sudo ip link add dev "$VCAN" type vcan || fail "cannot create $VCAN"
fi
sudo ip link set up "$VCAN" || fail "cannot bring $VCAN up"
ip -details link show "$VCAN" | head -1

# ------------------------------------------------------------------- the module
[ -x "$OUT/slave_io" ] || fail "$OUT/slave_io not built (see apps/slave_io)"
[ -x "$OUT/ib_probe" ]  || fail "$OUT/ib_probe not built (see apps/ib_probe)"

"$OUT/slave_io" --node "$NODE_IO" --device "$VCAN" >"$LOG.module" 2>&1 &
MODULE_PID=$!
trap 'kill $MODULE_PID 2>/dev/null' EXIT

# Give the module time to join the bus.
sleep 1
kill -0 "$MODULE_PID" 2>/dev/null || {
    cat "$LOG.module"
    fail "the IO module exited"
}

# --------------------------------------------------------------------- the probe
"$OUT/ib_probe" --device "$VCAN" --node "$NODE_CPU" --peer "$NODE_IO" \
    >"$LOG.probe" 2>&1
PROBE_RC=$?

echo "----- module log -----"; cat "$LOG.module"
echo "----- probe log -----";  cat "$LOG.probe"

[ "$PROBE_RC" -eq 0 ] || fail "the probe reported a failure"

# --------------------------------------------------------------- traffic check
# candump is part of can-utils and is optional, but when it is there it proves
# the frames really went over the wire.
if command -v candump >/dev/null; then
    timeout 3 candump "$VCAN" >"$LOG.candump" 2>/dev/null &
    CANDUMP_PID=$!
    "$OUT/ib_probe" --device "$VCAN" --node "$NODE_CPU" --peer "$NODE_IO" \
        >/dev/null 2>&1
    wait "$CANDUMP_PID" 2>/dev/null
    FRAMES=$(wc -l <"$LOG.candump")
    echo "----- candump ($FRAMES frames) -----"
    head -5 "$LOG.candump"
    [ "$FRAMES" -gt 0 ] || fail "no frames captured on $VCAN"
fi

echo "PASS: the internal bus works over $VCAN"
exit 0
