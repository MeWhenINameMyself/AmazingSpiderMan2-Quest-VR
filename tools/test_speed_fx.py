# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 101): the Flash's speed effects (vr/speed_fx.h): builds tests/speed_fx_test.cpp with it as it is and with each of BREAKS put in
# (each must be noticed). Usage: python -I tools/test_speed_fx.py [quick]
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
NATIVE = ROOT / "src/native"
BREAKS = [
    ("middle", "out = std::min(out, ramp(angle, kClear, kSide));", "out = std::min(out, 1.0f);"),
    ("close", " * not_near(e, l.at, to)", ""),
    ("at_once", "float want = i < m.lines ? l.alpha + kRise * dt : 0.0f;", "float want = i < m.lines ? 1.0f : 0.0f;"),
    ("goes_with_him", "            if (l.on) {\n", "            if (l.on) {\n                l.at = l.at + v * dt;\n"),
    ("slow_too", "return ramp(mps, kFrom, kWhole);", "return 1;"),
    ("off_is_light", "mode <= 0 ? Much{0, 0, 0, 0}", "mode < 0 ? Much{0, 0, 0, 0}"),
    ("arm_blinks", " * std::sin(3.1415927f * t);", ";"),
    ("into_the_middle_at_once", "constexpr int kSteps = 6;", "constexpr int kSteps = 6; if (true) { want = std::min(want, m.alpha * s * may_show(eye, look, l.at, to) * not_near(eye, l.at, to) * ramp(dot(l.at - eye, way) + behind, 0, kEnds)); l.alpha = want; if (want > 0.01f) out[n++] = {l.at, to, want, l.turn}; continue; }"),
    ("one_shape", "(s.shape + step) % kShapes}", "0}"),
    ("behind_his_arm", "return std::atan2(dot(e, y), dot(e, x));", "return std::atan2(dot(e, y), dot(e, x)) + 3.14f;"),
    ("ends_at_once", " * ramp(dot(l.at - e, way) + behind, 0, kEnds)", ""),
    ("ahead_as_he_looks_back", "ahead = kBehind + (kAhead - kBehind) * forward,", "ahead = kAhead,"),
    ("mark_blinks", "ramp(age, 0, up) * (1 - gone) * (1 - gone)", "(1 - gone)"),
    ("marks_for_ever", "if (!(age > 0) || age >= life) return 0;", "if (!(age > 0)) return 0;\n    age = std::min(age, 0.8f * life);"),
    ("wake_has_gaps", "m_piece[m_now] = {at, at, now,", "m_piece[m_now] = {at + (at - m_piece[(m_now + kKept - 1) % kKept].from) * 0.3f, at, now,"),
    ("wake_across_the_city", " || !(quest::length(at - p.from) < 12)", ""),
    ("arm_always", "s.next = now + kStroke + (0.08 + 0.5 * m_dice.roll()) * (1.6 - 1.2 * std::clamp(strong, 0.0f, 1.0f));", "s.next = now + kStroke;"),
    ("long_trail", "std::min(l, kTrailMost) / l", "1.0f"),
    ("trail_ahead", "Vec3 back = m_was[k] - hand;", "Vec3 back = hand - m_was[k];"),
]


def run(name, change=None):
    d = ROOT / "build/tests/speed_fx" / name
    (d / "vr").mkdir(parents=True, exist_ok=True)
    t = (NATIVE / "vr/speed_fx.h").read_text(encoding="utf-8").replace("\r\n", "\n")
    if change:
        if t.count(change[0]) != 1:
            return None, "its line stands there %d times" % t.count(change[0])
        t = t.replace(*change)
    (d / "vr/speed_fx.h").write_text(t, encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    c = subprocess.run([CLANG, "-std=c++20", "-O1", *(["-w"] if change else ["-Wall", "-Wextra", "-Werror"]), "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(NATIVE), "-I", str(NATIVE / "xr"),
                        str(ROOT / "tests/speed_fx_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return None, c.stderr[:1500]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    code, said = run("whole")
    print(said.strip())
    ok = code == 0
    if "quick" not in sys.argv and ok:
        for name, a, b in BREAKS:
            code, said = run(name, (a, b))
            print("breakage %s: %s" % (name, "noticed: " + next((l for l in said.split("\n") if l.startswith("FAIL")), "")[:140] if code else "NOT NOTICED" if code == 0 else "does not build: " + said[:300]))
            ok = ok and bool(code)
    print("test_speed_fx: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
