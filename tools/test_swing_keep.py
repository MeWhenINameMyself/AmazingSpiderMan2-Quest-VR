# 1.0.1 (item 56 again, the owner: "maintains momentum as naturally as possible"): Kept momentum, its options and wiring
from pathlib import Path
import subprocess, sys
ROOT = Path(__file__).resolve().parents[1]
V = ROOT / "src/native/vr"
def text(p): return p.read_text(encoding="utf8").replace("\r\n", "\n")
drive, main_, sets = text(V / "swing_drive.cpp"), text(V / "tasm2vr.cpp"), text(V / "settings.cpp")
java = text(next((ROOT / "src/java").rglob("Options.java")))
for want, where, what in (
        ("tune.keep = ask.keep;", drive, "the swing is told"), ("tune.drag = ask.drag;", drive, "... and the drag"),
        ("swing_step(g_s, at, in, tune, dt);", drive, "... by the step itself"), ("g_leave_v = fast > 100 ? v * (100 / fast) : v;", drive, "a fast carry is not dropped"),
        ("g_leave_v = leave_speed(g_s, g_tune);", drive, "a zip let go of in its burst gives no more than held"), ("    g_tune = tune;\n", drive, "... by the step's own tuning"),
        ("g_zip = fast > 100 ? z * (100 / fast) : z;", drive, "a fast zip where he looks is not dropped"),
        ("g_drive.keep = g_settings.swing_keep;", main_, "the option reaches the drive"), ("g_drive.drag = g_settings.swing_drag;", main_, "... the drag too"),
        ("both, g_settings.swing_keep);", main_, "the zip where he looks"), ("vr: 1.0.1 momentum:", main_, "the log names what ran"),
        ('b("swing_keep", s.swing_keep);', sets, "read"), ('f("swing_drag", s.swing_drag, 0.0f, 3.0f);', sets, "read"),
        ('"swing_keep", "Keep your momentum"', java, "in the menus"), ("SWING_KEEP, SWING_DRAG,", java, "... listed")):
    assert want in where, "not there: %s (%s)" % (want, what)
out = ROOT / "build/tests"; out.mkdir(parents=True, exist_ok=True); exe = out / "swing_keep_test.exe"
subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O2", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                str(ROOT / "tests/swing_keep_test.cpp"), "-o", str(exe)], check=True, stdin=subprocess.DEVNULL)
r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL)
print("test_swing_keep: " + ("every case holds" if r.returncode == 0 else "FAILED")); sys.exit(r.returncode)
