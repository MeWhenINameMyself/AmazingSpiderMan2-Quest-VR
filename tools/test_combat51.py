# 1.0.1 (item 51, the input side): VR-first combat. Builds tests/combat51_test.cpp (vr/combat_moves.h, combat_marks.h,
# combat_contact.h and the real vr/motion.cpp) and runs it, then checks the headset's frame, the hooks, the overlay, the
# options (both menus, same keys) and the texts use it.
# Usage: python -I tools/test_combat51.py     Exit 0 when every case holds.
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
KEYS = ("combat_contact", "counter_strike", "finisher_motion", "combat_prompts", "strike_circles")


def read(rel):
    p = ROOT / rel
    return p.read_text(encoding="utf8") if p.is_file() else ""


def game_file():
    """The game's binary (the tree's, or the project's: a working copy has no re/)."""
    for p in (ROOT / "re/bin/libtasm2arm32.so", Path("C:/TASM2Quest/re/bin/libtasm2arm32.so")):
        if p.is_file():
            return p.read_bytes()
    return None


def file_at(data, va, n):
    """`n` bytes at a file address of the ELF (its loadable parts)."""
    off = struct.unpack_from("<I", data, 28)[0]
    for i in range(struct.unpack_from("<H", data, 44)[0]):
        kind, o, v, _, size = struct.unpack_from("<IIIII", data, off + 32 * i)
        if kind == 1 and v <= va < v + size:
            return data[va - v + o:va - v + o + n]
    return b""


def wiring():
    bad = []
    t = read("src/native/vr/tasm2vr.cpp")
    for text, what in (
            ("m.fist_contact = g_settings.combat_contact;", "configure_motion: fists hit bodies by its option"),
            ("m.counter_strike = g_settings.counter_strike;", "configure_motion: counter by striking by its option"),
            ("m.finisher_motion = g_settings.finisher_motion;", "configure_motion: finishers by motion by its option (Off = 1.0.0's)"),
            ("CombatContact g_combat_contact[2];", "the shared contacts (combat_contact.h) defined once, here"),
            ("CombatCue g_combat_cue;", "the shared cue (combat_cue.h) defined once, here"),
            ("sense_warn_watch(s.active && (g_settings.counter_strike || g_settings.combat_prompts));", "warnings noted only while on"),
            ("s.gate = s.active && moves::prompt_gate(g);", "the prompts' gate"),
            ("const int hits = take_hit_enemies(ids, 8);", "the enemies his blows landed on, drained every frame"),
            ("k.by = kByGame;", "a blow that landed with no touch: the contact by the game"),
            ("circle_bonus_ask(k.enemy, moves::kCircleShare, now);", "a strike circle met: more damage asked"),
            ("circle_bonus_step(now);", "the circle's more damage stepped"),
            ("ov.mark_count = marks::plan(m, ov.marks, kCombatMarksMax);", "the marks planned for the overlay"),
            ("g.qte = taps_up || (in.qte.swipe != 0 && in.qte.alone) || (in.tap_fast && in.tap_fast_alone);", "no prompts in the game's QTEs or its mash"),
            ("g.phone = g_phone_held || g_phone_linger;", "no prompts with the phone"),
            ("g.cutscene = g_cine_3d || cine.screen || cine_wait;", "no prompts in cutscenes"),
            ("vr: 1.0.1 combat over 10 s", "the 10 s line with its cost"),
            ("vr: 1.0.1 combat: the %s fist met enemy %d's %s", "each contact logged")):
        if text not in t:
            bad.append("tasm2vr.cpp: " + what)
    # the order in the frame: the inputs before the pad's frame, the contacts right after it, the hits after the game's step,
    # the marks after the webs
    order = ["combat51_inputs(in, g, in.fighting || in.combat || in.engage, now);", "mev = gamepad(env, *fg, in);",
             "combat51_after_pad(mev, fi, now);", "game_step(env, cls);\r\n", "const GameEvents ev = take_game_events();",
             "combat51_after_step(ev, fi, now);", "web_strands(ov.web, webs_drawn, now, cable_out ? &cable_world : nullptr);",
             "combat51_marks(ov, fi, webs_drawn && play_3d, now);"]
    at = -1
    for o in order:
        i = t.find(o, at + 1) if o != "game_step(env, cls);\r\n" else t.find("    game_step(env, cls);", at + 1)
        if i < 0 or i < at:
            bad.append("tasm2vr.cpp: out of order or missing: " + o.strip())
            break
        at = i
    if t.count("CombatContact g_combat_contact[2]") != 1 or t.count("CombatCue g_combat_cue;") != 1:
        bad.append("tasm2vr.cpp: the shared contact/cue defined more than once")
    ev = read("src/native/vr/game_events.cpp")
    for text, what in (
            ("g_hit_ids[g_hit_id_n++] = static_cast<int>(guest::read_u32(e + 0x18));", "0x2be7fc: the enemy hit (r2 +0x18)"),
            ("note_warn(r[0], r[1] >= 0x10000u ? r[1] : 0u);", "0x27ec70: the warning's enemy and its VoidHint name"),
            ("if (!g_warn_on.load(std::memory_order_relaxed)", "warnings read only while the frame watches"),
            ("if (to < h && p4 != nullptr && pc != nullptr && wk == key)", "the circle's damage only below the game's, with its key"),
            ("TVR_LOG_LIMITED(6, kInfo, \"vr: 1.0.1 combat: enemy %d (type %d) model 0x%08x: %d of %d body joints found%s\"",
             "the skeleton found, logged")):
        if text not in ev:
            bad.append("game_events.cpp: " + what)
    # item 51 h: a boss's fight stays the game's own (no circle, no more damage on him)
    if "bool combat_enemy_boss(int enemy_id) {" not in ev or "if (e != 0 && enemy_boss(e)) {" not in ev:
        bad.append("game_events.cpp: a boss told (his own hurt), no more damage on him")
    if t.count("!combat_enemy_boss(") != 2:
        bad.append("tasm2vr.cpp: no strike circle opens on a boss (a clean run, a counter)")
    data = game_file()
    if data is None:
        print("note: no libtasm2arm32.so here: the bosses' hurt slots not checked")
    else:
        for fn, slot in ((0x3ecf60, 0x12fec30), (0x3ed25c, 0x12ff640), (0x3ed8c4, 0x12ff880), (0x5731d4, 0x1303fd0),
                         (0x314b40, 0x12fa7e0)):
            if file_at(data, slot, 4) != struct.pack("<I", fn):
                bad.append("the game's file at 0x%x: not the hurt 0x%x (a vtable's +0x30)" % (slot, fn))
    ov = read("src/native/vr/overlay.cpp")
    if "m_mark_prog = link(kMarkVs, kMarkFs);" not in ov or "glDrawArrays(GL_TRIANGLES, 0, mark_n);" not in ov:
        bad.append("overlay.cpp: the marks drawn in each eye")
    if 'if (far > 0.0 && v_more.x > far + 0.35 + 0.02 * far) discard;' not in ov:
        bad.append("overlay.cpp: a mark behind a wall hidden by the eye's depth")
    mo = read("src/native/vr/motion.cpp")
    if "if (m_s.finisher_motion && in.finisher_prompt && !mash) {" not in mo or "if (m_s.counter_strike && fight && !mash" not in mo:
        bad.append("motion.cpp: the finisher and the counter each behind its option")
    # the options: the launcher and the headset's menu (Options.java's ALL list), the native settings, same keys, On
    opts = read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    sh, sc = read("src/native/vr/settings.h"), read("src/native/vr/settings.cpp")
    for k in KEYS:
        name = k.upper()
        if not re.search(r'static final Option %s = new Option\(CONTROLS, "%s",' % (name, k), opts) or opts.count(name) < 2:
            bad.append("Options.java: %s on the Controls page and in the list" % k)
        if not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO\);', opts.split('"%s"' % k)[-1][:900] if '"%s"' % k in opts else ""):
            bad.append("Options.java: %s On by default" % k)
        if "bool %s = true;" % k not in sh or 'b("%s", s.%s);' % (k, k) not in sc:
            bad.append("settings: %s (On, read from the same key)" % k)
    # the texts
    controls, hints = read("assets/controls.txt"), read("assets/hints.txt")
    for start, what in (("Fists hit bodies |", "fists hit bodies"), ("Counter by striking |", "the counter by a blow / the guard"),
                        ("Finisher |", "the finisher by motion"), ("Arrows on enemies |", "the arrows"),
                        ("Strike circles |", "the strike circles")):
        if not re.search(r"^" + re.escape(start), controls, re.M):
            bad.append("controls.txt: " + what)
    for text in ("punch toward him, or raise both forearms", "raise both fists and slam them down",
                 "the arrow on your target shows the next blow"):
        if text not in hints:
            bad.append("hints.txt: " + text)
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_combat51: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "combat51_test.exe"
    native = ROOT / "src/native"
    code = 1
    test = ROOT / "tests/combat51_test.cpp"
    if not test.is_file():
        print("FAIL test_combat51: no tests/combat51_test.cpp")
    else:
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS",
               "-I", str(native), "-I", str(native / "xr"), str(test), str(native / "vr/motion.cpp"), "-o", str(exe)]
        if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
            print("FAIL test_combat51: the build failed")
        else:
            code = subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_combat51: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
