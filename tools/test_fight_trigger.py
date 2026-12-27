# 1.0.1 (review98): what a trigger does in a fight, tap and hold, through the real code in the frame's real order (tests/fight_trigger_test.cpp:
# people_play.inl, fight_long_asks, engage_asks, claims_trigger, configure_motion and the room's maps cut out of tasm2vr.cpp, motion.cpp,
# people_hold.cpp, enemy_hurt.cpp), its options' defaults, and mutations. Usage: python -I tools/test_fight_trigger.py [quick]
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
read = lambda n: (VR / n).read_text(encoding="utf-8")
FILES = {n: read(n) for n in ("tasm2vr.cpp", "claims_play.inl", "people_play.inl", "people_play.h", "ability_play.inl", "no_webs_play.inl", "no_webs.h", "claims.h", "people_hold.cpp", "people_hold.h", "enemy_hurt.cpp", "motion.cpp", "web_hold.h")}


def cut(text, a, b="\n}\n"):
    i = text.index(a)
    return text[i:text.index(b, i) + len(b)]


def build(tag, files):
    t = files["tasm2vr.cpp"]
    glue = "\n".join([cut(t, "struct WorldMap {", "\n};\n"), cut(t, "void map_dir("), cut(t, "struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut(t, "bool arm_world("), cut(t, "bool arm_world_way("),
                      cut(t, "void rotation_of("), cut(t, "Pose relative_to_anchor("), cut(t, "Mat4 leveling("), cut(t, "Mat4 eye_from_base("), cut(t, "Mat4 eye_correction("),
                      cut(t, "void camera_position("), cut(t, "WorldFromRoom overlay_world() {"), cut(t, "Vec3 room_of(")])
    trigger = "\n".join([cut(t, "void configure_motion() {"), cut(t, "void world_of("), "int g_engage_known = 0;", cut(t, "void engage_asks("),
                         cut(t, "Vec3 g_foes[16];", "long g_long_webs[4] = {};"), cut(t, "void fight_long_asks("), cut(files["claims_play.inl"], "claims::TriggerFacts claims_trigger(")])
    src = {"vr/people_hold.cpp": files["people_hold.cpp"], "vr/enemy_hurt.cpp": files["enemy_hurt.cpp"], "vr/motion.cpp": files["motion.cpp"], "vr/people_play.h": files["people_play.h"],
           "vr/people_hold.h": files["people_hold.h"], "vr/web_hold.h": files["web_hold.h"], "glue_cut.h": glue, "trigger_cut.h": trigger, "vr/people_play_inl.h": files["people_play.inl"],
           "vr/ability_play_inl.h": files["ability_play.inl"], "vr/no_webs_play_inl.h": files["no_webs_play.inl"], "vr/no_webs.h": files["no_webs.h"], "vr/claims.h": files["claims.h"]}
    cam = ", cam" if "void fight_long_asks(MotionInput& in, const quest::FrameInfo& fi, const glx::Camera& cam" in t else ""
    return build_game(ROOT, "fight_trigger_test", src, "ftrig_" + tag, ["-DTRIGGER_CAM=" + cam, "-DTVR_PEOPLE_INL=\"vr/people_play_inl.h\""])


def run(tag, files):
    exe, why = build(tag, files)
    if exe is None:
        return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=160)
    return r.returncode, r.stdout + r.stderr


code, said = run("now", FILES)
print(said.strip()[-9000:])
bad = code != 0
if len(sys.argv) > 1: raise SystemExit(bad)
MUTATIONS = [
    ("map_long", "tasm2vr.cpp", "on ? room_before_step(fi, cam) : WorldFromRoom{}", "((void)cam, on) ? overlay_world() : WorldFromRoom{}"),
    ("map_engage", "tasm2vr.cpp", "    const WorldFromRoom w = room_before_step(fi, cam);\n    const int n = w.valid ? near_enemies", "    const WorldFromRoom w = ((void)cam, overlay_world());\n    const int n = w.valid ? near_enemies"),
    ("early_pull", "people_play.h", "if (now_pulled || s.early > 0) s.early = std::max(s.early, back);", "if (now_pulled && i.tap_held) s.early = back;"),
    ("early_tap", "people_play.h", "if (i.tap_held && (s.early > 0 || closes || reeled)) {", "if (s.early > 0 || closes || reeled) {"),
    ("hand_eaten", "people_play.h", "                if (i.tap_held && s.shown == 0 &&", "                if (!i.tap_held) return;\n                if (i.tap_held && s.shown == 0 &&"),
    ("beside", "people_play.h", "in.fight ? kBeside : 0.0f", "0.0f"),
    ("seen_on_him", "people_play.h", "                    s.shown = s.target;\n", ""),
    ("drawn_back", "motion.cpp", "!theirs && !m_tap_drawn[h] && long_aim", "!theirs && long_aim"),
    ("long_is_a_swing", "people_play.inl", " && mev.web_long[h] == 0;", ";"),
    ("wrap_first", "people_play.inl", " && !(in.fight && fight_wrap_offered(h));", ";"),
    ("webless_shoots", "ability_play.inl", "a.eat[h] = w == claims::kTrigBomb || w == claims::kTrigStrike ||", "a.eat[h] = w == claims::kTrigBomb ||"),
    ("webless_nothing", "claims.h", "(f.fight || (f.engage && f.at_engage)), kTrigStrike);", "false, kTrigStrike);"),
    ("webless_yanks", "people_play.inl", '(g_settings.people_yank || given("reel")) && !g_webless', '(g_settings.people_yank || given("reel"))'),
    ("webless_no_hold", "people_play.inl", "        i.takes = no_webs_takes(h, i.trigger, now);\n", ""),
    ("webless_holds_at_once", "no_webs_play.inl", "now - k.at >= no_webs::Hand::kHold", "now - k.at >= 0.0"),
    ("webless_for_good", "ability_play.inl", "g_webless = who != nullptr && !who->webs && !g_settings.webs_for_all && lent == 0;", "g_webless = who != nullptr && !who->webs && lent == 0;"),
    ("hold_later", "motion.cpp", "now - m_tap_since[h] > web_taps::kHold) {", "now - m_tap_since[h] > web_taps::kHold + 0.1) {"),
    ("hold_sooner", "motion.cpp", "now - m_tap_since[h] > web_taps::kHold) {", "now - m_tap_since[h] > web_taps::kHold - 0.1) {"),
]
for tag, name, a, b in MUTATIONS:
    assert FILES[name].count(a) == 1, "%s: %d times" % (tag, FILES[name].count(a))
    code, said = run("m", {**FILES, name: FILES[name].replace(a, b)})
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:400])), flush=True)
    bad |= not code
print("test_fight_trigger: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
