# 1.0.2 (the owner: "make sure logs properly report combos/moves/prompts allat stuff to be sure nothing is missed in combat"): builds and
# runs tests/fight_tale_test.cpp (vr/fight_tale.h), then checks that the log is told every move, combo and sign, and that no fight reads it.
# Usage: python -I tools/test_fight_tale.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_fight_tale: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "fight_tale_test.exe"
    if subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS", "-I",
                       str(ROOT / "src/native"), str(ROOT / "tests/fight_tale_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("FAIL test_fight_tale: the build failed")
    bad = [] if subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0 else ["the cases"]
    vr = ROOT / "src/native/vr"
    tv, play = ((vr / n).read_text(encoding="utf8").replace("\r\n", "\n") for n in ("tasm2vr.cpp", "fight_play.inl"))
    for text, where, what in (
            ("if (g_fight.on) g_tale.begin(now);", tv, "a fight's tale begins with it"),
            ("LOGI(\"vr: 1.0.2 the fight told: %s\", g_tale.told(now).c_str());", tv, "... and is told at its end"),
            ("if (const int c = g_tale.count(hud_combo()); c > 0) {", tv, "the combo's number followed, its end told"),
            ("g_tale.move(begun[i].skill, now_seconds());", tv, "every move the game begins"),
            ("begins (skill %d; combo %d)", tv, "the moves that are no punch by name"),
            ("a punch became an attack (skill %d, %s; combo %d)", tv, "a punch's move by name, with the combo"),
            ("g_tale.met++;", play, "a sign answered"), ("g_tale.missed++;", play, "a sign not answered")):
        if text not in where:
            bad.append("the wiring: " + what)
    # the log alone: g_tale is only written to, but for the lines themselves
    for line in tv.splitlines() + play.splitlines():
        code = line.split("//")[0]
        if "g_tale." in code and not re.search(r"g_tale\.(begin|told|count|move|met\+\+|missed\+\+|on\b|combo\b|moved\b)", code):
            bad.append("g_tale read elsewhere: " + line.strip()[:100])
    for b in bad:
        print("FAIL " + b)
    print("test_fight_tale: %s" % ("every case holds" if not bad else "FAILED"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
