# 1.0.1 (item 82): the passers-by's fright at a shot: vr/fright.h by itself, breakages it must notice, and its wiring.
# (vr/people_hold.cpp's side runs against the stand-in game in tools/test_people_hold.py.)  Usage: python -I tools/test_fright.py [quick]
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
H = (ROOT / "src/native/vr/fright.h").read_text(encoding="utf-8")


def run(name, header):
    d = ROOT / "build/tests" / ("fright_" + name)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/fright.h").write_text(header, encoding="utf-8")
    r = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), str(ROOT / "tests/fright_test.cpp"), "-o", str(d / "t.exe")],
                       capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode: return 99, r.stderr
    r = subprocess.run([str(d / "t.exe")], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    return r.returncode, r.stdout


BREAK = [("for_ever", "m.left -= std::max(0.0f, dt);", ""), ("shorter", "m.left = std::max(m.left, secs), m.wait", "m.left = secs, m.wait"), ("anybody", "m.left > 0 && m.obj == obj) return m.wait", "m.left > 0) return m.wait"),
         ("alike", "static_cast<float>((h >> 12) & 1023u) / 1023.0f", "0.5f"), ("kept", "if (m.left > 0) on--;\n        m = Mark{};", ""), ("counts", "if (!m.answered) m.answered = true, people++;", "people++;")]
code, said = run("now", H)
print(said.strip())
bad = code != 0
if len(sys.argv) < 2:
    for tag, a, b in BREAK: assert H.count(a) == 1, tag
    with ThreadPoolExecutor(4) as pool:
        for (tag, _, _), (code, said) in zip(BREAK, pool.map(lambda t: run(t[0], H.replace(t[1], t[2])), BREAK)):
            seen = code not in (0, 99)
            print("%s %s: %s" % ("ok  " if seen else "FAIL", tag, said.strip().split("\n")[0][:140]))
            bad |= not seen
rd = lambda n: (ROOT / "src/native/vr" / n).read_text(encoding="utf-8")
ev, pistol, glider = rd("game_events.cpp"), rd("pistol_play.inl"), rd("glider_fight.inl")
for ok, what in [('{0x24d094, "a passer-by frightened by a shot", &people_fright_hook, 0xe92d4ff0, 0xe1a06000}' in ev, "the hook is in the game's list with its two words"),
                 (pistol.count("people_hold::frighten(") == 2, "a pistol shot frightens, whether it met somebody or not"),
                 (glider.count("people_hold::frighten(") == 2, "the glider's guns and a bomb do, too")]:
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    bad |= not ok
print("test_fright: " + ("FAILED" if bad else "PASS"))
raise SystemExit(bad)
