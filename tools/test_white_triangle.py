# 1.0.1 (item 2) the owner's small white triangle: builds tests/white_triangle_test.cpp (vr/white_triangle.h: when a frame's
# small draws are asked for, which of them goes along with him) for the PC and runs it; then checks tasm2vr.cpp asks and tells,
# and that the GL layer only looks (tests/gl_stereo_test.cpp asks in every frame it draws: both eyes to the dot as before).
# Usage: python -I tools/test_white_triangle.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ('#include "vr/white_triangle.h"', "if (g_triangle.ask(play, pitch, now)) glx::small_draws_next();",
                 "white_triangle(g_first_person && !g_cine_3d && res.drew && !selfie_frame, fi.head.orientation, now);",
                 "vr: 1.0.1 the white triangle:"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    gl = (ROOT / "src/native/gl/gl_layer.cpp").read_text(encoding="utf8")
    i = gl.find("void note_small(")
    body = gl[i:gl.find("\n}\n", i)]
    for call in ("glDraw", "glUniform", "glEnable", "glDisable", "glUseProgram", "glBindFramebuffer", "glColorMask", "glDepth"):
        if i < 0 or call in body:
            bad.append("gl_layer.cpp: note_small must only look: " + (call if i >= 0 else "it is not there"))
    if gl.count("if (g_small_frame == g_frame && (flags & kFlagCorr) != 0 && p != nullptr) note_small(") != 2:
        bad.append("gl_layer.cpp: a frame not asked for must cost one comparison a draw")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_white_triangle: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "white_triangle_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/white_triangle_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_white_triangle: tests/white_triangle_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_white_triangle: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
