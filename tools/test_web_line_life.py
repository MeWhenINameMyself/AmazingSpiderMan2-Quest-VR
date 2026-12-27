# 1.0.1 (item 35; the owner: "the web kind of gets stuck ... in combat ... in dialogue ... it didn't really go away even after
# I shot a web"; players: "webs rendering in random directions unprompted"). Builds tests/web_line_life_test.cpp (the real
# web_line_life.h in a model of the game's web lines and of the port's strand rule) and runs it, then checks the wiring in the
# sources and the game's file at the places the rule relies on (the update 0x2c313c, the line's show flag setter 0x28f3f4, the
# player class's +0x110).
# Usage: python -I tools/test_web_line_life.py     Exit 0 when every case holds.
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
    off = struct.unpack_from("<I", data, 28)[0]
    for i in range(struct.unpack_from("<H", data, 44)[0]):
        kind, o, v, _, size = struct.unpack_from("<IIIII", data, off + 32 * i)
        if kind == 1 and v <= va < v + size:
            return data[va - v + o:va - v + o + n]
    return b""


def word(data, va):
    b = at(data, va, 4)
    return struct.unpack("<I", b)[0] if len(b) == 4 else None


def src(rel):
    p = ROOT / rel
    return p.read_text(encoding="utf8", errors="replace") if p.is_file() else ""


def wiring():
    bad = []
    ec = src("src/native/vr/engine_camera.cpp")
    eh = src("src/native/vr/engine_camera.h")
    if '#include "vr/web_line_life.h"' not in ec:
        bad.append("engine_camera.cpp does not include vr/web_line_life.h")
    m = re.search(r"void note_web_line\(std::uint32_t web\) \{(.*?)\n\}", ec, re.S)
    body = m.group(1) if m else ""
    if not body:
        bad.append("engine_camera.cpp: note_web_line not found")
    for need, why in ((r"web \+ 0x14c", "the line's show flag W+0x14c"), (r"\(flags & 1u\)", "its bit 0"),
                      (r"player \+ 0x420", "his right swing line"), (r"player \+ 0x424", "his left swing line"),
                      (r"g_web_lives\[port\]\.step\(web, l\.state, his, shown,", "the line's life stepped"),
                      (r"l\.drawn = why == web_line_life::Why::kDrawn", "drawn set"),
                      (r"vr: 1\.0\.1 a web line of the game's", "its log line")):
        if not re.search(need, body):
            bad.append("note_web_line lacks %s" % why)
    # the life is stepped before the step's choice between two lines of a hand, and a live one wins
    i_life = body.find("g_web_lives[port].step")
    i_was = body.find("const WebLine& was")
    if i_life < 0 or i_was < 0 or i_life > i_was:
        bad.append("note_web_line: the life must be stepped before the choice between two lines of one hand")
    if "was.drawn && !l.drawn) return;" not in body:
        bad.append("note_web_line: a line that is none of his must not replace a live one of the same step")
    m = re.search(r"bool engine_camera_web_line\(int hand, WebLine& out\) \{(.*?)\n\}", ec, re.S)
    if not m or "out.drawn" not in m.group(1):
        bad.append("engine_camera_web_line does not give out a line that is none of his as none")
    if "bool drawn = true;" not in eh:
        bad.append("engine_camera.h: WebLine has no drawn")
    tv = src("src/native/vr/tasm2vr.cpp")
    m = re.search(r"void web_strands\(WebStrand out\[2\], bool own, double now(?:, const WorldFromRoom\* other(?: = nullptr)?)?\) \{(.*?)\n\}", tv, re.S)
    if not m or "engine_camera_web_line(h, line) && line.state <= 2" not in m.group(1):
        bad.append("tasm2vr.cpp web_strands no longer draws by engine_camera_web_line")
    elif not re.search(r"const bool seen = there && web_line_life::game_line_drawn\(own && g_physics_on, g_phys\[h\]\.rope\.state != RopeState::kNone\);"
                       r".*?\n        if \(there && !seen\) \{.*?s_gone\[h\] = -10;.*?continue;", m.group(1), re.S):
        bad.append("tasm2vr.cpp web_strands: with Physics swinging a line of the game's is drawn at a hand with no web of his (1.0.2)")
    # his own webs: the guard in phys_webs_pulled (each hand, after its let-go and hand-over), by the motion's web out
    m = re.search(r"void phys_webs_pulled\(const MotionEvents& mev, bool play, double now\) \{(.*?)\n\}", tv, re.S)
    pw = m.group(1) if m else ""
    g = pw.find("web_line_life::his_web_orphaned(p.rope.live(), p.by_grip, g_motion.web_out(h))")
    if g < 0 or pw.find("if (mev.web_let_go[h])") > g or pw.find("if (quiet) g_take[h] = WebTake{};") > g:
        bad.append("tasm2vr.cpp phys_webs_pulled: the guard for a web with no trigger on it missing or before the let-go")
    if "vr: 1.0.1 a web of his was still held with no trigger on it" not in pw:
        bad.append("tasm2vr.cpp phys_webs_pulled: the guard's log line missing")
    if "bool web_out(int h) const { return m_web_out[h]; }" not in src("src/native/vr/motion.h"):
        bad.append("motion.h: Motion::web_out missing")
    data = game_file()
    if data is None:
        print("test_web_line_life: no game file here: its checks skipped")
        return bad
    # the update 0x2c313c: W+0x310 the state (ldr r5, [r0, #0x310]); 1 -> 2 after the clip's vtbl +0x24 (ldr r0,[r0,#0x168];
    # ldr r3,[r0]; ldr r3,[r3,#0x24]; blx r3); 2 stays while player +0x424 / +0x420 is the line
    if word(data, 0x2c3144) != 0xE5905310:
        bad.append("the game's file: 0x2c3144 is not ldr r5, [r0, #0x310] (the web line's state)")
    if [word(data, 0x2c316c + 4 * k) for k in range(4)] != [0xE5900168, 0xE5903000, 0xE5933024, 0xE12FFF33]:
        bad.append("the game's file: state 1 does not ask its clip W+0x168 (vtbl +0x24) at 0x2c316c")
    if word(data, 0x2c3188) != 0xE3A03002 or word(data, 0x2c318c) != 0xE5843310:
        bad.append("the game's file: state 1 does not turn 2 at 0x2c3188")
    if word(data, 0x2c3320) != 0xE5953424 or word(data, 0x2c3334) != 0xE5953420:
        bad.append("the game's file: state 2 does not test player +0x424 / +0x420 at 0x2c3320 / 0x2c3334")
    if word(data, 0x2c334c) != 0xE3A03003 or word(data, 0x2c3350) != 0xE5843310:
        bad.append("the game's file: a line held that is not his does not turn 3 at 0x2c334c")
    # the line's vtable 0x12f9360: +0x78 the show setter 0x28f3f4 (orr r3, r3, #1 / bic r3, r3, #1 on [r0, #0x14c])
    if word(data, 0x12f9360 + 0x78) != 0x28F3F4:
        bad.append("the game's file: the web line's vtable +0x78 is not 0x28f3f4")
    if word(data, 0x28f410) != 0xE590314C or word(data, 0x28f418) != 0xE3833001 or word(data, 0x28f420) != 0xE580314C:
        bad.append("the game's file: 0x28f3f4 does not set W+0x14c bit 0 as it shows the line")
    if word(data, 0x28f508) != 0xE3C33001 or word(data, 0x28f510) != 0xE580314C:
        bad.append("the game's file: 0x28f3f4 does not clear W+0x14c bit 0 as it hides the line")
    # the pool's shot 0x2eedfc shows the line it shoots: vtbl +0x78 with 1
    if [word(data, 0x2eee90 + 4 * k) for k in range(3)] != [0xE3A01001, 0xE5933078, 0xE12FFF33]:
        bad.append("the game's file: the pool's shot 0x2eedfc does not show its line (vtbl +0x78, 1) at 0x2eee90")
    # his class (vtable 0x12fa490): +0x110 returns 1, so the update keeps a line held only while it is his swing line
    if word(data, 0x12fa490 + 0x110) != 0x265E6C or word(data, 0x265E6C) != 0xE3A00001:
        bad.append("the game's file: the player class's +0x110 is not 'return 1' (0x265e6c)")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_line_life: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_line_life_test.exe"
    native = ROOT / "src/native"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(native), str(ROOT / "tests/web_line_life_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("FAIL test_web_line_life: the build failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_web_line_life: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
