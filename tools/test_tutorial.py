# 0.6.7 (session 41, tuto41): the game's tutorial steps that wait for its pad (vr/pad_asks.h TutorialWants) played through the
# port's input path on the PC: builds tests/tutorial_test.cpp with src/native/vr/motion.cpp (LLVM for Windows' clang++) and runs
# it (Tutorial_Fly's roof and fall in both swing styles, the trigger at the HUD's panel and off it, a fist, A; Tutorial_Move's
# and the sky fight's web, blows and dodges; the steps A, Menu and the skill button answer), then checks the wiring and texts.
# Usage: python -I tools/test_tutorial.py            Exit 0 when every case holds.
#        python -I tools/test_tutorial.py --base DIR  the same cases against another tree's sources as they were before this
#                                                     work (-DTUTO_ON_BASE): they must fail there (exit 1)
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wiring():
    """What is wrong with how the headset reads and answers the tutorial's steps, and with the texts (nothing: an empty list)."""
    bad = []
    src = ROOT / "src/native/vr"
    tasm2vr = (src / "tasm2vr.cpp").read_text(encoding="utf8")
    motion = (src / "motion.cpp").read_text(encoding="utf8")
    asks = (src / "pad_asks.h").read_text(encoding="utf8")
    # the HUD pointer in play (the game holding it) leaves the triggers alone while a tutorial step waits for the hands
    branch = re.search(r"\} else if \(three_d && fi\.views_valid && \(engine_camera_play_held\(\) \|\| g_cine_3d \|\| "
                       r"\(asks_now\.dialog && !player_fighting\(\)\)\) &&(.*?)\) \{", tasm2vr, re.S)
    if not branch or "asks_now.tutorial == kTutNone" not in branch.group(1):
        bad.append("tasm2vr.cpp: the HUD pointer runs while a tutorial step waits for the triggers (session 41: it took them all "
                   "in Tutorial_Fly's fall)")
    if "pad_asks_told(in, mev, now);" not in tasm2vr or "the tutorial's step 0x%x is up" not in tasm2vr:
        bad.append("tasm2vr.cpp: the log does not tell the tutorial's step and what it waits for")
    if not re.search(r"a\.tutorial = waits \? tutorial_wants\(step\) : kTutNone;", asks):
        bad.append("pad_asks.h: read_pad_asks does not read what the tutorial's step waits for (believed by its hold or card)")
    # (session 42) a step is believed by its hold (the level's +0x1d, as engine_camera.cpp reads it) or its card's kind
    if "word(0x134f4bc + bias)" not in asks or '{"the level\'s +0x1d", 0x134f4bc, 0x1d}' not in (src / "engine_camera.cpp").read_text(
            encoding="utf8"):
        bad.append("pad_asks.h: the tutorial's hold is not read where engine_camera.cpp reads the level's +0x1d")
    for want in ("in.asks.tutorial", "tut_r2 || a_tut_r2", "const bool fighting = in.fighting || tut_fight;",
                 "const bool a_now = c.a || m_tut_a.on(now);", "out.value[17] = c.menu || m_tut_menu.on(now)",
                 "m_tut_trust.step(tut == kTutMap"):
        if want not in motion:
            bad.append("motion.cpp: not there: " + want)
    if "the tutorial's step 0x%x took %s as its tap" not in tasm2vr:
        bad.append("tasm2vr.cpp: the log does not tell a card's tap by a trigger")
    # (session 42) the game's own "Start battle" card tells the VR way (tools/vr_data.py: the build patches the game's text)
    sys.path.insert(0, str(ROOT / "tools"))
    import vr_data
    for key in ("UI/UI_TUTO_Enter_Battle", "PUB/Controller_UI_TUTO_Enter_Battle"):
        if "trigger" not in vr_data.TEXTS.get(key, ""):
            bad.append("tools/vr_data.py: the card %s does not tell of the open hand's trigger" % key)
    texts = {n: (ROOT / "assets" / n).read_text(encoding="utf8") for n in ("controls.txt", "whats_new.txt")}
    if "Tutorial cards |" not in texts["controls.txt"]:
        bad.append("assets/controls.txt has no line Tutorial cards |")
    # (0.6.8: a draft section may stand over it)
    whats = texts["whats_new.txt"]
    top = whats[whats.find("\n0.6.7") + 1 if not whats.startswith("0.6.7") else 0:].split("\n\n0.6.6")[0]
    if not top.startswith("0.6.7") or not re.search(r"Tutorial|tutorial", top) or "fall" not in top:
        bad.append("assets/whats_new.txt: no 0.6.7 line on top for the tutorial's fall (the trigger is its swing)")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_tutorial: no clang++ at %s" % CLANG)
    base = None
    if len(sys.argv) == 3 and sys.argv[1] == "--base":
        base = Path(sys.argv[2]).resolve()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    root = base or ROOT
    exe = out / ("tutorial_test_base.exe" if base else "tutorial_test.exe")
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS"] + (["-DTUTO_ON_BASE"] if base else []) + [
           "-I", str(root / "src/native"), "-I", str(root / "src/native/xr"),
           str(ROOT / "tests/tutorial_test.cpp"), str(root / "src/native/vr/motion.cpp"), "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("test_tutorial: the build failed")
    played = subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode
    if base:
        print("test_tutorial against %s: %s" % (base, "FAILED (as it must there)" if played != 0 else "all hold"), flush=True)
        sys.exit(1 if played != 0 else 0)
    bad = wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    if not bad:
        print("PASS the wiring, the Controls line and What's new", flush=True)
    print("test_tutorial: %s" % ("all hold" if played == 0 and not bad else "FAILED"), flush=True)
    sys.exit(1 if played != 0 or bad else 0)


if __name__ == "__main__":
    main()
