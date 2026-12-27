# 1.0.1 (item 78): the officers' pistol: how it behaves and what a shot meets (tests/pistol_test.cpp). Its picture: test_props.py.
# Usage: python -I tools/test_pistol.py
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
out = ROOT / "build/tests/pistol"
out.mkdir(parents=True, exist_ok=True)
exe = out / "pistol_test.exe"
r = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O2", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-I", str(ROOT / "src/native"),
                    "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/pistol_test.cpp"), "-o", str(exe)])
ok = r.returncode == 0 and subprocess.run([str(exe)]).returncode == 0
print("test_pistol: %s" % ("PASS" if ok else "FAILED"))
sys.exit(0 if ok else 1)
