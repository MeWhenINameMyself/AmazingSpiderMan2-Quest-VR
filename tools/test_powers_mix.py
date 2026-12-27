# vr/powers_mix.h (item 89b): who has which power, what a hand sends out, what flies; and that each rule is really tested (a line broken: caught).
# Usage: python -I tools/test_powers_mix.py
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CC = "C:/Program Files/LLVM/bin/clang++.exe"
SRC = (ROOT / "src/native/vr/powers_mix.h").read_text(encoding="utf-8")
BREAKS = {  # name: (as it is, broken)
    "off": ("(i < 0 || choice[i] != 0)", "(i < 0 || choice[i] != 7)"),
    "on": ("if (choice[i] == 1 &&", "if (choice[i] == 9 &&"),
    "left": ("const int best = left_handed ? 0 : 1;", "const int best = left_handed ? 1 : 1;"),
    "held": ("const bool fresh = pull && !m_down;", "const bool fresh = pull;"),
    "rest": ("o.shoots = true, m_next = now + r.rest;\n            break;\n        case kStream:", "o.shoots = true;\n            break;\n        case kStream:"),
    "hot": ("if (heat >= 1) hot = true,", "if (heat >= 9) hot = true,"),
    "open": ("            since = -1;\n        } else if (fresh", "            ;\n        } else if (fresh"),
    "thin": ("const int parts = std::max(1, static_cast<int>(quest::length(d) / 0.15f));", "const int parts = 1;"),
    "twice": ("had = had || f.met[k] == who[i].id;", "had = had && f.met[k] == who[i].id;"),
    "arm": ("if (a == kDisc && quest::length(arm) >= kDiscArm)", "if (a == kDisc && quest::length(arm) >= 99)"),
    "burst": ("return m >= r ? 0.0f : whole", "return m >= 90 ? 0.0f : whole"),
    "thaw": ("kFrozenAfter / kThaws * (now - o.cold_at > 0.5 ? 1 : 0)", "kFrozenAfter / kThaws * 0"),
    "again": ("now - o.frozen_at < kFrozenFor", "now - o.frozen_at < 0"),
    "burnt": ("now - o.lit_at > kBurnsFor || ", ""),
    "heals": ("return now - hurt_at < kHealsAfter ? 0.0f :", "return now < -1 ? 0.0f :"),
}


def run(tag, text):
    d = ROOT / "build/tests/powers_mix" / tag
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/powers_mix.h").write_text(text, encoding="utf-8")
    exe = d / "t.exe"
    c = subprocess.run([CC, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d),
                        "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/powers_mix_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return None, c.stderr[:3000]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120)
    return r.returncode, r.stdout


for name, (a, _) in BREAKS.items():
    if SRC.count(a) != 1:
        sys.exit(f"test_powers_mix: FAILED: the line of '{name}' stands {SRC.count(a)} times")
code, out = run("as_it_is", SRC)
print(out)
bad = code != 0
with ThreadPoolExecutor(4) as pool:
    for name, (code, out) in zip(BREAKS, pool.map(lambda k: run(k, SRC.replace(*BREAKS[k])), BREAKS)):
        caught = code not in (0, None)
        print(f"mutation {name}: {'caught' if caught else 'NOT CAUGHT' if code == 0 else 'DOES NOT BUILD ' + out}")
        bad = bad or not caught
print("test_powers_mix:", "FAILED" if bad else "every case holds")
sys.exit(bad)
