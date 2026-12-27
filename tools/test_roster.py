# 1.0.1 (items 62, 82): the characters' list (assets/roster/characters.txt), their files and the readers (tests/roster_test.cpp)
import re, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]; files = ROOT / "assets/roster"
out = ROOT / "build/tests"; out.mkdir(parents=True, exist_ok=True); exe = out / "roster_test.exe"
subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O2", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                str(ROOT / "tests/roster_test.cpp"), "-o", str(exe)], check=True, stdin=subprocess.DEVNULL)
r = subprocess.run([str(exe), str(files), str(ROOT / "assets/credits.txt")], stdin=subprocess.DEVNULL)
others = sum(1 for l in (files / "characters.txt").read_text(encoding="utf-8").splitlines() if l.startswith("[")) - 1
said = [int(n) for n in re.findall(r"[Pp]lay as (\d+) characters", (ROOT / "assets/whats_new.txt").read_text(encoding="utf-8"))]
told = bool(said) and set(said) == {others}
if not told: print("test_roster: FAIL: whats_new says %s characters, the list has %d besides Spider-Man" % (said, others))
print("test_roster: " + ("every case holds" if r.returncode == 0 and told else "FAILED")); sys.exit(r.returncode or (0 if told else 1))
