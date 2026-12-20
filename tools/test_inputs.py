# 0.6.9 (session 56, inputs): the owner's input items on the PC. Builds tests/input_guard_test.cpp (vr/input_guard.h: A the
# cutscene's Skip by the pointer; B nothing held across a change of the scene, BACK only from a B pressed in a menu, the last
# presses, the Menu button in a fight) and runs it; then checks what tasm2vr.cpp and motion.cpp, which no PC test builds whole,
# do with it, and the texts (Controls list, hints, what's new).
# Usage: python -I tools/test_inputs.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def block(text, start, end):
    i = text.find(start)
    if i < 0:
        return ""
    j = text.find(end, i + len(start))
    return text[i:j if j >= 0 else len(text)]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    motion = (ROOT / "src/native/vr/motion.cpp").read_text(encoding="utf8")
    motion_h = (ROOT / "src/native/vr/motion.h").read_text(encoding="utf8")
    if '#include "vr/input_guard.h"' not in cpp:
        return ["tasm2vr.cpp does not use vr/input_guard.h"]
    # A: the Skip
    skip = block(cpp, "const SkipOut so = g_cine_skip.update(si);", "in.scene_changed")
    for want in ("g_start_until = now + kSkipStart;", "fi.controls.menu = true;", "g_menu_cause.set(", 'LOGI("vr: a trigger in a cutscene',
                 'LOGI("vr: 0.5 s after the Skip\'s Start the cutscene'):
        if want not in skip:
            bad.append("A: the Skip: not there: " + want)
    si = block(cpp, "SkipIn si;", "const SkipOut so")
    for want in ("si.cutscene = (g_cine_3d || cine.screen) && !taps_up;", "si.on_panel = ptr_now && (g_skip_known ? g_skip_rules && g_skip_button.takes(g_pointer_hand, g_skip_in)",
                 "si.press = ptr_now && pointer_trigger;"):
        if want not in si:
            bad.append("A: the Skip's input: not there: " + want)
    if "s_hud_taps_logged" in cpp:
        bad.append("A: the HUD taps' log is still capped at 20 (every press must be logged)")
    pt = block(cpp, "bool pointer(JNIEnv* env, const quest::FrameInfo& fi,", "\n}\n")
    for want in ('LOGI("vr: the pointer\'s press (the %s trigger) at %.2f, %.2f %s (%s)"', "const bool lost = !fi.hand_valid[hand] || !hit.plane;",
                 "touch_at(env, down && !lost && (hit.hit || g_touch_down), hit.u, hit.v, hand);"):
        if want not in pt:
            bad.append("A/B: pointer(): not there: " + want)
    if "out.plane = true;" not in block(cpp, "PointerHit point_at(", "\n}\n"):
        bad.append("B: point_at does not say whether the ray met the panel's plane")
    # B: the scene, the game's buttons, BACK, the pointer in menus, the last presses, the fight's Menu
    gp = block(cpp, "MotionEvents gamepad(JNIEnv* env, const quest::FrameInfo& fi, const MotionInput& in) {", "\n}\n")
    for want in ("g_pad_spent.filter(out.value, in.scene_changed)", "g_back_edge.update(b, in.menus, in.scene_changed)",
                 "g_presses.add(in.now, pad_name(code));"):
        if want not in gp:
            bad.append("B: gamepad(): not there: " + want)
    if "if (in.menus && b && !g_back_down)" in gp:
        bad.append("B: gamepad(): B held from play still becomes BACK in a menu")
    if "in.scene_changed = g_scene_key.step(false, (menus ? 1 : 0) | (g_cine_3d || cine.screen || cine_wait ? 2 : 0));" not in cpp:
        bad.append("B: the frame does not tell the motion when the scene changed")
    if cpp.count("g_scene_key.step(true, 0);") != 2:
        bad.append("B: the VR options and the game unfocused must both make the first frame back a change")
    menu_ptr = block(cpp, "if (!three_d && !cine_wait && fi.views_valid && !taps_up) {", "} else if (three_d")
    if "if (!ptr_menu_was) {" not in menu_ptr or "g_ptr_menu_was = true;" not in menu_ptr:
        bad.append("B: the pointer in a menu: a trigger held as it came is a touch")
    if 'LOGI("vr: ... the port\'s presses in the last 2 s before it: %s"' not in cpp:
        bad.append("B: the pause opened by the game itself does not list the last 2 s of presses")
    mb = block(cpp, "void menu_button(JNIEnv* env, quest::FrameInfo& fi, double now, bool busy) {", "\n}\n")
    for want in ("gin.fight = g_menu_fight && !g_opts_shown;", 'g_menu.hint("hint_menu_fight_069"', 'g_presses.add(now, "the Menu button");'):
        if want not in mb:
            bad.append("B: menu_button: not there: " + want)
    if "g_menu_fight = !menus && g_was_3d && !engine_camera_play_held() && fight;" not in cpp:
        bad.append("B: the frame does not tell the Menu button of a fight")
    if not re.search(r"bool scene_changed = false;", motion_h):
        bad.append("B: motion.h MotionInput has no scene_changed")
    for want in ("if (in.scene_changed) {", "m_trig_spent[h] = true;", "if (c.a) m_a_scene = true;",
                 "if (m_a_scene) c.a = false;", "constexpr double kSettle = 0.15;",
                 "const double settle = m_s.settle ? kSettle : 0.0;", "now - t.found_at >= settle", "now - m_head_found >= settle"):
        if want not in motion:
            bad.append("B: motion.cpp: not there: " + want)
    # the texts
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    hints = (ROOT / "assets/hints.txt").read_text(encoding="utf8")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    for line in (r"^Skip a cutscene \|.*pull the trigger", r"^Pause menu in a fight \|.*Hold Menu a moment", r"^Nothing held over \|"):
        if not re.search(line, controls, re.M):
            bad.append("assets/controls.txt: no line " + line)
    for want in ("pull the trigger on it to skip (or tap Menu).",
                 "In a fight a quick tap of Menu does not pause"):
        if want not in hints:
            bad.append("assets/hints.txt: not there: " + want)
    first = (news[re.search(r"^0\.6\.9:", news, re.M).start():] if re.search(r"^0\.6\.9:", news, re.M) else "").split("\n\n")[0]  # (0.6.10 vis67: a newer block stands over 0.6.9's)
    if not first.startswith("0.6.9") or "Skip did not answer the pointer" not in news or "No input by accident or left over" not in news:
        bad.append("assets/whats_new.txt: 0.6.9 does not tell the Skip and the inputs held over")
    return bad


def phone_checks(bad):
    # 0.6.9 (inputs I): the finger itself taps the phone, no dot under it, the finger stopped on the glass
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    def need(text, what):
        if text not in src:
            bad.append("tasm2vr.cpp: " + what)
    need("phone_touch(glass, spec, tip, was, g_phone_tip_prev_ok ? &prev : nullptr, curl)", "phone_finger: swept, a pointing finger only")
    need("g_phone_slop.apply(t.down, t.u, t.v, spec.screen_w, spec.screen_h);", "the slop on the phone's touches")
    need("g_phone_finger_stop.step(phone_glass, phone_spec_here,", "the finger stopped on the glass")
    need("haptic(o, 0.2f, 0.018f, kFeelMenu);  // 0.6.9 (inputs I): a short light tick", "the tap's tick")
    for name in ("phone_screen_frame", "poke"):
        i = src.find("\n" + ("void " if name != "poke" else "bool ") + name + "(")
        j = src.find("\n}\n", i)
        body = src[i:j]
        if i < 0:
            bad.append("tasm2vr.cpp: no " + name)
            continue
        fin = body.find("if (t.over || t.down)") if name == "phone_screen_frame" else 0
        end = body.find("} else if (on)", fin) if name == "phone_screen_frame" else len(body)
        if "layers.dot = true" in body[fin:end]:
            bad.append("tasm2vr.cpp: %s still draws a dot under the finger" % name)


def zip_checks(bad):
    # 0.6.9 (inputs J): the zip in the air grows with the pull (swing_physics.h ZipGrow), begun as it is given
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for text, what in (("g_zip_grow[h].begin(now, y, speed, g_settings.zip_strength);", "the zip's growth begun with the zip"),
                       ("const float more = g_zip_grow[h].step(now,", "the zip's growth stepped while the web is held"),
                       ("speed = air ? boost_speed(y, g_settings.zip_strength) : zip_speed(y, g_settings.zip_strength);",
                        "the zip's size from the yank's strength")):
        if text not in src:
            bad.append("tasm2vr.cpp: " + what)


def main():
    if not CLANG.is_file():
        sys.exit("test_inputs: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "input_guard_test.exe"
    if subprocess.run([str(CLANG)] + FLAGS + ["-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                                              str(ROOT / "tests/input_guard_test.cpp"), "-o", str(exe)]).returncode != 0:
        print("FAIL test_inputs: the build of tests/input_guard_test.cpp failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    phone_checks(bad)
    zip_checks(bad)
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_inputs: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
