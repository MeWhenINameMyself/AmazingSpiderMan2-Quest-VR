# 0.6.6 (session 40, the independent review of the input): builds tests/input_review_test.cpp twice, with 0.6.5's own motion
# (tests/motion_065, frozen) and with today's src/native/vr/motion.cpp, and plays 40 runs of 8 minutes of a random player
# (every button, stick, trigger, grip, blow, sweep, lean, reach, sling, in play, fights, the air, swings, walls, climbs, menus
# and scenes, every setting) through both: with nothing of 0.6.6's up the game and the lead must get BIT FOR BIT what 0.6.5
# gave them (a hash every 10 s of play; the first block that differs is shown frame by frame). Then today's alone with the
# game's new asks coming and going at random (cards, talk, photo, skill, cars, chase, falling, boss target, quick items, swipe
# arrows, tap circles, bars, shoot bar, mail): the rules every press must keep (tests/input_review_test.cpp guard).
# Usage: python -I tools/test_input_review.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]
OUT = ROOT / "build/tests"
# what the random hours must at least have made him do (a run that tries nothing proves nothing)
LEAST = {"punches": 1000, "web shots in fights": 300, "webs shot": 1000, "pulled": 100, "dodges": 50, "counters": 20,
         "jumps by A": 1000, "flips": 200, "snap turns": 500, "reaches": 20, "jumps off a wall": 100,
         "finishers by a punch": 500}


def build(name, old):
    exe = OUT / (name + ".exe")
    args = ["-DMOTION_065", "-I", ROOT / "tests/motion_065"] if old else []
    motion = ROOT / ("tests/motion_065/vr/motion.cpp" if old else "src/native/vr/motion.cpp")
    args += ["-I", ROOT / "src/native", "-I", ROOT / "src/native/xr", ROOT / "tests/input_review_test.cpp", motion]
    if subprocess.run([str(CLANG)] + FLAGS + [str(a) for a in args] + ["-o", str(exe)], stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("test_input_review: the build of %s failed" % name)
    return exe


def run(exe, *args):
    return subprocess.run([str(exe)] + [str(a) for a in args], capture_output=True, text=True,
                          stdin=subprocess.DEVNULL).stdout.splitlines()


def main():
    if not CLANG.is_file():
        sys.exit("test_input_review: no clang++ at %s" % CLANG)
    OUT.mkdir(parents=True, exist_ok=True)
    old, new = build("input_review_065", True), build("input_review_066", False)
    bad = []
    a, b = run(old, "diff"), run(new, "diff")
    if len(a) < 1000:
        bad.append("0.6.5's build printed only %d lines" % len(a))
    if a != b:
        at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        bad.append("today's motion differs from 0.6.5's with nothing new up: %r, 0.6.5 %r" % (b[at:at + 1], a[at:at + 1]))
        m = re.match(r"(\d+) (\d+) ", a[at]) if at < len(a) else None
        if m:
            da, db = run(old, "dump", m.group(1), m.group(2)), run(new, "dump", m.group(1), m.group(2))
            f = next((i for i, (x, y) in enumerate(zip(da, db)) if x != y), None)
            if f is not None:
                bad.append("first frame that differs (run %s): today %s" % (m.group(1), db[f]))
                bad.append("                                   0.6.5 %s" % da[f])
    tally = next((line for line in b if line.startswith("tally ") and "punches" in line), "")
    for what, least in LEAST.items():
        m = re.search(r"(\d+) %s\b" % re.escape(what), tally)
        if not m or int(m.group(1)) < least:
            bad.append("the random hours made too few %s (%s, at least %d)" % (what, m.group(1) if m else "none", least))
    guard = subprocess.run([str(new), "guard", "40", "480"], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    for line in guard.stdout.splitlines():
        if line.startswith("FAIL"):
            bad.append(line)
    if guard.returncode != 0 and not any(x.startswith("FAIL guard") for x in bad):
        bad.append("guard: exit %d" % guard.returncode)
    for x in bad:
        print("FAIL: " + x, flush=True)
    if not bad:
        print("PASS 0.6.5's motion and today's, bit for bit with nothing new up (%d blocks of 10 s); %s" % (len(a) - 2, tally[6:]),
              flush=True)
        print("PASS " + guard.stdout.splitlines()[-2], flush=True)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
