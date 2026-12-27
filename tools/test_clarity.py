# TASM2 Quest VR 1.0.1 (items 49, 50; the owner: "make quest 2 and 3 as clear and crisp as possible, while maintaining good
# performance"; a Quest 2 tester: "distant objects appear excessively blurry unless approached closely"):
# 1. tests/clarity_test.cpp: vr/clarity.h (Auto by headset; dynamic foveation's step against the frame's real budget and
#    the graphics chip's own time), vr/headset_model.h, vr/profile_tree.h (the game's own profile values for the log).
# 2. tests/ClarityJavaTest.java: Options' headset name, Auto table, _userpreferedprofile.dat rule, defaults, live/next start.
# 3. The wiring: settings.cpp resolves Auto by the model and logs "1.0.1 game options in use"; update_foveation uses
#    fov_step (1.0.0's one-period CPU test gone); the mip bias (GL_QCOM_texture_lod_bias) set at start, live, copied to
#    the right eye's copies, logged; the GPU counter and frame periods from the headset; the game's own profile values
#    logged; the launcher writes the profile file before the game starts.
# Usage: python -I tools/test_clarity.py [tree]   Exit 0 when every case holds.
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if len(sys.argv) > 1 and not sys.argv[-1].startswith("--"):
    ROOT = Path(sys.argv[-1])
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"


def native(tmp):
    if not CLANG.is_file():
        print("FAIL  no clang++ at %s" % CLANG)
        return 1
    exe = Path(tmp) / "clarity_test.exe"
    r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I",
                        str(ROOT / "src/native"), str(ROOT / "tests/clarity_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        print("FAIL  clarity_test: the build failed (no vr/clarity.h, vr/headset_model.h or vr/profile_tree.h?)")
        return 1
    return 0 if subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0 else 1


def java(tmp):
    classes = Path(tmp) / "clarity_java"
    classes.mkdir(parents=True)
    stub = ROOT / "tests/android_stub/android/content"
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(classes), str(stub / "Context.java"), str(stub / "SharedPreferences.java"),
                        str(JAVA / "Options.java"), str(ROOT / "tests/ClarityJavaTest.java")], stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        print("FAIL  ClarityJavaTest: the build failed (no Options.headsetName / autoByHeadset / profileFile / LOD_BIAS / "
              "GAME_PROFILE?)")
        return 1
    return subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(classes),
                           "io.github.moistman42069.tasm2revr.vr.ClarityJavaTest"], stdin=subprocess.DEVNULL).returncode


def body_of(text, start):
    i = text.find(start)
    return text[i:text.find("\n    }\n", i)] if i >= 0 else ""


def wiring():
    bad = []
    src = ROOT / "src/native"
    rd = lambda p: p.read_text(encoding="utf8") if p.is_file() else ""
    sc, sh = rd(src / "vr/settings.cpp"), rd(src / "vr/settings.h")
    vr, gl, glh = rd(src / "vr/tasm2vr.cpp"), rd(src / "gl/gl_layer.cpp"), rd(src / "gl/gl_layer.h")
    xr, xrh, go = rd(src / "xr/xr_openxr.cpp"), rd(src / "xr/xr.h"), rd(src / "vr/game_options.cpp")
    la, gp = rd(JAVA / "LauncherActivity.java"), rd(JAVA / "GameProfile.java")
    want = [
        (sc, '__system_property_get("ro.product.device", dev);', "settings.cpp does not read the headset's device name"),
        (sc, "const ClarityAuto by = clarity_auto(s.headset_device.c_str(), s.headset_model.c_str());",
         "settings.cpp does not take Auto from vr/clarity.h"),
        (sc, "if (s.resolution_auto) s.resolution = by.resolution;", "Resolution Auto not resolved by the model"),
        (sc, "if (s.foveation_auto) s.foveation = by.foveation;", "Foveation Auto not resolved by the model"),
        (sc, "if (s.lod_bias_auto) s.lod_bias = by.lod_bias;", "Texture detail far away Auto not resolved by the model"),
        (sc, 'f("lod_bias", s.lod_bias, -1.0f, 0.0f);', "settings.cpp does not read lod_bias"),
        (sc, 'i("game_profile", s.game_profile, 0, 1);', "settings.cpp does not read game_profile"),
        (sc, '"1.0.1 game options in use: %s (%s, %s): Resolution %d%% (%s)', "no '1.0.1 game options in use' line"),
        (sc, 'std::ifstream pf(s.data_folder + "/_userpreferedprofile.dat");', "the profile file is not read back"),
        (sh, "std::string headset_device, headset_model;", "settings.h has no headset names"),
        # (1.0.1 item 54 R6, on purpose: fov_step through fov_step_room, which is exactly fov_step with fov_room off)
        (vr, "const FovStep st = fov_step_room(g_fov_level, most, now, g_fov_calm_since, g_fov_room_since, g_settings.fov_room,",
         "update_foveation does not use fov_step"),
        (vr, "if (fov_reading(g, budget)) {", "update_foveation takes a load's hitch for a frame's GPU time (item 107)"),
        (vr, "const double g = g_headset->last_gpu_ms();", "update_foveation does not gather the GPU's time"),
        (vr, "const int periods = g_headset->frame_periods();", "update_foveation does not know the frame's periods"),
        (vr, '"vr: 1.0.1 dynamic foveation: %s (at most %d, the option%s; %s)"', "no line for how it decides"),
        (vr, "glx::set_lod_bias(g_settings.lod_bias);      // 1.0.1", "the mip bias not set as the game starts"),
        (vr, "if (g_settings.lod_bias != keep.lod_bias) {", "the mip bias not changed live"),
        (vr, "texture detail far away: mip bias %.2f (%s) on %d textures%s", "the picture's line has no mip bias"),
        (vr, "the driver offers no \"\n                          \"GL_QCOM_texture_lod_bias", "the picture's line: no bias offered"),
        (gl, "constexpr GLenum kLodBiasQcom = 0x8C96;", "gl_layer has no GL_TEXTURE_LOD_BIAS_QCOM"),
        (gl, 'std::strstr(ext, "GL_QCOM_texture_lod_bias") != nullptr', "the driver is not asked for the extension"),
        (gl, "lod_bias_texture(target, a);  // 1.0.1 (items 49, 50)", "a new mipmapped texture gets no bias"),
        (gl, "apply_lod_bias();    // 1.0.1", "the bias not applied at a frame's start"),
        (gl, "glTexParameterf(t.target, kLodBiasQcom, an->second.bias);", "the right eye's copies have no bias"),
        (glh, "void set_lod_bias(float bias);", "gl_layer.h has no set_lod_bias"),
        (xrh, "virtual double last_gpu_ms() const { return 0; }", "xr.h has no last_gpu_ms"),
        (xr, "double last_gpu_ms() const override { return m_query_metric != nullptr ? m_metric_last[0] : 0.0; }",
         "the headset gives no GPU time"),
        (xr, "int frame_periods() const override { return m_frame_periods; }", "the headset gives no frame periods"),
        (go, "if (v == nullptr) return game_value(r, kProfileBool);", "the bool getter's game values not gathered"),
        (go, "if (v == nullptr) return game_value(r, kProfileInt);", "the int getter's game values not gathered"),
        (go, "if (v == nullptr) return game_value(r, kProfileFloat);", "the float getter's game values not gathered"),
        (go, "game_values_step(now);  // 1.0.1", "the game's values never logged"),
        (go, '"1.0.1 game options in use (the game\'s own profile on this %s', "no line of the game's own values"),
        (la, "config.writeForGame();\n            GameProfile.apply(this, config.get(Options.GAME_PROFILE));",
         "the launcher does not write the game's profile file before the game starts"),
        (gp, "String want = Options.profileFile(Build.DEVICE, Build.MODEL, option);", "GameProfile does not follow Options"),
        (vr, "in 3D play the multiview layers resolve it ON THE CHIP, foveated (the multiview line)",
         "the picture's line still reads as no anti-aliasing on the chip while multiview runs it (pass82 A5)"),
        (gl, "int multiview_way_now() { return g_mv.made ? g_mv.way : -1; }", "gl_layer has no multiview_way_now"),
    ]
    for text, s, why in want:
        if s not in text.replace("\r\n", "\n"):
            bad.append(why)
    if "const bool cpu_late = g_headset->last_work_seconds() > period * 0.9;" in vr:
        bad.append("update_foveation still compares the whole frame with ONE display period (1.0.0's dead branch)")
    # the Auto tables of C++ and Java agree (vr/clarity.h; Options.autoByHeadset)
    cl = rd(src / "vr/clarity.h")
    # (1.0.1 item 54: the rows grew by columns; every value of each row compared, in order)
    c = re.findall(r"return \{n, ([^}]*)\};", cl)
    j = re.findall(r"return new String\[\] \{([^}]*)\};", body_of(rd(JAVA / "Options.java"), "static String[] autoByHeadset("))
    val = lambda v: 1.0 if v in ("true", '"1"') else 0.0 if v == "false" else float(v.strip('"f '))
    norm = lambda rows: [[val(v.strip()) for v in r.split(",")] for r in rows]
    # (item 54 R4, on purpose: the Quest 3S has its own row now, its Headset smoothing Quality: 4 rows)
    if len(c) != 4 or len(j) != 4 or norm(c) != norm(j):
        bad.append("vr/clarity.h clarity_auto and Options.autoByHeadset differ: %s / %s" % (c, j))
    for b in bad:
        print("FAIL  " + b)
    return 1 if bad else 0


def main():
    with tempfile.TemporaryDirectory() as tmp:
        fails = native(tmp) + java(tmp) + wiring()
    if fails == 0:
        print("PASS  clarity: Auto by headset (Quest 2 / Pro: sharp profile, 100%, Medium, -0.5; Quest 3 / 3S: Medium at "
              "most, -0.25, 8x, smoothing), dynamic foveation by the GPU, the mip bias, the game's values logged")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
