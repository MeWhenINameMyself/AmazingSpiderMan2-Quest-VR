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
    # the hook: in the list once, and the list fits guest.cpp's table (kMaxHooks), off at its first line, never calling the game
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8")
    pushes = re.findall(r"list\.push_back\(\{\s*(0x[0-9a-fA-F]+)", ev)
    room = re.search(r"constexpr int kMaxHooks = (\d+);", (ROOT / "src/native/game/guest.cpp").read_text(encoding="utf8"))
    if pushes.count("0x4ddf00") != 1:
        bad.append("game_events.cpp: 0x4ddf00 is not once in the list of hooks")
    if not room or len(pushes) > int(room.group(1)):  # one past the table is left out of the game
        bad.append("game_events.cpp: %d hooks, more than guest.cpp's table holds" % len(pushes))
    body = re.search(r"bool sound_event_hook\(Cpu& cpu\) \{\r?\n(.*?)\r?\n\}", ev, re.S)
    if not body:
        bad.append("game_events.cpp: no sound_event_hook")
    else:
        # 1.0.1 (item 77): two blocks of the web sound's may stand before it, each behind a flag of its own and nothing outside them
        # (item 88: a third, the names for the log; item 103: a fourth, for one without webs: its flag is one relaxed read)
        lines = [l for l in body.group(1).splitlines() if l.strip() and not l.strip().startswith("//")]
        load = "    if (%s.load(std::memory_order_relaxed)) {"
        no_webs = "    if (no_webs_on()) {  // 1.0.1 (item 103): he has no webs: what one sounds like is not heard of him"
        if "\nbool no_webs_on() { return g_nw.on.load(std::memory_order_relaxed); }\n" not in (ROOT / "src/native/vr/no_webs_game.inl").read_text(encoding="utf8"):
            bad.append("no_webs_game.inl: no_webs_on is more than one relaxed read")
        # 1.0.3: first of all the game's copy of a web already heard: one look at the name's first letter, whatever the options
        door = "    {   // 1.0.3 (web_sound.h fly_copy)"
        if lines and lines[0].startswith(door):
            if "        if (n != nullptr && n[0] == 'e' && web_door_hook(w, n)) {" not in lines[:6]:
                bad.append("sound_event_hook: the web's door looks at more than the name's first letter")
            lines = lines[lines.index("    }") + 1:]
        else:
            bad.append("sound_event_hook: the web's door is not first")
        for flag in (load % "g_web_sound_copies", load % "g_wd.quiet", no_webs, load % "g_names_on"):
            if lines and lines[0] == flag:
                lines = lines[lines.index("    }") + 1:] if "    }" in lines else []
        if not lines or lines[0] != "    if (!g_event_on.load(std::memory_order_relaxed)) return false;":
            bad.append("sound_event_hook: with both options off it does not return at once")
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
