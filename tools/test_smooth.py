# Builds tests/body_smooth_test.cpp (with src/native/gl/skin_ik.cpp in it, through tests/skin_ik_test.cpp) for the PC (LLVM
# for Windows' clang++) and runs it: his body without jumps at 30 pictures a second, and the log's measure of it.
# Usage: python -I tools/test_smooth.py     Exit 0 when every case holds.
import importlib.util
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_smooth: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests/smooth"
    out.mkdir(parents=True, exist_ok=True)
    spec = importlib.util.spec_from_file_location("test_ik", ROOT / "tools/test_ik.py")
    ik = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ik)
    ik.overlay_hand(out / "overlay_hand.inc")  # (the touch's hand, which skin_ik_test.cpp takes in)
    exe = out / "body_smooth_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           "-I", str(out), str(ROOT / "tests/body_smooth_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_smooth: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
