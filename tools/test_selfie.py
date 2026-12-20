# 0.6.8 (session 44): the selfie and the phone in his hand. Builds tests/selfie_test.cpp (gl/skin_ik.cpp on the PC: the
# phone hand's forearm, his head following the player's) for the PC with LLVM for Windows' clang++ and runs it.
# Usage: python -I tools/test_selfie.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def build_run(name):
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / (name + ".exe")
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests" / (name + ".cpp")), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_selfie: the build of %s failed" % name)
    return subprocess.run([str(exe)]).returncode


def main():
    if not CLANG.is_file():
        sys.exit("test_selfie: no clang++ at %s" % CLANG)
    sys.exit(build_run("selfie_test"))


if __name__ == "__main__":
    main()
