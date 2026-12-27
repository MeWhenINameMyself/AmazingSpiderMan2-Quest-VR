# Builds tests/swing_test.cpp (swing_physics.h) for the PC and runs it, then checks the port's use of it (0.6.8: the web
# zip in the air is a burst of speed along his swing on a strong, deliberate yank only, never the launch at the building).
# Usage: python -I tools/test_swing.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def body(source, head):
    """The text of the function whose definition starts with `head` (up to its closing brace at column 0)."""
    i = source.find(head)
    if i < 0:
        return None
    j = source.find("\n}\n", i)
    return source[i:j + 3] if j > 0 else None


def two_hand_checks(src, hands, drive):
    """1.0.1 (item 56): two hands zipping together give the bigger zip; one hand exactly as before; a hand's own growing zip
    (ZipGrow) is never a second hand."""
    bad = []
    grow = hands.find("g_zip_grow[h].step(")
    grow_end = hands.find("if (y > 0 && g_settings.swing_zip) {", grow)
    if grow < 0 or grow_end < 0 or "swing_drive_boost(z);" not in hands[grow:grow_end] or "together" in hands[grow:grow_end]:
        bad.append("phys_web_hands: a zip growing with its pull (ZipGrow) can count as a second hand")
    for want, why in (("const bool second = now - g_zip_fresh_at[o] <= kZipTogether;",
                       "the second hand's yank is not caught at the two-hand thresholds"),
                      ("together = now - g_zip_fresh_at[o] <= kZipTogether;\n                        swing_drive_boost(z, together);",
                       "the air zip does not tell both hands together"),
                      ("1.0.1 zip: two hands together", "no log line for a two-hand zip"),
                      ("clip(o, now, kZipFeelOther, kZipCrack, 0.10f, kFeelSwing);",
                       "one hand's zip no longer echoes in the other hand as before")):
        if want not in hands:
            bad.append("phys_web_hands: " + why)
    if hands.count("g_zip_fresh_at[h] = now;") != 1 or hands.find("g_zip_fresh_at[h] = now;") < hands.find("swing_drive_boost(z, together);"):
        bad.append("phys_web_hands: a hand's fresh zip is not marked once, after its own boost")
    look = body(src, "bool look_zip(")
    if look is None or "const bool both = lines[0] && lines[1];" not in look or \
            "drv.wall, Vec3{drv.wall_normal[0], drv.wall_normal[1], drv.wall_normal[2]}, both, g_settings.swing_keep);" not in look:
        bad.append("look_zip: both hands as one are not the bigger throw (look_throw both)")
    if "1.0.1 zip: two hands over 10 s" not in src:
        bad.append("tasm2vr.cpp: no 10-s line for two-hand zips")
    for want, why in (("g_boost_together = (on && g_boost_together) || together;", "the two-hand flag is not kept with the boost"),
                      ("void swing_drive_boost(const float mps[3], bool together) {", "swing_drive_boost takes no two-hand flag")):
        if want not in drive:
            bad.append("swing_drive.cpp: " + why)
    take = body(drive, "void take_boost(")
    look_d = body(drive, "void swing_drive_look(")
    if take is None or "g_boost_together = false;" not in take or look_d is None or "g_boost_together = false;" not in look_d:
        bad.append("swing_drive.cpp: the two-hand flag outlives its boost")
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    line = re.search(r"^Two-hand web zip \| (.*)$", controls, re.M)
    if not line or "One hand alone zips just as before" not in line.group(1):
        bad.append("controls.txt: the two-hand web zip is not told")
    if 'g_menu.hint("hint_zip_two_101"' not in src:
        bad.append("tasm2vr.cpp: no hint hint_zip_two_101")
    return bad


def source_checks():
    bad = []
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    hands = body(src, "void phys_web_hands(")
    if hands is None:
        return ["tasm2vr.cpp has no phys_web_hands"]
    # the yank: the hand's own motion straight along the web (YankMove), one zip a web, never on a line both hands hold,
    # not in the first moment of a hold, nor during a launch
    # 0.6.10 (point 1): a pull begun in a web's first kYankBrace is no yank (Yank.step `from` = yank_from(held_at)); one
    # begun after it counts from its own start (0.6.9 counted nothing in the first 0.25 s)
    # 1.0.1 (item 56): the same call, with the second hand's thresholds (the yank's own unless the other hand just zipped)
    for want, why in (("g_yank[h].step(YankMove{g_yank_way[h], g_yank_whole[h], g_yank_own[h]}, now, dt, web.rope.shot_at,\n"
                       "                                   yank_from(web.rope.held_at), g_settings.quick_webs ? kYankShort : second ? kYankTogetherTravel : kYankTravel,\n"
                       "                                   second ? kYankTogetherSpeed : kYankSpeed);",
                       "the yank does not weigh the hand's whole and own motion, zips more than once a web, or counts a "
                       "pull begun in its web's first moment (the brace)"),
                      ("const bool shared = t.on || (own && g_take[o].on);", "a climb hand over hand on one web can zip"),
                      ("const bool ready = !shared && !web.launch.on;",
                       "a yank counts on a shared web or during a launch")):
        if want not in hands:
            bad.append("phys_web_hands: " + why)
    # in the air: the boost along his swing, never the launch at the building or the zip toward it
    if not re.search(r"const bool launch = !air && web\.rope\.surface && launch_from\(", hands):
        bad.append("phys_web_hands: a yank in the air can still launch him at the building (the grapple)")
    air = hands.find("} else if (air) {")
    rest = hands.find("} else {", air)
    if air < 0 or rest < 0 or "swing_drive_boost(" not in hands[air:rest] or "zip_along(" not in hands[air:rest]:
        bad.append("phys_web_hands: the zip in the air is not swing_drive_boost along his swing (zip_along)")
    if "speed = air ? boost_speed(y, g_settings.zip_now()) : zip_speed(y, g_settings.zip_now());" not in hands:
        bad.append("phys_web_hands: the zip in the air is not boost_speed's size")
    # felt as a zip (the crack, the rush) in web_haptics
    # 1.0.1 (move87): the swing's stick (left-handed, the phone), and one hand's yank without the other hand tracked
    frame = body(src, "void phys_webs_frame(")
    if frame is None or "swing_stick(fi.controls, g_settings.left_handed, g_phone_held && !(g_phone_state == kPhoneUi && g_phone_stick.legs()) ? g_phone_hand : -1, sx, sy);" not in frame:
        bad.append("phys_webs_frame: the swing is not steered by swing_stick (a left-hander's turn stick steers it)")
    # 1.0.1 (rev_move): what a snap turn, a recentre or a flip carried his hand goes to the swing beside it, never as his arm's pull
    if frame is None or "g_drive.hold[h].turned[i] += to_world(o, i)" not in frame or "g_flip.kind != 0 || s_flipped || same < 2.960f" not in frame:
        bad.append("phys_webs_frame: a snap turn, a recentre or a flip on a web pulls like his arm")
    if "in.hold[h].turned = Vec3{a.turned[0], a.turned[1], a.turned[2]} * (1.0f / sc);" not in (ROOT / "src/native/vr/swing_drive.cpp").read_text(encoding="utf8"):
        bad.append("swing_drive.cpp ride: the turn's part of the hand's way does not reach the swing")
    if "const bool holds = w.valid && (own ? mine_seen : hands) && web.placed && (own || t.on);" not in hands:
        bad.append("phys_web_hands: the yank of his own web waits for the other hand to be tracked")
    # ... every value that yank needs: where the hand was a frame ago, and that it was known then
    for want in ("const Vec3 rel = mine_seen ?", "const Vec3 at_room = mine_seen ?", "s_known[h] = mine_seen;"):
        if want not in hands:
            bad.append("phys_web_hands: the yank of his own web is cleared with the other hand lost (no '%s')" % want)
    haptics = body(src, "void web_haptics(const quest::FrameInfo& fi, const MotionEvents& mev, bool play, double now, float dt) {")
    if haptics is None or "zip_feel(" not in haptics or "g_zip_felt_at[h] = now;" not in hands:
        bad.append("tasm2vr.cpp: the zip is not felt as zip_feel (web_haptics)")
    drive = (ROOT / "src/native/vr/swing_drive.cpp").read_text(encoding="utf8")
    ride = body(drive, "void ride(")
    # (item 104: while a grapple's pull has him, its own step stands in the swing's place; in every other step the zip is begun right before it)
    if ride is None or not re.search(r"take_boost\(g_s, now\);[^\n]*\n(?:\s*(?:SwingTuning tune = |tune\.|g_tune = tune;|if \(began\) note_catch)[^\n]*\n)*"
                                     r"(?:    if \(haul_step\(ask, [^\n]*\n(?:        [^\n]*\n)+    \} else \{\n)?\s*swing_step\(g_s, at, in, tune, dt\);", ride):
        bad.append("swing_drive.cpp ride: the zip is not begun on the swing before its step")
    # 1.0.1 (item 56): zip_begin with the two-hand flag (was "zip_begin(s, g_boost);")
    if "zip_begin(s, g_boost, g_boost_together);" not in drive:
        bad.append("swing_drive.cpp: the boost is not swing_physics.h zip_begin (with both hands together)")
    bad += two_hand_checks(src, hands, drive)
    leave = body(drive, "void leave(")
    # 1.0.1 (item 56, rev_mom): the rest of a zip under way is in leave_speed (tests/swing_keep_test.cpp case 12)
    physics = (ROOT / "src/native/vr/swing_physics.h").read_text(encoding="utf8")
    if leave is None or "g_leave_v = leave_speed(g_s, g_tune);" not in leave or "s.v + (finite(s.zip) ? s.zip" not in physics:
        bad.append("swing_drive.cpp leave: a zip under way is lost when he lets go")
    # 0.6.11 the zip where he looks: trigger, then that hand's grip; one yank is one zip; the webs let go and not shot again
    look = body(src, "bool look_zip(")
    step = body(src, "void phys_look_zip(")
    if look is None or step is None:
        bad.append("tasm2vr.cpp: no zip where he looks (look_zip, phys_look_zip)")
    else:
        for text, want, why in (
                (look, "swing_drive_look(z);", "it is not thrown through swing_drive_look"),
                (look, "p.rope.let_go(now, hand ? &shooter : nullptr);\n            p.cut = true;",
                 "his webs are not let go with R2 (the rope holds him back, the held trigger swings on)"),
                (look, "quest::rotate(fi.head.orientation, Vec3{0, 0, -1})", "its way is not the head's"),
                (look, "drv.stood", "it goes off his feet"),
                (look, "g_climb_has", "it goes off a hold on a wall"),
                (step, "p.rope.holding() && p.placed && !p.by_grip", "a web held by no trigger counts"),
                (step, "(g_phone_held && h == g_phone_hand) || climb_held(h), web, p.rope.shot_at, now) &&\n"
                       "                  g_settings.look_zip;", "the phone's or a wall's grip counts, or the option does nothing"),
                (hands, "if (y > 0 && own && look_hand[h] && look_zip(fi, w, y, now, this_hand)) y = 0;", "one yank can be both zips"),
                (hands, "const bool this_hand[2] = {h == 0, h == 1};", "a hand's own yank zips with more than its line"),
                (step, "if (y > 0) look_zip(fi, w, y, now, by);", "the yank's hands are not given to its lines"),
                (step, "const bool by[2] = {g_look_yank.by[0], g_look_yank.by[1]};", "the yank's hands are not read"),
                (look, "if (hand && (lines[h] || !(lines[0] || lines[1]))) {", "a one-hand zip shoots a line from both hands")):
            if want not in text:
                bad.append("the zip where he looks: " + why)
        if hands.find("phys_look_zip(fi, w, look_hand, now, dt);") > hands.find("y = g_yank[h].step("):
            bad.append("phys_look_zip comes after the zip along the swing")
    if 'b("look_zip", s.look_zip);' not in (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp does not read look_zip")
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    if '"look_zip"' not in java or "SWING_ZIP, LOOK_ZIP, ZIP" not in java.replace("SWING_WEIGHT, SWING_SPEED, ", "") :
        bad.append("Options.java: no look_zip on the Swinging page after the zip")
    # taught: controls, hints, what's new
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    zip_line = re.search(r"^Web zip \| (.*)$", controls, re.M)
    if not zip_line or "burst of speed along your swing" not in zip_line.group(1) or "never zips" not in zip_line.group(1):
        bad.append("controls.txt: the Web zip line does not tell the new zip (a burst along the swing, a gentle pull never)")
    launch_line = re.search(r"^Launch off a building \| (.*)$", controls, re.M)
    if not launch_line or "From your feet or a wall" not in launch_line.group(1):
        bad.append("controls.txt: the launch is not told as from the feet or a wall")
    look_line = re.search(r"^Web zip where you look \| (.*)$", controls, re.M)
    if not look_line or "hold the trigger (your web), then squeeze the grip" not in look_line.group(1):
        bad.append("controls.txt: the zip where he looks is not told (trigger, then grip, then yank)")
    for key in ("hint_swing_068", "hint_web_building_068", "hint_look_zip_0611"):
        if 'g_menu.hint("%s"' % key not in src:
            bad.append("tasm2vr.cpp: no hint " + key)
    for old in ("hint_swing_064", "hint_web_building_065"):
        if 'g_menu.hint("%s"' % old in src:
            bad.append("tasm2vr.cpp: the old hint %s still tells the old zip" % old)
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8").split("\n\n0.6.7")[0]
    if "0.6.8" not in news or "burst of speed along your swing" not in news:
        bad.append("whats_new.txt: no 0.6.8 line for the zip")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_swing: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "swing_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/swing_test.cpp"),
           "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_swing: the build failed")
    code = subprocess.run([str(exe)]).returncode
    bad = source_checks()
    for b in bad:
        print("FAIL:", b)
    print("test_swing: %s" % ("every case holds" if code == 0 and not bad else "FAILED"))
    sys.exit(0 if code == 0 and not bad else 1)


if __name__ == "__main__":
    main()
