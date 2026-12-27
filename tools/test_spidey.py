# Builds tests/spidey_test.cpp (spidey_sense.h: the gesture at the temple) and tests/spidey_game_test.cpp (0.6.6: the real
# spidey_sense.cpp with its bindings and lengths, against a stand-in for the game) for the PC and runs them; runs the same
# random play through today's code with the old values and through 0.6.5's own files (tests/spidey_065, frozen): not one line
# may differ; then checks the options (the same keys in the launcher and in the headset), what refuses the click in
# tasm2vr.cpp, and the texts.
# Usage: python -I tools/test_spidey.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]
OUT = ROOT / "build/tests"


def build(name, args):
    exe = OUT / (name + ".exe")
    if subprocess.run([str(CLANG)] + FLAGS + [str(a) for a in args] + ["-o", str(exe)]).returncode != 0:
        sys.exit("test_spidey: the build of %s failed" % name)
    return exe


def game_test(name, old):
    """tests/spidey_game_test.cpp with today's spidey_sense, or with 0.6.5's."""
    args = ["-I", ROOT / "tests/spidey_stub"]
    if old:
        args += ["-DSPIDEY_065", "-I", ROOT / "tests/spidey_065"]
    return build(name, args + ["-I", ROOT / "src/native", "-I", ROOT / "src/native/xr", ROOT / "tests/spidey_game_test.cpp",
                               ROOT / "src/native/vr/motion.cpp"])


def as_before(new, old):
    """What differs between today's code with the old values and 0.6.5's."""
    bad = []
    for seed in range(1, 7):
        a, b = (subprocess.run([str(e), "trace", str(seed)], capture_output=True, text=True).stdout.splitlines()
                for e in (old, new))
        uses = int(re.match(r"uses (\d+)", a[-1]).group(1)) if a else 0
        if uses < 10:
            bad.append("trace %d: only %d uses in it" % (seed, uses))
        if a != b:
            at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
            bad.append("trace %d: line %d is %r, in 0.6.5 %r" % (seed, at, b[at:at + 1], a[at:at + 1]))
    return bad


def choice(java, key):
    """(field, page, default, names, values) of a CHOICE option in Options.java."""
    m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s",(.*?)\);' % key, java, re.S)
    if not m:
        return None
    tail = re.search(r'Store\.VR,\s*"(\w+)",\s*new String\[\] \{(.*?)\},\s*new String\[\] \{(.*?)\}$', m.group(3).strip(), re.S)
    if not tail:
        return None
    return (m.group(1), m.group(2), tail.group(1), re.findall(r'"([^"]*)"', tail.group(2)),
            re.findall(r'"([^"]*)"', tail.group(3)))


def wiring():
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    head = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    read = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    for key, default, names, values in (
            ("spidey_sense_length", "5", ["3 s", "5 s", "8 s", "12 s", "20 s", "30 s", "Until you end it"],
             ["3", "5", "8", "12", "20", "30", "0"]),
            ("spidey_sense_with", "1", ["Click the left stick", "Hand at your temple", "Thumb rest + stick up"],
             ["1", "0", "2"])):
        got = choice(java, key)
        if got is None or got[1] != "CONTROLS" or got[2:] != (default, names, values):
            bad.append("Options.java: %s is %r" % (key, got))
        if not re.search(r"^\s*int %s = %s;" % (key, default), head, re.M):
            bad.append("settings.h: no int %s = %s" % (key, default))
        if not re.search(r'i\("%s", s\.%s, 0, \d+\);' % (key, key), read):
            bad.append("settings.cpp does not read " + key)
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S).group(1)
    if not re.search(r"SPIDEY_SENSE,\s*SPIDEY_LENGTH,\s*SPIDEY_WITH,\s*SPIDEY_COOLDOWN", every):
        bad.append("Options.java: the two are not right under the Spider-Sense in ALL")
    version = int(re.search(r"DEFAULTS_VERSION = (\d+);", java).group(1))
    for row in ('{"spidey_sense_with", "0", "1", "', '{"spidey_sense_length", "3", "5", "'):
        m = re.search(re.escape(row) + r'(\d+)"\}', java)
        if not m or int(m.group(1)) > version or int(m.group(1)) < 11:
            bad.append("Options.java: no DEFAULT_CHANGES row " + row)
    # the headset's frame: what refuses the click and the thumb rest layer
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    m = re.search(r"SpideyHow sense;(.*?)\n        MotionInput in;", cpp, re.S)
    block = m.group(1) if m else ""
    for want in ("taps_up", "swipe_up = qte_now.swipe != 0 && qte_now.alone", "g_phone_held", "g_phone_linger", "engine_camera_play_held()",
                 "climb_held(h)", "g_take[h].on", "g_phys[h].by_grip && g_phys[h].rope.live()",
                 "sense_buttons(fg->controls, g_settings.left_handed, blocked)", "sense.with == kSenseRestStick && play_3d",
                 "sense.scene = g_cine_3d || cine.screen || cine_wait", "sense.world = play_3d"):
        if want not in block:
            bad.append("tasm2vr.cpp: the Spider-Sense's bindings do not see " + want)
    if "play_3d && !g_phone_held && !g_opts_shown, now)" not in cpp:
        bad.append("tasm2vr.cpp: the Spider-Sense's own rule of play changed")
    # the hint in play says the binding that is chosen
    hint = re.search(r"if \(sf\.hint && sense\.with == kSenseTemple\)(.*?)\n        \}\n", cpp, re.S)
    order = re.findall(r'hint\("(hint_sense_\w+)"', hint.group(0)) if hint else []
    if order != ["hint_sense_064", "hint_sense_rest_066", "hint_sense_click_left_handed_066", "hint_sense_click_066",
                 "hint_sense_end_068"]:  # (0.6.8: and as one first begins, that it ends at once with its seconds kept)
        bad.append("tasm2vr.cpp: the Spider-Sense's hints are %r" % order)
    # the texts: the click first, nothing that still says the temple is the way or 3 seconds its length
    texts = {n: (ROOT / "assets" / n).read_text(encoding="utf8") for n in ("controls.txt", "hints.txt", "whats_new.txt")}
    if "Spider-Sense | Click the left stick, short" not in texts["controls.txt"]:
        bad.append("assets/controls.txt: the Spider-Sense is not the click")
    for want in ("Slow motion lasts", "Spider-Sense with", "Until you end it", "temple", "thumb rest"):
        if want not in texts["controls.txt"]:
            bad.append("assets/controls.txt does not tell of " + want)
    if "down for 3 seconds" in texts["controls.txt"] + java:
        bad.append("a text still says 3 seconds")
    if texts["hints.txt"].find("Spider-Sense: click the left stick") > texts["hints.txt"].find("at your temple"):
        bad.append("assets/hints.txt: the click is not the first told")
    # (reveye, session 40) the thumb rest layer is the other way round for the left-handed (spidey_sense.h sense_buttons):
    # wherever it is told as the left thumb and the right stick, that is said too
    with_help = re.search(r'"spidey_sense_with",\s*"Spider-Sense with",((?:\s*\+?\s*"(?:[^"\\]|\\.)*")+)', java)
    told = {"Options.java Spider-Sense with": "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', with_help.group(1))) if with_help else "",
            "controls.txt Spider-Sense, your way": next((l for l in texts["controls.txt"].splitlines()
                                                          if l.startswith("Spider-Sense, your way |")), "")}
    for where, text in told.items():
        if "left thumb" in text and not re.search(r"left-handed[:,] the other way round", text, re.I):
            bad.append("%s: the thumb rest told as the left thumb with no word of the left-handed's way: %r" % (where, text))
    # 0.6.8 (move46): a use while it runs ends it at once and keeps its seconds: told everywhere, and the frame asks the game
    # for what is left of it (the gesture's ms) and tells the gesture its seconds
    sense_cpp = (ROOT / "src/native/vr/spidey_sense.cpp").read_text(encoding="utf8")
    for want in ("s_asked_ms = ask.ms;", "in.length = static_cast<float>(sense_length_ms(how.length)) / 1000.0f;",
                 "g_gesture.started(now, cooldown, outlasts, static_cast<float>(s_asked_ms) / 1000.0f,",
                 "g_holder.began(s_asked_ms <= 0, outlasts);", "n.running = g_gesture.on() || g_gesture.running();"):
        if want not in sense_cpp:
            bad.append("spidey_sense.cpp does not " + want)
    length_help = re.search(r'"spidey_sense_length",\s*"Slow motion lasts",((?:\s*\+?\s*"(?:[^"\\]|\\.)*")+)', java)
    rest_help = re.search(r'"spidey_sense_cooldown",\s*"Spider-Sense rest",((?:\s*\+?\s*"(?:[^"\\]|\\.)*")+)', java)
    helps = ["".join(re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))) if m else "" for m in (length_help, rest_help)]
    if "end it at once" not in helps[0] or "kept" not in helps[0]:
        bad.append("Options.java Slow motion lasts does not tell that a use while it runs ends it, its seconds kept")
    if "kept" not in helps[1] or "refills" not in helps[1]:
        bad.append("Options.java Spider-Sense rest does not tell that the seconds left are kept and the rest refills")
    if not re.search(r"^Spider-Sense off at once \|.*ends at once and keeps the seconds", texts["controls.txt"], re.M):
        bad.append("assets/controls.txt has no line Spider-Sense off at once")
    if "use it again while it runs to end it at once" not in texts["hints.txt"]:
        bad.append("assets/hints.txt does not tell that a use while it runs ends it")
    news = texts["whats_new.txt"]
    draft = (news[news.find("\n0.6.8") + 1:] if not news.startswith("0.6.8") else news).split("\n0.6.7")[0]  # (0.6.9: a newer block may stand over it)
    if not draft.startswith("0.6.8") or "end it at once" not in draft:
        bad.append("assets/whats_new.txt: the 0.6.8 (draft) section does not tell that a use while it runs ends it")
    newest = texts["whats_new.txt"].split("\n0.6.5:")[0]
    for want in ("short click of the left stick", "Slow motion lasts", "Spider-Sense with"):
        if want not in newest:
            bad.append("assets/whats_new.txt: 0.6.6 does not tell of " + want)
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_spidey: no clang++ at %s" % CLANG)
    OUT.mkdir(parents=True, exist_ok=True)
    gesture = build("spidey_test", ["-DTVR_OVERLAY_NO_GL", "-I", ROOT / "src/native", "-I", ROOT / "src/native/xr",
                                    ROOT / "tests/spidey_test.cpp"])
    new = game_test("spidey_game_test", False)
    old = game_test("spidey_game_test_065", True)
    codes = [subprocess.run([str(e)]).returncode for e in (gesture, new)]
    bad = as_before(new, old) + wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    if not bad:
        print("PASS the old values are 0.6.5's way, frame for frame; the options, the guards' wiring, the hints and the texts",
              flush=True)
    sys.exit(1 if any(codes) or bad else 0)


if __name__ == "__main__":
    main()
