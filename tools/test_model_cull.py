# Builds tests/model_cull_test.cpp (vr/model_cull.h, 0.6.10 body64: the game's culling of his model left off in first
# person, option body_always) for the PC and runs it.
# Usage: python -I tools/test_model_cull.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_model_cull: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "model_cull_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"),
           str(ROOT / "tests/model_cull_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_model_cull: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
