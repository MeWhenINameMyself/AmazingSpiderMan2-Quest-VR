# 0.6.8 the web's look: builds tests/web_look_test.cpp (web_strand.h web_look, web_fly, web_catch, the splat; web_swing.h)
# for the PC and runs it, after checking that the game wires it (tasm2vr.cpp: each shot its own look, both swing styles).
# Usage: python -I tools/test_web_look.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wiring():
    """The faults in how tasm2vr.cpp and overlay.cpp use the look (an empty list: none)."""
    bad = []
    vr = ROOT / "src/native/vr"
    tasm = (vr / "tasm2vr.cpp").read_text(encoding="utf8")
    want = [
        ("p.rope.look = shot_look(p.ask, h, p.rope.dir, set_was, w);", "the physics shot is given its own look"),
        ("const int set_was = p.rope.look.set;", "the hand's last set is known before the shot resets the web"),
        ("WebLook shot_look(int shot, int h, const Vec3& dir, int last, const WorldFromRoom& w) {", "shot_look"),
        ("s_look[h] = web_look(", "the game's own swing: each shot its own look"),
        ("web_fly(s, s_look[h],", "the game's own swing: its web flies with it"),
        ("web_catch(s, s_look[h],", "the game's own swing: its catch with it"),
        ("vr: 0.6.8 the webs' looks over 10 s", "the 10 s log counts the looks"),
        ("between.bow = between.ripple = between.splat = 0;",
         "a web in both hands: the piece between the hands has no twirl, ripple or splat (a splat at a hand)"),
    ]
    for text, what in want:
        if tasm.count(text) != 1:
            bad.append("tasm2vr.cpp: %s (%r)" % (what, text))
    for old in ("web_twirl(s, s.out, len * s.out, h == 0 ? -1.0f : 1.0f);",
                "web_settle(s, static_cast<float>(now - s_held[h]), len, h == 0 ? -1.0f : 1.0f);"):
        if old in tasm:
            bad.append("tasm2vr.cpp: still 0.6.5's one look: %r" % old)
    rope = (vr / "web_swing.h").read_text(encoding="utf8")
    for text in ("WebLook look;", "web_fly(s, look,", "web_catch(s, look,", "web_twirl(s, 1.0f, span, side, look);"):
        if text not in rope:
            bad.append("web_swing.h WebRope: %r" % text)
    # every buffer build_strand writes is sized kStrandVertices (the line and the splat)
    ov = (vr / "overlay.cpp").read_text(encoding="utf8")
    if "StrandVertex strand[2][kStrandVertices];" not in ov:
        bad.append("overlay.cpp: the strands' buffer must hold kStrandVertices (the line and its splat)")
    if "kStrandLine" in ov:
        bad.append("overlay.cpp: a buffer sized for the line alone (kStrandLine) cannot hold a splat")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_look: no clang++ at %s" % CLANG)
    bad = wiring()
    for b in bad:
        print("test_web_look FAIL: " + b, flush=True)
    if bad:
        sys.exit("test_web_look: %d wiring checks failed" % len(bad))
    print("test_web_look: the wiring holds (each shot its own look, both swing styles, the buffers)", flush=True)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_look_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/web_look_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_web_look: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
