# 0.6.10 (regress64, the owner's point 6: "as soon as I shoot the web, I should hear the web sound, not when it hits the
# building"). Builds tests/web_sound_test.cpp (the real web_sound.h and web_swing.h in a model of the port's frame, its sound
# queue and the game's swing start clips) and runs it, then checks the wiring in the sources and the game's file at the places
# the hook relies on.
# Usage: python -I tools/test_web_sound.py     Exit 0 when every case holds.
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


def word(data, va):
    b = at(data, va, 4)
    return struct.unpack("<I", b)[0] if len(b) == 4 else None


def branch_target(data, va):
    """The target of a b/bl at va (None if it is not one)."""
    w = word(data, va)
    if w is None or (w & 0x0e000000) != 0x0a000000:
        return None
    off = w & 0xffffff
    if off & 0x800000:
        off -= 0x1000000
    return (va + 8 + 4 * off) & 0xffffffff


def literal_string(data, ldr_va, add_va):
    """The C string an `ldr rX, [pc, #imm]` at ldr_va and an `add rX, pc, rX` at add_va point to."""
    w = word(data, ldr_va)
    lit = word(data, ldr_va + 8 + (w & 0xfff))
    s = at(data, (add_va + 8 + lit) & 0xffffffff, 64)
    return s.split(b"\0")[0]


def body_of(text, head):
    """The text of the function that starts with `head` (to its first line that is a lone closing brace)."""
    i = text.find(head)
    if i < 0:
        return ""
    j = text.find("\n}\n", i)
    return text[i:j if j > 0 else len(text)]


def wiring():
    bad = []
    src = ROOT / "src/native/vr"
    read = lambda name: (src / name).read_text(encoding="utf8")
    tasm2vr, events, sense, sense_h = read("tasm2vr.cpp"), read("game_events.cpp"), read("spidey_sense.cpp"), read("spidey_sense.h")
    motion, events_h = read("motion.cpp"), read("game_events.h")
    # the shot: the swing's own sound as the web leaves the hand (and the zip and the catch keep theirs)
    shot = tasm2vr[tasm2vr.find("p.rope.shoot(shooter, dir"):]
    shot = shot[:shot.find("if (p.rope.state == RopeState::kNone)")]
    if "p.sounded = game_sounds_work() && game_sound(web_sound::kShot);" not in shot:
        bad.append("tasm2vr.cpp: the shot plays the swing's web sound (web_sound::kShot) and notes that it did")
    if 'game_sound("ev_mc_web_shot")' in shot:
        bad.append("tasm2vr.cpp: the shot still plays the combat/zip shot sound")
    # (0.6.11: and once as the zip where he looks, look_zip)
    if tasm2vr.count('game_sound("ev_mc_web_shot")') != 2:
        bad.append("tasm2vr.cpp: the zip keeps \"ev_mc_web_shot\" (once)")
    if tasm2vr.count('game_sound("ev_mc_web_tension")') != 1:
        bad.append("tasm2vr.cpp: the catch keeps \"ev_mc_web_tension\"")
    if "bool sounded = false;" not in tasm2vr[tasm2vr.find("struct PhysWeb {"):tasm2vr.find("PhysWeb g_phys[2];")]:
        bad.append("tasm2vr.cpp: PhysWeb.sounded")
    flag = tasm2vr.find("web_sound_copies(play_3d && g_first_person && g_physics_on && copies);")
    step = tasm2vr.find("const double t_step0 = now_seconds();")
    if flag < 0 or step < 0 or flag > step:
        bad.append("tasm2vr.cpp: the frame's flag (first person, Physics, 3D play) before the game's step")
    if "const bool copies = s_copies.frame(live, sounded, now);" not in tasm2vr or \
            "const bool live[2] = {g_phys[0].rope.live(), g_phys[1].rope.live()};" not in tasm2vr:
        bad.append("tasm2vr.cpp: the flag from his two webs (web_sound::Copies)")
    if "the game's \"\n                         \"copy at its swing start left out %ld times" not in tasm2vr and \
            "copy at its swing start left out %ld times" not in tasm2vr:
        bad.append("tasm2vr.cpp: the 10 s line counts the sounds")
    if "g_ps.sound_left_out += ev.web_sounds_left_out;" not in tasm2vr:
        bad.append("tasm2vr.cpp: the left-out count is taken from the game's events")
    # the hook: first thing after the name is read, before any of its own compares; nothing else left out
    hook = body_of(events, "bool anim_event_hook(Cpu& cpu) {")
    drop = hook.find("if (web_sound::drop(n, g_web_sound_copies.load(std::memory_order_relaxed))) {")
    first = hook.find('std::strcmp(n, "landing_sound")')
    if drop < 0 or first < 0 or drop > first or "return true;" not in hook[drop:first]:
        bad.append("game_events.cpp: anim_event_hook leaves the copy out (returns before the game's handler) ahead of its compares")
    if hook.count("return true;") != 1:
        bad.append("game_events.cpp: anim_event_hook skips the game's handler for that sound alone")
    if "void web_sound_copies(bool on) { g_web_sound_copies.store(on, std::memory_order_relaxed); }" not in events or \
            "void web_sound_copies(bool on);" not in events_h:
        bad.append("game_events: web_sound_copies")
    if "e.web_sounds_left_out = g_web_sounds_left_out.exchange(0, std::memory_order_relaxed);" not in events:
        bad.append("game_events.cpp: the count reaches the frame")
    # the queue: taken by the game's step; "works" only while it is
    if "bool game_sound(const char* event);" not in sense_h or "return true;" not in body_of(sense, "bool game_sound(const char* event) {"):
        bad.append("spidey_sense: game_sound says whether it was queued")
    works = body_of(sense, "bool game_sounds_work() {")
    if "calls_allowed()" not in works or "kSoundManager" not in works or "g_drained_at" not in works:
        bad.append("spidey_sense.cpp: game_sounds_work needs the calls, the sound manager and the game's step taking the queue")
    if "g_drained_at.store(hit_stop_clock(), std::memory_order_relaxed);" not in sense:
        bad.append("spidey_sense.cpp: the step hook notes when it took the queue")
    # fights: the port shoots no web of its own there (the game's own web sounds stay as they are)
    if "if (trig[h] > 0.55f && !m_trig_spent[h] && !in.pointer_trigger && !fighting && in.play && !in.menus) {" not in motion:
        bad.append("motion.cpp: the physics shot is out of fights only")
    data = game_file()
    if data is None:
        print("note: no libtasm2arm32.so here: the game's file not checked")
        return bad
    # his events' handler 0x2f1f38 (the hook's place: push {r4-r11, lr}; mov r4, r0) passes a name it does not know to the
    # base handler 0x2c5a58 and returns (0x2f1fbc: mov r0, r4; mov r1, r5; bl 0x2c5a58)
    if word(data, 0x2f1f38) != 0xe92d4ff0 or word(data, 0x2f1f3c) != 0xe1a04000:
        bad.append("the game's file: his animation events' handler 0x2f1f38 is not as hooked")
    if word(data, 0x2f1fbc) != 0xe1a00004 or word(data, 0x2f1fc0) != 0xe1a01005 or branch_target(data, 0x2f1fc4) != 0x2c5a58:
        bad.append("the game's file: 0x2f1f38 does not hand a name to the base handler 0x2c5a58")
    # the base handler: strncmp(name, "S_", 2) == 0 -> 0x2c689c: the object's vfunc +0xac(name + 2), then its tail
    if word(data, 0x2c5ba0) is None or branch_target(data, 0x2c5ba8) != 0x2c689c or \
            literal_string(data, 0x2c5b90, 0x2c5b9c) != b"S_" or word(data, 0x2c5b98) != 0xe3a02002:
        bad.append("the game's file: the base handler's \"S_\" test (0x2c5b90..0x2c5ba8)")
    want = [0xe5963000, 0xe1a00006, 0xe2841002, 0xe59330ac, 0xe12fff33]
    if [word(data, 0x2c689c + 4 * i) for i in range(5)] != want or branch_target(data, 0x2c68b0) != 0x2c5c38:
        bad.append("the game's file: the S_ branch 0x2c689c is not the sound call alone (vfunc +0xac, name + 2)")
    # its tail keeps the name as the object's last event (+0x2cc); the graphs' conditions read no event name (session 18)
    if word(data, 0x2c5c38) != 0xe1a00004 or word(data, 0x2c5c3c) != 0xe2867fb3:
        bad.append("the game's file: the base handler's tail 0x2c5c38 (the last event's name at +0x2cc)")
    graphs = Path("C:/TASM2Quest/notes/swarm/session18/controls")
    if graphs.is_dir():
        for g in sorted(graphs.glob("*.gr.txt")):
            text = g.read_text(encoding="utf8", errors="replace")
            if re.search(r"Is\w*Event\w*|LastEvent|AnimEvent", text):
                bad.append("the game's graph %s has a condition on an animation event: check it" % g.name)
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_sound: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_sound_test.exe"
    native = ROOT / "src/native"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(native), "-I", str(native / "xr"),
           str(ROOT / "tests/web_sound_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("FAIL test_web_sound: the build failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_web_sound: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
