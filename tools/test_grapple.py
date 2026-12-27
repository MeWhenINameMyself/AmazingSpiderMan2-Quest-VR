# 1.0.1 (item 104): the grapple gun: tests/grapple_test.cpp on vr/grapple.h and vr/grapple_parts.h, its breakages, and its wiring.
# Usage: python -I tools/test_grapple.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
rd = lambda p: (ROOT / p).read_text(encoding="utf-8").replace("\r\n", "\n")
NAMES = ("grapple.h", "grapple_parts.h")
SRC = {n: rd("src/native/vr/" + n) for n in NAMES}
BREAK = [
    ("slow_gun", "grapple.h", "constexpr float kComes = 0.08f;", "constexpr float kComes = 0.25f;"),
    ("no_gun_at_shot", "grapple.h", "if (t.shot) out = 1;", "if (false) out = 1;"),
    ("claws_stay_folded", "grapple.h", "line == kFlies ? kSpread :", "line == kFlies ? kFolded :"),
    ("hook_never_home", "grapple.h", "back += dt / back_for;", "back += 0;"),
    ("gun_stays", "grapple.h", "in.now - std::max(free_at, home_at) < kStays", "in.now - std::max(free_at, home_at) < 99"),
    ("hook_left_behind", "grapple.h", "if (!in.may) back = -1;", ""),
    ("cable_never_taut", "grapple.h", "std::exp(-k / 0.045f)", "1.0f"),
    ("hook_short_of_it", "grapple_parts.h", "std::min(far, 0.075f * hs)", "std::min(far, 0.5f * hs)"),
]


def run(tag, src):
    out = ROOT / "build/tests" / ("grapple_" + tag)
    (out / "vr").mkdir(parents=True, exist_ok=True)
    for n, t in src.items():
        (out / "vr" / n).write_text(t, encoding="utf-8", newline="\n")
    exe = out / "grapple_test.exe"
    c = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(out), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                        str(ROOT / "tests/grapple_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return None, c.stderr[:1500]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


code, said = run("now", SRC)
print(said.strip()[-600:])
ok = code == 0
for name, f, a, b in BREAK:
    if SRC[f].count(a) != 1:
        print("breakage %s: its line is not there once" % name)
        ok = False
        continue
    code, said = run(name, {**SRC, f: SRC[f].replace(a, b)})
    print("breakage %s: %s" % (name, "noticed" if code == 1 else "NOT NOTICED"))
    ok = ok and code == 1
vr, play, claims, ab, nw, ev = (rd("src/native/vr/" + n) for n in ("tasm2vr.cpp", "grapple_play.inl", "claims_play.inl", "ability_play.inl", "no_webs_play.inl", "no_webs_game.inl"))
draw = vr.find("if (webs_drawn) phys_web_strands(ov, now, dt);")
for good, what in [
    (0 < draw < vr.find("if (g_grapple) grapple_frame(env, ov,") < vr.find("grapple_draw(props_at,"), "after the frame's strands, before the solid things"),
    ("engine_camera_hide_web_lines((webs_drawn || (cable_out && cable_world.valid)) && play_3d);" in vr, "the game's own web line is hidden in third person too"),
    ("if (g_pistol_in[h] || g_grapple_in[h])" in vr and "&& !g_grapple_in[h];" in vr, "his fingers round the grip, no web pose over them"),
    ("f.line = g_grapple;" in claims and "grapple_who(who, now);" in ab, "whose line it is, told each frame"),
    ("set_webs_unseen(g_grapple && !g_settings.webs_for_all);" in nw and "if (!webs_unseen()) return false;" in ev and "if (!webs_unseen() ||" in ev, "a web lent to him is neither seen nor heard"),
    ("vr: 1.0.1 grapple, these 10 s" in play and "leaves the muzzle" in play, "its log"),
]:
    print("%s  %s" % ("ok  " if good else "FAIL", what))
    ok = ok and good
print("test_grapple: %s" % ("PASS" if ok else "FAILED"))
sys.exit(0 if ok else 1)
