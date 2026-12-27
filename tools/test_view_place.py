# TASM2 Quest VR 1.0.1 (item 76, VR menu > Height and view): tests/view_place_test.cpp (vr/view_place.h: with everything at 0 the view
# is where 1.0.0 had it, to the bit; limits; third person never through a wall), then the wiring no PC test builds.
# Usage: python -I tools/test_view_place.py     Exit 0 when every check holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CXX = Path("C:/Program Files/LLVM/bin/clang++.exe")
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what)


out = ROOT / "build/tests"
out.mkdir(parents=True, exist_ok=True)
exe = out / "view_place_test.exe"
if subprocess.run([str(CXX), "-std=c++20", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "src/native"), str(ROOT / "tests/view_place_test.cpp"),
                   "-o", str(exe)], stdin=subprocess.DEVNULL).returncode:
    sys.exit("FAIL: tests/view_place_test.cpp does not build")
ok(subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0, "view_place.h")

read = lambda p: (ROOT / "src" / p).read_text(encoding="utf8")
vr, cam, ev = read("native/vr/tasm2vr.cpp"), read("native/vr/engine_camera.cpp"), read("native/vr/game_events.cpp")
eyes = vr[vr.index("// B: the eyes from his head joint"):vr.index("(A4: the frustum, plan_eyes)")]
ok("-eyes_ahead(g_settings.view_forward)" in eyes and "neck.y = neck_height(neck.y, g_settings.eye_raise);" in eyes,
   "first person's eyes use both choices")
ok(eyes.index("neck.y = neck_height(") < eyes.index("map_dir(m, neck, lw);"), "the height is in the lean his body is given: his body goes with the eyes")
third = vr[vr.index("// 0.6.5 third person: the engine's camera at its own place"):]
third = third[:third.index("engine_camera_plan(plan, g_frames);")]
ok(re.search(r"if \(g_third_play\) \{[^\n]*\n\s*plan\.cam_back_cm = g_settings\.cam_back;\s*plan\.cam_up_cm = g_settings\.cam_up;", third) is not None,
   "third person's choice goes to the camera's plan, in third-person play alone")
ok(vr.count("cam_back_cm = ") == 1 and "cam_back_cm" not in vr[vr.index("void plan_cutscene() {"):vr.index("// 0.6.0 motion combat: each hand's line")],
   "a cutscene's camera is never moved by it")
ok("if (g_plan.at_game_camera && g_place_on) mine.pos[i] += g_place_way[i] * g_place_room.part;" in cam and
   "swing_drive_world_ray(g_game_in.pos, to, at) == 1" in cam, "the camera goes as far as the world's ray leaves free")
step = ev[ev.index("bool step_hook(Cpu& cpu) {"):]
ok("engine_camera_room_step();" in step[:step.index("\n}")], "the ray is cast in the game's own step")
opt = read("java/io/github/moistman42069/tasm2revr/vr/Options.java")
for key, field in (("eye_raise", "eye_raise"), ("view_forward", "view_forward"), ("cam_back", "cam_back"), ("cam_up", "cam_up")):
    m = re.search(r'new Option\(HEIGHT, "%s".*?"(-?\d+)", (-?\d+), (\d+), \d+, "cm"\)' % key, opt, re.S)
    n = re.search(r'f\("%s", s\.%s, (-?\d+)\.0f, (\d+)\.0f\);' % (key, field), read("native/vr/settings.cpp"))
    ok(m is not None and n is not None and m.group(1) == "0" and m.group(2, 3) == n.group(1, 2), key + ": 0 to begin with, the same limits in the menu and the game")
print("PASS" if not bad else "%d FAILED" % bad)
sys.exit(1 if bad else 0)
