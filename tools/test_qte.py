# 0.6.6: the game's quick-time events (vr/qte.h) played through the port's input path on the PC: builds tests/qte_test.cpp with
# src/native/vr/motion.cpp (LLVM for Windows' clang++) and runs it (the whole Electro chain of MainMission002, every kind of
# circle, bar and arrow, first and third person), then checks the wiring and the texts.
# Usage: python -I tools/test_qte.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wiring():
    """What is wrong with how the headset reads and answers them, and with the texts (nothing: an empty list)."""
    bad = []
    src = ROOT / "src/native/vr"
    tasm2vr = (src / "tasm2vr.cpp").read_text(encoding="utf8")
    motion = (src / "motion.cpp").read_text(encoding="utf8")
    events = (src / "game_events.cpp").read_text(encoding="utf8")
    if "in.taps = taps_now;" not in tasm2vr or "hud_taps()" not in tasm2vr:
        bad.append("tasm2vr.cpp does not give the motion the tap circles (in.taps from hud_taps)")
    if "in.qte = " not in tasm2vr or "hud_qte()" not in tasm2vr:
        bad.append("tasm2vr.cpp does not give the motion the swipe arrow (in.qte from hud_qte)")
    if len(re.findall(r"&& !taps_up(?:\)| &&\n)", tasm2vr)) != 2:
        bad.append("tasm2vr.cpp: the pointer is not off on both of its paths while a tap widget is up")
    # L1 only for a circle or bar; R1 the right stick's click otherwise, as in 0.6.5
    if not re.search(r"out\.value\[11\] = \(taps\.up && taps\.press\[0\]\) \|\|\s*\(!taps_only && \(\(point && m_point_code == 11\)", motion):
        bad.append("motion.cpp: L1 (code 11) is not the left circle's alone while one is up")
    if not re.search(r"out\.value\[12\] = \(r1_taps && taps\.press\[1\]\) \|\|\s*\(!\(r1_taps && taps_only\) && \(\(point && m_point_code == 12\)", motion) \
            or "const bool point = (click[1] && !(boss_all && now < m_boss_ask)) || m_point.on(now);" not in motion:
        bad.append("motion.cpp: R1 (code 12) is not the right circle's while one is up and the stick's click otherwise")
    # the reader writes nothing of the game's (no store through a guest pointer in hud_taps / hud_qte)
    block = re.search(r"QteSeen hud_qte\(\) \{.*?\nGameEvents take_game_events", events, re.S)
    if not block:
        bad.append("game_events.cpp: hud_qte / hud_taps not found")
    elif re.search(r"guest_ptr<(?!const )", block.group(0)) or "Cpu::call" in block.group(0):
        bad.append("game_events.cpp: hud_qte / hud_taps must only read the game's memory (pointers to const, no call)")
    for name in ("0x1350bb8", "0x134fa98", "0x1350430", "0xf20a90"):
        if name not in events:
            bad.append("game_events.cpp: the reader does not use " + name)
    texts = {n: (ROOT / "assets" / n).read_text(encoding="utf8") for n in ("controls.txt", "hints.txt", "whats_new.txt")}
    for label in ("Swipe arrows |", "Tap circles |", "Pull bars |", "Shoot bar |"):
        if label not in texts["controls.txt"]:
            bad.append("assets/controls.txt has no line " + label)
    # (reveye, session 40) what each feels like (tasm2vr.cpp: swipe.pushed / counted, taps opened / shoot_in / took): told too
    lines = {l.split(" |")[0]: l for l in texts["controls.txt"].splitlines() if " | " in l}
    for label, feel in (("Swipe arrows", r"tick.*as the game counts it"), ("Tap circles", r"buzzes.*as the game takes"),
                        ("Pull bars", r"as the game takes"), ("Shoot bar", r"both hands buzz")):
        if not re.search(feel, lines.get(label, ""), re.I):
            bad.append("assets/controls.txt %s: what it feels like is not told (%s)" % (label, feel))
    for key in ("hint_swipe_066", "hint_taps_066", "hint_pull_066", "hint_shoot_066"):
        if 'g_menu.hint("%s"' % key not in tasm2vr:
            bad.append("tasm2vr.cpp: no hint " + key + " (each is taught in play)")
    whats = texts["whats_new.txt"]
    at = whats.find("\n\n0.6.6")  # (0.6.7: the newer versions' sections above it)
    whats = whats[at + 2:] if at >= 0 else whats
    if not whats.startswith("0.6.6"):
        bad.append("assets/whats_new.txt has no 0.6.6 section")
    elif not re.search(r"circles to tap", whats.split("\n\n0.6.5")[0], re.I):
        bad.append("assets/whats_new.txt 0.6.6 does not tell of the circles")
    if "qte: widget %d" not in tasm2vr:
        bad.append("tasm2vr.cpp: no log line of the tap widgets")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_qte: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "qte_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/qte_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_qte: the build failed")
    played = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    if not bad:
        print("PASS the wiring, the hints, the Controls lines and What's new", flush=True)
    print("test_qte: %s" % ("all hold" if played == 0 and not bad else "FAILED"), flush=True)
    sys.exit(1 if played != 0 or bad else 0)


if __name__ == "__main__":
    main()
