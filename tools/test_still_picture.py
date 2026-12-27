# 1.0.1 (item 41) the world behind the pause menu: builds tests/still_picture_test.cpp (vr/still_picture.h: one still picture,
# drawn once and kept) for the PC and runs it; then checks tasm2vr.cpp keeps it (never under the phone, never after a held
# frame) and the headset's layer shows the eyes' last images again with none taken.
# Usage: python -I tools/test_still_picture.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    xr = (ROOT / "src/native/xr/xr_openxr.cpp").read_text(encoding="utf8")
    for name, text, want in (
            ("tasm2vr.cpp", cpp, "eyes_still = !phone && g_headset->eyes_handed_over() && g_still.keep(g_frames, g_snap_serial, still_w, still_h, stage);"),
            ("tasm2vr.cpp", cpp, "for (int e = 0; e < 2 && !eyes_still; e++) {"),
            ("tasm2vr.cpp", cpp, "if (!eyes_still) g_headset->drawn_views(views, view_fov);"),
            ("tasm2vr.cpp", cpp, "g_headset->finish_frame(eyes, eyes_still, panel);"),
            ("tasm2vr.cpp", cpp, "g_snap_valid = true;\n    g_snap_serial++;"),
            ("xr_openxr.cpp", xr, "return chain.acquired || (eyes_kept && chain.released);"),
            ("xr_openxr.cpp", xr, "return m_targets[kTargetLeftEye].released && m_targets[kTargetRightEye].released;")):
        if want not in text:
            bad.append(name + ": not there: " + want)
    i = cpp.find("g_headset->finish_frame(fi.should_render, true, g_load_card.on ? g_load_panel : quest::PanelLayer{});")
    if i < 0 or "g_still.whole = false;" not in cpp[max(0, i - 200):i]:
        bad.append("tasm2vr.cpp: a held frame must end the kept picture")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_still_picture: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "still_picture_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/still_picture_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_still_picture: tests/still_picture_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_still_picture: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
