# Builds tests/web_test.cpp (web_strand.h, web_swing.h, sound_feel.h) for the PC and runs it.
# Usage: python -I tools/test_web.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def reach_068():
    """0.6.8 the web's reach (web_swing.h kWebReach 100 m, SpidyVR's web range; 0.6.7: 50): the world's rays reach it,
    and every text a player reads says it. Returns the faults."""
    import re
    bad = []
    vr = ROOT / "src/native/vr"
    web = (vr / "web_swing.h").read_text(encoding="utf8")
    m = re.search(r"constexpr float kWebReach = ([0-9.]+)f;", web)
    reach = float(m.group(1)) if m else 0
    if reach < 100:
        bad.append("web_swing.h kWebReach %.0f m: under SpidyVR's 100 m" % reach)
    if "kAnchorFarthest = kWebReach" not in web:
        bad.append("web_swing.h: the game's swing must take a web as far as it reaches (kAnchorFarthest)")
    drive = (vr / "swing_drive.cpp").read_text(encoding="utf8")
    m = re.search(r"job\.reach = std::isfinite\(reach_m\) \? std::clamp\(reach_m, 2\.0f, ([^)]*)\)", drive)
    top = m.group(1).strip() if m else ""
    if not ("kWebReach" in top or (re.fullmatch(r"[0-9.]+f?", top) and float(top.rstrip("f")) >= reach)):
        bad.append("swing_drive.cpp swing_drive_web_ray: the world's rays are cut at %r, short of the reach" % top)
    if "AssistHit hits[kAssistMost]" not in drive:
        bad.append("swing_drive.cpp: the aim's help must hold every ray it casts (kAssistMost)")
    tasm = (vr / "tasm2vr.cpp").read_text(encoding="utf8")
    if "swing_drive_web_ray(h, p.ray_id, p.from_w, way, kWebReach)" not in tasm:
        bad.append("tasm2vr.cpp: the world's rays along a shot must reach kWebReach")
    # 0.6.9 (fix15): a held web is let go as left behind by web_swing.h web_left_behind (15 m past its catch), never by a
    # fixed length under the reach (0.6.8's 65 m let every web caught past 65 m go on the frame it caught)
    if "web_left_behind(p.rope.length, p.rope.span_at_catch)" not in tasm:
        bad.append("tasm2vr.cpp: a held web left behind must be judged by web_left_behind (its catch + 15 m)")
    if re.search(r"rope\.length > [0-9.]+f", tasm):
        bad.append("tasm2vr.cpp: a held web is still let go at a fixed length (0.6.8: 65 m, under the 100 m reach)")
    said = "%d m" % round(reach)
    texts = {
        "assets/hints.txt": "aim at a building within " + said,
        "assets/controls.txt": "up to " + said + " away",
        "src/java/io/github/moistman42069/tasm2revr/vr/Options.java": "a web sticks to what it hits within " + said,
        "src/native/vr/tasm2vr.cpp": "aim at a building within " + said,
    }
    for rel, want in texts.items():
        s = (ROOT / rel).read_text(encoding="utf8")
        if want not in s:
            bad.append("%s does not say %r" % (rel, want))
        if "within 50 m" in s or "building within 50" in s:
            bad.append("%s still says 50 m" % rel)
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    top = (news[news.find("\n0.6.8") + 1:] if not news.startswith("0.6.8") else news).split("\n\n0.6.7", 1)[0]  # (0.6.9 on top)
    if not top.startswith("0.6.8") or said not in top:
        bad.append("whats_new.txt: the 0.6.8 lines do not tell of the %s reach" % said)
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web: no clang++ at %s" % CLANG)
    bad = reach_068()
    for b in bad:
        print("test_web FAIL: " + b)
    if bad:
        sys.exit("test_web: %d source checks failed" % len(bad))
    print("test_web: the reach's source checks hold (rays, the game's anchor, hints, controls, options, what's new)")
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/web_test.cpp"),
           "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_web: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
