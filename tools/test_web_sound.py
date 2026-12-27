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
    if "p.sounded = p.sound.leaves(now, 0.35) || (web_heard(web_sound::kShot));" not in shot or \
            "p.sound.left(now, p.sounded);" not in shot:
        bad.append("tasm2vr.cpp: the shot plays the swing's web sound (web_sound::kShot) and notes that it did")
    if 'game_sound("ev_mc_web_shot")' in shot:
        bad.append("tasm2vr.cpp: the shot still plays the combat/zip shot sound")
    # 1.0.1 (item 77): the shot's sound is asked for before the game's step, in phys_webs_pulled, which runs before it
    pulled = body_of(tasm2vr, "void phys_webs_pulled(const MotionEvents& mev, bool play, double now) {")
    if "p.sound.trigger(now, web_heard(web_sound::kShot));" not in pulled:
        bad.append("tasm2vr.cpp: the shot's sound at the trigger (phys_webs_pulled)")
    if "if (launch || l > sc) web_sound_zip(now, in_combat(now) || player_fighting());" not in pulled:
        bad.append("tasm2vr.cpp: the pull off the ground or a wall leaves its clip's web shot out")
    # 1.0.4 (the owner: "web sound should just play when you click trigger to shoot the web, and NO other times"): the port plays a web's
    # sound at the trigger, as that web leaves the hand if it was not heard yet, and at the second asking: nowhere else
    if len(re.findall(r"(?<![a-z_])web_heard\(", tasm2vr)) != 4 or tasm2vr.count("web_heard(web_sound::kShot)") != 3 or '"ev_mc_web_shot"' in tasm2vr:
        bad.append("tasm2vr.cpp: a web sounds at its trigger only (three asks, all of the shot; none at a pull)")
    people = (Path(__file__).resolve().parent.parent / "src/native/vr/people_play.inl").read_text(encoding="utf8")
    if "case people_play::kPulled: continue;" not in people:
        bad.append("people_play.inl: a pull on somebody's web is felt, not heard")
    call, step = tasm2vr.find("phys_webs_pulled(mev, play_3d, now);"), tasm2vr.find("const double t_step0 = now_seconds();")
    if call < 0 or step < 0 or call > step:
        bad.append("tasm2vr.cpp: phys_webs_pulled runs before the game's step")
    if "if (!p.sounded && p.sound.retry(now) && web_heard(web_sound::kShot))" not in tasm2vr:
        bad.append("tasm2vr.cpp: a shot whose sound could not play is tried again")
    if tasm2vr.count("game_sound(web_sound::kTension);") != 2:
        bad.append("tasm2vr.cpp: the catch and the other hand's take have \"ev_mc_web_tension\"")
    # 1.0.3: only what he hears counts as heard (the port's own playing): an ask of the game's engine is silent
    if "bool web_heard(const char* event) { return web_voice(nullptr) && game_sound(event); }" not in tasm2vr:
        bad.append("tasm2vr.cpp: web_heard: true only when the port plays the recording itself")
    # 1.0.3 (one web, one sound): at the door of every sound of the game's engine, before anything else reads the name; each zip of
    # the port's says it sounded; a fight ends that at once; every web sound of the engine is told, played or left out
    door = body_of(events, "bool sound_event_hook(Cpu& cpu) {")
    if "if (n != nullptr && n[0] == 'e' && web_door_hook(w, n)) {" not in door or \
            door.find("web_door_hook(w, n)") > door.find("g_web_sound_copies.load"):
        bad.append("game_events.cpp: the game's copy of a web that sounded is stopped at the door (sound_event_hook, first)")
    if "web_sound::fly_copy(n, copies, ours) || web_sound::shot_copy(n, g_shot_copies.load(std::memory_order_relaxed), ours) || zip" not in body_of(events, "bool web_door_hook(const std::uint32_t* r, const char* n) {"):
        bad.append("game_events.cpp: web_door_hook goes by web_sound::fly_copy")
    if tasm2vr.count("web_sound_zip(now, in_combat(now) || player_fighting());") != 3 or \
            "const bool fight = in_combat(now) || player_fighting() || now - s_tap_at < web_sound::kTapSounds;\n        web_sound_copies(" not in tasm2vr or "if (fight) web_sound_fight();" not in tasm2vr:
        bad.append("tasm2vr.cpp: each of the three zips leaves its clip's web shot out, and a fight ends that")
    told = (SRC / "vr/play_told.inl").read_text(encoding="utf8") if "SRC" in globals() else (Path(__file__).resolve().parent.parent / "src/native/vr/play_told.inl").read_text(encoding="utf8")
    if "vr: 1.0.3 web sound in the game's engine: %s" not in told or "after > 1.2) continue;" not in told:
        bad.append("play_told.inl: every web sound of the game's engine is told, up to 1.2 s after the shot")
    # the game's own second tension: its name read as empty, never the port's own (t_port_sound), before anything else
    ev = body_of(events, "bool sound_event_hook(Cpu& cpu) {")
    k = ev.find("if (web_sound::drop_tension(n, true, port_sound_playing())) {")
    if k < 0 or k > ev.find("if (!g_event_on") or 'w[2] += static_cast<std::uint32_t>(sizeof("ev_mc_web_tension") - 1);' not in ev:
        bad.append("game_events.cpp: sound_event_hook leaves the game's own web tension out")
    play = body_of(sense, "bool play_event(const char* name) {")
    if not re.search(r"t_port_sound = true;\n    game_call\(kPlayEvent, args, 7\);\n    t_port_sound = false;", play):
        bad.append("spidey_sense.cpp: the port's own sound calls are marked")
    # 1.0.2: the port's quick way first (WebSound.java: the game's own recordings), the game's own when it cannot
    ask = body_of(sense, "bool game_sound(const char* event) {")
    if "if (game_sound_quick(event)) {" not in ask or ask.find("game_sound_quick(event)") > ask.find("for (auto& s : g_sounds)"):
        bad.append("spidey_sense.cpp: game_sound asks the port's quick way first")
    if "play != nullptr && play(nullptr)) return true;" not in body_of(sense, "bool game_sounds_work() {"):
        bad.append("spidey_sense.cpp: game_sounds_work knows the quick way")
    voice = body_of(tasm2vr, "bool web_voice(const char* event) {")
    if "g_webless" not in voice or "web_sound::voice_gain(voice, game_effects_volume())" not in voice or "game_sound_voice(&web_voice);" not in tasm2vr:
        bad.append("tasm2vr.cpp: web_voice, as loud as the game's sliders say, nothing for one without webs")
    if 'find(g_web_sound_cls, "play", "(IF)Z")' not in tasm2vr:
        bad.append("tasm2vr.cpp: WebSound.play found")
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/WebSound.java").read_text(encoding="utf8")
    if "public static boolean play(final int kind, final float gain)" not in java or '{"fly", "shot"}' not in java or "RATE = 48000" not in java:
        bad.append("WebSound.java: play(int, float), its two kinds, the headset's own rate")
    if 'WEB_SOUNDS = "web_sounds"' not in (ROOT / "tools/build.py").read_text(encoding="utf8"):
        bad.append("build.py: the recordings are packed")
    game = game_file()
    if game is not None:
        # her get-volume: ldr r0, [r0, #0x2a0]; b 0xbd4024; the two groups' names; softfp (the float comes back in r0)
        if word(game, 0x4dab10) != 0xe59002a0 or branch_target(game, 0x4dab14) != 0xbd4024 or at(game, 0x1191424, 4) != b"SFX\0" or at(game, 0x1192004, 7) != b"master\0":
            bad.append("the game's file: its volume of a sound group (0x4dab10) and the names SFX and master")
    if "bool sounded = false;" not in tasm2vr[tasm2vr.find("struct PhysWeb {"):tasm2vr.find("PhysWeb g_phys[2];")]:
        bad.append("tasm2vr.cpp: PhysWeb.sounded")
    flag = tasm2vr.find("web_sound_copies(play_3d && g_first_person && g_physics_on && copies, fight);")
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
    # (1.0.1, session 93: and for the web shot of a pull that was heard already, test_web_hold.py)
    # (1.0.3: and for the web shot of the clip that carries his zip, which the port sounded at the pull)
    if hook.count("return true;") != 4 or "if (web_sound::shot_event(n) && (g_shot_copies.load(std::memory_order_relaxed) || now_seconds() < g_zip_copies.load(std::memory_order_relaxed))) {" not in hook or "if (web_sound::shot_event(n) && web_shot_heard()) return true;" not in hook or "if (web_sound::shot_event(n) && game_sound_quick(web_sound::kShotName)) return true;" not in hook:
        bad.append("game_events.cpp: anim_event_hook skips the game's handler for those two sounds alone")
    if "g_web_sound_copies.store(on, std::memory_order_relaxed);\n    g_shot_copies.store(on && !fight, std::memory_order_relaxed);" not in events or \
            "void web_sound_copies(bool on, bool fight);" not in events_h:
        bad.append("game_events: web_sound_copies")
    if "e.web_sounds_left_out = g_web_sounds_left_out.exchange(0, std::memory_order_relaxed);" not in events:
        bad.append("game_events.cpp: the count reaches the frame")
    # the queue: taken by the game's step; "works" only while it is
    if "bool game_sound(const char* event);" not in sense_h or "return true;" not in body_of(sense, "bool game_sound(const char* event) {"):
        bad.append("spidey_sense: game_sound says whether it was queued")
    works = body_of(sense, "bool game_sounds_work() {")
    if "calls_allowed()" not in works or "kSoundManager" not in works or "g_drained_at" not in works:
        bad.append("spidey_sense.cpp: game_sounds_work needs the calls, the sound manager and the game's step taking the queue")
    # 1.0.1 (web_sound.h Takers): the gameplay's step hook takes the queue and notes it; the HUD's update takes it in a step
    # whose gameplay the game skipped (it holds its play: the tutorial's cards after a load)
    hook = body_of(sense, "bool spidey_slowmo_hook(Cpu& cpu) {")
    if not re.search(r"g_takers\.step\(hit_stop_clock\(\)\);[^\n]*\n    take_sounds\(\);\n    return false;", hook):
        bad.append("spidey_sense.cpp: the step hook takes the queue and notes it (g_takers.step, take_sounds)")
    takes = body_of(sense, "int take_sounds() {")
    if "play_event(name)" not in takes or "g_drained_at.store(g_takers.taken_at" not in takes:
        bad.append("spidey_sense.cpp: take_sounds plays the queue and notes when")
    if "if (!g_takers.hud(hit_stop_clock())) return;" not in body_of(sense, "void game_sounds_hud_step() {"):
        bad.append("spidey_sense.cpp: game_sounds_hud_step takes the queue only in a step the gameplay skipped")
    if "void game_sounds_hud_step();" not in sense_h:
        bad.append("spidey_sense.h: no game_sounds_hud_step")
    clips = body_of(events, "bool hud_clips_hook(Cpu& cpu) {")
    i, j = clips.find("kLinesVt + kBias"), clips.find("game_sounds_hud_step();")
    if i < 0 or j < 0 or j < i or j > clips.find("if (s_blocked)"):
        bad.append("game_events.cpp: hud_clips_hook (the lines' widget alone) calls game_sounds_hud_step before its own guard")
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
    # 0x4ddf00 with an empty name: cmp r5, #0; beq; ldrb r3, [r5]; cmp r3, #0; bne -> on; else the empty handle (0x4ddf50)
    if [word(data, 0x4ddf3c + 4 * i) for i in range(5)] != [0xe3550000, 0x0a000002, 0xe5d53000, 0xe3530000, 0x1a00000e] or \
            word(data, 0x4ddf1c) != 0xe1a05002:
        bad.append("the game's file: 0x4ddf00 no longer answers an empty name with an empty handle")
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
    # 1.0.1: the gate that skips the gameplay while the level's +0x1d holds it (ldrb r3, [r3, #0x1d]; cmp r3, #0; bne) goes past
    # the call of 0x331168 (the step hook); the spoken lines' widget update 0x56a848 (hud_clips_hook) is the HUD widgets' slot
    # +0x14, as the tutorial card's own step 0x349568 that runs (and ends the step) while the play is held
    if word(data, 0x400b00) != 0xe5d3301d or word(data, 0x400b04) != 0xe3530000 or \
            (word(data, 0x400b08) or 0) & 0xff000000 != 0x1a000000 or branch_target(data, 0x400b0c) != 0x331168:
        bad.append("the game's file: the gate 0x400b00 (the level's +0x1d) before the step hook's call 0x400b0c")
    if word(data, 0x1303f00 + 0x14) != 0x56a848 or word(data, 0x12fd050 + 0x14) != 0x349568 or \
            word(data, 0x1303f00 + 0x1c) != 0x561d10 or word(data, 0x12fd050 + 0x1c) != 0x561d10:  # (their base's +0x1c)
        bad.append("the game's file: 0x56a848 and the card's step 0x349568 not the same HUD widget slot +0x14")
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
