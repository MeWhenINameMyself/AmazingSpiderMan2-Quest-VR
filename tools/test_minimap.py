# Builds tests/minimap_test.cpp (vr/minimap.h's pure parts: the game's map lookup, the near-objective hysteresis, the
# wrist's glance) for the PC (LLVM for Windows' clang++) and runs it.
# Usage: python -I tools/test_minimap.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_minimap: no clang++ at %s" % CLANG)
    # 1.0.1 (item 59 D): in a fight alone, by the counter block's own place, with the poses motion.cpp gives the block
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    for want in ("        bool guard = false;\n        if ((in_combat(now) || player_fighting()) && fi.hand_valid[0] && fi.hand_valid[1]) {\n",
                 "const Vec3 hands[2] = {fi.hand_grip[0].position, fi.hand_grip[1].position};\n",
                 "guard = moves::guard_place(hands, quest::neck_of(fi.head), Vec3{-std::sin(yaw), 0, -std::cos(yaw)});\n",
                 "g_mm_glance.update(dt, g_mm_disc, fi.head.position, forward, guard);\n"):
        if cpp.count(want) != 1:
            sys.exit("test_minimap: FAILED: tasm2vr.cpp does not keep the wrist's map down in the counter block's pose: " + want.strip())
    # the owner, session 110: with the map on the wrist it shows only there, never in his view: nothing but the option's 2
    # (always on the HUD) brings the HUD's disc back, no tutorial card either
    if cpp.count("g_mm_hud_alpha = mode == 2 ? 1.0f : 0.0f;\n") != 1 or len(re.findall(r"\bg_mm_hud_alpha = ", cpp)) != 3:
        sys.exit("test_minimap: FAILED: with the wrist map on, something else shows the map in his view")
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "minimap_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/minimap_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_minimap: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
