# 1.0.1 (items 62, 82, 83): the characters in the game (src/native/vr/characters.cpp, tests/characters_test.cpp), with the shipped files
import subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]; files = ROOT / "assets/roster"
out = ROOT / "build/tests"; out.mkdir(parents=True, exist_ok=True); exe = out / "characters_test.exe"
subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O2", "-Wall", "-Wno-unused-const-variable", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                str(ROOT / "tests/characters_test.cpp"), "-o", str(exe)], check=True, stdin=subprocess.DEVNULL)
r = subprocess.run([str(exe), str(files), *sorted(p.name for p in files.iterdir())], stdin=subprocess.DEVNULL, timeout=300)
print("test_characters: " + ("every case holds" if r.returncode == 0 else "FAILED")); sys.exit(r.returncode)
