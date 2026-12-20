# Builds tests/climb_test.cpp (climb_physics.h) and tests/climb_drive_test.cpp (climb.cpp and swing_drive.cpp against a small
# stand-in for the game) for the PC and runs them; then looks at what tasm2vr.cpp, which no PC test builds, has to do for them.
# Usage: python -I tools/test_climb.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
BASE = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS",
        "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr")]

# climb.cpp and swing_drive.cpp read the time from std::chrono::steady_clock: the test's own there (g_test_time)
CLOCK = """#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <vector>
extern double g_test_time;
namespace std::chrono {
struct tvr_test_clock {
    static time_point<system_clock, duration<double>> now() {
        return time_point<system_clock, duration<double>>(duration<double>(g_test_time));
    }
};
}
#define steady_clock tvr_test_clock
"""
JNI = """#pragma once
typedef int jint;
struct JavaVM;
struct JNIEnv;
"""


def build_and_run(name, args):
    exe = ROOT / "build/tests" / (name + ".exe")
    if subprocess.run([str(CLANG)] + BASE + args + [str(ROOT / "tests" / (name + ".cpp")), "-o", str(exe)]).returncode != 0:
        sys.exit("test_climb: the build of %s failed" % name)
    return subprocess.run([str(exe)]).returncode == 0


def lead_holds():
    """What tasm2vr.cpp does as a hand takes hold (the rest of it is the two tests')."""
    text = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf-8")
    bad = []
    taken = re.search(r"if \(climb_take\(h, fi, a, now\)\) \{(.*?)\n {12}\} else \{", text, re.S)
    if not taken or "g_climb_web.taken();" not in taken.group(1):
        bad.append("a hold taken does not end a web's pull off the wall, which lets go of every hold (he would fall)")
    if "g_climb_web.pulled(now);" not in text or "ask.web = g_climb_web.step(now, type >= 26 && type <= 31);" not in text:
        bad.append("a web pulled off the wall is not asked of climb.cpp as climb_physics.h WebOff has it")
    hands = re.search(r"\nvoid phys_web_hands\(.*?\n\}\n", text, re.S)
    if not hands or not re.search(r"other = .*climb_held\(h\);", hands.group(0)) or ".step(grip[h], other);" not in hands.group(0):
        bad.append("a grip left closed by a hold on a wall may take the other hand's web (WebGrip)")
    for b in bad:
        print("FAIL tasm2vr.cpp:", b)
    return not bad


def lead_near_and_push():
    """0.6.8 (move46, move47): what tasm2vr.cpp climb_hands / climb_ask / climb_after_step do for the grip near a wall and the
    push off it, as tests/climb_test.cpp's HandSim does it (no accidental hold or push)."""
    text = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf-8")
    climb = (ROOT / "src/native/vr/climb.cpp").read_text(encoding="utf-8")
    bad = []
    hands = re.search(r"\nvoid climb_hands\(.*?\n\}\n", text, re.S)
    body = hands.group(0) if hands else ""
    if not re.search(r"climb_near_wall\(p\.n, Vec3\{0, 1, 0\}\)\) continue;\s*const float d = climb_near\(palm, back \* -1\.0f, "
                     r"p\.at, p\.n, p\.sup, p\.nsup\);", body):
        bad.append("the near grip does not look for a WALL near the palm (climb_near_wall, climb_near)")
    step = body.find("near_grip_step(c.near_grip, c.latch, on, near_d, c.speed, peak, grip, now)")
    latch = body.find("latch_step(c.latch, li)")
    if step < 0 or latch < 0 or step > latch or "li.on = on;" not in body[step:latch] or "li.grip = grip;" not in body[step:latch]:
        bad.append("near_grip_step does not tell the latch (li.on) before latch_step: a punch's fist could take a wall")
    if "const float peak = std::max(c.raw_speed, quest::length(c.meter.take(now)));" not in body or \
            "c.raw_speed = std::min(v, 10.0f);" not in body:
        bad.append("the near grip's thrown hand is not judged by this frame's speed and the last tenth of a second's most")
    if not re.search(r"&& !on\) \{\s*on = near_only = true;\s*c\.seen_at = near_at;\s*c\.seen_n = near_n;\s*c\.seen_at_t = now;",
                     body):
        bad.append("a near grip does not put his drawn palm onto the wall (climb_take reads seen_*)")
    if "near_only ? 0.18f : 0.30f" not in body or "g_cl.taken_near[h] += near_only ? 1 : 0;" not in body:
        bad.append("the near tick (softer) or the near holds' count is missing")
    m = re.search(r"const bool open = (.*?);\s*Vec3 arm\{0, 0, 0\};\s*c\.push_ok = c\.push\.step\(open, now - c\.wall_at_t <= 0\.3, "
                  r"c\.meter\.v, now, arm\) && finite\(arm\) &&\s*arm_world_way\(a, arm, c\.push_v, false\);", body, re.S)
    need = ["g_climb_on", "tracked", "!fight", "!web", "!webs", "!phone", "g_body_state != kMoveSwinging", "!c.latch.latched",
            "!c.latch.closed", "li.grip < kLatchOff", "trig < 0.35f"]
    if not m or any(w not in m.group(1) for w in need):
        bad.append("a push is offered without its guards (open, free, no web on either hand, not swinging, no fight, phone or "
                   "hold) or not through PushHand (the thrust ended, the hand still open)")
    if "const bool webs = g_phys[0].rope.live() || g_phys[1].rope.live() || g_take[0].on || g_take[1].on;" not in body:
        bad.append("the push's `webs` is not both hands' webs")
    if "if (climb_near_wall(n, Vec3{0, 1, 0})) c.wall_at_t = now;" not in body:
        bad.append("a hand right on a floor or a top counts as at a wall for a push")
    ask = re.search(r"\nvoid climb_ask\(.*?\n\}\n", text, re.S)
    if not ask or "ask.push_open[h] = g_climb[h].push_ok;" not in ask.group(0) or \
            "std::copy(g_climb[h].push_v, g_climb[h].push_v + 3, ask.push_v[h]);" not in ask.group(0):
        bad.append("climb_ask does not hand the pushes to climb.cpp")
    after = re.search(r"\nvoid climb_after_step\(.*?\n\}\n", text, re.S)
    if not after or "if (st.pushes != was.pushes) both(" not in after.group(0):
        bad.append("a push off the wall is not felt")
    if "cs.pushes" not in text or "cl.taken_near[0], cl.taken_near[1]" not in text:
        bad.append("the 10-s logs do not count the pushes and the near holds")
    if "else if (air && touch && !g_run.on && !swing_type(type) && std::fabs(dot(n, up)) < kClimbWall) wn = n, on_it = true;" \
            not in climb:
        bad.append("climb.cpp: a push in the air may come in the game's swing")
    for b in bad:
        print("FAIL near grip / push:", b)
    return not bad


def near_and_push_texts():
    """0.6.8: the launcher's and the headset's Options help, the Controls list, the hints and What's new tell of both."""
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf-8")
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf-8")
    hints = (ROOT / "assets/hints.txt").read_text(encoding="utf-8")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf-8")
    tasm2vr = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf-8")
    bad = []
    climbing = re.search(r'static final Option CLIMBING = new Option\(SWINGING, "climbing", "Climb with your hands",(.*?)\);',
                         java, re.S)
    help_text = re.sub(r'"\s*\+\s*"', "", climbing.group(1)) if climbing else ""
    if "a hand on a wall or near it ticks" not in help_text or "thrust your open hands at the wall to push off it" not in help_text:
        bad.append("Options.java CLIMBING's help does not tell of the grip near a wall and the push off it")
    launch = re.search(r'static final Option CLIMB_LAUNCH = .*?\);', java, re.S)
    if not launch or "a push of your open hands" not in re.sub(r'"\s*\+\s*"', "", launch.group(0)):
        bad.append("Options.java CLIMB_LAUNCH's help does not say it is the push's strength too")
    row = re.search(r"^Take hold of a wall \| (.*)$", controls, re.M)
    if not row or "on it or near it" not in row.group(1) or "a fist thrown at the wall" not in row.group(1):
        bad.append("controls.txt: 'Take hold of a wall' does not tell of near it (and the punch that stays a fist)")
    push = re.search(r"^Push off a wall \| (.*)$", controls, re.M)
    if not push or "thrust one open hand or both at it" not in push.group(1) or \
            "does not catch you straight back" not in push.group(1):
        bad.append("controls.txt: no 'Push off a wall' row")
    for key in ("hint_climb_068", "hint_wall_push_068"):
        if 'g_menu.hint("%s"' % key not in tasm2vr:
            bad.append("tasm2vr.cpp: no hint " + key)
    if "hint_climb_065" in tasm2vr or "a hand right on a wall holds on instead" in tasm2vr + hints or \
            "Your hand is right on the wall" in hints:
        bad.append("a hint still says the hand must be right on the wall")
    top = (news[news.find("\n0.6.8") + 1:] if not news.startswith("0.6.8") else news).split("\n0.6.7", 1)[0]  # (0.6.9: a newer block may stand over it)
    if not top.startswith("0.6.8") or "near a wall" not in top or "Push off a wall" not in top:
        bad.append("whats_new.txt: the 0.6.8 (draft) section does not tell of the grip near a wall and the push")
    for b in bad:
        print("FAIL texts:", b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_climb: no clang++ at %s" % CLANG)
    pc = ROOT / "build/tests/climb_pc"
    pc.mkdir(parents=True, exist_ok=True)
    (pc / "test_clock.h").write_text(CLOCK, encoding="utf-8")
    (pc / "jni.h").write_text(JNI, encoding="utf-8")
    vr = ROOT / "src/native/vr"
    ok = build_and_run("climb_test", [])
    ok = build_and_run("climb_drive_test", ["-include", str(pc / "test_clock.h"), "-I", str(pc), str(vr / "climb.cpp"),
                                            str(vr / "swing_drive.cpp")]) and ok
    ok = lead_holds() and ok
    ok = lead_near_and_push() and ok
    ok = near_and_push_texts() and ok
    print("test_climb: %s" % ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
