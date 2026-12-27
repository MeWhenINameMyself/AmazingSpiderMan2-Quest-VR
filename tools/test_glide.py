# 1.0.1 (item 67): the glide.
#  1. tests/glide_flight_test.cpp: its flight (vr/glide_flight.h), by numbers and by 900000 random steps;
#     tests/web_wings_test.cpp: the net between his arms and his sides (gl/web_wings.h), its waves and its places;
#  2. its wiring: the start and the end asked of claims.h, before the motion's frame; off by default; the drive's step; the log.
# Usage: python -I tools/test_glide.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def text(name):
    return (ROOT / name).read_text(encoding="utf-8").replace("\r\n", "\n")


def wired():
    vr, play, drive = text("src/native/vr/tasm2vr.cpp"), text("src/native/vr/glide_play.inl"), text("src/native/vr/swing_drive.cpp")
    layer = text("src/native/gl/gl_layer.cpp")
    snd = text("src/java/io/github/moistman42069/tasm2revr/vr/VrSound.java")
    java, sets = text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), text("src/native/vr/settings.cpp")
    order = [vr.find(x) for x in ("        claims_frame(in, fi);", "        claims_body(in, fi, now, dt);", "        glide_frame(in, fi, cam, now, dt);", "        mev = gamepad(env, *fg, in);")]
    step = drive[drive.index("void swing_drive_step()"):]
    cases = [
        (min(order) > 0 and order == sorted(order), "asked after today's claims, before the motion's frame"),
        ("bool glide = false;" in text("src/native/vr/settings.h") and 'b("glide", s.glide);' in sets, "off by default, read live"),
        (re.search(r'GLIDE = new Option\(SWINGING, "glide",.*?Store\.VR, "0"', java, re.S) is not None and re.search(r"ALL = Arrays\.asList\(.*?\bGLIDE,", java, re.S) is not None,
         "in the launcher, off"),
        ("g_claims.ask(2, claims::kBothGlide, g_claims_here)" in play and "g_claims.mine(claims::kBothGlide, 2)" in play, "it takes both hands only when nothing above it wants them"),
        ("claims::GlideStart::goes_on(b)" in play and "!b.hand[0].easy() || !b.hand[1].easy()" in play, "arms in, a grip or a trigger ends it"),
        ("g_drive.glide = g_gliding;" in play and play.index("g_drive.glide = g_gliding;") < play.index("if (!g_gliding) return;"), "the drive is told each frame, the end too"),
        (0 < step.find("if (found && glide_step(ask, player, m, now, dt)) return;") < step.find("if (!ask.physics || !found)"), "the drive's step: before the flight, with either swing style"),
        ("g_leaving = true, g_leave_v = g_glide.v" in drive, "as it ends his speed goes on"),
        ('i("web_wings", s.web_wings, 0, 2);' in sets and re.search(r'WEB_WINGS = new Option\(SWINGING, "web_wings",.*?Store\.VR, "1"', java, re.S) is not None and "GLIDE, GLIDE_LEAN, GLIDE_RECORDS, WEB_WINGS," in java,
         "the web wings: an option of their own, while gliding"),
        (layer.index("wings_draw(*p, mode, count, type, indices);") < layer.index("roster_draw(*p, mode, count, type, indices)") and "    wings_frame();" in layer and "wings_new_context();" in layer,
         "drawn before his body or the character in its place, in every pass; made anew with a new context"),
        ('find(g_sound_cls, "wind", "(FF)V")' in vr and "public static void wind(float gain, float rate)" in snd and "h.postDelayed(left, 500);" in snd and "WIND.ask(gain, rate);" in snd and "glide_wind(env, now, dt);" in vr,
         "the wind he hears: played in Java, told from the frame, silent by itself when the frames stop"),
        ("the glide begins" in play and "the glide%s ends after" in play, "the log says how it began and why it ended"),
    ]
    for ok, what in cases:
        print("%s  %s" % ("ok  " if ok else "FAIL", what))
    return all(c[0] for c in cases)


def flight(name):
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / (name + ".exe")
    cmd = [str(CLANG), "-std=c++20", "-O2", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests" / (name + ".cpp")), "-o", str(exe)]
    return subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode == 0 and subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0


if __name__ == "__main__":
    a, b = wired(), all([flight("glide_flight_test"), flight("web_wings_test"), flight("wrist_web_test")])
    print("test_glide: %s" % ("PASS" if a and b else "FAILED"))
    sys.exit(0 if a and b else 1)
