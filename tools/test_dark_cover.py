# 0.6.10 (vis67) the calm place under the game's black pictures (the owner's rule: never black; his 0.6.9 log 19 at 45.594:
# the opening of the game's first cutscene black dot for dot for about 5 s, in every log with counts). Three parts:
#  1. tests/dark_cover_test.cpp: vr/dark_cover.h, the frame's loop with the counts as tasm2vr.cpp runs them;
#  2. tests/dark_cover_gl_test.cpp: vr/dark_cover_gl.h, the pass on a real OpenGL ES 3 driver (ANGLE, as
#     tools/test_gl_stereo.py finds it), dot for dot, and the headset's composite over the calm place;
#  3. the wiring in tasm2vr.cpp (which no PC test builds), the option in both menus, and the log lines.
# Usage: python -I tools/test_dark_cover.py     Exit 0 when every case holds (part 2 skipped, said so, with no ANGLE here).
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def block(text, start, end):
    i = text.find(start)
    if i < 0:
        return ""
    j = text.find(end, i + len(start))
    return text[i:j if j >= 0 else len(text)]


def pure():
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "dark_cover_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-I", str(ROOT / "src/native"), str(ROOT / "tests/dark_cover_test.cpp"),
           "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_dark_cover: tests/dark_cover_test.cpp did not build")
        return False
    return subprocess.run([str(exe)], timeout=300).returncode == 0


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_dark_cover: the GL part SKIPPED, nothing tested there: no %s" %
              ("ANGLE (libEGL.dll, libGLESv2.dll, vk_swiftshader.dll; or set ANGLE_DIR)" if angle is None
               else "GLES headers (%s)" % gs.HEADERS))
        return True
    out = ROOT / "build/tests/dark_cover"
    inc = out / "gles_include"
    inc.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "dark_cover_gl_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-g", "-Wno-language-extension-token", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-I", str(ROOT / "src/native"), "-isystem", str(inc),
           str(ROOT / "tests/dark_cover_gl_test.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_dark_cover: the GL test's build failed")
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    try:
        return subprocess.run([str(exe)], env=env, timeout=600).returncode == 0
    except subprocess.TimeoutExpired:
        print("test_dark_cover: the GL test did not end in 10 minutes")
        return False


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ('#include "vr/dark_cover.h"', '#include "vr/dark_cover_gl.h"', "DarkCover g_dark;", "DarkCoverGl g_dark_gl;"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    # the counts: each told to the cover before the watch, as they come; the pace four a second while it covers or doubts,
    # and in a cutscene around him
    dots = block(cpp, "void eyes_dots(const unsigned tex[2], const int w[2], const int h[2], int draws, double now) {", "\n}\n")
    # (0.6.10 rev67b: counted only with the calm place made: never "shown behind them" in the log when it could not be)
    for want in ("const DarkCover::Event dv = g_dark.count(black, now);",
                 "if (g_settings.dark_stage && g_headset->backdrop_ready() && g_dots_frame >= g_dark_from) {",
                 "g_dots_next = std::min(g_dots_next, now + dots_every());", "g_dots_next = now + dots_every();",
                 "the menus' calm place shown behind them", "the game's picture is drawn"):
        if want not in dots:
            bad.append("eyes_dots: not there: " + want)
    if dots.find("g_dark.count(black, now)") > dots.find("g_eye_guard.count(black, g_dots_scene, now)"):
        bad.append("eyes_dots: the cover told after the watch")
    every = block(cpp, "double dots_every() {", "\n}\n")
    if "g_settings.dark_stage && g_headset->backdrop_ready() ? std::min(g_eye_guard.count_every(), DarkCover::kEvery)" \
            not in every:
        bad.append("dots_every: the counts not four a second with the calm place under black pictures")
    # the watch given only the counts begun at its own pace (it judges as before)
    for want in ("g_dots_guard ? g_eye_guard.count(black, g_dots_scene, now) : EyeGuard::Event::kNone",
                 "if (g_dots_guard) g_guard_next = std::min(g_guard_next, now + g_eye_guard.count_every());",
                 "g_dots_guard = now >= g_guard_next;", "if (g_dots_guard) g_guard_next = now + g_eye_guard.count_every();"):
        if want not in dots:
            bad.append("eyes_dots: the watch's own pace: not there: " + want)
    # the 3D frame: assumed after the calm place alone, counted at once; the step after the count, fresh only for a drawn
    # picture; the pass after everything is drawn on the eyes (the phone too), the calm place under them see-through, the
    # smoother motion off, no snapshot of a covered picture
    three = block(cpp, "const bool dark_allowed = g_settings.dark_stage && g_headset->backdrop_ready();",
                  "// the HUD: it follows the gaze lazily")
    for want in ("if (dark_allowed && !g_prev_3d && g_prev_stage_only) {", "g_dark.assume(now);", "g_dark_from = g_frames;",
                 "g_dots_next = now;",
                 "eyes_dots(eye_tex, eye_w, eye_h,",
                 "const float dark_a = g_dark.step(dark_allowed, res.drew && !selfie_frame, now, dt, &dark_stale);",
                 "g_dark_yaw = quest::tracking_yaw(fi.head.orientation);",
                 "if (!g_prev_3d) g_dark.opens();",  # 0.6.11: a scene's opening
                 "if (!g_dark.on && g_dark.black_run == 0 &&",  # (0.6.11: no snapshot of a film's black either)
                 "(!g_snap_valid || ++g_snap_tick % 8 == 0 || g_phone_state == kPhoneGame)) keep_snapshot(fi);",
                 "passed += g_dark_gl.pass(eye_tex[e], eye_w[e], eye_h[e], dark_a) ? 1 : 0;", "bd.yaw = g_dark_yaw;",
                 "g_headset->show_backdrop(bd, passed == 2);", "if (g_warp_on && !g_dark.on) {", "g_warp.none();"):
        if want not in three:
            bad.append("the 3D frame: not there: " + want)
    order = [three.find(w) for w in ("g_dark.assume(now);", "eyes_dots(eye_tex", "g_dark.step(", "g_overlay.draw_eye(ov",
                                     "g_phone_gl.draw_eye(pd", "g_dark_gl.pass(", "g_warp.frame(")]
    if -1 in order or order != sorted(order):
        bad.append("the 3D frame: not in order (assumed, counted, stepped, the overlay, the phone, the pass, the motion)")
    # (0.6.10 rev67b) an assumed cover keeps the calm place where the frame before showed it: assume() sets `on` before
    # dark_was is read, so the head's yaw is never taken for it (the calm place jumped round to an old turn as 3D began)
    assumed = block(three, "if (dark_allowed && !g_prev_3d && g_prev_stage_only) {", "\n            }\n")
    if "g_dark.assume(now);" not in assumed or "g_dark_yaw = g_stage_yaw;" not in assumed or \
            assumed.find("g_dark_yaw = g_stage_yaw;") < assumed.find("g_dark.assume(now);"):
        bad.append("the 3D frame: a cover assumed as 3D begins does not keep the calm place's turn (g_dark_yaw = g_stage_yaw)")
    if "float g_stage_yaw = 0;" not in cpp:
        bad.append("tasm2vr.cpp: no g_stage_yaw (the turn the menus' calm place was shown at)")
    stage = block(cpp, "            if (g_settings.menu_room) {\n                quest::BackdropLayer bd;",
                  "g_headset->show_backdrop(bd, faded == 2);")
    if "bd.yaw = quest::tracking_yaw(screen.orientation);\n                g_stage_yaw = bd.yaw;" not in stage:
        bad.append("the menus' frame: the calm place's turn not kept for the cover (g_stage_yaw = bd.yaw)")
    # (0.6.10 rev67b) a new GL context: the pass's framebuffer, program and vertex array made again (the old names may be
    # the game's own in the new context), as every other GL object of the port's; the pause snapshot's fading edges too
    init = block(cpp, "void j_init_gl(JNIEnv* env, jclass cls) {", "\n}\n")
    for want in ("g_dark_gl = DarkCoverGl{};", "g_snapfade_prog = g_snapfade_vao = 0;", "g_snapfade_failed = false;"):
        if want not in init:
            bad.append("j_init_gl: a new GL context does not reset: " + want)
    end = block(cpp, "g_headset->finish_frame(eyes, eyes_still, panel);", "g_dark.step(false, false, now, 0.0f);") + \
        "g_dark.step(false, false, now, 0.0f);"
    for want in ("g_prev_3d = three_d && eyes;", "g_prev_stage_only = !eyes && g_settings.menu_room && g_headset->backdrop_ready();",
                 "if (!three_d || !fi.should_render) g_dark.step(false, false, now, 0.0f);"):
        if want not in end:
            bad.append("after the frame: not there: " + want)
    hold = block(cpp, "bool hold_frame(JNIEnv* env, const quest::FrameInfo& fi) {", "\n}\n")
    if "g_dark_gl.pass(tex, w, h, g_dark.alpha)" not in hold or "g_headset->show_backdrop(bd, dark_eyes == 2);" not in hold:
        bad.append("hold_frame: a held frame while covered shows the black picture")
    if "the game's black pictures these 10 s (option dark_stage %s)" not in cpp or "g_dark.told();" not in cpp:
        bad.append("tasm2vr.cpp: no 10 s line of the calm place under the black pictures")
    if "the calm place under the eyes' pictures (option dark_stage): %s, %d of 2 eyes weighted" not in cpp:
        bad.append("tasm2vr.cpp: what ran (the pass or the coverage-only way) not told")
    if "the calm place under the eyes' pictures given back: no count of them" not in cpp:
        bad.append("tasm2vr.cpp: a cover given back for want of counts not told")
    # the option: the launcher and the headset's menu, the same key, On
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    if not re.search(r'static final Option DARK_STAGE = new Option\(VIEW, "dark_stage", "Never a black world",.*?Store\.VR, "1", '
                     r'ON_OFF, ONE_ZERO\);', java, re.S):
        bad.append("Options.java: no option dark_stage (On)")
    if not re.search(r"List<Option> ALL = Arrays\.asList\([^;]*\bDARK_STAGE\b", java):
        bad.append("Options.java: dark_stage not in ALL (the launcher and the headset's menu)")
    st = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    sh = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    if 'b("dark_stage", s.dark_stage);' not in st or "bool dark_stage = true;" not in sh:
        bad.append("settings: dark_stage not read, or not On by default")
    # the cutscene's wait: the log says what is shown (the calm place since 0.6.9, black only without it)
    if "the cutscene waits for the game's projection (black) before it is shown around him" in cpp:
        bad.append("tasm2vr.cpp: the cutscene's wait still told as black")
    if "\"the menus' calm place (a cutscene waiting for the game's projection)\"" not in cpp:
        bad.append("tasm2vr.cpp: the picture's mode 6 still told as black when the calm place shows")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_dark_cover: no clang++ at %s" % LLVM)
    ok = wiring()
    ok = pure() and ok
    ok = gl() and ok
    print("test_dark_cover: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
