# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (items 101, 103): the lightning of the Flash's blows in the frame: vr/speed_punch.h and speed_punch_play.inl as they are and with each of
# BREAKS put in (tests/speed_punch_glue_test.cpp), and their place in the frame. Usage: python -I tools/test_speed_punch_glue.py [quick | <breakage> ...]
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import test_speed_fx_glue as fx  # noqa: E402
from people_build import build_game  # noqa: E402

TEXTS = [fx.rd(fx.VR / "speed_punch_play.inl"), fx.rd(fx.VR / "speed_punch.h")]
host = fx.once(fx.rd(ROOT / "tests/speed_fx_glue_test.cpp"), "\nint main(int argc, char** argv) {\n", "\nint speed_fx_glue_main(int argc, char** argv) {\n")
BASE = dict(fx.BASE, **{"vr/speed_fx_play_inl.h": fx.PLAY, "vr/speed_fx.h": fx.RULES, "vr/speed_fx_model.h": fx.SHAPES, "speed_fx_glue_test_inl.h": host})
FLAGS = fx.FLAGS + ["-DTVR_SPEED_PUNCH_INL=\"vr/speed_punch_play_inl.h\""]
BREAKS = [  # name, file, as it is, broken
    ("off_is_on", 0, " && g_settings.flash_fx > 0", ""),
    ("everybody", 0, "w.valid && speed_by_switch() &&", "w.valid &&"),
    ("in_a_menu", 0, "if (!(play && w.valid", "if (!((play || true) && w.valid"),
    ("counted_twice", 1, ": now - std::max(m_last[0], m_last[1]) < kSame", ": false"),
    ("still_in_him", 1, "touched ? now - m_last[hand] < kAgain", "touched ? false"),
    ("blows_of_before", 0, "p.on = false, p.hits_seen = -1;", "p.on = false;"),
    ("elsewhere", 0, "land(h, k.point,", "land(h, k.point + Vec3{0, 0.3f, 0},"),
    ("from_nowhere", 0, "0.75f : 0.45f, place);", "0.75f : 0.45f), (void)place;"),
    ("same_without_speed", 1, "fast ? 1.0f : 0.6f", "fast ? 1.0f : 1.0f"),
    ("stays", 1, "kLives = 0.24f;", "kLives = 1.2f;"),
    ("over_the_thump", 1, "kTicks[2] = {0.07, 0.13}", "kTicks[2] = {0.0, 0.13}"),
    ("one_crackle", 1, "if (b.hand != hand || b.ticks >= 2", "if (b.hand != hand || b.ticks >= 1"),
    ("no_bolt_from_his_hand", 0, "< 0.9f) put(", "< 0.0f) put("),
    ("each_a_picture_of_its_own", 0, "if (ok) g_props.list[g_props.n - 1].over = true;", ""),
    ("quiet_log", 0, "if (now - p.log_at >= 10.0) {", "if (now - p.log_at >= 1e9) {"),
]


def run(name, file=None, a="", b=""):
    texts = list(TEXTS)
    if file is not None:
        if texts[file].count(a) != 1: return None, "its line stands there %d times" % texts[file].count(a)
        texts[file] = texts[file].replace(a, b)
    exe, why = build_game(ROOT, "speed_punch_glue_test", dict(BASE, **{"vr/speed_punch_play_inl.h": texts[0], "vr/speed_punch.h": texts[1]}), "speed_punch_glue_" + name, FLAGS)
    if exe is None: return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=170)
    return r.returncode, r.stdout


def main():
    t = fx.TASM
    order = [t.find(x) for x in ("            speed_fx_draw(props_at,", "            speed_punch_draw(env, props_at, fi, play_3d && !menus && !selfie_frame, now);", "            const bool props_drawn = ")]
    ok = min(order) > 0 and order == sorted(order) and t.count("speed_punch_draw(") == 1
    print("%s  drawn after the speed effects, before the props' drawing, not in the selfie's picture" % ("ok  " if ok else "FAIL"))
    quiet = not any(x in TEXTS[0] for x in ("web_", "zip", "game_sound"))
    print("%s  no web, no blow of the game's in it" % ("ok  " if quiet else "FAIL"))
    ok = ok and quiet
    code, said = run("as_it_is")
    print(said.strip()[:4000])
    ok = ok and code == 0
    only = [a for a in sys.argv[1:] if a != "quick"]
    if ok and "quick" not in sys.argv:
        rows = [b for b in BREAKS if not only or b[0] in only]
        with ThreadPoolExecutor(2) as pool:
            for b, (code, said) in zip(rows, pool.map(lambda b: run(*b), rows)):
                print("breakage %s: %s" % (b[0], "noticed: " + next((l for l in said.split("\n") if l.startswith("FAIL")), "")[:150] if code else "NOT NOTICED" if code == 0 else "does not build: " + said[:400]))
                ok = ok and bool(code)
    print("test_speed_punch_glue: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
