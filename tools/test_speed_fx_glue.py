# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 101): the Flash's speed effects in the frame: vr/speed_fx_play.inl as it is and with each of BREAKS put in
# (tests/speed_fx_glue_test.cpp), its places in the frame, both menus and the wind. Usage: python -I tools/test_speed_fx_glue.py [quick | draws <file>]
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
rd = lambda p: p.read_text(encoding="utf-8").replace("\r\n", "\n")
TASM, PROPS, PLAY, RULES, SHAPES = (rd(VR / n) for n in ("tasm2vr.cpp", "props.cpp", "speed_fx_play.inl", "speed_fx.h", "speed_fx_model.h"))


def cut(a, b="\n}\n", text=TASM):
    i = text.index(a)
    return text[i:text.index(b, i) + len(b)]


def once(text, a, b):
    assert text.count(a) == 1, a
    return text.replace(a, b)


CUT = "\n".join([cut("struct WorldMap {", "\n};\n"), cut("void map_dir("), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("), cut("bool arm_world_way("),
                 cut("void rotation_of("), cut("Pose relative_to_anchor("), cut("Mat4 leveling("), cut("Mat4 eye_from_base("), cut("Mat4 eye_correction("),
                 cut("void camera_position("), cut("WorldFromRoom overlay_world() {"), cut("Vec3 room_of("), cut("void world_of(")])
PUT = "static " + cut("void put(", text=PROPS)
j = PROPS.index("void prop_place(")
PUT += PROPS[j:PROPS.index("\n\n", j) + 1]
people, powers = rd(ROOT / "tests/people_glue_test.cpp"), rd(ROOT / "tests/powers_glue_test.cpp")
people = once(people, "int main() {\n    g.open();\n    g_host.cpu_call = &cpu_call;\n    pg::g_more = &more;\n    third_person();", "int people_glue_main() {\n    third_person();")
powers = once(powers, "\nint main() {\n", "\nint powers_glue_main() {\n")
powers = once(powers, "bool player_arm_joints(int, ArmJoints& out) { return out.wrist[0] = 30, out.wrist[1] = 20, out.wrist[2] = 160, true; }", "bool player_arm_joints(int h, ArmJoints& out);")
BASE = {"vr/people_hold.cpp": rd(VR / "people_hold.cpp"), "vr/enemy_hurt.cpp": rd(VR / "enemy_hurt.cpp"), "glue_cut.h": CUT, "props_cut.h": PUT, "people_glue_test_inl.h": people, "powers_glue_test_inl.h": powers}
FLAGS = ["-I", str(ROOT / "tests"), "-DTVR_PEOPLE_INL=\"vr/people_play.inl\"", "-DTVR_POWERS_INL=\"vr/powers_play.inl\"", "-DTVR_SPEED_FX_INL=\"vr/speed_fx_play_inl.h\""]
BREAKS = [  # name, file, as it is, broken
    ("not_in_one_go", 0, "if (ok) g_props.list[g_props.n - 1].over = true;", ""),
    ("off_is_light", 0, "? g_settings.flash_fx : 0,", "? std::max(1, g_settings.flash_fx) : 0,"),
    ("everybody", 0, "speed_by_switch() && speed_on(), slow", "speed_on(), slow"),
    ("in_a_menu", 0, "const int mode = play && w.valid", "const int mode = (play || true) && w.valid"),
    ("other_arm", 0, "wrists[h] = room_of(w, b[2 + h]), elbow = room_of(w, a[2 + h])", "wrists[h] = room_of(w, b[8 + h]), elbow = room_of(w, a[2 + h])"),
    ("size", 0, "const float per = 1 / std::max(1.0f, w.scale);", "const float per = 0.01f;"),
    ("the_other_foot", 0, "high(foot[0]) < high(foot[1])", "high(foot[0]) > high(foot[1])"),
    ("flat_on_a_wall", 0, "if (!player_model_up(up)) up[g_up_axis] = g_up_sign;", "up[g_up_axis] = g_up_sign;"),
    ("wake_in_his_eyes", 0, "if (!g_first_person) {\n            static", "if (true) {\n            static"),
    ("after_images_in_his_eyes", 0, "if (!g_first_person && strong > 0.25f) glx::", "if (strong > 0.25f) glx::"),
    ("no_after_images", 0, "strong > 0.25f) glx::", "strong > 9.0f) glx::"),
    ("trail_from_outside", 0, "if (runs && g_first_person && p.hand[h].step(", "if (runs && p.hand[h].step("),
    ("street_goes_with_him", 0, "n = p.street.step(mode, at, sees, p.v, dt, s);", "(void)at, (void)sees, n = p.street.step(mode, eye, look, p.v, dt, s);"),
    ("wind_stays", 0, "now - g_fx.wind_at < 0.25 ? g_fx.wind : -1.0f", "now > 0 ? g_fx.wind : -1.0f"),
    ("wind_as_he_stands", 0, "runs && fast > 5 ?", "runs ?"),
    ("marks_stay", 0, "p.street.clear(), p.ground.clear();", ""),
    ("slowed_has_it_all", 0, "    if (!runs) {\n        p.street.clear();\n    } else {", "    {"),
    ("no_beginning", 0, "std::max(begins, slow", "std::max(0 * begins, slow"),
    ("night_as_day", 0, "s.alpha * dim, 300", "s.alpha, 300"),
    ("across_the_city", 1, "|| !(quest::length(at - p.from) < 12)", ""),
    ("quiet_log", 0, "if (now - p.log_at >= 10.0) {", "if (now - p.log_at >= 1e9) {"),
    ("before_him", 1, "else p.to = at;", "else p.to = at + (at - p.from) * 2.0f;"),
]


def build(tag, play, rules):
    return build_game(ROOT, "speed_fx_glue_test", dict(BASE, **{"vr/speed_fx_play_inl.h": play, "vr/speed_fx.h": rules, "vr/speed_fx_model.h": SHAPES}), "speed_fx_glue_" + tag, FLAGS)


def run(name, file=None, a="", b=""):
    texts = [PLAY, RULES]
    if file is not None:
        if texts[file].count(a) != 1: return None, "its line stands there %d times" % texts[file].count(a)
        texts[file] = texts[file].replace(a, b)
    exe, why = build(name, *texts)
    if exe is None: return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=170)
    return r.returncode, r.stdout


def wired():
    java = rd(ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    sets, glide = rd(VR / "settings.cpp"), rd(VR / "glide_play.inl")
    order = [TASM.find(x) for x in ("            props_begin();", "            powers_draw(props_at,", "            speed_fx_draw(props_at, fi, play_3d && !menus && !selfie_frame, now);", "            const bool props_drawn = ")]
    cases = [
        (min(order) > 0 and order == sorted(order) and TASM.count("speed_fx_draw(") == 1, "drawn between the props' begin and their drawing, not in the selfie's picture"),
        (TASM.count("speed_fx_steps(ev.steps);") == 1, "his steps come from the game's own word"),
        ("speed_wind(now), d.glide_turn, gain, rate);" in glide, "the wind: one source with the glide's"),
        ('i("flash_fx", s.flash_fx, 0, 2);' in sets and "int flash_fx = 1;" in rd(VR / "settings.h"), "read live, Light by itself"),
        (re.search(r'FLASH_FX = new Option\(POWERS, "flash_fx",.*?Store\.VR, "1", new String\[\] \{"Off", "Light", "Full"\}, new String\[\] \{"0", "1", "2"\}\)', java, re.S) is not None and java.count("FLASH_FX") == 2, "in the launcher"),
        ("glDepthMask" not in PLAY and "game_sound" not in PLAY, "it only looks"),
    ]
    for ok, what in cases: print("%s  %s" % ("ok  " if ok else "FAIL", what))
    return all(c[0] for c in cases)


def main():
    if sys.argv[1:2] == ["draws"]:  # (for tools/test_speed_fx_pics.py)
        exe, why = build("draws", PLAY, RULES)
        if exe is None: raise SystemExit("DOES NOT BUILD\n" + why)
        return subprocess.run([str(exe), "draws", sys.argv[2]], stdin=subprocess.DEVNULL, timeout=170).returncode
    ok = wired()
    code, said = run("whole")
    print(said.strip()[-5000:])
    ok = code == 0 and ok
    only = sys.argv[1:] if sys.argv[1:] != ["quick"] else []
    if sys.argv[1:] != ["quick"]:
        rows = [b for b in BREAKS if not only or b[0] in only]
        with ThreadPoolExecutor(2) as pool:
            for b, (code, said) in zip(rows, pool.map(lambda b: run(*b), rows)):
                print("breakage %s: %s" % (b[0], "noticed: " + next((l for l in said.split("\n") if l.startswith("FAIL")), "")[:150] if code else "NOT NOTICED" if code == 0 else "does not build: " + said[:400]))
                ok = ok and bool(code)
    print("test_speed_fx_glue: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
