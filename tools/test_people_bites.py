# vr/people_bites.h (item 73) and its mutations.
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = (ROOT / "src/native/vr/people_bites.h").read_text(encoding="utf-8")
OUT = ROOT / "build/tests/people_bites"


def run(tag, text):
    d = OUT / tag
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/people_bites.h").write_text(text, encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    c = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-Wextra", "-I", str(d), "-I", str(ROOT / "src/native"), "-I",
                        str(ROOT / "src/native/xr"), str(ROOT / "tests/people_bites_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode: return None, c.stderr[:2000]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, r.stdout


code, said = run("now", SRC)
print(said.strip()[-1500:])
bad = code != 0
for tag, a, b in [("part", "if (gone[k]) continue;", ""), ("reach", "> kReach) return false;", "> 9.0f) return false;"), ("whole", "return n >= 5 ||", "return n >= 9 ||"),
                  ("hollow", "* 0.92f);", "* 0.0f);"), ("side", "if (contact::dot(q - a, ab) > 0 && ", "if ("), ("row", "bones[k * 16 + c * 4 + 3] = v[c]", "bones[k * 16 + c * 4 + 2] = v[c]"),
                  ("room", "(count - 1) / 3)", "count / 3)"), ("whose", "const float most = 0.24f * scale;", "const float most = 1.2f * scale;"), ("head", " || head < most * most", ""),
                  ("stump", "q.to = stump", "q.to = q.b")]:
    assert SRC.count(a) == 1, tag
    code, said = run(tag, SRC.replace(a, b))
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % code))
    bad |= not code
print("test_people_bites: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
