# 0.6.8 (move44, move46): no menu opens by accident in 3D play. Builds tests/menu_guard_test.cpp (vr/menu_guard.h: the Menu
# button's press judged while he is busy, the controller's speed, the HUD minimap's square, what opened a menu) for the PC
# and runs it; then checks what tasm2vr.cpp, which no PC test builds, does with it: every way into a menu in play guarded,
# and the one log line naming what opened one. (A in a fight is never the skill button: tests/pad_asks_test.cpp.)
# Usage: python -I tools/test_menu_guard.py     Exit 0 when every case holds.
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
    if '#include "vr/menu_guard.h"' not in cpp:
        return ["tasm2vr.cpp does not use vr/menu_guard.h"]
    # the Menu button: judged by the guard, a refusal felt and told, busy as the guard needs it
    mb = block(cpp, "void menu_button(JNIEnv* env, quest::FrameInfo& fi, double now, bool busy) {", "\n}\n")
    for want in ("g_menu_guard.update(gin)", "gin.busy = busy && !g_opts_shown;", "gin.grip = fi.controls.left_grip;",
                 "gin.speed = g_hand_speed[0].speed();", "g.press == kMenuRefused", "clip(0, now,", "g.press == kMenuOptions",
                 "g.press == kMenuPause", "g_start_until = now + 0.1;", 'g_menu_cause.set('):
        if want not in mb:
            bad.append("menu_button: not there: " + want)
    if "g_menu_button_since" in cpp:
        bad.append("tasm2vr.cpp: the Menu button still judged by its own old timer, beside the guard")
    frame = block(cpp, 'mark("vr: the Menu button (the VR options)");', "const QuickActions qa")
    for want in ("g_hand_speed[h].update(fi.hand_valid[h], fi.hand_grip[h].position, now)", "!engine_camera_play_held()",
                 "in_combat(now) || player_fighting()", "climb_held(0) || climb_held(1)", "g_body_state == kMoveSwinging",
                 "g_body_state == kMoveAir", "g_phys[0].rope.live()", "menu_button(env, fi, now, busy)"):
        if want not in frame:
            bad.append("the frame's busy for the Menu button: not there: " + want)
    # the HUD pointer in 3D play: a trigger held as it comes is no touch; no touch begins on the minimap
    ta = block(cpp, "void touch_at(JNIEnv* env, bool down, float u, float v, int hand) {", "\n}\n")
    if not re.search(r"if \(down && !g_touch_down && g_ptr_hud_3d && hud_on_minimap\(u, v\)\) \{.*?return;", ta, re.S):
        bad.append("touch_at: a touch may begin on the HUD's minimap in play (the game's pause)")
    pt = block(cpp, "bool pointer(JNIEnv* env, const quest::FrameInfo& fi,", "\n}\n")
    if "const bool down = g_trigger_down[hand] && !g_ptr_stale[hand] &&" not in pt or "g_ptr_stale[h] = false;" not in pt:
        bad.append("pointer: a trigger held as the pointer came is a touch")
    hud = block(cpp, "} else if (three_d && fi.views_valid && (engine_camera_play_held() || g_cine_3d || (asks_now.dialog && !player_fighting()))",
                "} else {")
    for want in ("if (!hud_ptr_was) {", "g_ptr_stale[h] = (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) > 0.35f;",
                 "g_ptr_hud_3d = true;", "g_ptr_hud_3d = false;"):
        if want not in hud:
            bad.append("the HUD pointer in play: not there: " + want)
    # the phone taken while busy only by a hand that slowed at the hip
    ph = block(cpp, "void phone_frame(JNIEnv* env, const quest::FrameInfo& fi, bool three_d, bool menus, double now) {", "g_phone_held = true;")
    if "g_hand_speed[h].speed() > kPhoneReachMax" not in ph:
        bad.append("phone_frame: an arm swung back past the hip in a swing takes the phone")
    # what opened a menu: every press of the port's that opens one names itself, and the one line as the menus come up
    for where, want in (("the Menu button's tap", "g_menu_cause.set(busy ? \"the Menu button's tap"),
                        ("the phone's game app", 'g_menu_cause.set("the phone (its game app)", now);'),
                        ("the phone closing", 'g_menu_cause.set("the phone closing the game\'s menu (its Start)", now);'),
                        ("the tutorial's minimap card", 'if (a.tutorial == kTutMap) g_menu_cause.set('),
                        ("the pointer's touch on the HUD", "g_menu_cause.set(s_what, now_seconds());"),
                        ("A on the skill button", 'if (mev.skill_pressed) g_menu_cause.set(')):
        if want not in cpp:
            bad.append("what opened a menu: %s does not name itself" % where)
    line = block(cpp, "static bool s_menus_was = true;", "s_menus_was = menus;")
    if not line or "if (menus && !s_menus_was && g_first_3d_at >= 0)" not in line or \
            'LOGI("vr: the game\'s %s opened: by %s (its screen %s)"' not in line or "g_menu_cause.recent(now)" not in line \
            or '"pause menu"' not in line or "the game itself" not in line:
        bad.append("tasm2vr.cpp: no one line naming what opened the game's menu as it comes up in play")
    if cpp.count('LOGI("vr: the VR options opened: by %s", by);') != 1 or "options_open(env, fi, \"the Menu button held 1 s\")" \
            not in cpp or "options_open(env, fi, \"the phone's VR menu\")" not in cpp:
        bad.append("tasm2vr.cpp: the VR options do not say once what opened them")
    # 0.6.10 the menu's card as the menu goes: the flag read again after the step, the card told, never black, the last
    # picture shown again by the headset's layer, the interface counted in the flat pictures
    for where, text, want in (
            ("tasm2vr.cpp", cpp, "g_menu_card.step(card_menu, card_play, res.flat_ui_draws, now);"),
            ("tasm2vr.cpp", cpp, "const bool card_play = card_menu && seen.valid && (!cam.valid || seen.frame != cam.frame) &&"),
            ("tasm2vr.cpp", cpp, "const bool card_hide = card == kCardHide && (eyes || stage) && !load_hold;"),
            ("tasm2vr.cpp", cpp, "const bool card_keep = load_hold || (!card_hide && card != kCardShow);"),
            ("tasm2vr.cpp", cpp, "panel.keep = card_keep;"),
            ("tasm2vr.cpp", cpp, "panel.visible = !cine.black && !cine_wait && !card_hide && (g_first_place.done || !fi.should_render || !fi.views_valid);"),
            ("xr_openxr.cpp", (ROOT / "src/native/xr/xr_openxr.cpp").read_text(encoding="utf8"),
             "(panel.keep && m_targets[kTargetPanel].released)")):
        if want not in text:
            bad.append("%s: the menu's card as the menu goes: not there: %s" % (where, want))
    if cpp.find("g_menu_card.step(") < cpp.find("const glx::FrameResult res = glx::end_frame();"):
        bad.append("tasm2vr.cpp: the menu's card judged before the game's step")
    gl = (ROOT / "src/native/gl/gl_layer.cpp").read_text(encoding="utf8")
    if gl.count("p->ui && count > 0) g_result.flat_ui_draws++;") != 2:
        bad.append("gl_layer.cpp: the interface's draws in a flat picture not counted in both draw calls")
    # the texts: the Controls list and a hint tell the still, open hand
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    hints = (ROOT / "assets/hints.txt").read_text(encoding="utf8")
    if not re.search(r"^Pause menu while you swing, climb, fly or fight \|.*open left hand", controls, re.M):
        bad.append("assets/controls.txt: the pause does not tell of the still, open left hand while busy")
    if "open left hand" not in hints:
        bad.append("assets/hints.txt: no hint tells of the still, open left hand for the pause while busy")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_menu_guard: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "menu_guard_test.exe"
    if subprocess.run([str(CLANG)] + FLAGS + ["-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                                              str(ROOT / "tests/menu_guard_test.cpp"), "-o", str(exe)]).returncode != 0:
        print("FAIL test_menu_guard: the build of tests/menu_guard_test.cpp failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_menu_guard: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
