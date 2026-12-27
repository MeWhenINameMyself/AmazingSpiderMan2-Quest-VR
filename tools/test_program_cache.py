# 1.0.1 (perf76, option program_cache "Keep the game's shaders"; GitHub's known issue "shader stutters", loads of 4-4.8 s):
#  1. the option's wiring: the same key in the launcher and the headset, On by default, live, handed to the GL layer;
#  2. tests/program_cache_test.cpp (tests/gl_stereo_test.cpp and gl/gl_layer.cpp whole) on a real OpenGL ES 3 driver (ANGLE,
#     as tools/test_gl_stereo.py finds it): the same frames with no cache, an empty one, a full one; and damaged files,
#     refused binaries, a driver update, a crash in the driver.
# Usage: python -I tools/test_program_cache.py     Exit 0 when every case holds (part 2 skipped, said so, with no ANGLE here).
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEY = "program_cache"


def wired():
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    m = re.search(r'static final Option (\w+) = new Option\(PERFORMANCE, "%s",(.*?)\);' % KEY, java, re.S)
    if not m or not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO$', m.group(2).strip()):
        bad.append("Options.java has no On/Off option %s on the Performance page, On by default" % KEY)
    else:
        every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
        if not every or m.group(1) not in re.split(r"[\s,]+", every.group(1)):
            bad.append("Options.java: not in ALL (the launcher and the headset would not show it)")
        if "o != " + m.group(1) not in java:
            bad.append("Options.java: told as from the next start; it changes at once")
    native = ROOT / "src/native"
    read = {n: (native / n).read_text(encoding="utf8") for n in
            ("vr/settings.h", "vr/settings.cpp", "vr/tasm2vr.cpp", "gl/gl_layer.cpp", "core/crash.h")}
    for name, want in (("vr/settings.h", "bool program_cache = true;"),
                       ("vr/settings.cpp", 'b("program_cache", s.program_cache);'),
                       ("vr/tasm2vr.cpp", "glx::set_program_cache(g_settings.program_cache, "),
                       ("gl/gl_layer.cpp", "H(glBindAttribLocation)"), ("gl/gl_layer.cpp", "pc_twin_load(key)"),
                       ("core/crash.h", "kPhaseProgramCache")):
        if want not in read[name]:
            bad.append("%s has no: %s" % (name, want))
    if "Keep the game's shaders" not in (ROOT / "assets/controls.txt").read_text(encoding="utf8"):
        bad.append("assets/controls.txt does not tell of it")
    for b in bad:
        print("test_program_cache: " + b)
    return not bad


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_program_cache: the GL part SKIPPED, nothing tested there: no ANGLE or GLES headers here")
        return True
    out = ROOT / "build/tests/program_cache"
    inc = out / "gles_include"
    (inc / "sys").mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    (inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (inc / "sys/syscall.h").write_text("#pragma once\n")
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "program_cache_test.exe"
    native = ROOT / "src/native"
    cmd = [str(gs.LLVM / "clang++.exe"), "-std=c++20", "-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-Wno-language-extension-token", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES",
           "-DTVR_MV_DEPTH", "-I", str(native), "-I", str(native / "xr"), "-isystem", str(inc),
           str(ROOT / "tests/program_cache_test.cpp"), str(native / "gl/skin_ik.cpp"), str(native / "vr/overlay.cpp"),
           *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_program_cache: the GL test's build failed")
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    try:
        return subprocess.run([str(exe), str(out)], env=env, timeout=600).returncode == 0
    except subprocess.TimeoutExpired:
        print("test_program_cache: no end after 10 minutes")
        return False


if __name__ == "__main__":
    a, b = wired(), gl()
    print("test_program_cache: %s" % ("every case holds" if a and b else "FAILED"))
    sys.exit(0 if a and b else 1)
