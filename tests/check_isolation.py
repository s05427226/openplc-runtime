"""Compare two built CMake trees and inspect offline tests without running them."""

import argparse
from collections import Counter
import json
import re
from pathlib import Path
import subprocess


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def production(build, enabled):
    cache = (build / "CMakeCache.txt").read_text().splitlines()
    require("PLC_RTE_TESTS:BOOL=" + enabled in cache,
            f"{build} must have PLC_RTE_TESTS={enabled}")
    for name in ("plc_config.h", "plc_board_config.h", "plc/plc_version.h"):
        require((build / "gen/include" / name).is_file(), f"Missing {name} in {build}")

    # Use CMake's spelling of the build path, including /tmp symlinks.
    build = Path(next(line.split("=", 1)[1] for line in cache
                      if line.startswith("CMAKE_CACHEFILE_DIR:INTERNAL=")))
    commands = Counter()
    for item in json.loads((build / "compile_commands.json").read_text()):
        root = Path(item["directory"])
        source = Path(item["file"])
        command = item["command"].replace(str(build), "<build>")
        # Make places objects relative to the target subdirectory. Ninja
        # uses paths relative to the build root, including the tests prefix.
        if (build / "tests" in (root, *root.parents) or
                "tests/CMakeFiles/" in command.replace("\\", "/")):
            continue
        require("IB_IOM_ENABLED=1" not in command,
                f"Unexpected IB enable flag on production {source.name}")
        commands[source.name, command] += 1
    for name in ("plc_main.c", "ib_iom.c", "ib_slave.c"):
        require(any(key[0] == name for key in commands), f"Missing production {name}")
    return commands


def check_tests(build, nm, pdbutil):
    listing = subprocess.check_output(["ctest", "--show-only=json-v1"], cwd=build)
    tests = json.loads(listing)["tests"]
    loopback = {"ib", "ib_iom", "io", "ib_cycle", "runtime"}
    if any(case["name"] == "incident" for case in tests):
        loopback.add("incident")
    forbidden = {"ib_can_socketcan_if", "ib_can_rtthread_if", "gpio_export",
                 "pal_sock_open", "pal_rtc_init"}
    names = set()
    for case in tests:
        name = case["name"]
        names.add(name)
        exe = Path(case["command"][0])
        require(exe.is_file() and exe.stem == "test_" + name,
                f"Unexpected CTest command for {name}")
        if pdbutil:
            output = subprocess.check_output(
                [pdbutil, "dump", "-publics", str(exe.with_suffix(".pdb"))], text=True)
            symbols = {s.lstrip("_") for s in re.findall(r"S_PUB32 .*?`([^`]+)`", output)}
        else:
            output = subprocess.check_output([nm, "-g", str(exe)], text=True)
            symbols = {line.split()[-1].lstrip("_") for line in output.splitlines()
                       if line.strip()}
        require("main" in symbols, f"Could not inspect {exe}, use unstripped binaries")
        require(not forbidden & symbols, f"{name} includes {sorted(forbidden & symbols)}")
        if name in loopback:
            require("ib_can_loopback_if" in symbols, f"No loopback backend in {name}")
    require(loopback | {"filters", "ib_deadline", "scan", "slave", "rt", "static_loader"} <= names,
            "Missing offline regression tests")
    return len(tests)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("off", type=Path)
    parser.add_argument("on", type=Path)
    parser.add_argument("--nm", default="nm", help="nm compatible with the target format")
    parser.add_argument("--pdbutil", help="use llvm-pdbutil on companion Windows PDBs")
    args = parser.parse_args()
    off = production(args.off.resolve(), "OFF")
    on = production(args.on.resolve(), "ON")
    changed = sorted({name for name, cmd in off.keys() | on.keys()
                      if off[name, cmd] != on[name, cmd]})
    require(not changed, f"Production compile commands differ for {changed}")
    count = check_tests(args.on.resolve(), args.nm, args.pdbutil)
    print(f"{sum(on.values())} unchanged production commands, {count} isolated tests")


if __name__ == "__main__":
    main()
