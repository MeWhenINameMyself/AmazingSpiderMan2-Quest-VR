# 1.0.1 (item 19): builds tests/far_people_test.cpp (vr/far_people.h: far people's animation, the game's own skipper by
# mode, live writes) for the PC and runs it, then checks the option is wired end to end: the launcher's key (default
# Smooth, live, a DEFAULT_CHANGES row), the headset's setting, the start values for EVERY Crowds value (1.0.0 wrote
# 10 / 2000 with Light only) and the live step after each game step.
# Usage: python -I tools/test_far_people.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8").replace("\r\n", "\n")


def wiring():
    bad = []
    java = read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    m = re.search(r'static final Option FAR_PEOPLE = new Option\(GAME, "far_people",.*?Store\.VR, "(\d)"', java, re.S)
    if not m:
        bad.append("Options.java: no far_people option on the Game page")
    elif m.group(1) != "2":
        bad.append("Options.java: far_people's default is %s, not Smooth (2)" % m.group(1))
    if not re.search(r"&& o != FAR_PEOPLE\)", java):
        bad.append("Options.java: far_people is not live in the headset (nextStart)")
    if '{"far_people", "0", "2", "18"}' not in java:
        bad.append("Options.java: no DEFAULT_CHANGES row for far_people (version 18)")
    if not re.search(r"\bCROWDS, FAR_PEOPLE\b", java):
        bad.append("Options.java: FAR_PEOPLE is not in ALL after CROWDS")
    if not re.search(r"int far_people = 2;", read("src/native/vr/settings.h")):
        bad.append("settings.h: no far_people = 2")
    if 'i("far_people", s.far_people, 0, 2)' not in read("src/native/vr/settings.cpp"):
        bad.append("settings.cpp: far_people not read")
    go = read("src/native/vr/game_options.cpp")
    crowds = re.search(r"if \(s\.crowds == 0\) \{(.*?)\n    \}", go, re.S)
    if crowds is None or "emplace_back(\"Anim_FrameSkip" in crowds.group(1):
        bad.append("game_options.cpp: the Anim_FrameSkip values still come from Crowds Light (1.0.0's 10 / 2000)")
    if not re.search(r"far_people_values\(s\.far_people\).*?\"Anim_FrameSkip_InSight\", fp\.in_sight.*?"
                     r"\"Anim_FrameSkip_Distance\", fp\.distance_cm", go, re.S):
        bad.append("game_options.cpp: the start values are not the option's for every Crowds value")
    if "void far_people_step(double now, double step_ms)" not in go or "far_people_apply(mem, s, kGameLoadBias" not in go:
        bad.append("game_options.cpp: no live far_people_step")
    tv = read("src/native/vr/tasm2vr.cpp")
    i = tv.find("render_distance_step(t0 + ms / 1000.0")
    if i < 0 or "far_people_step(t0 + ms / 1000.0, ms);" not in tv[i:i + 400]:
        bad.append("tasm2vr.cpp: far_people_step is not called after each game step (next to render_distance_step)")
    return bad


def main():
    bad = wiring()
    for b in bad:
        print("FAIL  " + b)
    if not CLANG.is_file():
        sys.exit("test_far_people: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "far_people_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), str(ROOT / "tests/far_people_test.cpp"),
           "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        print("FAIL  test_far_people: the build failed")
        sys.exit(1)
    rc = subprocess.run([str(exe)]).returncode
    print("%s  far people wiring (%d problems)" % ("FAIL" if bad else "PASS", len(bad)))
    sys.exit(1 if (bad or rc) else 0)


if __name__ == "__main__":
    main()
