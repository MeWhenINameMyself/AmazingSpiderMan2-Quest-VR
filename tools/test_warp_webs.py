# 0.6.8 his webs in SpaceWarp's motion (the owner: "cars, people and his webs judder"). Three parts:
#  1. the motion pass's hide rule for the webs (space_warp.cpp kWebFs) is the overlay's (overlay.cpp kWebFs), word for
#     word: a web is in the motion exactly where the eye's picture shows it;
#  2. tests/warp_webs_test.cpp with src/native/vr/space_warp_math.cpp (LLVM for Windows' clang++): the pairing of last
#     frame's strand with this frame's, each step's motion, still in the room, no last eye, behind the eye, fading out,
#     the corners where the overlay draws them, the depth by the overlay's rows;
#  3. tests/warp_webs_gl_test.cpp (space_warp.cpp whole) on a real OpenGL ES 3 driver, ANGLE, as tools/test_gl_stereo.py
#     finds it: both eyes' motion images and depths with and without the webs, dot by dot.
# And assets/whats_new.txt's 0.6.8 (draft) block tells of it.
# Usage: python -I tools/test_warp_webs.py     Exit 0 when every case holds (part 3 skipped, said so, with no ANGLE here).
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


def hide_rule_same():
    vr = ROOT / "src/native/vr"
    ov = (vr / "overlay.cpp").read_text(encoding="utf-8")
    sw = (vr / "space_warp.cpp").read_text(encoding="utf-8")
    o = re.search(r'const char\* kWebFs = R"\((.*?)\)";', ov, re.S)
    s = re.search(r'const char\* kWebFs = R"\((.*?)\)";', sw, re.S)
    if not o or not s:
        print("test_warp_webs: no kWebFs in %s" % ("overlay.cpp" if not o else "space_warp.cpp"))
        return False
    bad = []
    # the overlay's lines (its distance ahead is v_more.x; the motion's `ahead`), each in the motion's shader
    for line in ("vec2 uv = gl_FragCoord.xy * u_view.zw;", "uv = mix(uv, 1.0 - uv, u_turn);",
                 "float ndc = textureLod(u_depth, uv, 0.0).r * 2.0 - 1.0;", "float den = ndc * u_rows.z - u_rows.x;",
                 "if (abs(den) > 1e-9) {", "float far = u_view.x * (u_rows.y - ndc * u_rows.w) / den / u_view.y;",
                 "if (far > 0.0 && %s > far + 0.03 + 0.01 * far) discard;"):
        if line.startswith("if (far"):
            if line % "v_more.x" not in o.group(1):
                bad.append("the overlay's rule changed: " + line % "v_more.x")
            if line % "ahead" not in s.group(1):
                bad.append("the motion's rule is not the overlay's: " + line % "ahead")
            continue
        if line not in o.group(1):
            bad.append("the overlay's rule changed: " + line)
        if line not in s.group(1):
            bad.append("the motion's rule is not the overlay's: " + line)
    # the depth's rows and flips handed as the overlay's (tasm2vr.cpp: ov.depth)
    t = (vr / "tasm2vr.cpp").read_text(encoding="utf-8")
    for line in ("webs.depth.valid = ov.depth.valid;", "webs.depth.p22 = ov.depth.p22, webs.depth.p23 = ov.depth.p23;",
                 "webs.depth.p32 = ov.depth.p32, webs.depth.p33 = ov.depth.p33;", "webs.depth.forward = ov.depth.forward;",
                 "webs.depth.scale = ov.depth.scale;", "webs.depth.flip_x = ov.depth.flip_x;",
                 "webs.depth.flip_y = ov.depth.flip_y;", "webs.web[k] = ov.web[k];", "webs.eye[k] = g_drawn_pose[k];",
                 "webs.drawn = g_overlay.draws_webs();", "webs.marks = [](int w, int h, int e) {",
                 "g_warp.frame(*g_headset, warp_view(glx::camera()), warp_body(), depth, res.drew, &webs"):
        if line not in t:
            bad.append("tasm2vr.cpp does not hand the motion the overlay's webs: " + line)
    for b in bad:
        print("test_warp_webs: " + b)
    return not bad


def news():
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    draft = (news[news.find("\n0.6.8") + 1:] if not news.startswith("0.6.8") else news).split("\n\n0.6.7")[0]  # (0.6.9: a newer block may stand over it)
    if not draft.startswith("0.6.8") or "Smoother webs" not in draft or "SpaceWarp" not in draft:
        print("test_warp_webs: assets/whats_new.txt's 0.6.8 (draft) block does not tell of his webs in the smoother motion")
        return False
    return True


def math():
    out = ROOT / "build/tests/warp_webs"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "warp_webs_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/warp_webs_test.cpp"), str(ROOT / "src/native/vr/space_warp_math.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_warp_webs: the math test's build failed")
        return False
    return subprocess.run([str(exe)]).returncode == 0


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_warp_webs: the GL part SKIPPED, nothing tested there: no %s" %
              ("ANGLE (libEGL.dll, libGLESv2.dll, vk_swiftshader.dll; or set ANGLE_DIR)" if angle is None
               else "GLES headers (%s)" % gs.HEADERS))
        return True
    out = ROOT / "build/tests/warp_webs"
    inc = out / "gles_include"
    inc.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "warp_webs_gl_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-g", "-Wno-language-extension-token", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           "-isystem", str(inc), str(ROOT / "tests/warp_webs_gl_test.cpp"),
           str(ROOT / "src/native/vr/space_warp_math.cpp"), str(ROOT / "src/native/vr/overlay.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_warp_webs: the GL test's build failed")
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    try:
        r = subprocess.run([str(exe)], env=env, timeout=600)
    except subprocess.TimeoutExpired:
        print("test_warp_webs: the GL test did not end in 10 minutes")
        return False
    return r.returncode == 0


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_warp_webs: no clang++ at %s" % LLVM)
    ok = hide_rule_same()
    ok = news() and ok
    ok = math() and ok
    ok = gl() and ok
    print("test_warp_webs: " + ("ALL PASS" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
