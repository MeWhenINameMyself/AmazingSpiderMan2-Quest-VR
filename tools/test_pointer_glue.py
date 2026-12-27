# 1.0.1 (rows91, item 59 D): the menus' and the talks' pointer and the cutscene's Skip, through the real code: the pieces of
# src/native/vr/tasm2vr.cpp that drive them (pointer, touch_at, skip_button_frame, skip_button_lit, the VR options' open, frame and
# close, and the part of the frame from the pointer's state to the Skip's Start) and game_events.cpp's hook that fades the game's
# Skip and its Menu glyph are cut out and built with tests/pointer_glue_test.cpp's stand-ins and the real motion.cpp.
# Usage: python -I tools/test_pointer_glue.py     Exit 0 when every case holds.
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def cut(src, a, b, keep=True):
    """The text from `a` (there once) to `b` after it, with `b` or not."""
    if src.count(a) != 1:
        sys.exit("test_pointer_glue: not there once (%d): %s" % (src.count(a), a))
    i = src.index(a)
    j = src.index(b, i + len(a))
    return src[i:j + (len(b) if keep else 0)] + "\n"


def main():
    if not CLANG.is_file():
        sys.exit("test_pointer_glue: no clang++ at %s" % CLANG)
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8")
    end = "\n}\n"
    inc = {
        "STATE": cut(src, "bool g_touch_down = false;\n", "bool g_on_screen = false;\n"),
        "TOUCH": cut(src, "void touch_release(JNIEnv* env) {", end) + cut(src, "void release_all(JNIEnv* env) {", end),
        "POINTER": cut(src, "struct PointerHit {", "\n// 1.0.1 (item 8, vr/world_told.h FightLines)", False) +
                   cut(src, "void skip_button_lit(double now) {", end) + cut(src, "bool g_fight_ray_kept = false;", "\n") +
                   cut(src, "bool poke(JNIEnv* env, const quest::FrameInfo& fi, int hand,", end),
        "OPTS_STATE": cut(src, "bool g_opts_shown = false;\n", "Pose options_place(const Pose& head) {", False) + cut(src, "Pose options_place(const Pose& head) {", end) +  # (1.0.3: they stand further up)
                      cut(src, "constexpr int kNavUp = 1,", "double g_start_until = 0;\n"),
        "OPTIONS": cut(src, "void options_close(JNIEnv* env) {", end) + cut(src, "bool options_open(JNIEnv* env, const quest::FrameInfo& fi, const char* by) {", end) +
                   cut(src, "void options_frame(JNIEnv* env,", end),
        "ASKS": cut(src, "bool boss_asks(const PadAsks& a) {", "\n"),
        "FRAME": cut(src, "    const bool hud_ptr_was = g_ptr_hud_3d_was;", "        if (phone_live && g_phone_state != kPhoneGame) {\n", False),
        "MOTION": cut(src, "        in.scene_changed = g_scene_key.step(false,", "        in.chord = ", False),
        "LIT": cut(src, "            if (cine.screen && !g_skip_lit) skip_button_lit(now);", "\n"),
        "END": cut(src, "    if (!g_opts_shown && !phone && !g_skip_lit &&", "    g_headset->show_pointer(layers);\n"),
        "CLIPS": cut(ev, "constexpr std::uint32_t kLinesVt = ", "    return false;  // the game's own update runs\n}\n") +
                 cut(ev, "void set_hud_clips(bool subtitles, float skip_alpha) {", end) + cut(ev, "bool hud_skip_offered(bool& known) {", end),
        "LEAVE": cut(ev, "void combat_leave_frame(bool want, bool on) {", end),
    }
    with tempfile.TemporaryDirectory(prefix="pointer_glue_") as tmp:
        out = Path(tmp)
        (out / "core").mkdir()
        (out / "core/host.h").write_text("#pragma once\n#include <cstdint>\nstruct Cpu;\n", encoding="utf8")
        defs = []
        for k, v in inc.items():
            (out / (k.lower() + ".inc")).write_text(v, encoding="utf8")
            defs.append('-DGLUE_%s="%s.inc"' % (k, k.lower()))
        exe = out / "pointer_glue_test.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-unused-variable", "-Wno-unused-but-set-variable",
               "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_PHONE_NO_GL", "-DTVR_OVERLAY_NO_GL"] + defs + ["-I", tmp, "-I", str(ROOT / "src/native"),
               "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/pointer_glue_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)]
        none = subprocess.DEVNULL
        if subprocess.run(cmd, stdin=none).returncode != 0:
            sys.exit("test_pointer_glue: it does not build")
        code = subprocess.run([str(exe)], stdin=none).returncode
    print("test_pointer_glue: %s" % ("PASS" if code == 0 else "FAIL"))
    sys.exit(1 if code else 0)


if __name__ == "__main__":
    main()
