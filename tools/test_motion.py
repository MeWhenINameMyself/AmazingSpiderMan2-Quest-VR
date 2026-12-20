# Builds tests/motion_test.cpp with src/native/vr/motion.cpp for the PC (LLVM for Windows' clang++) and runs it.
# Usage: python -I tools/test_motion.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
# 0.6.5 the reach for the game's buttons and the slingshot (vr/reach_prompts.h): key, page, what the texts call them
OPTIONS = (("reach_prompts", "CONTROLS", "Reach for prompts"), ("slingshot", "SWINGING", "Slingshot launch"))


def option_checks():
    """What is wrong with the two options' wiring and texts (nothing: an empty list)."""
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    settings_h = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    settings_cpp = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    motion_h = (ROOT / "src/native/vr/motion.h").read_text(encoding="utf8")
    tasm2vr = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    texts = {n: (ROOT / "assets" / n).read_text(encoding="utf8") for n in ("controls.txt", "hints.txt", "whats_new.txt")}
    for key, page, name in OPTIONS:
        m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s", "([^"]*)",(.*?)\);' % key, java, re.S)
        if not m:
            bad.append("Options.java has no option " + key)
            continue
        if m.group(2) != page or m.group(3) != name:
            bad.append("Options.java %s: page %s, name %r" % (key, m.group(2), m.group(3)))
        if not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO$', m.group(4).strip()):
            bad.append("Options.java %s: not an On/Off option of the VR settings, on by default" % key)
        if not every or m.group(1) not in re.split(r"[\s,]+", every.group(1)):
            bad.append("Options.java %s: not in ALL (the launcher and the headset would not show it)" % key)
        if not re.search(r"^\s*bool %s = true;" % key, settings_h, re.M):
            bad.append("settings.h: no bool %s = true" % key)
        if 'b("%s", s.%s);' % (key, key) not in settings_cpp:
            bad.append("settings.cpp does not read " + key)
        if "m.%s = g_settings.%s;" % (key, key) not in tasm2vr:
            bad.append("tasm2vr.cpp configure_motion does not pass " + key)
        if not re.search(r"^\s*bool %s = true;" % key, motion_h, re.M):
            bad.append("motion.h MotionSettings: no bool %s = true" % key)
        for n in ("controls.txt", "whats_new.txt"):
            if name not in texts[n]:
                bad.append("assets/%s does not name %r" % (n, name))
    if "Reach for prompts (VR options, Controls)" not in texts["hints.txt"]:
        bad.append("assets/hints.txt does not say where the reach is turned off")
    for key in ("hint_reach_065", "hint_reach_both_065", "hint_sling_065"):
        if 'g_menu.hint("%s"' % key not in tasm2vr:
            bad.append("tasm2vr.cpp: no hint " + key + " (each is taught in play)")
    if "vr: reaching for the game's buttons over 10 s" not in tasm2vr:
        bad.append("tasm2vr.cpp: no 10 s log line of the reach and the slingshot")
    sys.path.insert(0, str(ROOT / "tools"))
    import vr_data
    card = vr_data.TEXTS.get("SKILL/Skills_webcatapult_description_01", "")
    if not re.search(r"both fists back", card) or not re.search(r"\bA\b", card) or len(card) > 100:
        bad.append("vr_data.py: the Web Catapult's skill card does not tell the slingshot (and A), short: %r" % card)
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_motion: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "motion_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/motion_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_motion: the build failed")
    # every case in both swing styles: 0 Physics (the default), 1 The game's own; 0.6.5 and with punches going to the
    # game as they count (punch_early, 1: option combat_speed above 0, the default) and as the fist stops (0)
    bad = [(style, early) for style in ("0", "1") for early in ("1", "0")
           if subprocess.run([str(exe), style, early]).returncode != 0]
    wiring = option_checks()
    for b in wiring:
        print("FAIL: " + b, flush=True)
    if not wiring:
        print("PASS the reach's and the slingshot's options, hints, texts and log line", flush=True)
    sys.exit(1 if bad or wiring else 0)


if __name__ == "__main__":
    main()
