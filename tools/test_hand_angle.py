# 1.0.1 (item 66) the hand angle: the option in both menus, live, its default 1.0.0's angle, and the turn itself
from pathlib import Path
import subprocess, sys
ROOT = Path(__file__).resolve().parents[1]
def text(p): return p.read_text(encoding="utf8").replace("\r\n", "\n")
V = ROOT / "src/native/vr"
main_, sets, head, over = text(V / "tasm2vr.cpp"), text(V / "settings.cpp"), text(V / "settings.h"), text(V / "overlay.cpp")
java = text(next((ROOT / "src/java").rglob("Options.java")))
for want, where, what in (
        ('f("hand_angle", s.hand_angle, -20.0f, 30.0f);', sets, "read, held to its range"), ("float hand_angle = 0.0f;", head, "the usual angle by default"),
        ('new Option(CONTROLS, "hand_angle", "Hand angle",', java, "in the menus"), ('"0", -20f, 30f, 2f,', java, "the same default and range"),
        ("HAND_ANGLE, FIST_STOP,", java, "listed"), ("g_phone_held && g_phone_hand == h ? 0.0f : g_settings.hand_angle;", main_, "the phone's hand keeps its grip"),
        ("hand_lean(h == 0, s_lean[h]);", main_, "set for each hand"), ("vr: 1.0.1 hands: turned back", main_, "told in the log")):
    assert want in where, "not there: %s (%s)" % (want, what)
assert main_.index("hand_lean(h == 0, s_lean[h]);") < main_.index("    // 0.6.9 (menus F): the floor, and the crouch's shift"), "set before the frame's own work"
assert over.count("hand_in_grip(left)") == 2, "every place that lays something on the hand asks hand_in_grip: a new one?"
out = ROOT / "build/tests"; out.mkdir(parents=True, exist_ok=True); exe = out / "hand_angle_test.exe"
subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                str(ROOT / "tests/hand_angle_test.cpp"), str(V / "overlay.cpp"), "-o", str(exe)], check=True, stdin=subprocess.DEVNULL)
r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL)
print("test_hand_angle: " + ("every case holds" if r.returncode == 0 else "FAILED")); sys.exit(r.returncode)
