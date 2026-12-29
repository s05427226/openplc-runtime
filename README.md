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

## License

The library sources are distributed under the GNU Lesser General Public
License v3 — see [lib/COPYING.LESSER](lib/COPYING.LESSER). Third-party
components under `3rdparty/` (such as nanopb) keep their own licenses;
please consult their source headers before redistribution.
