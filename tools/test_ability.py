# 1.0.1 (item 101): his own ability on the Spider-Sense's press (vr/ability.h), the bomb from an open hand (vr/glider_arms.h). Builds
# tests/ability_test.cpp whole and with each of BREAKS put in (each must be noticed), and checks how both hang in the frame.
# Usage: python -I tools/test_ability.py [quick]
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
NATIVE = ROOT / "src/native"

BREAKS = [  # (file, name, what stands there, what stands there instead)
    ("ability.h", "ends_by_a_push", "b, play, !runs) != kClickNone", "b, play, true) != kClickNone"),
    ("ability.h", "never_starts_with_a_push", "b, play, !runs) != kClickNone", "b, play, false) != kClickNone"),
    ("ability.h", "menus_end_it", "if (w.play || w.menu) m_lost = -1;", "if (w.play) m_lost = -1;"),
    ("ability.h", "scenes_do_not", "m_lost >= 0 && now - m_lost > kFilmFor ? kFilm : kStill;", "kStill;"),
    ("ability.h", "one_frame_ends_it", "now - m_lost > kFilmFor", "now - m_lost >= 0"),
    ("glider_arms.h", "toss_too_short", "return (level + up * t) * (c * s);", "return (level + up * t) * (c * s * 0.8f);"),
    ("glider_arms.h", "toss_flat", "return (level + up * t) * (c * s);", "return level * s;"),
    ("glider_arms.h", "toss_slower_than_he", "std::max(kTossFast, dot3(ride, at) + 12.0f)", "kTossFast"),
    ("glider_arms.h", "toss_at_passers_by", "        if (who[i].civilian) continue;\n        const Vec3 d = middle(who[i], up) - from;\n        const float l = quest::length(d);\n        if (l < 0.8f || l > std::min(kTossFar,",
     "        const Vec3 d = middle(who[i], up) - from;\n        const float l = quest::length(d);\n        if (l < 0.8f || l > std::min(kTossFar,"),
    ("glider_arms.h", "toss_through_walls", "std::min(kTossFar, far + 1.5f)", "kTossFar"),
    ("glider_arms.h", "help_always", "float least = help ? kTossHelp : kTossAlone;", "float least = kTossHelp;"),
]


def build_run(name, change=None):
    d = ROOT / "build/tests" / ("ability_" + name)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    if change:
        f, a, b = change
        src = (NATIVE / "vr" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        if src.count(a) != 1:
            return None, "its line stands there %d times" % src.count(a)
        (d / "vr" / f).write_text(src.replace(a, b), encoding="utf-8")
    exe = d / "t.exe"
    c = subprocess.run([str(CLANG), "-std=c++20", "-O1", *(["-w"] if change else ["-Wall", "-Wextra", "-Werror"]), "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(NATIVE), "-I", str(NATIVE / "xr"),
                        str(ROOT / "tests/ability_test.cpp"), "-o", str(exe)], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if c.returncode != 0:
        return None, "does not build: " + c.stderr[:1500]
    r = subprocess.run([str(exe)], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    return r.returncode, r.stdout


def glue():
    text = lambda f: (ROOT / f).read_text(encoding="utf-8").replace("\r\n", "\n")
    vr, ab, sp, claims = text("src/native/vr/tasm2vr.cpp"), text("src/native/vr/ability_play.inl"), text("src/native/vr/speed_play.inl"), text("src/native/vr/claims_play.inl")
    sprint, java, cfg, ctl = text("src/native/vr/sprint_play.inl"), text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), text("src/native/vr/settings.cpp"), text("assets/controls.txt")
    order = ["    ability_who(now);", "    glider_fight_frame(env, fi, cam,", "        claims_frame(in, fi);", "        ability_frame(in, fi_play, fg,", "        glider_frame(in, fi, fi_play, fg,", "        speed_frame(env, in, now, dt);",
             "        sprint_frame(in, fi, fi_play, fg,", "        mev = gamepad(env, *fg, in);", "spidey_sense_frame(*fg,"]
    at = [vr.find(x) for x in order]
    rows = [
        (-1 not in at and at == sorted(at), "the frame's order: who, claims, the press, the glider and the speed, the motion"),
        ("spidey_sense_frame(*fg, g_settings.spidey_sense && !g_ab.his," in vr, "his Spider-Sense does not slow the world; everybody else's is as it was"),
        ("ability_blocked = blocked;" in vr and vr.index("ability_blocked = blocked;") < vr.index("blocked = blocked || climb_held(h)") if "blocked = blocked || climb_held(h)" in vr else "ability_blocked = blocked;" in vr, "a hand on a wall does not keep it from him"),
        ("g_claims.mine(claims::kMoveAbility, 2)" in ab and "g_claims.mine(claims::kTurnAbility, 2)" in ab, "both clicks only where nothing above wants them"),
        ("in.asks.point != kPointNone" in ab and "in.asks.boss_target" in ab and "in.asks.chase" in ab and "in.asks.photo" in ab and "!in.chord" in ab, "the turning stick: never while the game's sign asks for it"),
        ("in.turn_hold = claims::ShortClick::kMost;" in ab and "in.turn_hold = claims::ShortClick::kLonger;" in ab and "double turn_hold = 0.20;" in text("src/native/vr/motion.h"), "everybody else's held click is the game's after 0.20 s, as before"),
        ("claims::click_wants(claims_clicks(in))" in claims, "the clicks are in the table"),
        ("(!speed_by_switch() || speed_on())" in sprint, "the Flash is that fast only while he wants it"),
        (all(w in sp for w in ("super speed ON", "super speed OFF", "ability::said(end)")) and "was none for" in ab, "each start, end and refusal has its line"),
        (all('b("%s", s.%s)' % (k, k) in cfg and '"%s"' % k in java for k in ("ability_press", "webs_for_all", "bomb_trigger", "flash_time")), "the options, in both menus"),
        ("No ability | " in ctl, "the controls list says what Off does"),
        ("return g_ab.has == ability::kSpeed && g_ab.his && g_settings.flash_time;" in ab and "a.pressed = a.has" in ab and ab.count("a.pressed = a.has") == 1 and "off || dead" in text("src/native/vr/glider_play.inl"),
         "ability_press Off is off: no other input calls an ability in its place"),
    ]
    for ok, what in rows:
        print("%s %s" % ("ok  " if ok else "FAIL", what))
    return all(ok for ok, _ in rows)


def main():
    good = glue()
    code, out = build_run("whole")
    print(out.strip()[-6000:])
    good &= code == 0
    if "quick" not in sys.argv[1:]:
        with ThreadPoolExecutor(3) as pool:
            runs = [(n, pool.submit(build_run, n, (f, a, b))) for f, n, a, b in BREAKS]
        for n, r in runs:
            code, out = r.result()
            seen = code not in (0, None)
            good &= seen
            print("%s broken %s: %s" % ("ok  " if seen else "FAIL", n, next((l for l in out.split("\n") if l.startswith("FAIL")), out[:200])[:150]))
    print("test_ability: %s" % ("PASS" if good else "FAILED"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
