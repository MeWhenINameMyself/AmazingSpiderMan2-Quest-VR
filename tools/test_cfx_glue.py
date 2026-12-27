# 1.0.1 (item 51, the join of cin and cfx): builds tests/cfx_glue_test.cpp (vr/cfx_glue.h: cin's contacts and prompt answers
# handed to cfx's feedback once each) for the PC and runs it, then checks the wiring in tasm2vr.cpp: the pad's part handed right
# before combat_feel_arm, the step's part right after combat51_after_step, both only on a frame cin's inputs ran.
# Usage: python -I tools/test_cfx_glue.py     Exit 0 when every case holds.
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
PAD = "cfx_glue::take(g_combat_contact, g_combat_cue, false, g_cfx_handed, g_cfx_touch, g_cfx_cue);"
STEP = "cfx_glue::take(g_combat_contact, g_combat_cue, true, g_cfx_handed, g_cfx_touch, g_cfx_cue);"
GATE = "if (g_c51.input_frame == g_frames) "


def wiring():
    """What is wrong with the join's wiring (nothing: an empty list)."""
    bad = []
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    if '#include "vr/cfx_glue.h"' not in src:
        bad.append("tasm2vr.cpp does not include vr/cfx_glue.h")
    if src.count(PAD) != 1 or src.count(STEP) != 1:
        bad.append("tasm2vr.cpp: the pad's and the step's hand-over are not there once each")
        return bad
    arm = src.find("combat_feel_arm(open ")
    pad = src.find(PAD)
    if arm < 0 or not (0 < arm - pad < 200) or GATE not in src[pad - 60:pad]:
        bad.append("tasm2vr.cpp: the pad's part is not handed right before combat_feel_arm, under cin's frame")
    after = src.find("combat51_after_step(ev, fi, now);")
    step = src.find(STEP)
    if after < 0 or not (0 < step - after < 300) or GATE not in src[after:step]:
        bad.append("tasm2vr.cpp: the step's part is not handed right after combat51_after_step, under cin's frame")
    if not re.search(r"^cfx_glue::Handed g_cfx_handed;", src, re.M):
        bad.append("tasm2vr.cpp: no g_cfx_handed")
    if re.search(r"^\s*(CombatContact g_combat_contact\[2\];)", src, re.M) is None:
        bad.append("tasm2vr.cpp: cin's g_combat_contact is not defined (the join lost cin)")
    if src.count("void combat_feel_arm(") != 1:
        bad.append("tasm2vr.cpp: cfx's combat_feel_arm is not defined once (the join lost cfx)")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_cfx_glue: no clang++ at %s" % CLANG)
    out = Path(tempfile.mkdtemp(prefix="cfx_glue_"))
    exe = out / "cfx_glue_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/cfx_glue_test.cpp"), "-o", str(exe)]
    failed = subprocess.run(cmd).returncode != 0 or subprocess.run([str(exe)]).returncode != 0
    bad = wiring()
    for b in bad:
        print("FAIL", b)
    if not bad:
        print("PASS the join: cin's contacts and answers reach cfx's feedback, the pad's part before combat_feel_arm, the step's after")
    sys.exit(1 if failed or bad else 0)


if __name__ == "__main__":
    main()
