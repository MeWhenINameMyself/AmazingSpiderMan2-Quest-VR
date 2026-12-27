# 1.0.1 (item 19): builds tests/obj_writes_test.cpp (gl/obj_writes.h: the bytes written into a buffer, for SpaceWarp's
# cars and people) for the PC and runs it. The layer end to end: python -I tools/test_gl_stereo.py pool
# Usage: python -I tools/test_obj_writes.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_obj_writes: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "obj_writes_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS",
           "-I", str(ROOT / "src/native"), str(ROOT / "tests/obj_writes_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("FAIL  test_obj_writes: the build failed")
        sys.exit(1)
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
