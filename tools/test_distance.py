# Builds tests/render_distance_test.cpp (render_distance.h: the max render distance) for the PC and runs it.
# Usage: python -I tools/test_distance.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_distance: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "render_distance_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/render_distance_test.cpp"),
           "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_distance: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
