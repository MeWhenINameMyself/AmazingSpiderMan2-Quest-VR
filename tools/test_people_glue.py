# vr/people_play.inl as it is (items 65, 73) with the room's and the camera's maths cut out of tasm2vr.cpp, the real people_hold.cpp and
# enemy_hurt.cpp and the stand-in game (tests/people_glue_test.cpp), its calls' places in the frame, and mutations.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
TASM = (VR / "tasm2vr.cpp").read_text(encoding="utf-8")
INL = (VR / "people_play.inl").read_text(encoding="utf-8")


def cut(a, b="\n}\n"):
    i = TASM.index(a)
    return TASM[i:TASM.index(b, i) + len(b)]


CUT = "\n".join([cut("struct WorldMap {", "\n};\n"), cut("void map_dir("), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("), cut("bool arm_world_way("),
                 cut("void rotation_of("), cut("Pose relative_to_anchor("), cut("Mat4 leveling("), cut("Mat4 eye_from_base("), cut("Mat4 eye_correction("),
                 cut("void camera_position("), cut("WorldFromRoom overlay_world() {"), cut("Vec3 room_of(")])


def run(tag, inl):
    src = {"vr/people_hold.cpp": (VR / "people_hold.cpp").read_text(encoding="utf-8"), "vr/enemy_hurt.cpp": (VR / "enemy_hurt.cpp").read_text(encoding="utf-8"),
           "glue_cut.h": CUT, "vr/people_play_inl.h": inl}
    test = (ROOT / "tests/people_glue_test.cpp").read_text(encoding="utf-8")
    assert '#include "vr/people_play.inl"' in test
    exe, why = build_game(ROOT, "people_glue_test", src, "pglue_" + tag, ["-DTVR_PEOPLE_INL=\"vr/people_play_inl.h\""])
    if exe is None:
        return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, r.stdout


code, said = run("now", INL)
print(said.strip()[-4000:])
bad = code != 0
# the calls' places: before whatever looks at a grip or a trigger; the haptics before the clips; the web after his own
for a, b in (("    people_frame(env, fi, cam, play_3d, menus, now, dt);", "    phone_frame(env, fi, play_3d, menus, now);"), ("        claims_told(mev, in, now);", "        people_heard(mev, "),
             ("    people_told(env, now, dt);", "    clips_frame(now, fi.frame_seconds);"), ("phys_web_strands(ov, now, dt);", "    people_draw(ov, fi, seen, ")):
    if TASM.count(a) != 1 or TASM.count(b) != 1 or TASM.index(a) > TASM.index(b):
        print("FAIL tasm2vr.cpp: %s before %s" % (a.strip(), b.strip())); bad = True
if len(sys.argv) > 1: raise SystemExit(bad)
for tag, a, b in [("axis", "{-cam.forward * g_proj_y, g_proj_y, -cam.forward}", "{1, 1, 1}"), ("shoulder", "1.62f * a.scale", "0.0f"), ("full", "if (out.full[h]) g_hand_full[h] = true;", "if (out.full[h]) (void)0;"),
                  ("back", "else if (p.had[h]) g_hand_full[h] = false;", ""), ("menus", "play_3d && !menus &&", "play_3d && static_cast<int>(menus) >= 0 &&"), ("given", "return g_settings.powers && has(word) && ", "return false && "), ("reels", "in.reels = reels;", "in.reels = reels && in.now < 0;"),
                  ("bite_holds", " || (eats && (given(\"eat\") || g_settings.power_mix[powers::mix_index(\"throw\")] != 0));", ";"),
                  ("off", "in.yank_on = yanks && g_settings.gestures;", "in.yank_on = true;"),
                  ("blood", "    if (g_settings.blood) {\n", "    if (true) {\n"), ("strand", "        ov.web[h] = o;\n", ""), ("level", "leveling(cam, false) * cam.view", "cam.view"),
                  ("bites", "people_hold::show_bites_by(&glx::set_bites), true", "true"), ("stays", "p.strand[h] = people_play::Strand{}, p.known[h]", "p.known[h]"),
                  ("along", "was.hand[h].palm[k] + in.player[k] - was.player[k]", "was.hand[h].palm[k]"), ("set_line", "p.set_at = now + 1.0, people_set(who, yanks, eats, picks);", "p.set_at = now + 1.0;"),
                  ("ten", "    people_ten(now);\n", ""), ("mute", "        if (!ok) TVR_LOG_LIMITED", "        if (false) TVR_LOG_LIMITED")]:
    assert INL.count(a) == 1, tag
    code, said = run("m", INL.replace(a, b))
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:300])))
    bad |= not code
print("test_people_glue: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
