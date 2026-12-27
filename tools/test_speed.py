# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 101): how the Flash runs (vr/speed.h, climb_speed.inl, own_time.inl): builds tests/speed_test.cpp with vr/climb.cpp as it is and with
# each of BREAKS put in (each must be noticed), and looks that it hangs in the frame. Usage: python -I tools/test_speed.py [quick]
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import test_climb  # (its clock, its jni.h, its flags)

CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
V = "src/native/vr/"
WIRES = {
    V + "game_events.cpp": ['list.push_back({0x32bf18, "his own time and the speed of his clips", &player_update_hook, 0xe92d4ff0, 0xe1a0b000});'],
    V + "tasm2vr.cpp": ["ask.super = speed_on() ? speed::kFast : 0.0f;", "speed_frame(env, in, now, dt);"],
    V + "sprint_play.inl": ["s_stick.step(x, y, dt, feet, player_fighting(), flash_pace());", "if (f.on && feet) flash_past(fi, o.x, o.y, now);"],
}
BREAKS = [
    ("speed.h", "jolt", "a += std::clamp(to - a, -kJerkSlow * dt, (a < 0 ? kJerkSlow : kJerk) * dt);", "a = to;"),
    ("speed.h", "forgets_at_a_hop", "return now - at > kKept;", "return now - at > 0.1;"),
    ("speed.h", "never_runs_out", "|| m_left > static_cast<float>(kCoast)", ""),
    ("speed.h", "stops_dead", "            m_left += std::clamp(dt, 0.0f, 0.1f);\n", "            return stop(o);\n"),
    ("speed.h", "low_hops", "return std::min(kHopMost, kFall * hop_time(high));", "return 0.7f * kFall * hop_time(high);"),
    ("speed.h", "into_people", "s.left > 0 ? -1.0f : 1.0f", "s.left > 0 ? 1.0f : -1.0f"),
    ("speed.h", "late_hops", "t <= hop_time(a.high) + 0.03f ? kHop", "t <= 0.02f ? kHop"),
    ("speed.h", "up_too_soon", "return t <= kWallS || a.far < 0.7f ? kUp : kRunOn;", "return kUp;"),
    ("climb_speed.inl", "stairs_are_things", "if (in == 0.30f && !(o.high - street > speed::kStep)) return o;", ""),
    ("climb_speed.inl", "no_railings", "for (const float in : {0.04f, 0.30f,", "for (const float in : {0.30f,"),
    ("climb_speed.inl", "up_lamp_posts", "f.round = a.thin, f.round_until", "f.round = 0, f.round_until"),
    ("climb_speed.inl", "no_top", "if (rise > 3.0f && --f.rest <= 0) {", "if (false) {"),
    ("climb_speed.inl", "no_ledges", "if (flash_round(at, rise, now, out))", "if (false)"),
    ("climb_speed.inl", "never_back", "v = f.round_it.n * -speed::kBack + ", "v = f.round_it.n * speed::kBack + "),
    ("speed.h", "into_the_ledge", "std::clamp(to_go * 20.0f, 0.0f, kRoundOut)", "std::clamp(to_go * 20.0f, 0.0f, 0.4f)"),
    ("climb_speed.inl", "never_from_rest", "if (now < g_flash.wall_rest ||", "if (true ||"),
    ("speed.h", "round_too_near", "to_go = out - is_out", "to_go = out - 0.5f - is_out"),
    ("climb_speed.inl", "sticks_to_it", "if (g_run.loose > speed::kLoose) {", "if (false) {"),
    ("climb_speed.inl", "stuck", "        if (stands) {\n", "        if (false) {\n"),
    ("climb_speed.inl", "his_clips", "    own_clip_say(speed::clip_speed(v));\n", ""),
    ("climb.cpp", "clips_stay", "g_pace.stop(), own_clip_say(1);", "g_pace.stop();"),
    ("climb.cpp", "everybody_hops", "if (g_sprint_say.flash) return flash_ground(", "if (true) return flash_ground("),
    ("climb_physics.h", "tires", "        if (super > 0) {\n            run_super(", "        if (false) {\n            run_super("),
    ("own_time.h", "any_slow_motion", "|| mine <= 0 || factor != mine) return ms;", "|| mine <= 0) return ms;"),
    ("own_time.h", "clip_twice", "        if (is == want) return false;\n", ""),
]
FILES = ["speed.h", "climb_speed.inl", "climb.cpp", "climb_physics.h", "own_time.h", "own_time.inl", "climb.h", "sprint.h"]


def run(name, change=None):
    d = ROOT / "build/tests/speed" / name
    shutil.rmtree(d, ignore_errors=True)
    (d / "vr").mkdir(parents=True)
    for f, t in (("test_clock.h", test_climb.CLOCK), ("jni.h", test_climb.JNI)):
        (d / f).write_text(t, encoding="utf-8", newline="\n")
    for f in FILES:
        t = (ROOT / V / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        if change and change[0] == f:
            if t.count(change[1]) != 1:
                return None, "its line stands there %d times" % t.count(change[1])
            t = t.replace(change[1], change[2])
        (d / "vr" / f).write_text(t, encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    base = [a for a in test_climb.BASE]
    c = subprocess.run([CLANG, "-I", str(d)] + base + ["-include", str(d / "test_clock.h"), str(d / "vr/climb.cpp"), str(ROOT / V / "swing_drive.cpp"), str(ROOT / "tests/speed_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return None, c.stderr[:1500]
    try:
        r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        return 1, "it hangs"
    if change is not None and r.returncode:
        shutil.rmtree(d, ignore_errors=True)
    return r.returncode, r.stdout


def main():
    ok = True
    for f, lines in WIRES.items():
        t = (ROOT / f).read_text(encoding="utf-8")
        for line in lines:
            if t.count(line) != 1:
                print("FAIL %s: not there once: %s" % (f, line))
                ok = False
    code, said = run("whole")
    print((said or "").strip())
    ok = code == 0 and ok
    if "quick" not in sys.argv:
        with ThreadPoolExecutor(2) as pool:
            for b, (code, said) in zip(BREAKS, pool.map(lambda b: run(b[1], (b[0], b[2], b[3])), BREAKS)):
                print("breakage %s: %s" % (b[1], "noticed" if code else "NOT NOTICED" if code == 0 else "does not build: " + said[:400]))
                ok = ok and bool(code)
    print("test_speed: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
