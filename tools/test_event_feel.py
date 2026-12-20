# Builds tests/event_feel_test.cpp (vr/event_feel.h: the game's own events felt in the hands, option haptic_events) for
# the PC and runs it, then checks that its option is the same one in the launcher and in the headset, on by default, told
# of in the texts, and that its hook is the last of the list and as event_feel.h expects (tools/hook_check.py proves the
# hook itself against the game).
# Usage: python -I tools/test_event_feel.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
KEY = "haptic_events"


def option_checks():
    """What is wrong with the option's wiring (nothing: an empty list)."""
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s",(.*?)\);' % KEY, java, re.S)
    if not m:
        return ["Options.java has no option " + KEY]
    if m.group(2) != "HANDS":
        bad.append("its page is " + m.group(2))
    if not re.search(r'Store\.VR, "1", ON_OFF,\s+ONE_ZERO$', m.group(3).strip()):
        bad.append("Options.java: not an On/Off option of the VR settings, on by default")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or m.group(1) not in re.split(r"[\s,]+", every.group(1)):
        bad.append("Options.java: not in ALL (the launcher and the headset would not show it)")
    if not re.search(r"^\s*bool %s = true;" % KEY, (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8"), re.M):
        bad.append("settings.h: no bool %s = true" % KEY)
    if 'b("%s", s.%s);' % (KEY, KEY) not in (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp does not read it")
    for name, want in (("controls.txt", "Feel the game (first person) | "), ("hints.txt", "Game events (VR options, ")):
        if want not in (ROOT / "assets" / name).read_text(encoding="utf8"):
            bad.append("assets/%s does not tell of it: %r" % (name, want))
    # the hook: the last of the list (the 32nd of guest.cpp's 32), off at its first line, never calling the game
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8")
    pushes = re.findall(r"list\.push_back\(\{\s*(0x[0-9a-fA-F]+)", ev)
    if not pushes or pushes[-1] != "0x4ddf00":
        bad.append("game_events.cpp: 0x4ddf00 is not the last hook of the list")
    body = re.search(r"bool sound_event_hook\(Cpu& cpu\) \{\r?\n(.*?)\r?\n\}", ev, re.S)
    if not body:
        bad.append("game_events.cpp: no sound_event_hook")
    else:
        lines = body.group(1).splitlines()
        if "if (!g_event_on.load(std::memory_order_relaxed)) return false;" not in lines[0]:
            bad.append("sound_event_hook: its first line is not the option's return")
        if re.search(r"game_call|Cpu::call|\.call\(|return true", body.group(1)):
            bad.append("sound_event_hook: calls the game or skips its function")
        if re.search(r"guest_ptr<(?!const)", body.group(1)):
            bad.append("sound_event_hook: may write the game's memory")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_event_feel: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "event_feel_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), str(ROOT / "tests/event_feel_test.cpp"), "-o",
           str(exe)]
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_event_feel: the build failed")
    bad = option_checks()
    for b in bad:
        print("FAIL: " + b, flush=True)
    code = subprocess.run([str(exe)]).returncode
    sys.exit(code if code != 0 else 1 if bad else 0)


if __name__ == "__main__":
    main()
