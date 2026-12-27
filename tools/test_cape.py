# 1.0.1 (item 104): Batman's cape as cloth: tests/cape_test.cpp (gl/cape.h), on a cape made there and on every model of assets/roster given
# below that has one, if it is there.   Usage: python -I tools/test_cape.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wired():
    """What no test of the cloth alone can see: who asks for it, and that the places it needs elsewhere are there."""
    def text(p):
        return (ROOT / p).read_text(encoding="utf-8", errors="replace")
    java, sets, play, tasm = text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), text("src/native/vr/settings.cpp"), text("src/native/vr/glide_play.inl"), text("src/native/vr/tasm2vr.cpp")
    layer, warp, warp_h = text("src/native/gl/gl_layer.cpp"), text("src/native/vr/space_warp.cpp"), text("src/native/vr/space_warp.h")
    limbs = re.search(r"kWarpLimbs = (\d+);", warp_h).group(1)
    checks = {
        "Cape cloth is in the launcher (On), in its list and in the headset's settings": 'b("cape_cloth", s.cape_cloth);' in sets and "CAPE_CLOTH," in java
            and re.search(r'CAPE_CLOTH = new Option\(SWINGING, "cape_cloth",.*?Store\.VR, "1"', java, re.S) is not None and "bool cape_cloth = true;" in text("src/native/vr/settings.h"),
        "Off means off: the cloth is on only with the option": "l.on = g_grapple && g_settings.cape_cloth;" in play,
        "it is told each frame, and made before the frame's draws": "cape_play(in, now);" in tasm and "cape_frame();" in layer and "cape_new_context();" in layer,
        "metres off it takes fewer rounds, and a draw that cannot see it has none of it": "g_cape.now.far = g_ro.far_now;" in text("src/native/gl/cape_draw.inl") and "if (caped && (sun || !cape_hidden(p)))" in text("src/native/gl/roster_draw.inl"),
        "the shader of SpaceWarp takes as many limbs as are sent (%s)" % limbs: [m for m in re.findall(r"uniform vec4 u_d?[ab]\[(\d+)\];", warp)] == [limbs] * 4 and "glx::cape_limbs(" in tasm,
    }
    for name, ok in checks.items():
        if not ok:
            print("FAIL  " + name)
    print("test_cape: %d places it is wired at, %d missing" % (len(checks), sum(not ok for ok in checks.values())))
    return all(checks.values())


if __name__ == "__main__":
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "cape_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O2", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests"),
           str(ROOT / "tests/cape_test.cpp"), "-o", str(exe)]
    models = [str(m) for m in [ROOT / "assets/roster/c44.bin"] if m.is_file()]
    ok = wired()
    ok = subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode == 0 and subprocess.run([str(exe)] + models, stdin=subprocess.DEVNULL).returncode == 0 and ok
    print("test_cape: %s%s" % ("PASS" if ok else "FAILED", "" if models else " (his model c44 is not in this tree: the made one alone)"))
    sys.exit(0 if ok else 1)
