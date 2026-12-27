# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 96, the still view): builds and runs tests/steady_view_test.cpp (vr/steady_view.h) and looks that the camera, the body
# and the option are wired to it. Usage: python -I tools/test_steady_view.py     Exit 0 when every case holds.
import subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
WIRES = {
    "src/native/vr/engine_camera.cpp": ["g_steady_now = g_steady_view.step({", "steady = g_steady_head;", "g_owned.steady = g_steady_now.part;"],
    "src/native/vr/tasm2vr.cpp": ["const bool feet = s_feet.step(g_body_state == kMoveStanding || g_body_state == kMoveRunning, g_body_state == kMoveAir, own_way, now);","plan.steady = own && g_steady_want && !g_climb_holding && !g_climb_ease;", "t.steady = ov->steady;",
                                  "g_steady_want = !own_way && g_settings.fp_body != 0 && ((fight && g_settings.steady_view >= 1) || (feet && g_settings.steady_view >= 2));"],
    "src/native/gl/skin_ik.cpp": ["std::clamp(g_t.steady, 0.0f, 1.0f)", "shift(N, r.root, way), H = H + way;"],
    "src/native/vr/settings.cpp": ['i("steady_view", s.steady_view, 0, 2);'],
}


def main():
    ok = True
    for f, lines in WIRES.items():
        t = (ROOT / f).read_text(encoding="utf-8")
        for line in lines:
            if t.count(line) != 1:
                print("FAIL %s: not there once: %s" % (f, line))
                ok = False
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "steady_view_test.exe"
    r = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I",
                        str(ROOT / "src/native/xr"), str(ROOT / "tests/steady_view_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL)
    ok = r.returncode == 0 and subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0 and ok
    print("test_steady_view: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
