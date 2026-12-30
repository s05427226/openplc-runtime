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

## Platform and worker contracts

Darwin defaults to the POSIX simulation with the sim board and in-process
CAN. Linux retains its SocketCAN backend and board selection. Rebuild PAL
consumers after the mutex alignment and interrupt API changes. Save the
return value of `pal_irq_critical_enter()` in a local `pal_irq_state_t` and
pass it to `pal_irq_critical_exit(saved)` in reverse order. This replaces
the old unconditional interrupt macros and no-argument exit. Critical
sections must stay short. Keep waits, callbacks and scans outside them.
Bare-metal mutexes are for foreground use on one core.

RT-Thread and bare-metal builds resolve linked applications through
`platform/static/pal_dl_static.c`. Set CMake's `PLC_STATIC_APP_SOURCE` to
the board registry source, or define `PLC_STATIC_APPS` when integrating
that source in the board build. Supply the null-terminated
`plc_static_apps` table declared in `<plc/pal/pal_static.h>`. A normal
boot without a stored application ID looks up `userapp`. Each entry
supplies a function returning the application ABI pointer. The period in
nanoseconds and writable scan clock are optional pointers. Leave either
NULL when absent. An empty registry leaves the runtime stopped. Static
builds reject code downloads. The board must link the application itself.

RT-Thread needs heap, mutex and semaphore support. For CMake, provide
`RTTHREAD_ROOT` and the board configuration directory `RTTHREAD_BSP_DIR`.
The STM32F2 reference PAL requires board startup and SysTick support and
has no threads or sockets. It cannot run the background bus or debug server.

A single owner controls the slave lifecycle. `ib_slave_init_device` opens
one backend with the requested device and bitrate. The driver or board
still determines the actual bus rate. `ib_slave_init(NULL, node)` uses
the configured defaults. A non-null argument borrows an already open
interface. Its caller must keep it alive until shutdown and close it
afterwards. Register handlers after init. A thread creation failure
releases the initialization. `ib_slave_stop` now returns a status and
waits for callbacks while retaining the bus for restart. End external
image access and call `ib_slave_shutdown` to also release the bus and
owned interface. Retry a failed join before reuse. Never join from a
worker callback. The hosted slave requests shutdown on SIGINT or SIGTERM.

## Offline regression

The offline tests use simulated I/O and in-process transports. On a supported
native host, run them in a separate build directory.

```sh
cmake -S . -B build-tests -DPLC_BSP=sim -DPLC_RTE_TESTS=ON
cmake --build build-tests
(cd build-tests && ctest --output-on-failure)
```

For an isolation check, configure a second, otherwise identical build
with tests disabled. Use a single-configuration Make or Ninja generator,
unstripped binaries, Python 3 and CTest 3.14 or newer.

```sh
cmake -S . -B build-off -DPLC_BSP=sim -DPLC_RTE_TESTS=OFF
cmake --build build-off
python3 tests/check_isolation.py build-off build-tests
```

The checker compares production compile commands, verifies generated
headers, lists CTest programs and checks their symbols for device
backends. It never executes a target binary. Use `--nm llvm-nm` for
cross builds or `--pdbutil llvm-pdbutil` for Windows builds with PDBs.
Run CTest only in a native test build. The RT-Thread tests use deterministic
stubs and do not establish board timing or scheduler behavior.

## License

The library sources are distributed under the GNU Lesser General Public
License v3 — see [lib/COPYING.LESSER](lib/COPYING.LESSER). Third-party
components under `3rdparty/` (such as nanopb) keep their own licenses;
please consult their source headers before redistribution.
