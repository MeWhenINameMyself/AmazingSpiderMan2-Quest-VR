# vr/people_motion.h (items 65, 73) and its mutations.
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = (ROOT / "src/native/vr/people_motion.h").read_text(encoding="utf-8")
OUT = ROOT / "build/tests/people_motion"


def run(tag, text):
    d = OUT / tag
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/people_motion.h").write_text(text, encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    c = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-Wextra", "-I", str(d), "-I", str(ROOT / "src/native"), "-I",
                        str(ROOT / "src/native/xr"), str(ROOT / "tests/people_motion_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode: return None, c.stderr[:2000]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, r.stdout


code, said = run("now", SRC)
print(said.strip()[-1500:])
bad = code != 0
for tag, a, b in [("grows", "std::clamp(std::min(l.length, now + 0.05f)", "std::clamp(std::max(l.length, now + 0.05f)"), ("pushes", "if (away > -back)", "if (false)"),
                  ("slider", "* std::clamp(strength, 0.25f, 3.0f), 0.0f, kFastest", ", 0.0f, kFastest"), ("floor", "    rests(Vec3{0, 0, 0}, 0.05f);\n    rests(Vec3{0, 0, kTall}, 0.12f);\n", ""),
                  ("walls", "b.middle = b.middle + way * std::min(free, far);", "b.middle = b.middle + go;"), ("hand", "b.v = no_longer(hand_v * k, kFastest);", "b.v = Vec3{0, 0, 0};"),
                  ("weight", "b.spin = b.spin + cross(r, down) * (dt / arm2);", ""), ("lies", "f.still >= kRestFor || ", ""), ("drop", "hard < 3.5f ? 0.0f : ", "")]:
    assert SRC.count(a) == 1, tag
    code, said = run(tag, SRC.replace(a, b))
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % code))
    bad |= not code
print("test_people_motion: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
