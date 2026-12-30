"""Native-host regression. Pass the userapp CMake options, including -DIEC2C_EXE."""

import ctypes
import os
from pathlib import Path
import subprocess
import sys
import tempfile


SOURCE = Path(__file__).resolve().parents[1] / "tools" / "userapp"
PROGRAM = """PROGRAM Counter
VAR
  n : DINT := 0;
END_VAR
n := n + {step};
END_PROGRAM
CONFIGURATION Demo
RESOURCE {resource} ON PLC
TASK MainTask(INTERVAL := T#10ms, PRIORITY := 0);
PROGRAM P1 WITH MainTask : Counter;
END_RESOURCE
END_CONFIGURATION
"""


def execute(library, resource, step):
    app = ctypes.CDLL(library)
    value = ctypes.c_int32.in_dll(app, resource.upper() + "__P1")
    app.config_init__()
    values = [value.value]
    for tick in range(3):
        app.config_run__(ctypes.c_ulong(tick))
        values.append(value.value)
    if values != [step * i for i in range(4)]:
        raise RuntimeError(f"expected increment {step}, observed {values}")
    print(resource, values, flush=True)


def check(root):
    st = root / "counter.st"
    build = root / "build"
    command = ["cmake", "--build", str(build), "-j", "4"]

    def write(step, resource="Rtest"):
        st.write_text(PROGRAM.format(step=step, resource=resource), encoding="ascii")

    def verify(step, resource="Rtest"):
        subprocess.run(command, check=True)
        # Load in a fresh process so the loader cannot reuse an older image.
        subprocess.run([sys.executable, __file__, "--execute",
                        str(build / "userapp.dll"), resource, str(step)], check=True)

    write(1)
    subprocess.run(["cmake", "-S", str(SOURCE), "-B", str(build),
                    f"-DST_FILE={st}", *sys.argv[1:]], check=True)
    verify(1)
    # Model a Make implementation that cannot see the new input as newer.
    # The configuration check still sees that the ST has changed.
    obj = build / "Rtest.c.obj"
    later = obj.stat().st_mtime + 2
    os.utime(obj, (later, later))
    write(100)
    verify(100)
    write("INVALID +")
    for _ in range(2):
        failed = subprocess.run(command, capture_output=True)
        if not failed.returncode or b"iec2c failed" not in failed.stdout + failed.stderr:
            raise RuntimeError("expected a translation error on every invalid build")
    print("Invalid ST rejected twice", flush=True)
    write(7, "Rnew")
    verify(7, "Rnew")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--execute"]:
        execute(sys.argv[2], sys.argv[3], int(sys.argv[4]))
    else:
        with tempfile.TemporaryDirectory(prefix="userapp-") as directory:
            check(Path(directory))
