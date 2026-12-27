# 1.0.1 (session 93): in a fight a tap is a web shot, a hold past the enemies the long web of a swing. Builds tests/web_hold_test.cpp
# (vr/web_hold.h and the real vr/motion.cpp) and runs it, then checks how the headset's frame and the game's step use it, and the
# game's own way out of a fight in its file. Usage: python -I tools/test_web_hold.py     Exit 0 when every case holds.
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def game_file():
    for p in (ROOT / "re/bin/libtasm2arm32.so", Path("C:/TASM2Quest/re/bin/libtasm2arm32.so")):
        if p.is_file():
            return p.read_bytes()
    return None


def word(data, va):
    off = struct.unpack_from("<I", data, 28)[0]
    for i in range(struct.unpack_from("<H", data, 44)[0]):
        kind, o, v, _, size = struct.unpack_from("<IIIII", data, off + 32 * i)
        if kind == 1 and v <= va < v + size:
            return struct.unpack_from("<I", data, va - v + o)[0]
    return 0


def goes_to(data, va):
    """Where the bl at `va` goes, or 0."""
    w = word(data, va)
    return (va + 8 + (((w & 0xffffff) ^ 0x800000) - 0x800000) * 4) & 0xffffffff if (w >> 24) == 0xeb else 0


def wiring():
    bad = []
    src = ROOT / "src/native/vr"
    files = {n: (src / n).read_text(encoding="utf8") for n in ("game_events.cpp", "tasm2vr.cpp", "settings.cpp", "motion.cpp")}
    for name, text, what in (
            ("game_events.cpp", "kLeaveFight = 0x32bbdc, kHasAbility = 0x280250", "the game's own way out, his ability asked"),
            ("game_events.cpp", "combat_leave_step();        // 1.0.1", "the way out in the game's step alone"),
            ("game_events.cpp", "if (d.tries >= kLeaveTries) {", "asked a few times at most"),
            ("game_events.cpp", "if (rd(player + 0x4ac) != 0) return kLeaveElectro;", "never out of Electro's own fight"),
            ("game_events.cpp", "if (rd8(player + 0x604) != 0) return kLeaveScript;", "never where the game keeps him"),
            ("tasm2vr.cpp", "in.fight_exit = on && combat_leave_state().may;", "the motion told whether he may leave"),
            ("tasm2vr.cpp", "fight_long_asks(in, fi, cam, now);", "the enemies and the world for the motion"),
            ("tasm2vr.cpp", "fight_long_told(mev, in);", "the leaving asked"),
            ("tasm2vr.cpp", "m.fight_long_web = g_settings.fight_long_web;", "the option given to the motion"),
            ("tasm2vr.cpp", "vr: 1.0.1 long webs out of a fight over 10 s", "the 10 s line"),
            ("tasm2vr.cpp", "g_phys[h].sound.let_go_as_tap(now, g_phys[h].shot_until >= 0, g_phys[h].sounded) && g_physics_on;",
             "whether a pull let go at once was heard"),
            ("tasm2vr.cpp", "if (mev.web_tap[h]) combat_web_tap(h, heard);", "... told with its tap"),
            ("tasm2vr.cpp", "if (mev.tap_late[0] || mev.tap_late[1]) s_copies.none();", "no game swing waited for after it"),
            ("game_events.cpp", "if (web_sound::shot_event(n) && web_shot_heard()) return true;", "the clip's web shot sound left out"),
            ("game_events.cpp", "if (web_sound::shot_sound(n, port_sound_playing()) && web_shot_heard()) {", "the combos' own too"),
            ("settings.cpp", 'b("fight_long_web", s.fight_long_web);', "the option read"),
            ("motion.cpp", "now - m_leave_at > kLeaveMost", "a fight that keeps him: the web let go")):
        if text not in files[name]:
            bad.append("%s: %s" % (name, what))
    if files["tasm2vr.cpp"].count("combat_leave_frame(false, false);") != 2:
        bad.append("tasm2vr.cpp: no leaving while the VR options are up or while unfocused")
    if files["game_events.cpp"].count("kLeaveFight,") != 1:
        bad.append("game_events.cpp: the way out called from one place")
    options = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    if '"fight_long_web"' not in options or options.count("FIGHT_LONG_WEB") < 2:
        bad.append("Options.java: fight_long_web, shown on a page")
    data = game_file()
    if data is None:
        print("note: no libtasm2arm32.so here: the game's words not checked")
        return bad
    for va, to, what in ((0x32bea0, 0x32bbdc, "going to a dock leaves the fight"),
                         (0x32c990, 0x32bbdc, "the player's update leaves it as the enemies are gone")):
        if goes_to(data, va) != to:
            bad.append("the game's file at 0x%x: %s" % (va, what))
    for va, w, what in ((0x307230, 0xe590430c, "IsMCInCombat reads +0x30c"), (0x307234, 0xe2044001, "... its bit 0")):
        if word(data, va) != w:
            bad.append("the game's file at 0x%x: %s" % (va, what))
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_hold: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_hold_test.exe"
    native = ROOT / "src/native"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS",
           "-I", str(native), "-I", str(native / "xr"), str(ROOT / "tests/web_hold_test.cpp"), str(native / "vr/motion.cpp"),
           "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("FAIL test_web_hold: the build failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_web_hold: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
