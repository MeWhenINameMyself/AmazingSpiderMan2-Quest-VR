# vr/grapple_play.inl as it is (item 104) in the people's stand-in game (tests/grapple_glue_test.cpp), and mutations.
# Usage: python -I tools/test_grapple_glue.py [quick]
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
rd = lambda p: p.read_text(encoding="utf-8")
TASM, INL, PROPS = rd(VR / "tasm2vr.cpp"), rd(VR / "grapple_play.inl"), rd(VR / "props.cpp")


def cut(a, b="\n}\n"):
    i = TASM.index(a)
    return TASM[i:TASM.index(b, i) + len(b)]


CUT = "\n".join([cut("struct WorldMap {", "\n};\n"), cut("void map_dir("), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("), cut("bool arm_world_way("),
                 cut("void rotation_of("), cut("Pose relative_to_anchor("), cut("Mat4 leveling("), cut("Mat4 eye_from_base("), cut("Mat4 eye_correction("),
                 cut("void camera_position("), cut("WorldFromRoom overlay_world() {"), cut("Vec3 room_of("), cut("void world_of(")])
i = PROPS.index("void put(")
PUT = "static " + PROPS[i:PROPS.index("\n}\n", i) + 3]
j = PROPS.index("void prop_place(")
PUT += PROPS[j:PROPS.index("\n\n", j) + 1]
people = rd(ROOT / "tests/people_glue_test.cpp")
for a, b in (("int main() {\n    g.open();\n    g_host.cpu_call = &cpu_call;\n    pg::g_more = &more;\n    third_person();", "int people_glue_main() {\n    third_person();"),
             ("struct { struct { bool live() const { return false; } } rope; } g_phys[2];", "struct PhysWeb { WebRope rope; bool by_grip = false, placed = true, cut = false; struct { bool on = false; } launch; } g_phys[2];"),
             ("struct { bool on = false, near_it = false; } g_take[2];", "struct WebTake { bool on = false, near_it = false; } g_take[2];"),
             ('#include "vr/web_strand.h"\n', '#include "vr/engine_camera.h"\n#include "vr/web_strand.h"\n#include "vr/web_swing.h"\n')):
    assert people.count(a) == 1, a
    people = people.replace(a, b)


def run(tag, inl):
    src = {"vr/people_hold.cpp": rd(VR / "people_hold.cpp"), "vr/enemy_hurt.cpp": rd(VR / "enemy_hurt.cpp"), "glue_cut.h": CUT, "props_cut.h": PUT, "people_glue_test_inl.h": people,
           "vr/grapple_play_inl.h": inl}
    exe, why = build_game(ROOT, "grapple_glue_test", src, "grapple_glue_" + tag, ["-I", str(ROOT / "tests"), "-DTVR_PEOPLE_INL=\"vr/people_play.inl\"", "-DTVR_GRAPPLE_INL=\"vr/grapple_play_inl.h\""])
    if exe is None:
        return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, r.stdout


code, said = run("now", INL)
print(said.strip()[-5000:])
bad = code != 0
if len(sys.argv) > 1:
    raise SystemExit(bad)
MUT = [("world", "gun.tip = room_of(w, g.tip_w[h]);", "static_cast<void>(room_of(w, g.tip_w[h]));"),
       ("menus", "in.may = play && w.valid && !busy && !by_hand;", "in.may = (play || true) && w.valid && !busy && !by_hand;"),
       ("climbs", "!busy && !by_hand;", "!busy;"), ("fight", "g_claims.mine(claims::kTrigSwing, h)", "true"), ("dropped", "&& !dropped &&", "&& (!dropped || true) &&"),
       ("wrist", "const Vec3 muzzle = grapple::muzzle_of(at, size)", "const Vec3 muzzle = grip.position"), ("hero", "if (g_first_person) {\n        if (g_frame_hands_valid", "if (true) {\n        if (g_frame_hands_valid"),
       ("one", "in.may = play && g_first_person && g_physics_on && !player_fighting();", "in.may = play && g_first_person && g_physics_on;"),
       ("edge", "if (!over || !p.rope.live()) continue;", "if (!p.rope.live()) continue;"), ("again", "s_pull.done();", "s_pull.on = false;"),
       ("always", "g_grapple = who != nullptr && who->grapples();", "g_grapple = true;"), ("fingers", "g_grapple_in[h] = gun.here();", ""),
       ("glide", " || g_cape_fist[h]);", ");"), ("lent", "in.line = grapple::kFlies, in.tip = in.muzzle", "in.tip = in.muzzle"), ("motor", "g_gr.hauls = true;", ""), ("motor_on", "    g_gr.hauls = false;\n", "")]
for tag, a, b in MUT:
    assert INL.count(a) == 1, tag
with ThreadPoolExecutor(2) as pool:
    answers = list(pool.map(lambda m: run("m_" + m[0], INL.replace(m[1], m[2])), MUT))
for (tag, a, b), (code, said) in zip(MUT, answers):
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:300])))
    bad |= not code
print("test_grapple_glue: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
