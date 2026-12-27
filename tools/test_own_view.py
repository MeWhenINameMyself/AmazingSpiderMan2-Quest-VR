# 1.0.1 (rule 88): what of his own head gets into his own view, counted for the log (src/native/gl/own_view.h, tests/own_view_test.cpp), with the shipped models
import subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
out = ROOT / "build/tests"; out.mkdir(parents=True, exist_ok=True); exe = out / "own_view_test.exe"
subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O2", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-I", str(ROOT / "src/native"),
                str(ROOT / "tests/own_view_test.cpp"), "-o", str(exe)], check=True, stdin=subprocess.DEVNULL)
r = subprocess.run([str(exe), str(ROOT / "assets/roster")], stdin=subprocess.DEVNULL, timeout=300)
print("test_own_view: " + ("every case holds" if r.returncode == 0 else "FAILED")); sys.exit(r.returncode)
