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
    for want, why in (("g_yank[h].step(YankMove{g_yank_way[h], g_yank_whole[h], g_yank_own[h]}, now, dt, web.rope.shot_at,\n"
                       "                                   yank_from(web.rope.held_at));",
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
    if "speed = air ? boost_speed(y, g_settings.zip_strength) : zip_speed(y, g_settings.zip_strength);" not in hands:
        bad.append("phys_web_hands: the zip in the air is not boost_speed's size")
    # felt as a zip (the crack, the rush) in web_haptics
    haptics = body(src, "void web_haptics(const quest::FrameInfo& fi, const MotionEvents& mev, bool play, double now, float dt) {")
    if haptics is None or "zip_feel(" not in haptics or "g_zip_felt_at[h] = now;" not in hands:
        bad.append("tasm2vr.cpp: the zip is not felt as zip_feel (web_haptics)")
    drive = (ROOT / "src/native/vr/swing_drive.cpp").read_text(encoding="utf8")
    ride = body(drive, "void ride(")
    if ride is None or not re.search(r"take_boost\(g_s, now\);[^\n]*\n\s*swing_step\(", ride):
        bad.append("swing_drive.cpp ride: the zip is not begun on the swing before its step")
    if "zip_begin(s, g_boost);" not in drive:
        bad.append("swing_drive.cpp: the boost is not swing_physics.h zip_begin")
    leave = body(drive, "void leave(")
    if leave is None or "g_s.zip" not in leave:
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
                (hands, "if (y > 0 && own && look_hand[h] && look_zip(fi, w, y, now)) y = 0;", "one yank can be both zips")):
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
