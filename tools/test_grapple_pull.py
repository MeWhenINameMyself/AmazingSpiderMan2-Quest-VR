# vr/grapple_pull.h (item 104) as it is, and with breakages. Usage: python -I tools/test_grapple_pull.py
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
SRC = (ROOT / "src/native/vr/grapple_pull.h").read_text(encoding="utf-8")
OUT = ROOT / "build/tests"


def run(tag, src):
    d = OUT / ("grapple_pull_" + tag)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/grapple_pull.h").write_text(src, encoding="utf-8")
    exe = d / "t.exe"
    b = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/grapple_pull_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if b.returncode:
        return None, b.stderr[-2500:]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


code, said = run("now", SRC)
print(said.strip())
bad = code != 0
for tag, a, b in (("together", "<= kPullTogether", "<= 9"), ("held", "in.now - both >= kPullHeld", "in.now - both >= 0.1"), ("spent", "on = false, spent = true;", "on = false;"), ("taut", "now - at >= kPullTaut", "true"),
                  ("weight", "kPullFall = 3.4f", "kPullFall = 17.0f"), ("past", "std::min(gone, std::max(0.0f, r.left - 0.8f))", "gone"), ("wall", "if (wall) {", "if (false) {"), ("big", "* big, a0", ", a0"),
                  ("side", "+ s0 * e", "+ s0"), ("rise", "std::clamp(rise + 0.9f, 1.0f, 8.0f)", "0.6f")):
    assert SRC.count(a) == 1, tag
    c, s = run("m_" + tag, SRC.replace(a, b))
    print("breakage %s: %s" % (tag, "noticed" if c else "NOT NOTICED %s" % (s[:300] if c is None else "")))
    bad |= not c
rd = lambda p: (ROOT / "src/native/vr" / p).read_text(encoding="utf-8")
for f, t in (("tasm2vr.cpp", "in.haul = grapple_haul(fi, play_3d, now);"), ("tasm2vr.cpp", "g_drive.haul = in.haul;"), ("swing_drive.cpp", "if (haul_step(ask, player, m, at, in, g_s.big, tune.fall, sc, dt)) {"),
             ("motion.cpp", "in.web_held[h] && in.haul && now >= m_down_until"), ("swing_drive.cpp", "g_state.haul = g_haul;")):
    if rd(f).count(t) != 1:
        print("FAIL %s: %s" % (f, t)); bad = True
print("test_grapple_pull: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
