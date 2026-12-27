# 1.0.1 (rev_move, item 59): cuts phys_web_hands and the state it uses out of src/native/vr/tasm2vr.cpp, builds the text with
# tests/move_glue_test.cpp's stand-ins for the PC and runs it: a one-hand yank with the other controller asleep or lost.
# Also phys_webs_frame's lines for the stick and his hands, with world_map and the flip: turns on a web, and which stick steers;
# and the lines that count, for the log, the leans that were no dodge.
# 1.0.1 (rev104, item 99): phys_webs_off and phys_webs_pulled too: the air attack lets both his webs go.
# Usage: python -I tools/test_move_glue.py     Exit 0 when every case holds.
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_move_glue: no clang++ at %s" % CLANG)
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")

    def cut(a, b):
        i = src.index(a)
        return src[i:src.index(b, i) + len(b)]

    with tempfile.TemporaryDirectory(prefix="move_glue_") as tmp:
        out = Path(tmp)
        (out / "core").mkdir()
        (out / "core/host.h").write_text("#pragma once\n#include <cstdint>\nstruct Cpu;\n", encoding="utf8")
        (out / "state.inc").write_text(cut("struct PhysWeb {", "PhysStats g_ps;") + "\n", encoding="utf8")
        (out / "code.inc").write_text("\n".join(cut(f, "\n}\n") for f in ("bool launch_from(int h,", "bool zip_along(int h,",
                                                                         "void phys_web_hands(", "void phys_webs_off(", "void phys_webs_pulled(")), encoding="utf8")
        (out / "frame.inc").write_text(cut("        const auto level = [](Vec3 v) {", "        s_map_frame = g_frames;\n"), encoding="utf8")
        (out / "map.inc").write_text("\n".join((cut("struct WorldMap {", "\n};\n"), cut("constexpr double kFlipSeconds", "} g_flip;\n"),
                                                cut("float g_glide_lean = 0;", "\n}\n"),
                                                cut("void flip_frame(double now, bool in_air) {", "\n}\n"))), encoding="utf8")
        (out / "lean.inc").write_text(cut("        {  // 1.0.1 (move87) one count a lean", "\n        }\n"), encoding="utf8")
        (out / "gest.inc").write_text(cut("struct GestureCount {", "GestureCount g_gest;\n"), encoding="utf8")
        exe = out / "move_glue_test.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-unused-variable",
               "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", '-DGLUE_STATE="state.inc"', '-DGLUE_CODE="code.inc"',
               '-DGLUE_FRAME="frame.inc"', '-DGLUE_MAP="map.inc"', '-DGLUE_LEAN="lean.inc"',
               '-DGLUE_GEST="gest.inc"', "-I", tmp,
               "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/move_glue_test.cpp"), "-o", str(exe)]
        none = subprocess.DEVNULL
        if subprocess.run(cmd, stdin=none).returncode != 0:
            sys.exit("test_move_glue: it does not build")
        sys.exit(subprocess.run([str(exe)], stdin=none).returncode)


if __name__ == "__main__":
    main()
