# vr/powers.h and vr/powers_model.h (item 79): tests/powers_test.cpp as they are, and with things broken on purpose (each must be caught).
# Usage: python -I tools/test_powers.py
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CC = "C:/Program Files/LLVM/bin/clang++.exe"
FILES = {n: (ROOT / "src/native/vr" / n).read_text(encoding="utf-8").replace("\r\n", "\n") for n in ("powers.h", "claims.h")}


def run(tag, files):
    d = ROOT / "build/tests/powers" / tag
    (d / "vr").mkdir(parents=True, exist_ok=True)
    for name, text in files.items(): (d / "vr" / name).write_text(text, encoding="utf-8", newline="\n")
    exe = d / "powers_test.exe"
    c = subprocess.run([CC, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(ROOT / "src/native"),
                        "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/powers_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode: return None, c.stderr[:3000]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


MUT = [("told_twice", "return waits = false, true;", "return true;"), ("forget", "void forget() { at = -1000, waits = false; }", "void forget() {}"), ("hush", "if (hush) {", "if (hush && real < 0) {"),
       ("late", "give_until = now + kTap; }", "give_until = now - 1; }"), ("kept", "else if (now - seen > kAimKept) id = 0;", "else id = 0;"), ("off", "if (!held) id = 0;", "if (!held) {}"),
       ("apart", "if (gap > 0.40f) return \"\";", ""), ("spam", "kSplatRest = 4.0", "kSplatRest = 0.5"), ("sags", "age / kNetOpens", "age * 0"),
       ("miss_knees", "if (!b.seated && bent < S::kBent) ", "if (false) "), ("miss_slow", "< 0.7f * S::kUp ||", "< 0.0f ||"), ("miss_twice", "        low_at = -10;\n        if (std::min(peak", "        if (std::min(peak"),
       ("knees_up", "if (now - over_since >= kUpFor) top = over_low", "if (false) top = over_low"), ("knees_down", "if (now - under_since >= kDownFor) top = under_high", "if (false) top = under_high"),
       ("knees_still", "if (under_high - under_low > kStill)", "if (false)"), ("knees_sits", "top < stands - kSits : top < kSitsLow", "false : false"), ("knees_none", "return std::fmax(0.0f, top - neck);", "return 0;"),
       ("seated_knees", "bent = bent || b.seated || b.bent >= kBent;", "bent = bent || b.bent >= kBent;")]
WHERE = {tag: next(n for n, t in FILES.items() if a in t) for tag, a, b in MUT}
code, said = run("now", FILES)
print(said.strip())
bad = code != 0
for tag, a, b in MUT: assert FILES[WHERE[tag]].count(a) == 1, tag
with ThreadPoolExecutor(3) as pool:
    answers = list(pool.map(lambda m: run("m_" + m[0], {**FILES, WHERE[m[0]]: FILES[WHERE[m[0]]].replace(m[1], m[2])}), MUT))
for (tag, a, b), (code, said) in zip(MUT, answers):
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:300])))
    bad |= not code
print("test_powers: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
