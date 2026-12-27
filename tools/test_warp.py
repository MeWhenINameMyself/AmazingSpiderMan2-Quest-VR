# Builds tests/space_warp_test.cpp with src/native/vr/space_warp_math.cpp for the PC (LLVM for Windows' clang++) and runs it.
# Usage: python -I tools/test_warp.py     Exit 0 when every case holds.
# 0.6.5: first checks that the shader (space_warp.cpp kFs) still has the steps space_warp_math.cpp warp_sample/warp_pixel
# mirror (the PC cases test those): the reach, the weight, the blend, the corners, the limbs found in this frame's base
# space, the bound.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def shader_mirrors():
    vr = ROOT / "src/native/vr"
    head = (vr / "space_warp.h").read_text(encoding="utf-8")
    gl = (vr / "space_warp.cpp").read_text(encoding="utf-8")
    cpp = (vr / "space_warp_math.cpp").read_text(encoding="utf-8")
    bad = []
    reach_h = re.search(r"constexpr float kWarpReach = ([0-9.]+)f;", head)
    reach_s = re.search(r"const float kReach = ([0-9.]+);", gl)
    if not reach_h or not reach_s or float(reach_h.group(1)) != float(reach_s.group(1)):
        bad.append("the reach: space_warp.h kWarpReach and the shader's kReach differ")
    for text, where, what in (
            ("body = 1.0 - smoothstep(1.0, kReach, sqrt(best));", gl, "the shader's weight"),
            ("s.body = 1.0f - smoothstep01(1.0f, kWarpReach, std::sqrt(best));", cpp, "warp_sample's weight"),
            ("before = before * (1.0 - body) + limb * body;", gl, "the shader's blend"),
            ("before[k] = before[k] * (1.0f - s.body) + limb[k] * s.body;", cpp, "warp_sample's blend"),
            ("(k & 1) != 0 ? 0.5 : -0.5, (k & 2) != 0 ? 0.5 : -0.5", gl, "the shader's corners"),
            ("(k & 1) != 0 ? 0.5f : -0.5f), frag_y + ((k & 2) != 0 ? 0.5f : -0.5f)", cpp, "warp_pixel's corners"),
            ("if (b > body || (b > 0.0 && b == body && e.w < c.w))", gl, "the shader's choice of corner"),
            ("if (e.body > c.body || (e.body > 0.0f && e.body == c.body && e.depth < c.depth)) c = e;", cpp,
             "warp_pixel's choice of corner"),
            ("glUniformMatrix4fv(m_u_base, 1, GL_FALSE, m.to_base[eye].m);", gl, "u_base: this frame's base space"),
            ("mul4(m.to_base[eye], now, h);", cpp, "warp_sample: this frame's base space"),
            ("if (dot(o3, o3) < u_bound.w * u_bound.w) {", gl, "the shader's bound"),
            ("glUniform4fv(m_u_bound, 1, m.bound);", gl, "u_bound given"),
            # 1.0.1 (item 107, warp_edges)
            ("} else if (u_edges > 0.0 && body <= 0.0 && e.w < c.w && 1.0 - e.w > edge) {", gl, "the shader's edge rule"),
            ("else if (edges > 0.0f && c.body <= 0.0f && e.depth < c.depth && 1.0f - e.depth > edge) c = e;", cpp, "warp_pixel's edge rule"),
            ("glUniform1f(m_u_edges, m_edges ? kWarpEdgeNearer : 0.0f);", gl, "u_edges given"),
            ("g_warp.set_edges(g_settings.warp_edges);", (vr / "tasm2vr.cpp").read_text(encoding="utf-8"), "the option handed over each frame"),
            ('b("warp_edges", s.warp_edges);', (vr / "settings.cpp").read_text(encoding="utf-8"), "the option read"),
            ("bool warp_edges = true;", (vr / "settings.h").read_text(encoding="utf-8"), "the option's default"),
            ("&& o != WARP_EDGES", (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf-8"), "the option changes at once"),
            # 1.0.1 (item 107): a jump of the room is looked for in every picture's motion and says nothing then; said in the log
            ("if (const int why = m_jump.look(m, now); why >= 0) {\n        m_cuts_why.by[why]++;\n"
             "        m = warp_motion(WarpView{}, now, WarpBody{}, WarpBody{});\n    }\n    m_then = now;", gl, "a jump is a cut"),
            ("out.skip = m.cut;", gl, "a cut's skip mark"),
            ("const SpaceWarp::CutsWhy cw = g_warp.cuts_why();", (vr / "tasm2vr.cpp").read_text(encoding="utf-8"), "the log: why")):
        if text not in where:
            bad.append("%s: not found: %s" % (what, text))
    for b in bad:
        print("test_warp: the shader and its C++ mirror: " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_warp: no clang++ at %s" % CLANG)
    if not shader_mirrors():
        sys.exit("test_warp: space_warp.cpp's shader and space_warp_math.cpp's mirror of it differ")
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "space_warp_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/space_warp_test.cpp"), str(ROOT / "src/native/vr/space_warp_math.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_warp: the build failed")
    sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
