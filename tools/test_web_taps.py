# 0.6.9 (inputs O): webs from the triggers in a fight. Builds tests/web_taps_test.cpp (vr/web_taps.h and the real vr/motion.cpp
# against a model of the game's fight) and runs it, then checks how the game's hooks and the headset's frame use it.
# Usage: python -I tools/test_web_taps.py     Exit 0 when every case holds.
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def game_file():
    """The game's binary (the tree's, or the project's: a working copy has no re/)."""
    for p in (ROOT / "re/bin/libtasm2arm32.so", Path("C:/TASM2Quest/re/bin/libtasm2arm32.so")):
        if p.is_file():
            return p.read_bytes()
    return None


def at(data, va, n):
    """`n` bytes at a file address of the ELF (its loadable parts)."""
    off = struct.unpack_from("<I", data, 28)[0]
    for i in range(struct.unpack_from("<H", data, 44)[0]):
        kind, o, v, _, size = struct.unpack_from("<IIIII", data, off + 32 * i)
        if kind == 1 and v <= va < v + size:
            return data[va - v + o:va - v + o + n]
    return b""


def wiring():
    bad = []
    src = ROOT / "src/native/vr"
    events = (src / "game_events.cpp").read_text(encoding="utf8")
    tasm2vr = (src / "tasm2vr.cpp").read_text(encoding="utf8")
    for text, what in (
            ("lr != 0x3071b4 && lr != 0x308074 && lr != 0x3070dc", "the three places the game asks for the web button"),
            # 0.6.10: the attack button is answered at all three of its asks (0x3080a0: a combo asked with its skill) for the
            # waiting throw alone, so a punch's own X never takes the window before the web combo (web_taps_test after_a_punch)
            ("lr != 0x3070fc && lr != 0x307154 && lr != 0x3080a0", "a kept punch's combo, asked with its skill"),
            ("combat_speed::button_answer(g_cd.waiting.n > 0,", "the attack button answered for the waiting throw alone"),
            ("g_wd.taps.begin(skill, combat_clock())", "a shot or a web combo takes the waiting tap"),
            ("h = g_wd.taps.ball(combat_clock());", "each ball asks for its hand"),
            ("web_hand = g_wd.taps.aim_hand();", "the target is the next ball's hand's"),
            ("web_taps::nearest_ahead(", "no enemy on the line: the nearest ahead")):
        if text not in events:
            bad.append("game_events.cpp: " + what)
    for text, what in (
            ("in.fighting = fight_step(play_3d, now);", "the steady fight (FightLatch) is what the triggers go by"),
            ("if (mev.web_tap[h]) combat_web_tap(h, heard);", "the taps given to the game's step"),
            ("in.web_wait[h] = combat_web_waits(h);", "a waiting tap's hand keeps its line"),
            ("(asks_now.dialog && !player_fighting())", "a line of talk in a fight leaves the triggers alone"),
            ("g_web_balls_felt[h] += ev.web_balls[side];", "each ball felt in the hand it leaves"),
            ("vr: webs in fights over 10 s", "the 10 s line"),
            ("vr: a fight begins", "the fight's begin logged"),
            ("vr: the fight ends", "the fight's end logged")):
        if text not in tasm2vr:
            bad.append("tasm2vr.cpp: " + what)
    if tasm2vr.count("combat_web_frame(false, false, false, false);") != 2:
        bad.append("tasm2vr.cpp: the taps are off while the VR options are up and while unfocused")
    # the game's words: what the hooks go by, in its file
    data = game_file()
    if data is None:
        print("note: no libtasm2arm32.so here: the game's words not checked")
    else:
        for va, want, what in ((0x11998dc, b"combatshootl\0", "the left ball's event name"),
                               (0x1199928, b"combatshootr\0", "the right ball's event name"),
                               (0x3071ac, bytes.fromhex("0d10a0e3"), "IsCombatRangeTriggered asks button 13"),
                               (0x30806c, bytes.fromhex("0d10a0e3"), "the web combo asks button 13"),
                               (0x3070d4, bytes.fromhex("0d10a0e3"), "the web combo without a skill asks button 13"),
                               (0x308098, bytes.fromhex("0c10a0e3"), "the punch combo asks button 12"),
                               (0x28219c, bytes.fromhex("0c0390e5"), "the fight flag's word +0x30c")):
            if at(data, va, len(want)) != want:
                bad.append("the game's file at 0x%x: %s" % (va, what))
        # each return address is the one after a call of IsBtnPressed 0x282fb4
        for call in (0x3071b0, 0x308070, 0x3070d8, 0x30809c):
            w = struct.unpack("<I", at(data, call, 4))[0]
            to = (call + 8 + (((w & 0xffffff) ^ 0x800000) - 0x800000) * 4) & 0xffffffff
            if (w >> 24) != 0xeb or to != 0x282fb4:
                bad.append("the game's file at 0x%x: not a call of IsBtnPressed" % call)
    # texts
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    hints = (ROOT / "assets/hints.txt").read_text(encoding="utf8")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    if not re.search(r"^Web shot \|.*[Tt]ap.*as fast as", controls, re.M) or not re.search(r"^Web combo \|", controls, re.M):
        bad.append("controls.txt: the taps and the web combo")
    if "as fast as you like" not in hints:
        bad.append("hints.txt: the taps")
    if "every quick tap" not in news.split("\n0.6.8:")[0].lower():
        bad.append("whats_new.txt: 0.6.9's webs in a fight")
    options = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    if '"web_taps"' not in options or options.count("WEB_TAPS") < 2:
        bad.append("Options.java: web_taps, shown on a page")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_taps: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_taps_test.exe"
    native = ROOT / "src/native"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS",
           "-I", str(native), "-I", str(native / "xr"), str(ROOT / "tests/web_taps_test.cpp"), str(native / "vr/motion.cpp"),
           "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("FAIL test_web_taps: the build failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_web_taps: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
