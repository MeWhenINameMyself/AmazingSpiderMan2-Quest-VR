# Builds tests/combat_speed_test.cpp (vr/combat_speed.h: how fast his blows land, option combat_speed) for the PC and
# runs it.
# Usage: python -I tools/test_combat.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def texts():
    """review62: whats_new's "Punches hit at once" line names the settings plan()'s waiting branch runs in (mode >= 1: Fast
    and Instant), since combat_speed.h returns the game's own speed only for mode <= 0."""
    plan = (ROOT / "src/native/vr/combat_speed.h").read_text(encoding="utf8")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    line = next((l for l in news.splitlines() if l.startswith("• Punches hit at once")), "")
    if "if (mode <= 0 ||" not in plan:
        sys.exit("test_combat: combat_speed.h plan() no longer gates on mode <= 0: look at whats_new again")
    if not line or "Instant" not in line or "Fast" not in line:
        sys.exit("test_combat: whats_new's 'Punches hit at once' line must name Fast and Instant (plan's waiting branch, mode >= 1)")
    print("ok    whats_new: Punches hit at once names Fast and Instant")
    # review66 (0.6.10, the owner: "one punch, one hit"): one throw is one attack (combat_speed.h button_answer, Waiting one
    # throw; motion.cpp one_throw; the X button a throw as it goes down): the Controls list says so on its Attack row
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    attack = next((l for l in controls.splitlines() if l.startswith("Attack |")), "")
    if "One throw is one blow" not in attack or "X is one blow a press" not in attack:
        sys.exit("test_combat: controls.txt's Attack row must tell one throw = one blow and X = one blow a press (0.6.10)")
    if "inline int button_answer(bool waiting, bool tutorial)" not in plan or "bool one_throw = true;" not in \
            (ROOT / "src/native/vr/motion.h").read_text(encoding="utf8"):
        sys.exit("test_combat: one throw, one attack is gone from the code: look at controls.txt's Attack row again")
    print("ok    controls.txt: Attack tells one throw = one blow, X one a press")


def main():
    texts()
    if not CLANG.is_file():
        sys.exit("test_combat: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "combat_speed_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/combat_speed_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_combat: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
