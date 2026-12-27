# vr/pistol_play.inl and vr/props_play.inl as they are (item 78) in the people's stand-in game (tests/pistol_glue_test.cpp), the calls'
# places in the frame, and mutations. Usage: python -I tools/test_pistol_glue.py [quick]
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
rd = lambda p: p.read_text(encoding="utf-8")
TASM, INL, PROPS = rd(VR / "tasm2vr.cpp"), rd(VR / "pistol_play.inl"), rd(VR / "props.cpp")


def cut(a, b="\n}\n"):
    i = TASM.index(a)
    return TASM[i:TASM.index(b, i) + len(b)]


CUT = "\n".join([cut("struct WorldMap {", "\n};\n"), cut("void map_dir("), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("), cut("bool arm_world_way("),
                 cut("void rotation_of("), cut("Pose relative_to_anchor("), cut("Mat4 leveling("), cut("Mat4 eye_from_base("), cut("Mat4 eye_correction("),
                 cut("void camera_position("), cut("WorldFromRoom overlay_world() {"), cut("Vec3 room_of(")])
i = PROPS.index("void put(")
PUT = "static " + PROPS[i:PROPS.index("\n}\n", i) + 3]
j = PROPS.index("void prop_place(")
PUT += PROPS[j:PROPS.index("\n\n", j) + 1]
people = rd(ROOT / "tests/people_glue_test.cpp")
for a, b in (("int main() {\n    g.open();\n    g_host.cpu_call = &cpu_call;\n    pg::g_more = &more;\n    third_person();", "int people_glue_main() {\n    third_person();"),
             ("bool behind_hip(const quest::FrameInfo&, int) { return false; }", "static bool s_hip[2] = {false, false};\nbool behind_hip(const quest::FrameInfo&, int h) { return s_hip[h]; }")):
    assert people.count(a) == 1, a
    people = people.replace(a, b)


def run(tag, inl):
    src = {"vr/people_hold.cpp": rd(VR / "people_hold.cpp"), "vr/enemy_hurt.cpp": rd(VR / "enemy_hurt.cpp"), "glue_cut.h": CUT, "props_cut.h": PUT, "people_glue_test_inl.h": people,
           "vr/pistol_play_inl.h": inl}
    exe, why = build_game(ROOT, "pistol_glue_test", src, "pistol_glue_" + tag, ["-I", str(ROOT / "tests"), "-DTVR_PEOPLE_INL=\"vr/people_play.inl\"", "-DTVR_PISTOL_INL=\"vr/pistol_play_inl.h\""])
    if exe is None:
        return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, r.stdout


def thighs(roster):
    """Each officer's `thigh` in characters.txt against his own model."""
    out = ROOT / "build/tests/thigh_test.exe"
    out.parent.mkdir(parents=True, exist_ok=True)
    c = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                        str(ROOT / "tests/thigh_test.cpp"), "-o", str(out)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return 1, c.stderr[:3000]
    r = subprocess.run([str(out), str(roster)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


bad, said = thighs(ROOT / "assets/roster")
print(said.strip())
code, said = run("now", INL)
print(said.strip()[-4000:])
bad = bool(bad) | (code != 0)
for a, b in (("    pistol_frame(env, fi, cam, play_3d, menus, now, dt);", "    phone_frame(env, fi, play_3d, menus, now);"), ("pistol_draw(fi, cam, props_at,", "g_overlay.draw_eye(ov, eye_tex[e]"),
             ("const bool props_drawn = ", "webs.props = props_drawn"), ("webs.props = props_drawn", "g_warp.frame(*g_headset"), ("g_warp.frame(*g_headset", "props_end(props_drawn);")):
    if TASM.count(a) != 1 or TASM.index(a) > TASM.index(b):
        print("FAIL tasm2vr.cpp: %s before %s" % (a.strip(), b.strip())); bad = True
if len(sys.argv) > 1: raise SystemExit(bad)
MUT = [("full", "if (has) g_hand_full[h] = true;", "if (false) g_hand_full[h] = true;"), ("back", "else if (g.had[h]) g_hand_full[h] = false;", ""), ("menus", "play_3d && !menus &&", "play_3d && static_cast<int>(menus) >= 0 &&"),
       ("hip", "place && !hip && k.valid", "place && k.valid"), ("wall", "wall == 1 ? quest::length(metres(at) - o) : pistol::kReach", "pistol::kReach"),
       ("civ", "k.target >= 0 && !t[k.target].civilian", "k.target >= 0"), ("side", "const int s = side > 0 ? 1 : 0;", "const int s = 1;"), ("off", "g_settings.pistol && who", "who"),
       ("hurt", "no = enemy_hurt::hurt(", "no = 0 * enemy_hurt::hurt(0 * "), ("fast", "k.speed <= claims::HolsterGrip::kSlow) {", "true) {"), ("leg", "g_pistol.on_leg = ok;", "")]
for tag, a, b in MUT:
    assert INL.count(a) == 1, tag
with ThreadPoolExecutor(3) as pool:
    answers = list(pool.map(lambda m: run("m_" + m[0], INL.replace(m[1], m[2])), MUT))
for (tag, a, b), (code, said) in zip(MUT, answers):
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:300])))
    bad |= not code
print("test_pistol_glue: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
