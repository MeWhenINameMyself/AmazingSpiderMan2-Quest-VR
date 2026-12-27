# 1.0.1 (item 22): builds tests/health_beat_test.cpp (vr/health_beat.h: his health read as the game's getter reads it, the
# heartbeat in both hands while it is low) for the PC and runs it, then checks that its option is the same one in the launcher
# and in the headset, on by default, and that the headset reads his health only through health_beat.h's decode (no call).
# Usage: python -I tools/test_health_beat.py     Exit 0 when every case holds.
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
KEY = "health_beat"


def wiring():
    """What is wrong with the option's wiring and the read (nothing: an empty list)."""
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s",(.*?)\);' % KEY, java, re.S)
    if not m:
        return ["Options.java has no option " + KEY]
    if m.group(2) != "HANDS":
        bad.append("its page is " + m.group(2))
    if not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO$', m.group(3).strip()):
        bad.append("Options.java: not an On/Off option of the VR settings, on by default")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or m.group(1) not in re.split(r"[\s,]+", every.group(1)):
        bad.append("Options.java: not in ALL (the launcher and the headset would not show it)")
    if not re.search(r"^\s*bool %s = true;" % KEY, (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8"), re.M):
        bad.append("settings.h: no bool %s = true" % KEY)
    if 'b("%s", s.%s);' % (KEY, KEY) not in (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp does not read it")
    tasm2vr = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    if "g_settings.health_beat && g_settings.haptics && play_3d" not in tasm2vr:
        bad.append("tasm2vr.cpp: the heartbeat is not under its option, the vibration and play")
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8")
    body = re.search(r"bool player_health\(float& health, std::uint32_t& owner\) \{(.*?)\n\}", ev, re.S)
    if not body:
        bad.append("game_events.cpp: no player_health")
    elif "health_beat::decode(rd(k + 0x14), rd(k + 0x18), rd(k + 0x1c), health)" not in body.group(1) or "call" in body.group(1):
        bad.append("game_events.cpp player_health: not the three words through health_beat::decode alone")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_health_beat: no clang++ at %s" % CLANG)
    out = Path(tempfile.mkdtemp(prefix="health_beat_"))
    exe = out / "health_beat_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"),
           str(ROOT / "tests/health_beat_test.cpp"), "-o", str(exe)]
    failed = subprocess.run(cmd).returncode != 0 or subprocess.run([str(exe)]).returncode != 0
    bad = wiring()
    for b in bad:
        print("FAIL", b)
    if not bad:
        print("PASS the option health_beat: the launcher and the headset, on by default; his health read alone")
    sys.exit(1 if failed or bad else 0)


if __name__ == "__main__":
    main()
