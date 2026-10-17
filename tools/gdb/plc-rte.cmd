@echo off
rem ===========================================================================
rem  Single step debug launcher for the PLC runtime.
rem
rem      tools\gdb\plc-rte.cmd [extra gdb arguments...]
rem
rem  What it does for you
rem    - points gdb at the MinGW toolchain in the project
rem    - runs from the project root so the sources resolve
rem    - loads the breakpoint set in tools\gdb\plc-rte-breakpoints.gdb
rem
rem  Inside gdb, the commands you will use most:
rem      next / step      step over / step into
rem      continue         run to the next breakpoint
rem      Ctrl-C           interrupt a running program
rem      bt               backtrace        info locals / info args
rem      print X          evaluate an expression
rem      info threads     all threads      thread N   switch thread
rem      finish           run until the current function returns
rem ===========================================================================

setlocal enabledelayedexpansion

set "GDB=%QT_MINGW%\bin\gdb.exe"
if "%QT_MINGW%"=="" set "GDB=D:\Qt6\Tools\mingw810_32\bin\gdb.exe"

if not exist "%GDB%" (
    echo [plc-rte] gdb not found at %GDB%
    echo [plc-rte] set QT_MINGW to your MinGW prefix and retry
    exit /b 1
)

rem Project root, two levels up from tools\gdb
set "ROOT=%~dp0..\.."
pushd "%ROOT%"

if not exist "build\out\plc-rte.exe" (
    echo [plc-rte] build\out\plc-rte.exe not found, configure and build first:
    echo     cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug ^
    -DCMAKE_C_COMPILER=D:/Qt6/Tools/mingw810_32/bin/gcc.exe
    echo     cmake --build build
    popd
    exit /b 1
)

rem The breakpoint script carries everything gdb needs, including the
rem settings. There is no .gdbinit: gdb declines to auto-load one unless the
rem directory is in auto-load safe-path, and a warning on every start is
rem worse than no file.
rem The breakpoint script no longer ends with "run" (so the same file can be
rem used by the VS Code F5 config). Launch it here with an explicit "run".
"%GDB%" -q -x tools/gdb/plc-rte-breakpoints.gdb build/out/plc-rte.exe -ex run %*

popd
endlocal
