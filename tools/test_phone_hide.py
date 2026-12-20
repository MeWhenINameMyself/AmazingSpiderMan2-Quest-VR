# 0.6.10 the phone behind his hand (the owner's 0.6.9 test: "the phone is drawn over my hand"). Two parts:
#  1. the wiring in tasm2vr.cpp: each eye's phone is given that eye's own depth of this frame, in first person, and the
#     10 s line counts what hid it (and the pictures drawn with no depth);
#  2. tests/phone_hide_gl_test.cpp (phone.cpp whole) on a real OpenGL ES 3 driver, ANGLE, as tools/test_gl_stereo.py finds
#     it: both eyes' pictures with a finger before the glass, behind the phone, nothing, and a wall, dot by dot.
# (That the depth itself is this frame's, in every way the scene can be drawn: tools/test_gl_stereo.py multiview_chip.)
# Usage: python -I tools/test_phone_hide.py     Exit 0 when every case holds (part 2 skipped, said so, with no ANGLE here).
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


def wired():
    t = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf-8")
    ok = True
    for line in ("for (int e = 0; e < 2; e++) ov.eye_depth[e] = glx::target_depth(e == 0 ? glx::kLeft : glx::kRight);",
                 "pd.hide = g_first_person && !g_at_game_cam && ov.depth.valid", "pd.depth = ov.eye_depth[e];", "pd.eye = e;",
                 "pd.ask = ", "g_phone_no_depth++", "his hand before the phone (first person): the left eye"):
        if line not in t:
            print("test_phone_hide: tasm2vr.cpp has no: " + line)
            ok = False
    return ok


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_phone_hide: the GL part SKIPPED, nothing tested there: no %s" %
              ("ANGLE (libEGL.dll, libGLESv2.dll, vk_swiftshader.dll; or set ANGLE_DIR)" if angle is None
               else "GLES headers (%s)" % gs.HEADERS))
        return True
    out = ROOT / "build/tests/phone_hide"
    inc = out / "gles_include"
    inc.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "phone_hide_gl_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-g", "-Wno-language-extension-token", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           "-isystem", str(inc), str(ROOT / "tests/phone_hide_gl_test.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_phone_hide: the GL test's build failed")
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    try:
        return subprocess.run([str(exe)], env=env, timeout=600).returncode == 0
    except subprocess.TimeoutExpired:
        print("test_phone_hide: the GL test did not end in 10 minutes")
        return False


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_phone_hide: no clang++ at %s" % LLVM)
    ok = wired()
    ok = gl() and ok
    print("test_phone_hide: " + ("ALL PASS" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
