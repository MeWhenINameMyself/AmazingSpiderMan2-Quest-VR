# 0.6.10 (vis67) the owner's 0.6.9 point 7 ("a little bit of a black box at the bottom of the screen"): how far each lens's
# view reaches past the picture given to it (out of it the headset shows black). Builds tests/view_edge_test.cpp
# (vr/view_edge.h) for the PC and runs it; then checks tasm2vr.cpp counts it in every 3D frame (the views the pictures are
# given with, against the frame's lens views) and tells it in the 10 s lines.
# Usage: python -I tools/test_view_edge.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ('#include "vr/view_edge.h"', "EdgeCount g_edge;",
                 "const EdgeShort es = edge_short(fi.eye[e].orientation, fi.fov[e], g_drawn_pose[e].orientation, g_drawn_fov[e]);",
                 "g_edge.add(worst);", "vr: the view past the eyes' pictures these 10 s: %ld of %ld 3D frames the lens saw past",
                 "g_edge.told();"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    i, j = cpp.find("g_headset->drawn_views(g_drawn_pose, g_drawn_fov);\n            eyes = true;"), cpp.find("g_edge.add(worst);")
    if i < 0 or j < i or j - i > 900:
        bad.append("tasm2vr.cpp: the edge not counted right after the 3D frame's pictures are given their views")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_view_edge: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "view_edge_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/view_edge_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_view_edge: tests/view_edge_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_view_edge: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
