# 1.0.1 (rev_move, item 59): cuts climb_hands, climb_take and climb_ask with their state out of src/native/vr/tasm2vr.cpp, builds the
# text with tests/climb_glue_test.cpp's stand-ins for the PC and runs it: his hands on a wall through a blow, a warning, a fight.
# Usage: python -I tools/test_climb_glue.py     Exit 0 when every case holds.
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_climb_glue: no clang++ at %s" % CLANG)
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")

    def cut(a, b="\n}\n"):
        i = src.index(a)
        return src[i:src.index(b, i) + len(b)]

    state = (cut("struct WorldMap {", "\n};\n"), cut("constexpr double kFlipSeconds", "} g_flip;\n"), cut("float g_glide_lean = 0;"),
             cut("void map_dir("), cut("struct PhysWeb {", "PhysStats g_ps;\n"), cut("struct ClimbHand {", "} g_cl;\n"),
             cut("bool climb_held(int h) {", "}\n"), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("),
             cut("bool arm_world_way("), cut("constexpr float kClimbPalmAlong"))
    code = (cut("void climb_release(int h, "), cut("bool climb_release_both("), cut("void climb_stand_webs("), cut("bool climb_take("),
            cut("void climb_hands("), cut("void climb_ask("))
    with tempfile.TemporaryDirectory(prefix="climb_glue_") as tmp:
        out = Path(tmp)
        (out / "core").mkdir()
        (out / "core/host.h").write_text("#pragma once\n#include <cstdint>\nstruct Cpu;\n", encoding="utf8")
        (out / "state.inc").write_text("\n".join(state), encoding="utf8")
        (out / "code.inc").write_text("\n".join(code), encoding="utf8")
        exe = out / "climb_glue_test.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-unused-variable",
               "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", '-DGLUE_STATE="state.inc"', '-DGLUE_CODE="code.inc"', "-I", tmp,
               "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/climb_glue_test.cpp"), "-o", str(exe)]
        none = subprocess.DEVNULL
        if subprocess.run(cmd, stdin=none).returncode != 0:
            sys.exit("test_climb_glue: it does not build")
        sys.exit(subprocess.run([str(exe)], stdin=none).returncode)


if __name__ == "__main__":
    main()
