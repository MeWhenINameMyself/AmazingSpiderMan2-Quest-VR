# TASM2 Quest VR 1.0.1 (item 54; the owner: "i still feel quest 3/3s image quality/picture can be much clearer while
# maintaining good performance. so check EVERYTHING you can there"):
# 1. tests/picture_log_test.cpp: vr/picture_log.h, the "1.0.1 picture chain / cost / change / edge" lines.
# 2. tests/clarity3_test.cpp: the Quest 3 / 3S Auto row (foveation at most Medium, 8x anisotropy, headset smoothing,
#    foveation off while the GPU has room), the edge margin (gl/scene_size.h SpareView tight, the guard back to 6), the
#    layer flags with the headset smoothing (xr/xr.h eye_layer_flags), the motion images' size (warp_detail).
# 3. The wiring: the lines logged where they belong, every new option in both menus with the same key, live where it says.
# Usage: python -I tools/test_clarity3.py [tree]   Exit 0 when every case holds.
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if len(sys.argv) > 1 and not sys.argv[-1].startswith("--"):
    ROOT = Path(sys.argv[-1])
# (the tests are this file's own, built against ROOT's sources: pointed at an older tree they fail on what it lacks)
HERE = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
TESTS = ["picture_log_test.cpp", "clarity3_test.cpp"]


def native(tmp):
    if not CLANG.is_file():
        print("FAIL  no clang++ at %s" % CLANG)
        return 1
    fails = 0
    for t in TESTS:
        exe = Path(tmp) / (t[:-4] + ".exe")
        r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I",
                            str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), str(HERE / "tests" / t), "-o",
                            str(exe)], stdin=subprocess.DEVNULL)
        if r.returncode != 0:
            print("FAIL  %s: the build failed (no vr/picture_log.h, or 1.0.0's headers)" % t)
            fails += 1
            continue
        fails += 0 if subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0 else 1
    return fails


def java(tmp):
    classes = Path(tmp) / "clarity3_java"
    classes.mkdir(parents=True)
    stub = HERE / "tests/android_stub/android/content"
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(classes), str(stub / "Context.java"), str(stub / "SharedPreferences.java"),
                        str(JAVA / "Options.java"), str(HERE / "tests/Clarity3JavaTest.java")], stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        print("FAIL  Clarity3JavaTest: the build failed (an option of item 54 missing from Options.java?)")
        return 1
    return 1 if subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(classes),
                                "io.github.moistman42069.tasm2revr.vr.Clarity3JavaTest"],
                               stdin=subprocess.DEVNULL).returncode else 0


def body(text, start):
    i = text.find(start)
    if i < 0:
        return ""
    depth, j = 0, text.find("{", i)
    while j < len(text):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[i:j + 1]
        j += 1
    return text[i:]


def wiring():
    bad = []
    src = ROOT / "src/native"
    rd = lambda p: p.read_text(encoding="utf8").replace("\r\n", "\n") if p.is_file() else ""
    vr, xr, xrh = rd(src / "vr/tasm2vr.cpp"), rd(src / "xr/xr_openxr.cpp"), rd(src / "xr/xr.h")
    gl, glh = rd(src / "gl/gl_layer.cpp"), rd(src / "gl/gl_layer.h")
    sc, sh = rd(src / "vr/settings.cpp"), rd(src / "vr/settings.h")
    want = [
        # piece 1: the lines
        (xrh, "virtual PerfWindow perf_window() const { return {}; }", "xr.h has no perf_window"),
        (xrh, "virtual std::string picture_chain_words() const { return {}; }", "xr.h has no picture_chain_words"),
        (xr, "PerfWindow perf_window() const override { return m_window; }", "the headset gives no window of counters"),
        (xr, "m_window = w;", "performance_report does not keep its window"),
        (xr, "m_window.fps = rate;", "statistics does not add the window's frames a second"),
        (xr, "m_levels_words = std::string(\"CPU \")", "the performance levels taken are not kept for the chain"),
        (glh, "int max_samples();", "gl_layer.h has no max_samples"),
        (gl, "glGetIntegerv(GL_MAX_SAMPLES, &most);\n    return most;", "gl_layer has no max_samples"),
        (vr, '#include "vr/picture_log.h"', "tasm2vr.cpp does not include vr/picture_log.h"),
        (vr, "picture_log_step(three_d);  // 1.0.1 (item 54)", "the picture lines are not stepped each frame"),
        (vr, 'LOGI("vr: %s", picture_chain_line(c).c_str());', "no 1.0.1 picture chain line"),
        (vr, 'LOGI("vr: %s", picture_cost_line(p, w, budget).c_str());', "no 1.0.1 picture cost line"),
        (vr, "if (was != now) LOGI(\"vr: %s\", picture_change_line(option, was, now).c_str());", "no picture change mark"),
        (vr, "LOGI(\"vr: %s\", picture_edge_line(g_edge.short_frames, g_edge.frames, g_pic_short_tight,",
         "no 1.0.1 picture edge line"),
        # piece 3 (R2): the edge margin
        (sh, "int edge_margin = 1;", "settings.h has no edge_margin (Auto the default)"),
        (sc, 'i("edge_margin", s.edge_margin, 0, 1);', "settings.cpp does not read edge_margin"),
        (vr, "g_spare.tight = g_settings.edge_margin == 1 && g_scene_tight && !g_margin_guard.held;",
         "the option does not reach the view (or the view goes tight on a scene not sized for it)"),
        (vr, "tight ? glx::kSpareTight : glx::kSpareStill);\n    g_scene_tight = tight && px.w > 0;",
         "size_scene does not size the scene for the tight view"),
        (vr, "if (g_margin_guard.frame(at_tight, short_now)) {", "no guard over the tight margin"),
        (vr, "Edge margin Auto back to 6 degrees for this run", "the guard's change is quiet (no log line)"),
        (vr, 'g_menu.hint("hint_edge_margin_101",', "the guard's change is quiet (no hint)"),
        (vr, "g_margin_guard.window();", "the guard's window never starts again"),
        (vr, "if (g_settings.edge_margin == 1 && keep.edge_margin != 1) {\n            g_margin_guard.again();",
         "Auto chosen again stays held"),
        # piece 5 (R4): Headset smoothing
        (sh, "int super_sampling = 0;\n    bool super_sampling_auto = true;", "settings.h has no super_sampling (Auto)"),
        (sc, 'i("super_sampling", s.super_sampling, 0, 2);', "settings.cpp does not read super_sampling"),
        (sc, "if (s.super_sampling_auto) s.super_sampling = by.super_sampling;", "Headset smoothing Auto not by the model"),
        (vr, "xs.super_sampling = g_settings.super_sampling;", "the headset not told the smoothing at the start"),
        (vr, "const bool has = g_headset->set_super_sampling(g_settings.super_sampling);", "the smoothing not changed live"),
        (vr, 'g_menu.hint("hint_smoothing_refused_101",', "a refused smoothing is quiet (no hint)"),
        (xr, "m_settings.layer_filter, m_ss_refused ? 0 : m_settings.super_sampling);", "the layer not given the smoothing"),
        (xr, "if (XR_FAILED(submitted) && m_ss_given && !m_ss_refused) {", "no live fallback for a refused smoothing"),
        (xr, "Headset smoothing off for this run, the sharpening as before", "the fallback is quiet (no log line)"),
        # piece 6 (R6): foveation off while the GPU has room
        (sh, "bool fov_room = false;\n    bool fov_room_auto = true;", "settings.h has no fov_room (Auto)"),
        (sc, 'b("fov_room", s.fov_room);', "settings.cpp does not read fov_room"),
        (sc, "if (s.fov_room_auto) s.fov_room = by.fov_room;", "fov_room Auto not by the model"),
        (vr, "const FovStep st = fov_step_room(g_fov_level, most, now, g_fov_calm_since, g_fov_room_since, g_settings.fov_room,",
         "update_foveation does not use fov_step_room"),
        (vr, '"vr: 1.0.1 picture: foveation %s (the graphics chip %.1f ms of the frame\'s %.1f; "', "a foveation switch is quiet"),
        # piece 7 (R7): Smoother motion detail
        (sh, "int warp_detail = 0;", "settings.h has no warp_detail (Normal the default)"),
        (sc, 'i("warp_detail", s.warp_detail, 0, 2);', "settings.cpp does not read warp_detail"),
        (vr, "xs.motion_scale = g_settings.warp_detail == 2 ? 2.0f : g_settings.warp_detail == 1 ? 1.5f : 1.0f;",
         "the headset not told the motion images' scale"),
        (xr, "motion_image_size(m_motion_rec_w, m_motion_rec_h, k, w, h);", "the motion images not made at the scale"),
        (xr, "could not be made (\" + why + \"): the runtime's", "a refused size at the start is quiet"),
        (xr, "if (XR_FAILED(submitted) && m_warp_given && m_motion_scaled) {", "no live fallback for the bigger motion images"),
        (xr, "Smoother motion detail back to the runtime's size", "the live fallback is quiet"),
    ]
    for text, s, why in want:
        if s not in text:
            bad.append(why)
    rel = body(vr, "\nvoid reload_settings() {")
    for option in ("Resolution", "Foveation", "Texture sharpness", "Texture detail far away", "Sharpening"):
        if 'mark("%s",' % option not in rel:
            bad.append("reload_settings: no picture change mark for %s" % option)
    for b in bad:
        print("FAIL  " + b)
    return 1 if bad else 0


def main():
    with tempfile.TemporaryDirectory() as tmp:
        fails = native(tmp) + java(tmp) + wiring()
    if fails == 0:
        print("PASS  clarity3: the 1.0.1 picture lines")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
