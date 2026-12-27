# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (items 97, 98, the sprint and the ears): builds and runs tests/sprint_test.cpp (vr/sprint.h, vr/ears.h) and looks that the hooks
# and the options are wired. Usage: python -I tools/test_sprint.py     Exit 0 when every case holds.
import subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
WIRES = {
    "src/native/vr/game_events.cpp": ['list.push_back({0x2c8880, "his walk, run and sprint", &ground_step_hook, 0xe92d4ff0, 0xe1a09000});',
                                      'list.push_back({0x4da898, "the ears of the game\'s 3D sound", &ear_hook, 0xe92d43f0, 0xe1a05000});'],
    "src/native/vr/tasm2vr.cpp": ["sprint_frame(in, fi, fi_play, fg, now, dt);", "void climb_off() {\n    sprint_say(SprintSay{});", "ears_frame();", "if (!ears_fresh(ov.valid, ov.frame, g_frames) || g_settings.ear_sound == 0) return false;"],
    "src/native/vr/climb.cpp": ["*full_for = g_sprint_say.on ? 60000 : 0;"],
    "src/native/vr/sprint_play.inl": ['who->can("speed")', "if (std::isfinite(o.x + o.y) && (std::fabs(o.x - x) > 0.001f || std::fabs(o.y - y) > 0.001f)) {",
                                      "|| in.climbing || in.on_wall || in.menus || !in.play;", "e.on = g_settings.ear_sound != 0 && ears_fresh(ov.valid, ov.frame, g_frames);"],
    "src/native/vr/settings.cpp": ['i("sprint", s.sprint, 0, 1);', 'i("ear_sound", s.ear_sound, 0, 1);'],
    "src/java/io/github/moistman42069/tasm2revr/vr/VrSound.java": ["public static void play(final String name, final float left, final float right) {"],
}


def super_speed():  # 1.0.1 (item 89b): vr/climb.cpp's ground step in the stand-in street, whole and broken
    import shutil
    from concurrent.futures import ThreadPoolExecutor
    sys.path.insert(0, str(ROOT / "tools"))
    import test_climb  # (its clock, its jni.h)
    text = lambda f: (ROOT / f).read_text(encoding="utf-8").replace("\r\n", "\n")
    climb, street = text("src/native/vr/climb.cpp"), text("tests/climb_drive_test.cpp")
    assert street.count("\nint main(int argc, char** argv) {\n") == 1
    street = street.replace("\nint main(int argc, char** argv) {\n", "\nint climb_drive_main(int argc, char** argv) {\n")

    def run(name, source):
        d = ROOT / "build/tests/super" / name
        shutil.rmtree(d, ignore_errors=True)
        d.mkdir(parents=True)
        for f, t in (("test_clock.h", test_climb.CLOCK), ("jni.h", test_climb.JNI), ("climb.cpp", source), ("climb_drive_inl.h", street)): (d / f).write_text(t, encoding="utf-8", newline="\n")
        exe = d / "t.exe"
        c = subprocess.run([CLANG] + test_climb.BASE + ["-include", str(d / "test_clock.h"), "-I", str(d), str(d / "climb.cpp"), str(ROOT / "src/native/vr/swing_drive.cpp"), str(ROOT / "tests/super_speed_test.cpp"),
                            "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
        if c.returncode: return None, c.stderr[:1500]
        r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
        return r.returncode, r.stdout
    code, said = run("whole", climb)
    print((said or "").strip())
    ok = code == 0
    broken = [("twice", "    game_call(kGroundStep, args, 3);\n", "    game_call(kGroundStep, args, 3);\n    game_call(kGroundStep, args, 3);\n"), ("walks", "(!std::isfinite(is) || is < 4)", "!std::isfinite(is)"),
              ("into_walls", "if (into > 0.3f) g_super_v = is;", ""), ("goes_on_later", "if (!say.on) g_super_v = 0;", ""), ("at_once", "std::max(g_super_v, is) + kSuperPicks * dt", "1000.0f"), ("no_faster", "m.way[3] = g_super_v * g_sc, g_sprint_fast++;", ";")]
    for b in broken: assert climb.count(b[1]) == 1, b[0]
    with ThreadPoolExecutor(2) as pool:
        for b, (code, said) in zip(broken, pool.map(lambda b: run(b[0], climb.replace(b[1], b[2])), broken)):
            print("mutation %s: %s" % (b[0], "caught" if code else "NOT CAUGHT" if code == 0 else "does not build: " + said[:300]))
            ok = ok and bool(code)
    return ok


def main():
    ok = True
    for f, lines in WIRES.items():
        t = (ROOT / f).read_text(encoding="utf-8")
        for line in lines:
            if t.count(line) != 1:
                print("FAIL %s: not there once: %s" % (f, line))
                ok = False
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "sprint_test.exe"
    r = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I",
                        str(ROOT / "src/native/xr"), str(ROOT / "tests/sprint_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL)
    ok = r.returncode == 0 and subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0 and ok
    ok = super_speed() and ok
    print("test_sprint: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
