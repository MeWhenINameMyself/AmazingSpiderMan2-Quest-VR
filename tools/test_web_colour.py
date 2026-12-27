# 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: the first webs of a run drawn WHITE for a frame or two, then in the suit's
# own colour): the suit's web colour is told only as the game loads its first silk*.bdae. vr/web_colour.h holds the last run's
# colour until then. Two parts: tests/web_colour_test.cpp (the hold, a real file in a scratch folder) and the wiring in
# tasm2vr.cpp / game/guest.cpp (which no PC test builds).
# Usage: python -I tools/test_web_colour.py     Exit 0 when every case holds.
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS"]


def pure():
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_colour_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-I", str(ROOT / "src/native"), str(ROOT / "tests/web_colour_test.cpp"),
           "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        print("test_web_colour: tests/web_colour_test.cpp did not build")
        return False
    with tempfile.TemporaryDirectory() as d:
        return subprocess.run([str(exe), d], stdin=subprocess.DEVNULL, timeout=120).returncode == 0


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ('#include "vr/web_colour.h"', "WebColourHold g_web_colour;", "ov.silk_rgb = guest::silk_rgb();",
                 "vr: 0.6.11 the suit's web colour: the last run's (#%06x) until the game tells this run's at its first web",
                 "worn.ok = guest::worn_suit_web(&worn.id, &worn.rgb);",
                 "ov.silk_rgb = g_web_colour.step(guest::silk_known(), ov.silk_rgb, g_settings.data_folder, &ev, &worn);"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    i, j = cpp.find("ov.silk_rgb = g_web_colour.step("), cpp.find("web_strands(ov.web, webs_drawn, now, cable_out ? &cable_world : nullptr);")
    if i < 0 or j < 0 or i > j:
        bad.append("tasm2vr.cpp: the held colour not set before the webs are made")
    guest = (ROOT / "src/native/game/guest.cpp").read_text(encoding="utf8")
    for want in ("bool silk_known() { return silk_seen.load(); }", "silk_seen.store(true);",
                 "bool worn_suit_web(std::uint32_t* id, unsigned* rgb) {", "for (const auto& m : kSuitWebs)",
                 "__system_property_get(\"debug.asm2.suitwebs\", v)"):
        if want not in guest:
            bad.append("game/guest.cpp: not there: " + want)
    if "bool worn_suit_web(std::uint32_t* id, unsigned* rgb);" not in (ROOT / "src/native/game/guest.h").read_text(encoding="utf8"):
        bad.append("game/guest.h: no worn_suit_web")
    if "bool silk_known();" not in (ROOT / "src/native/game/guest.h").read_text(encoding="utf8"):
        bad.append("game/guest.h: no silk_known")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_web_colour: no clang++ at %s" % LLVM)
    ok = wiring()
    ok = pure() and ok
    print("test_web_colour: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
