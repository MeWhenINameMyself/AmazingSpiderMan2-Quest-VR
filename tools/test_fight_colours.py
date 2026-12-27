# 1.0.1 (item 83): builds and runs tests/fight_colours_test.cpp (the real combat_colours.h, combat_marks.h) and checks the wiring:
# the shader's line colour, the three options on both sides with one order of colours. Usage: python -I tools/test_fight_colours.py
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "fight_colours_test.exe"
    native = ROOT / "src/native"
    if subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS",
                       "-I", str(native), "-I", str(native / "xr"), str(ROOT / "tests/fight_colours_test.cpp"), "-o", str(exe)]).returncode:
        sys.exit("test_fight_colours: the build failed")
    code = subprocess.run([str(exe)]).returncode
    read = lambda p: (ROOT / p).read_text(encoding="utf8")
    overlay, main_cpp, cfg = read("src/native/vr/overlay.cpp"), read("src/native/vr/tasm2vr.cpp"), read("src/native/vr/settings.cpp")
    java, colours = read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), read("src/native/vr/combat_colours.h")
    bad = []
    if "mix(v_rgb.rgb, v_line.rgb, core * 0.85)" not in overlay or "layout(location = 4) in vec4 a_line;" not in overlay or \
            "v_line = a_line;" not in overlay or not re.search(r"for \(int i = 0; i < 5; i\+\+\) \{[^\n]*\n\s*glEnableVertexAttribArray\(i\);\n\s*glVertexAttribPointer\(i, 4, GL_FLOAT, GL_FALSE, sizeof\(marks::MarkVertex\)", overlay):
        bad.append("overlay.cpp: the line's colour is not drawn")
    body = main_cpp[main_cpp.find("void combat51_marks("):]
    body = body[:body.find("\n}\n")]
    a, b = body.find("marks::plan("), body.find("fight_colours::paint(ov.marks, ov.mark_count, c);")
    if not 0 <= a < b or "g_settings.fight_colours, g_fight_character" not in body:
        bad.append("tasm2vr.cpp: the marks are not painted after they are planned")
    if main_cpp.find("g_fight_suit_known = worn.ok") > main_cpp.find("combat51_marks(ov, fi") or "g_fight_suit_known = worn.ok" not in main_cpp:
        bad.append("tasm2vr.cpp: the suit worn is not known before the marks")
    wired = re.search(r"chars::frame\(now[^\n]*\n(.*?)\n    \}\n", main_cpp, re.S)  # the character played sets them, Spider-Man himself does not
    if not wired or "const bool named = chars::fight_colours(four);" not in wired.group(1) or \
            "if (named) his = {four[0], four[1], four[2], four[3]};" not in wired.group(1) or \
            "g_fight_character = named ? &his : nullptr;" not in wired.group(1):
        bad.append("tasm2vr.cpp: the character played does not give his colours to the arrows and circles")
    if 'b("fight_colours", s.fight_colours);' not in cfg or 'i("arrow_colour", s.arrow_colour, 0, 9);' not in cfg or \
            'i("circle_colour", s.circle_colour, 0, 9);' not in cfg:
        bad.append("settings.cpp: the three options")
    names = re.search(r"COLOUR_NAMES = \{(.*?)\};", java, re.S)
    names = re.findall(r'"([^"]+)"', names.group(1)) if names else []
    picks = re.findall(r"// (\d) (\w+)", colours[colours.find("kPicks[] = {"):colours.find("kPickCount")])
    if [n.lower() for n in names] != [p[1] for p in picks] or [int(p[0]) for p in picks] != list(range(10)):
        bad.append("the colours' order in Options.java and combat_colours.h: %s / %s" % (names, picks))
    if "FIGHT_COLOURS, ARROW_COLOUR, CIRCLE_COLOUR," not in java:
        bad.append("Options.java: the three rows are not in the menus")
    for x in bad:
        print("FAIL " + x)
    print("test_fight_colours: %s" % ("PASS" if code == 0 and not bad else "FAILED"))
    sys.exit(1 if code or bad else 0)


if __name__ == "__main__":
    main()
