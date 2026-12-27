# 1.0.1 (item 87): the webs the game itself draws, in his colour (gl/web_paint.h).
#  1. its wiring: the option, the colour handed over, the layer's draws; its pictures are the game's by name;
#  2. tests/web_gl_test.cpp: which draws are webs, the game's own shader with the paint on a real driver, and through the layer
#     with both ways of drawing the two eyes; the texts through the reference compiler.
# Usage: python -I tools/test_web_paint.py     Exit 0 when every case holds.
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAMES = {"a6913": "kStrands", "a6907": "kWhole", "a6918": "kWhole", "a6490": "kWhole", "a6580": "kWhole", "a6586": "kWhole", "a6910": "kUpper", "a6915": "kShot",
         "a6912": "kBubble", "a6902": "kInk", "a6259": "kTile", "a6262": "kRainbow", "a6080": "kStrip", "a6914": "kRed", "a6404": "kRed", "a6527": "kIron", "a6909": "kPuff"}


def text(name):
    return (ROOT / name).read_text(encoding="utf-8").replace("\r\n", "\n")


def tool(name):
    spec = importlib.util.spec_from_file_location(name + "_tool", ROOT / "tools" / (name + ".py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def wired():
    vr, gl, paint, java = text("src/native/vr/tasm2vr.cpp"), text("src/native/gl/gl_layer.cpp"), text("src/native/gl/web_paint.h"), text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    names = {}
    for f in (ROOT / "assets").rglob("*.txt"):
        for m in re.finditer(r"^(a\d{4}) \d+ \d+ ([0-9a-f]{16})", f.read_text(encoding="utf-8", errors="replace"), re.M):
            names[m.group(1)] = m.group(2)
    keys = dict(re.findall(r"\{0x([0-9a-f]{16})ull, (k\w+)\}", paint))
    before = gl[gl.index("std::uint16_t before_draw(GLsizei count) {"):][:1200]
    cases = [
        (len(keys) == len(NAMES) and all(keys.get(names.get(n, "")) == k for n, k in NAMES.items()), "the pictures are the game's own %d, each by its name" % len(NAMES)),
        ("bool web_paint = true;" in text("src/native/vr/settings.h") and 'b("web_paint", s.web_paint);' in text("src/native/vr/settings.cpp"), "on by default, read live"),
        (re.search(r'WEB_PAINT = new Option\(SWINGING, "web_paint",.*?Store\.VR, "1"', java, re.S) is not None and "WEB_TINT, WEB_PAINT," in java, "in the menus, on"),
        ("paint.on = g_settings.web_paint && (other || g_settings.web_tint > 0);" in vr, "Spider-Man himself with his suit's webs: the game's own"),
        ("paint.rgb = silk.rgb, paint.sheen = silk.sheen;" in vr and "glx::set_web_paint(paint);" in vr, "the colour is the one of his own strands"),
        ("if (p->web_loc >= 0) web_read(*p, count);" in before and gl.count("= before_draw(count);") == 2, "asked before every live draw, with its corners"),
        ("web_picture(w, h, bytes, data);" in gl and "g_webs.forget(names[i])" in gl, "pictures are known as they come and forgotten as they go"),
        ("webs::web_fragment(night::night_fragment(sun_filter(inject_fragment(src))))" in gl, "the paint is put into the game's shader"),
    ]
    for ok, what in cases:
        print("%s  %s" % ("ok  " if ok else "FAIL", what))
    return all(c[0] for c in cases)


def gl():
    gs, city = tool("test_gl_stereo"), tool("test_city_time")
    angle = gs.find_angle()
    effects = ROOT / "re/data/x/effects"
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file() or not (effects / "textured_fp.glsl").is_file():
        print("the GL part SKIPPED, nothing tested there: no ANGLE, GLES headers or game's shaders here")
        return True
    out = ROOT / "build/tests/web_gl"
    inc, texts = out / "gles_include", out / "texts"
    (inc / "sys").mkdir(parents=True, exist_ok=True)
    texts.mkdir(exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    (inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (inc / "sys/syscall.h").write_text("#pragma once\n")
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    good = city.one(gs, "web_gl_test", [["rules", str(effects)], ["text", str(effects), str(texts)], ["frames", str(effects)]], out, inc, ROOT / "src/native", libs, env)
    sc = tool("shader_check")
    bad = 0
    files = sorted(texts.glob("web_*")) if sc.GLSLANG.is_file() else []
    for f in files:
        full = f.with_name("es1_" + f.name)
        full.write_text("#version 100\n" + f.read_text(encoding="utf8"), encoding="utf8", newline="\n")
        r = subprocess.run([str(sc.GLSLANG), str(full)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
        if r.returncode != 0:
            bad += 1
            print("FAIL  %s: %s" % (f.name, r.stdout[:500]))
    print("%s  the reference compiler takes the %d texts" % ("ok  " if bad == 0 else "FAIL", len(files)))
    return good and bad == 0


if __name__ == "__main__":
    a, b = wired(), gl()
    print("test_web_paint: %s" % ("PASS" if a and b else "FAILED"))
    sys.exit(0 if a and b else 1)
