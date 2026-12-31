# Debug protocol regression and benchmark

The runtime starts the Beremiz debug/download server from `core/src/plc_main.c`.
The default port is TCP 6666, overridable with `PLC_DBG_PORT`. An accepted
connection uses TCP_NODELAY and runs `dbg_session` on the debug thread. The
internal I/O bus has a separate path. These tests skip runtime startup and
use an empty I/O registry and a synthetic application.

## Reproduce on a native POSIX host

```sh
cmake -S . -B build-perf -DPLC_BSP=sim -DPLC_RTE_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-perf -j4
ctest --test-dir build-perf --output-on-failure
build-perf/tests/test_debug
cmake --build build-perf --target bench_debug -j4
build-perf/tests/bench_debug
```

The offline `debug` test supplies a memory stream and a controlled protocol
clock. It checks exact bytes, fragmented and combined commands, short I/O,
the inline and 65535-byte boundaries, failed transfers, timeout recovery,
snapshot lifetime, scanner access and EOF. Its call counts assume all
available bytes fit in a single receive up to the requested size.
They measure transport calls, not packets on the wire.

The optional benchmark binds only to 127.0.0.1 on an ephemeral port. It
uses real TCP, the protocol state machine, runtime lock and a concurrent
`plc_runtime_cycle` loop with the default 3 ms period. It verifies every
GET_V response against a fixed tick and payload. SET_V waits for the initial
ACK, sends 128 alternating subscriptions and four-byte forces, and waits for
a following IDLE ACK to include all registrations in the measurement.
The separate slow-reader test requests 4 KiB socket buffers, pauses for
60 ms after ACK and checks scan progress and the entire 128 KiB response.

## Local comparison against c243329

Use the same benchmark sources and build flags on both versions. Build
`bench_debug` with the original `modules/debug/src/plc_dbg.c` first and
save that executable as `build-perf/baseline`. Rebuild after applying the
protocol change. Only the fixed version should pass the reduced call counts.

```sh
for binary in baseline tests/bench_debug tests/bench_debug baseline baseline tests/bench_debug
do
    build-perf/"$binary" || exit 1
done
```

macOS arm64, AppleClang 16 Release. Each invocation runs three rounds with
100 warmups per workload before each measured round. The table reports
the median of nine round results per version. Latencies in microseconds
include client validation. Throughput in completed exchanges per second
includes pacing delays. The paced workload targets one request every 2 ms.

| Workload | Samples/round | p50 before → after | p99 before → after | Exchanges/s before → after |
|---|---:|---:|---:|---:|
| GET_V 64 B paced | 300 | 124 → 120 | 523 → 331 | 409 → 411 |
| GET_V 64 B | 3000 | 22 → 21 | 74 → 69 | 36998 → 38798 |
| GET_V 4 KiB | 3000 | 22 → 18 | 38 → 32 | 43636 → 53442 |
| GET_V 128 KiB | 1000 | 60 → 56 | 82 → 77 | 16381 → 17672 |
| SET_V 128 variables | 1000 | 173 → 71 | 224 → 96 | 5666 → 13934 |

With complete input, SET_V needed 322 → 3 receives including the command.
GET_V needed 4 → 2 sends for 64 B and 4 KiB and 6 → 4 for 128 KiB including
the ACK. The SET_V buffer costs 1 KiB per server. The lock still releases
between fields and around sends. GET_V retains one snapshot copy under
the lock and reuses existing scratch space for payloads up to 504 bytes.

Measured windows recorded 3373 → 2975 scans, 21 → 1 skipped slots and
zero execution overruns in both versions. Durations differ with throughput.
Slow reads allowed 21–22 scans per pause in both versions with zero skips.
Scheduling noise affects tails and skipped slots. For example, 128 KiB p99
ranged from 73–850 µs before and 73–118 µs after in the paired runs. An
earlier unpaired run also showed a 653 µs p99 after the change. Use the
counts for deterministic regression checks. These results do not predict
field timing with real I/O, application callbacks, network delays or an IDE.
