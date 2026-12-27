# 1.0.3 the menu screens stand still: builds tests/still_screen_test.cpp (vr/still_screen.h) for the PC and runs it; then checks
# tasm2vr.cpp: nothing of the game's 2D, the pause or the VR menu follows a head, only the named ways place them, each told in the
# log by its name; and no pointer before the calm place alone (1.0.1, item 5).
# Usage: python -I tools/test_still_screen.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]
# who may place the screens: (what recentre() is told, how often it stands in the source)
WHO = {"the run's first head pose, nothing shown yet", "the run's first place: the headset shows the game, his head is still",
       "the headset's own recentre, in 3D play", "the VR menu's Recentre", "both sticks clicked",
       "the end of a cutscene on the screen: play"}


def body(cpp, head):
    at = cpp.index(head)
    return cpp[at:cpp.index("\n}\n", at)]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in (": screen_pose();  // 1.0.3: it stands still\n",
                 ": play_menu && !cine.screen ? menu_pose(fi.head, now)",
                 "} else if (fi.recentred && g_screens_flat) {\n            carry_screens(",
                 "if (!g_opts_shown && !phone && !g_skip_lit && (three_d ? g_dark.on : !panel.visible)) layers = quest::PointerLayers{};\n"
                 "    g_headset->show_pointer(layers);"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    if "card_follow" in cpp or "CardFollow" in cpp or (ROOT / "src/native/vr/card_follow.h").exists():
        bad.append("the card that followed his look is back")
    told = re.findall(r'recentre\(fi\.head, "([^"]*)"\)', cpp)
    if sorted(told) != sorted(WHO) or len(re.findall(r"\brecentre\(fi\.head", cpp)) != len(told):
        bad.append("who places the screens is not the known six: %s" % told)
    if "head" in body(cpp, "Pose screen_pose() {"):
        bad.append("screen_pose looks at the head")
    pause = body(cpp, "Pose menu_pose(")
    if len(re.findall(r"\bhead\b", pause.split("if (!g_menu_placed) {")[1].split("}\n")[1])) or pause.count("g_menu_yaw =") != 1:
        bad.append("the pause follows the head")
    if len(re.findall(r"g_opts_pose = ", cpp)) != 3:
        bad.append("the VR menu is placed by another way than its opening, a recentre and a moved origin")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_still_screen: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "still_screen_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/still_screen_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_still_screen: tests/still_screen_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_still_screen: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
