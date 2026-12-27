# 1.0.1 (item 89b): the flight: its rules (vr/flight.h) and its step in the game's hands (vr/swing_drive.cpp) in the stand-in street of the
# glider's test, whole and broken on purpose; and how it hangs in the frame. Usage: python -I tools/test_flight.py [quick | mutations by name]
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import test_climb  # noqa: E402  (its clock and its jni.h)

CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
OUT = ROOT / "build/tests/flight"
text = lambda f: (ROOT / f).read_text(encoding="utf-8").replace("\r\n", "\n")
RULES, DRIVE, STREET = text("src/native/vr/flight.h"), text("src/native/vr/swing_drive.cpp"), text("tests/glider_drive_test.cpp")
assert STREET.count("\nint main() {\n") == 1
STREET = STREET.replace("\nint main() {\n", "\nint glider_drive_main() {\n")


def run(name, rules, drive):
    d = OUT / name
    shutil.rmtree(d, ignore_errors=True)
    (d / "vr").mkdir(parents=True)
    for f, t in (("test_clock.h", test_climb.CLOCK), ("jni.h", test_climb.JNI), ("swing_drive.cpp", drive), ("glider_drive_inl.h", STREET), ("vr/flight.h", rules)):
        (d / f).write_text(t, encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    c = subprocess.run([str(CLANG), "-I", str(d)] + test_climb.BASE + ["-include", str(d / "test_clock.h"), str(d / "swing_drive.cpp"), str(ROOT / "tests/flight_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode != 0:
        return None, c.stderr[:1800]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


MUT = [
    ("shoulder", "+ Vec3{0, kShoulder, 0}", "+ Vec3{0, 0.3f, 0}"),
    ("near", "(m - kNear) / (kFar - kNear)", "m / kFar"),

    ("no_brake", "if (into > may) out = out + in.before * (into - may);", ""),
    ("stuck_at_a_wall", "meets(side, r) && meets(over, o) ? flight::faces(a, r, o, way) : way * -1.0f", "way * -1.0f"),
    ("through", "into < 0) out = out - in.wall * into;", "into > 1e9f) out = out - in.wall * into;"),
    ("jerks", "rate = len(in.want) >= len(v) ? kPicks : kBrakes;", "rate = 900;"),
    ("lies_up", "const Vec3 level = v - up * glide::dot3(v, up);", "const Vec3 level = chest * len(v);"),
    ("falls", "    m.weight() = 0;\n    m.off_feet();\n    g_leaving = false, g_flying = true;\n    g_fly_level = quest::length(g_flight_v", "    m.off_feet();\n    g_leaving = false, g_flying = true;\n    g_fly_level = quest::length(g_flight_v"),
    ("menu_drops", "|| (ask.flight.id == 0 && g_flight.id != 0 && player == g_flight_of)", ""),
    ("menu_flies", "if (ask.flight.id > 0) in.want", "in.want"),
    ("load", "&& player == g_flight_of", ""),
    ("speed_lost", "g_leaving = true, g_leave_v = g_flight_v, g_leave_until = now + 0.5;  //", ";  //"),
    ("on_a_web", "|| pos == nullptr || webs ||", "|| pos == nullptr ||"),
    ("on_a_wall", "webs || climb_has_him() || !air) {\n        if (g_flight.id == 0)", "webs || !air) {\n        if (g_flight.id == 0)"),
    ("broken", "    if (!flight::sound(g_flight_v)) g_flight_v = Vec3{};\n", ""),
]


def frame():
    vr, body, climb, small, glide, sprint, claims = (text("src/native/" + f) for f in ("vr/tasm2vr.cpp", "vr/mix_body.inl", "vr/climb.cpp", "vr/powers_small.inl", "vr/glide_play.inl", "vr/sprint_play.inl", "vr/claims_play.inl"))
    at = [vr.index(x) for x in ("        mix_frame(env, in, fi, now, dt);", "        mix_body_frame(env, in, fi, fi_play, fg, now, dt);", "        glider_frame(in, fi, fi_play, fg, cam, now, dt);", "        mev = gamepad(env, *fg, in);",
                                "        mix_body_heard(env, mev, now);")]
    rows = [
        (at == sorted(at), "after the powers' palms are known, before the motion"),
        ("drive.flight.id != 0 ? OntoWall::kNo" in climb, "the game puts him on no wall as he flies"),
        ("if (g_gliding || g_flies)" in small, "his fists steer: no air dash"),
        ("!g_glider_here && !g_flies" in glide and "g_gliding || g_flies || g_glider_here" in glide, "no glide, no hand flip in it"),
        ("g_glider_rides || g_flies || g_body_state" in sprint, "the stick is the flight's, not the sprint's"),
        ("f.riding = g_glider_rides || g_flies;" in claims, "A is the way out of it"),
        ("t.fly = g_fly_lies;" in vr and "|| g_glider_rides || g_flies;" in vr, "his body lies forward, no steadying of the view"),
        ("ask.id = g_flies ? m.flights : -1;" in body and "g_drive.flight.id = -1;" in body, "no power, no flight"),
        ("in.fi = fg;" in body, "the motion gets the frame without the stick"),
    ]
    for ok, what in rows:
        print("%s %s" % ("ok  " if ok else "FAIL", what))
    return all(ok for ok, _ in rows)


if __name__ == "__main__":
    only = [a for a in sys.argv[1:] if a != "quick"]
    good = frame()
    code, said = run("whole", RULES, DRIVE)
    print(said.strip() if code is not None else "DOES NOT BUILD\n" + said)
    good &= code == 0
    if "quick" not in sys.argv:
        odd = [(m[0], RULES.count(m[1]) + DRIVE.count(m[1])) for m in MUT if RULES.count(m[1]) + DRIVE.count(m[1]) != 1]
        assert not odd, odd
        todo = [m for m in MUT if not only or m[0] in only]
        with ThreadPoolExecutor(2) as pool:
            for m, (code, said) in zip(todo, pool.map(lambda m: run("m_" + m[0], RULES.replace(m[1], m[2]), DRIVE.replace(m[1], m[2])), todo)):
                print("mutation %s: %s" % (m[0], "caught" if code else "NOT CAUGHT" if code == 0 else "does not build: " + said[:300]), flush=True)
                good &= bool(code)
    print("test_flight: " + ("every case holds" if good else "FAILED"))
    raise SystemExit(0 if good else 1)
