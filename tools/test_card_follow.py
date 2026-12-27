# 1.0.1 (item 5) the loading card cropped and off to one side: builds tests/card_follow_test.cpp (vr/card_follow.h) for the PC
# and runs it; then checks tasm2vr.cpp places the game's 2D out of play by it (never 3D, the phone or the big screen), and
# shows no pointer before the calm place alone.
# Usage: python -I tools/test_card_follow.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in (": card_pose(fi.head, !three_d && !phone && !g_big_screen && fi.views_valid, g_on_screen, g_touch_down, now, dt);",
                 "if (!follow) return screen_pose();",
                 "if (!g_opts_shown && !phone && !g_skip_lit && (three_d ? g_dark.on : !panel.visible)) layers = quest::PointerLayers{};\n"
                 "    g_headset->show_pointer(layers);"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_card_follow: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "card_follow_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/card_follow_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_card_follow: tests/card_follow_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_card_follow: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
