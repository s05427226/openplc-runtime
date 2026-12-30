# plc-rte — PLCEdge PLC Runtime Environment

A layered, cross-platform PLC runtime environment (version 4.0.0) written in C.
It provides the execution kernel, I/O and communication modules, a platform
abstraction layer, and tooling for loading and debugging IEC 61131-3 PLC
applications produced by Beremiz / MatiEC.

## Repository origin

This project is a mirror of the `plc-rte` repository originally hosted at
`https://gitee.com/jerryywy/plc-rte`, preserving its original commit history.
It is an independent repository and is not affiliated with OpenPLC /
Autonomy-Logic.

## Layout

```
apps/       Standalone programs (module firmwares, e.g. ib_probe, slave_io)
core/       Runtime kernel: main loop, I/O manager, application loader
modules/    Functional modules: io, comm, diag, debug, storage, ib (internal bus)
bsp/        Board support packages (sim, nuc-243, common)
platform/   Platform abstraction layer (win32, posix, linux, rtthread, baremetal)
proto/      Protobuf configuration schema and generated sources (nanopb)
lib/        IEC 61131-3 standard function blocks / functions and COPYING.LESSER
3rdparty/   Third-party code (nanopb) and patches
include/    Public headers (include/plc/*)
cmake/      CMake helpers and toolchain files
tools/      Debugger, GDB helpers, example and user application tools
tests/      Host unit tests and Linux tests
```

## Building

The project uses CMake (minimum 3.10).

Native debug build on Windows (MinGW GCC):

```bash
cmake -S . -B build -G "MinGW Makefiles" \
      -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_C_COMPILER=<path-to-gcc>
cmake --build build
```

Release build:

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
```

Cross build for ARM Linux:

```bash
cmake -S . -B build-arm \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-linux-gnueabi.cmake
cmake --build build-arm
```

The resulting executable is placed in `<build>/out`.

## Scan timing and bus timeouts

The runtime reads the generated `common_ticktime__` period in nanoseconds
on each successful start. It rounds up to whole microseconds and uses 3 ms
when the symbol is missing or zero. The first scan starts a new monotonic
timeline. A late scan runs once, skips missed slots and retains the original
phase. `plc_runtime_stats()` reports the period, scans, overruns and skipped
slots for the current or most recent run. I/O scheduling runs once per
executed scan. Control requests are checked at intervals of at most 3 ms
between scans, subject to OS scheduling.

Rebuild generated applications with the current user shim to receive the
scheduled slot number and elapsed microseconds through `plc_scan_time__`.
IEC timers use elapsed time, including delays within a run. The separate RTC
interface continues to provide wall clock values. Older libraries can still load but
retain their own timer and tick behavior.

`ib_bus_request` and `ib_bus_send` each have one monotonic budget, including
transmission, flow control, unrelated traffic and retries. Each attempt gets
the remaining milliseconds divided by the remaining attempts, rounded up.
Zero budget starts no exchange. Rebuild external transports and initialize
the entire `ib_transport_t` to zero before assigning callbacks. Segmented
transports can implement `send_until` and `recv_until` to honor the same
absolute deadline as the caller.

Stopping waits for the current scan and any in-flight image exchange to
finish. The runtime cannot interrupt application code, driver calls, bus
handlers or transport callbacks. A late callback can delay shutdown, and a
callback that never returns can prevent it. These budgets are not hard
real-time guarantees.

The offline tests use simulated I/O and in-process transports. On a supported
native host, run them in a separate build directory.

```sh
cmake -S . -B build-tests -DPLC_BSP=sim -DPLC_RTE_TESTS=ON
cmake --build build-tests
(cd build-tests && ctest --output-on-failure)
```

## License

The library sources are distributed under the GNU Lesser General Public
License v3 — see [lib/COPYING.LESSER](lib/COPYING.LESSER). Third-party
components under `3rdparty/` (such as nanopb) keep their own licenses;
please consult their source headers before redistribution.
