# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 101): gl/after_images.h as it is and with each of BREAKS put in (tests/after_images_test.cpp), and its places: asked for by
# vr/speed_fx_play.inl from outside only, drawn by gl/roster_draw.inl. Usage: python -I tools/test_after_images.py
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
rd = lambda p: (ROOT / "src/native" / p).read_text(encoding="utf-8").replace("\r\n", "\n")
RULES, DRAW, PLAY, LAYER = rd("gl/after_images.h"), rd("gl/roster_draw.inl"), rd("vr/speed_fx_play.inl"), rd("gl/gl_layer.cpp")
CXX = Path("C:/Program Files/LLVM/bin/clang++.exe")
BREAKS = [("on_himself", "|| apart(i, bones, scale) < kApart * static_cast<float>(got + 1)", ""), ("for_ever", "age > kLife ||", ""), ("as_bright", "left * left}", "0.5f}"),
          ("across_the_city", "|| apart(newest(), bones, scale) > kLeap", ""), ("another_man", "who != m_who ||", ""), ("a_pause", "|| now - newest().at > 0.5", ""), ("clock_back", "now < newest().at ||", ""),
          ("another_skeleton", "|| newest().n != n", ""), ("each_frame", "if (m_n > 0 && now - newest().at < kEvery) return;", ""), ("too_many", "std::min(most, kMost)", "most"),
          ("oldest_first", "(m_at - k + kKept) % kKept", "(m_at + 1 + k) % kKept"), ("not_his_centimetres", "/ std::max(0.01f, scale)", ""), ("too_long", "if (n < 1 || n > kBones) return;", "if (n > 80) return;"),
          ("not_cleared", "void clear() { m_n = 0; }", "void clear() {}")]
WIRES = [("asked for from outside only, at a run", PLAY, r"if \(!g_first_person && strong > 0\.25f\) glx::set_after_images\(mode == 1 \? 2 : 4,"),
         ("two in Light, never his own eyes'", DRAW, r"if \(most <= 0 \|\| strong <= 0 \|\| real - asked > 0\.25 \|\| skin::head_away\(\)\) return s_kept\.clear\(\);"),
         ("once a frame", DRAW, r"if \(g_after\.frame == g_frame\) return;"),
         ("no depth written", DRAW, r"h_glDepthMask\(GL_FALSE\);\n\s+h_glBlendFuncSeparate\(GL_CONSTANT_COLOR, GL_ONE, GL_ZERO, GL_ONE\);"),
         ("never his arms, never the lens's", LAYER, r"if \(g_ro_now\.in\) \{  // 1\.0\.1 \(item 62\)\n\s+if \(g_ro_now\.after\) return 0;")]


def run(folder, text):
    folder.mkdir(parents=True)
    (folder / "gl").mkdir()
    (folder / "gl/after_images.h").write_text(text, encoding="utf-8")
    exe = folder / "t.exe"
    b = subprocess.run([str(CXX), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(folder), str(ROOT / "tests/after_images_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if b.returncode != 0:
        return None, b.stderr[-1500:]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


bad = 0
for what, text, rule in WIRES:
    if not re.search(rule, text):
        bad += 1
        print("FAIL  not wired:", what)
with tempfile.TemporaryDirectory() as t:
    code, said = run(Path(t) / "real", RULES)
    print(said.strip())
    bad += code != 0
    for name, a, b in BREAKS:
        assert RULES.count(a) == 1, (name, RULES.count(a))
        code, said = run(Path(t) / name, RULES.replace(a, b))
        if code is None or code == 0:
            bad += 1
            print("FAIL ", name, "not noticed" if code == 0 else "does not build: " + said)
print("test_after_images:", "PASS, %d breakages noticed" % len(BREAKS) if bad == 0 else "FAILED")
sys.exit(bad != 0)
