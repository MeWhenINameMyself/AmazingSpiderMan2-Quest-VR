# 1.0.1 (item 60): the boss fights played through the port's input path on the PC: builds tests/boss_test.cpp with
# src/native/vr/motion.cpp (LLVM for Windows' clang++) and runs it, then checks the wiring in the headset's loop.
# Usage: python -I tools/test_boss.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wiring():
    """What is wrong with how the headset steps it (nothing: an empty list)."""
    bad = []
    t = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want, what in (
            ("qte_alone_taps(menus || g_opts_shown ? TapSeen{} : hud_taps(), now)", "the tap widgets pass QteAlone"),
            ("const bool taps_up = taps_now.kind != kTapNone && taps_now.alone;", "one over or standing still is not up"),
            ("qte_alone_arrow(menus || g_opts_shown ? QteSeen{} : hud_qte(), now)", "the swipe arrow passes QteAlone"),
            ("arrow_seen(s), s.over, kQteStillArrow, now)", "... by its own clock"),
            ("in.tap_fast_alone = qte_alone_mash(mash_widget, mash_gauge, now);", "the tap-fast gauge passes QteAlone"),
            ("(g_cine_3d || !boss_asks(asks_now) || game_card_up(asks_now))", "the HUD pointer leaves a boss's sign the triggers"),
            ("boss_told(in, mev, now);", "the boss's log lines"),
            ("g_boss_sign = sign_up && now - s_no_sign_at < 20.0;", "a sign that stands never keeps the phone away for good"),
            ("const bool sign_up = asks_now.boss_fight == 1 && asks_now.boss_target && asks_now.boss_live;", "Electro's live sign alone counts for the phone (another boss's could stand for good)"),
            ("if (in_combat(now) || player_fighting() || g_boss_sign || (!new_way && !behind_hip(fi, h))) {", "the phone is not taken with his sign up"),
            ("if (g_boss_sign) return phone_away(env, now, \"a boss's sign\", g_phone_away_fight, true);", "the phone in his hand goes as his sign comes up"),
            ("boss_card(asks_now, play_3d, menus, now);", "what works in his fight, on the retry screen"),
            ("const bool retry = menus && !play && game_screen(screen) && retry_screen(screen);", "... on it alone"),
            ('if (!s_cards.up() || g_opts_shown) g_menu.moment_over("boss_card");', "... gone with it")):
        if want not in t:
            bad.append("tasm2vr.cpp: not there: %s (%s)" % (want, what))
    # the owner's rule: nothing pops up in fights. What runs in them tells the log alone, the cards have one way out
    for name in ("boss_told", "held_back_told"):
        body = re.search(r"\nvoid %s\(.*?\n}\n" % name, t, re.S)
        if not body or "g_menu" in body.group(0):
            bad.append("tasm2vr.cpp: %s shows something on the headset in a fight" % name)
    if t.count("boss_card_text(") != 1 or t.count("s_cards.step(") != 1:
        bad.append("tasm2vr.cpp: a boss's card has another way out than boss_card's")
    # the game's own tip in Aleksei's fight: his sign's press is R1 (a hand's pull at him, the right stick's click), never B
    tip = re.search(r"Alexsei_waves_tutorial01': '([^']*)'", (ROOT / "tools/vr_data.py").read_text(encoding="utf8"))
    if not tip or "press B" in tip.group(1) or "click the right stick" not in tip.group(1):
        bad.append("vr_data.py: the tip at Aleksei names a button that does not hold him")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_boss: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "boss_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-missing-field-initializers",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/boss_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)] + sys.argv[1:]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("test_boss: the build failed")
    played = subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode
    bad = wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    if not bad:
        print("PASS the wiring", flush=True)
    print("test_boss: %s" % ("all hold" if played == 0 and not bad else "FAILED"), flush=True)
    sys.exit(1 if played != 0 or bad else 0)


if __name__ == "__main__":
    main()
