# 1.0.1 (item 91): how the street takes the sight of him: vr/react.h with vr/fright.h by themselves, breakages the test must notice, its wiring.
# Usage: python -I tools/test_react.py [quick]
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
rd = lambda n: (ROOT / n).read_text(encoding="utf-8").replace("\r\n", "\n")
R, F = rd("src/native/vr/react.h"), rd("src/native/vr/fright.h")


def run(name, react, fright):
    d = ROOT / "build/tests" / ("react_" + name)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/react.h").write_text(react, encoding="utf-8")
    (d / "vr/fright.h").write_text(fright, encoding="utf-8")
    r = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), str(ROOT / "tests/react_test.cpp"), "-o", str(d / "t.exe")],
                       capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode: return 99, r.stderr
    r = subprocess.run([str(d / "t.exe")], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    return r.returncode, r.stdout


BREAK = [("no_fearless", "if (n >= kFearless) return kStands;", "", 0), ("all_alike", "return static_cast<float>(h & 0xffffu) / 65535.0f;", "return 0.4f;", 0),
         ("off_runs", "if (how <= 0) return {};", "", 0), ("little_is_all", "if (how == 1) c.dread *= 0.55f, c.reach *= 0.75f;", "", 0),
         ("eyes_behind", "if (!faces && far > kNear && c.dread < 1) return kUnseen;", "", 0), ("farther_worse", "(1.0f - 0.55f * far / c.reach)", "(0.45f + 0.55f * far / c.reach)", 0),
         ("at_once", "return m.wait > 0 ? nullptr : &m;", "return &m;", 1), ("waits_again", "m.wait = std::min(m.wait, std::max(0.0f, wait));", "m.wait = wait + 1;", 1)]
code, said = run("now", R, F)
print(said.strip()[:2000])
bad = code != 0
if len(sys.argv) < 2:
    for tag, a, b, w in BREAK: assert (F if w else R).count(a) == 1, tag
    with ThreadPoolExecutor(4) as pool:
        for (tag, _, _, _), (code, said) in zip(BREAK, pool.map(lambda t: run(t[0], R if t[3] else R.replace(t[1], t[2]), F.replace(t[1], t[2]) if t[3] else F), BREAK)):
            seen = code not in (0, 99)
            print("%s %s: %s" % ("ok  " if seen else "FAIL", tag, said.strip().split("\n")[0][:140]))
            bad |= not seen
hold, play, chars, java, table = rd("src/native/vr/people_hold.cpp"), rd("src/native/vr/people_play.inl"), rd("src/native/vr/characters.h"), rd("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), rd("assets/roster/characters.txt")
block = {m.group(1): m.group(2) for m in re.finditer(r"(?ms)^\[([^\]]+)\]\n(.*?)(?=^\[|\Z)", table)}
fear = lambda k: int((re.search(r"(?m)^fear = (\d)$", block[k]) or [0, 0])[1])
for ok, what in [("if (slot_of(id, o) != nullptr) return;" in hold[hold.index("React react_look("):], "nobody in his hand, on his web or dead is made to run"),
                 ("people_react(who, on, now);" in play, "looked at each 0.4 s, only in play"),
                 ("g_settings.people_react" in play and '"people_react"' in java and "PEOPLE_REACT," in java, "the option reaches it"),
                 ('word == "fear"' in chars, "the table's word is read"),
                 (fear("venom") == 3 and fear("goblin") == 2, "Venom and the Goblin are feared"),
                 (all(fear(k) == 0 for k in block if k not in ("venom", "goblin")), "nobody else is")]:
    print(("ok  " if ok else "FAIL"), what)
    bad |= not ok
print("test_react: " + ("FAILED" if bad else "PASS"))
sys.exit(1 if bad else 0)
