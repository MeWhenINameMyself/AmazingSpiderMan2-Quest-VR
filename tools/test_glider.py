# 1.0.1 (item 80): the Green Goblin's glider: its flight (vr/glider.h) flown by tests/glider_test.cpp, and the same flight broken on
# purpose, one thing at a time: the test must notice each.
# Usage: python -I tools/test_glider.py [quick]     (quick: without the breakages)     Exit 0 when every case holds.
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
OUT = ROOT / "build/tests/glider"
SRC = (ROOT / "src/native/vr/glider.h").read_text(encoding="utf-8").replace("\r\n", "\n")
def glue():  # how it hangs in the frame (vr/glider_play.inl)
    text = lambda f: (ROOT / f).read_text(encoding="utf-8").replace("\r\n", "\n")
    vr, play, claims, drive = text("src/native/vr/tasm2vr.cpp"), text("src/native/vr/glider_play.inl"), text("src/native/vr/claims_play.inl"), text("src/native/vr/swing_drive.cpp")
    java, snd, roster, body = (text("src/java/io/github/moistman42069/tasm2revr/vr/" + f) for f in ("Options.java", "VrSound.java")).__iter__(), None, text("src/native/gl/roster_draw.inl"), text("src/native/gl/skin_ik.cpp")
    java, snd = list(java)
    fight, ability = text("src/native/vr/glider_fight.inl"), text("src/native/vr/ability_play.inl")
    ctl = text("assets/controls.txt").lower()
    call = " ".join(l for l in ctl.split("\n") if l.startswith(("call the glider", "send it off")))
    call += " ".join(l for l in text("assets/hints.txt").lower().split("\n") if "your glider comes" in l)
    at = [vr.index(x) for x in ("        claims_frame(in, fi);", "        claims_body(in, fi, now, dt);", "        glider_frame(in, fi, fi_play, fg, cam, now, dt);", "        mev = gamepad(env, *fg, in);")]
    rows = [
        (at == sorted(at), "after today's claims, before the motion's frame"),
        ('who->ride == "glider"' in play and "chars::now()" in play, "who has one: the table's word, no fixed character"),
        ("g_ab.pressed == ability::kGlider" in play and "p.leaves++, ask.hop = 0;" in play and "p.calls++;" in play and "trigger" not in play.lower(), "the ability press calls it and sends it off (item 101), and no trigger has a word in it"),
        ("g_claims.mine(claims::kTrigBomb, h)" in fight and "f.webless = g_webless, f.bomb = g_webless && bombs_by_trigger();" in claims, "an open hand's bomb only where nothing above wants that trigger"),
        ("if (a.eat[0]) fi_play.controls.left_trigger = 0;" in ability and "if (a.eat[1]) fi_play.controls.right_trigger = 0;" in ability and vr.index("        ability_frame(in,") < vr.index("        glider_frame(in,"), "... and the motion never sees that pull"),
        ("trigger" not in call and "call the glider" in ctl, "no text calls it by the trigger any more"),
        ("!in.a_prompt && !in.finisher_prompt && !game_asks" in play, "its jump is never pressed into a prompt of the game's"),
        ("g_glider_rides ? claims::kRide" in claims, "on it he is in no other place"),
        ("glider_targets(t);  // 1.0.1 (item 80)" in vr and "if (glider_third(t))" in vr, "under his feet in first and third person"),
        # (his place is taken after the body's own draw, and nothing changes it before he is drawn; a cape may be drawn between: item 104)
        ("extra_now, " not in "".join(roster.partition("g_ro.extra_pose, sizeof g_ro.extra_now);\n    }\n    g_ro_now.files = nullptr;\n")[2].partition("    if (g_ro.extra_live && g_ro.now[kRoExtra].id >= 0) {")[0:1])
         and "g_ro.extra_pose, sizeof g_ro.extra_now);\n    }\n    g_ro_now.files = nullptr;\n" in roster
         and "    if (g_ro.extra_live && g_ro.now[kRoExtra].id >= 0) {" in roster.partition("    g_ro_now.files = nullptr;\n    if (caped && (sun || !cape_hidden(p)))")[2], "drawn where this frame's body stands, not the last one's"),
        ("a.calls != 0 && a.leaves != g_board_leaves" in drive, "a menu over the game does not send it off"),
        ('GLIDER_LEAN = new Option(SWINGING, "glider_lean"' in java and 'b("glider_lean", s.glider_lean);' in text("src/native/vr/settings.cpp"), "its option in the launcher and in the game"),
        ("public static void jet(float left, float right, float rate)" in snd and 'find(g_sound_cls, "jet", "(FFF)V")' in vr and "on ? ears.left : 0.0f" in play and "on ? ears.right : 0.0f" in play and "glider_sound(env, now, dt);" in vr, "its sound"),
        ("ride_stance(G, sc, R);" in body and "if (ride) yaw_t = 0;" in body, "his body stands on it"),
        ("enemy_hurt::hurt(near[k].id, enemy_hurt::kBlast" in fight and "enemy_hurt::kRammed" in fight and "enemy_hurt::kShot" in fight, "his weapons' hits are the game's own (item 85)"),
        ("if (near[k].civilian || force <= 0) continue;" in fight and "!t[k.target].civilian) enemy_hurt" in fight, "no passer-by is hurt"),
        ('who->can("bombs")' in fight and "g_hand_full[h] = g.had[h] = true" in fight and "f.bomb = g_bomb_near[h];" in claims, "the bag: the table's word, the hand is full, its row in claims.h"),
        ("g_claims.mine(claims::kTrigGliderGun, h)" in fight and "settings.left_handed ? 1.0f : -1.0f" in fight, "the guns: the closed hand's trigger; the bag: the hip opposite the pistol's"),
        ("glider_fight_draw(fi, props_at" in vr and vr.index("glider_fight_frame(env") < vr.index("claims_frame(in, fi);"), "stepped before the motion, drawn with the port's things"),
        ("kJets[i]" in fight and "kMuzzle[h]" in fight and play.count("glx::set_extra_place(") == 1, "its flames and its guns' mouths sit on the board as drawn"),
        (all('"%s"' % n in text("src/java/io/github/moistman42069/tasm2revr/vr/SfxSynth.java") for n in ("bomb_take", "bomb_beep", "bomb_blast", "glider_gun")), "their sounds"),
        ("(player != s_player || jumped)" in drive and "!g_glider_has || off || dead ||" in play, "a load, a restart, his death: he stands on no board after it"),
        ("(feet || on_wall) && g_board.comes" in drive and "if (feet || on_wall) {" in drive and "drive.glider.where == glider::kRiding || drive.flight.id != 0 ? OntoWall::kNo" in text("src/native/vr/climb.cpp"), "off the game's wall onto it by the game's jump, and never from it onto a wall"),
        ("now - g.seen_at[h] < 1.0) continue;" in fight and "g.was[h][(g.was_n[h] + 5) % 6]" in fight, "a hand out of sight for a moment keeps its bomb, and never throws from the room's middle"),
        ("overlay_world()" not in play and "room_before_step(fi, cam)" in play and "if (g_first_person && g_frames - g_arm_space.frame > 3) return WorldFromRoom{};" in text("src/native/vr/people_play.inl"),
         "his look: the last step's map (overlay_world() is not there before the step: it would fly one way whatever he looks at)"),
        ("overlay_world()" not in text("src/native/vr/glide_play.inl") and "room_before_step(fi, cam)" in text("src/native/vr/glide_play.inl"), "... the web wings' too"),
        ("overlay_world()" not in vr[vr.index("in.asks = asks_now;"):vr.index("        mev = gamepad(env, *fg, in);")], "... and every aim asked before the motion (a car's sign, a boss's)"),
        (all("overlay_world()" not in vr[vr.index(f):vr.index("\n}\n", vr.index(f))] for f in ("void engage_asks(", "void fight_long_asks(")), "... and in the two that ask it for the motion (review98: they did, and no hold in a fight was ever a long web)"),
        ("phone" not in play.lower().replace("g_phone", ""), "nothing of it on the phone"),
    ]
    for ok, what in rows:
        print("%s %s" % ("ok  " if ok else "FAIL", what))
    return all(ok for ok, _ in rows)


BREAKS = [  # (name, what stands there, what stands there instead)
    ("chest_left_out", "if (!on && speed < 9.0f && c > 0.3f) {", "if (false) {"),
    ("chest_always", "about = std::fabs(off) > (about ? 0.30f : 0.87f);", "about = std::fabs(off) > 0.05f;"),
    ("head_always_steers", "if (on && ll > 0.10f)", "if (ll > 0.10f)"),
    ("swings_past", "1.0f), 5.0f * std::fabs(err)), err);", "1.0f), 99.0f), err);"),
    ("mirrored_turn", "const float r = -dot3(l, left) / ll,", "const float r = -dot3(l, left) * in.right / ll,"),
    ("nods_climb", "const float k = std::clamp((std::fabs(lookup) - kLevel) / (kSteep - kLevel), 0.0f, 1.0f);", "const float k = std::clamp(std::fabs(lookup) / kSteep, 0.0f, 1.0f);"),
    ("no_street", "        if (h < 60) {", "        if (h < -60) {"),
    ("dive_stops_dead", "if (on && slope < 0 && down > want_down) {", "if (false) {"),
    ("hard_catch", "up_most = std::clamp(std::max(kCatch * ease, need * 1.15f), 10.0f, kCatchMost);", "up_most = 4000;"),
    ("comes_late", "std::clamp(0.40f * left, kSoonest, kComes)", "kComes"),
    ("into_walls", "into < 0) v = v - in.wall * into;", "into < 0) v = v - in.wall * 0.0f;"),
    ("coasts_for_ever", "!any ? kCoast + 0.5f * speed", "!any ? 0.5f"),
    ("banks_outward", "const float to_bank = std::clamp(turn *", "const float to_bank = std::clamp(-turn *"),
    ("no_lean", "want += 0.75f * std::clamp(in.lean", "want += 0.0f * std::clamp(in.lean"),
    ("stays_in_a_film", "if (in.body && where != kGoing) leave(in);", ""),
    ("jumps_to_him", "off = from * ease + bow * (4 * s * k * k);", "off = s < 0.5f ? from : Vec3{};"),
    ("slow_answer", "std::exp(-dt / 0.085f)", "std::exp(-dt / 0.60f)"),
]


def build_run(name, header, strict=False):
    d = OUT / name
    if d.exists():
        shutil.rmtree(d)
    (d / "vr").mkdir(parents=True)
    (d / "vr/glider.h").write_bytes(header.encode("utf-8"))
    exe = d / "t.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", *(["-Wall", "-Wextra"] if strict else ["-w"]), "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           "-I", str(ROOT / "src/native/vr"), str(ROOT / "tests/glider_test.cpp"), "-o", str(exe)]
    c = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode != 0 or "warning" in c.stderr:
        return None, c.stderr[:1500]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


# ---- in the game's hands: vr/swing_drive.cpp in the stand-in street (tests/glider_drive_test.cpp)
sys.path.insert(0, str(ROOT / "tools"))
DRIVE = (ROOT / "src/native/vr/swing_drive.cpp").read_text(encoding="utf-8").replace("\r\n", "\n")
DRIVE_BREAKS = [
    ("no_hold_in_the_air", "    m.set_throw(g_board.v, up, sc, 1);\n    m.weight() = 0;\n    m.off_feet();\n", "    m.set_throw(g_board.v, up, sc, 1);\n    m.weight() = 0;\n"),
    ("falls_all_the_same", "    m.set_throw(g_board.v, up, sc, 1);\n    m.weight() = 0;\n    m.off_feet();", "    m.set_throw(g_board.v, up, sc, 1);\n    m.off_feet();"),
    ("never_jumps", "now - g_board_jump_at < 0.20 || now - g_board_jump_at > 0.45;", "false;"),
    ("no_look_ahead", "if (in.height < 9.0f && g_board.rides())", "if (false)"),
    ("never_higher", "told.lift = std::min(kLiftMost, told.lift + 0.15f);", ";"),
    ("never_gives_up", "if (g_board_tries > 8)", "if (false)"),
    ("whole_jump", "if (r > 2.0f && in.height < 3.0f)", "if (false)"),
    ("speed_lost", "g_leaving = true, g_leave_v = g_board.parting(in) + up * hop, g_leave_until = now + 0.5;", ""),
    ("goes_at_a_blow", "            told.others++, told.jump = false;", "            told.others++, told.jump = false, off_it(kNoHim, 0);"),
    ("stays_on_a_web", "if (g_board.rides() && (ask.hold[0].on || ask.hold[1].on)) off_it(kWeb, 0);", ""),
    ("stays_on_a_wall", "if (g_board.rides() && climb_has_him()) off_it(kWallHand, 0);", ""),
    ("no_wall", "in.wall = out;", ";"),
]


def drive_run(name, source):
    import test_climb  # (its clock and its jni.h)
    d = OUT / ("drive_" + name)
    if d.exists():
        shutil.rmtree(d)
    d.mkdir(parents=True)
    (d / "test_clock.h").write_text(test_climb.CLOCK, encoding="utf-8")
    (d / "jni.h").write_text(test_climb.JNI, encoding="utf-8")
    (d / "swing_drive.cpp").write_bytes(source.encode("utf-8"))
    exe = d / "t.exe"
    c = subprocess.run([str(CLANG)] + test_climb.BASE + ["-include", str(d / "test_clock.h"), "-I", str(d), str(d / "swing_drive.cpp"),
                       str(ROOT / "tests/glider_drive_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode != 0:
        return None, c.stderr[:1500]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


ARMS = [  # (vr/glider_arms.h, broken)
    ("no_help", "    if (best < 0) return v + ride;", "    return v + ride;"),
    ("no_fuse", "now - lit >= kFuse", "now - lit >= 60"),
    ("flies_through", "const float l2 = dot3(way, way), k = l2 > 1e-8f ? std::clamp(dot3(m, way) / l2, 0.0f, 1.0f) : 0.0f;", "const float k = 0.0f; (void)m;"),
    ("hurts_civilians", "if (s < kRamLeast || b.civilian) return 0;", "if (s < kRamLeast) return 0;"),
    ("ram_backwards", "on < -0.4f ||", ""),
    ("ram_thin", "on > 1.3f + s * dt", "on > 0.1f"),
]


def arms_run(name, header, strict=False):
    d = ROOT / "build/tests" / ("arms_" + name)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/glider_arms.h").write_text(header, encoding="utf-8")
    exe = d / "t.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", *(["-Wall", "-Wextra", "-Werror"] if strict else ["-w"]), "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/glider_arms_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        return 99, r.stderr
    r = subprocess.run([str(exe)], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    return r.returncode, r.stdout


def arms(quick):
    src = (ROOT / "src/native/vr/glider_arms.h").read_text(encoding="utf-8")
    code, out = arms_run("whole", src, True)
    print(out.strip()[-1500:])
    good = code == 0
    exe = ROOT / "build/tests/arms_whole/look.exe"  # (the pumpkin and the flames)
    r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                        str(ROOT / "tests/bomb_model_test.cpp"), "-o", str(exe)], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode == 0:
        r = subprocess.run([str(exe)], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    print((r.stdout + r.stderr).strip()[-900:])
    good &= r.returncode == 0
    for name, a, b in [] if quick else ARMS:
        if src.count(a) != 1:
            print("FAIL %s: its line is not there once" % name)
            good = False
            continue
        code, out = arms_run(name, src.replace(a, b))
        seen = code not in (0, 99)
        print("%s arms %s: %s" % ("ok  " if seen else "FAIL", name, out.strip().split("\n")[0][:150]))
        good &= seen
    return good


def main():
    good = glue() & arms("quick" in sys.argv[1:])
    code, out = drive_run("whole", DRIVE)
    print(out.strip()[-3000:])
    good &= code == 0
    code, out = build_run("whole", SRC, True)
    print(out.strip()[-1500:])
    good &= code == 0
    if "quick" not in sys.argv[1:]:
        for name, a, src in [(n, a, SRC) for n, a, _ in BREAKS] + [(n, a, DRIVE) for n, a, _ in DRIVE_BREAKS]:
            if src.count(a) != 1:
                print("FAIL  breakage %s: its place stands there %d times" % (name, src.count(a)))
                good = False
        with ThreadPoolExecutor(3) as pool:
            runs = {n: pool.submit(build_run, n, SRC.replace(a, b)) for n, a, b in BREAKS if SRC.count(a) == 1}
            runs.update({"drive: " + n: pool.submit(drive_run, n, DRIVE.replace(a, b)) for n, a, b in DRIVE_BREAKS if DRIVE.count(a) == 1})
        for name, f in runs.items():
            code, out = f.result()
            seen = code not in (0, None)
            good &= seen
            print("%s  %s: %s" % ("ok  " if seen else "FAIL", name, out.strip().split("\n")[0][:110] if seen else ("does not build: " + out[:300] if code is None else "NOT noticed")))
    print("test_glider: %s" % ("PASS" if good else "FAILED"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
