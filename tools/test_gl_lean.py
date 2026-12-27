# 1.0.1 (perf87, item 59, option lean_gl "Fewer graphics calls"):
#  1. the option's wiring: the same key in the launcher and the headset, On by default, live, its 10 s log line;
#  2. tests/gl_lean_test.cpp (tests/gl_stereo_test.cpp and gl/gl_layer.cpp whole) on a real OpenGL ES 3 driver (ANGLE, SwiftShader):
#     the same pictures with it off, on and switched as it runs, a quarter or more of the driver's calls gone, uniforms read back right.
# Usage: python -I tools/test_gl_lean.py     Exit 0 when every case holds (part 2 skipped, said so, with no ANGLE here).
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def wired():
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf-8")
    if not re.search(r'LEAN_GL = new Option\(PERFORMANCE, "lean_gl", .*?Store\.VR, "1", ON_OFF, ONE_ZERO\);', java, re.S):
        bad.append("Options.java: no lean_gl on the Performance page, On by default")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or "LEAN_GL" not in re.split(r"[\s,]+", every.group(1)):
        bad.append("Options.java: LEAN_GL is not in ALL")
    if "o != LEAN_GL" not in java:
        bad.append("Options.java: shown as a next-start option (it is live)")
    for name, want in (("vr/tasm2vr.cpp", "mask_fov_frame(fi, three_d, now);  // 1.0.1 (item 59, perf87)"),  # (the "foveation" run's caller)
                       ("vr/settings.h", "bool lean_gl = true;"), ("vr/settings.cpp", 'b("lean_gl", s.lean_gl);'),
                       ("vr/tasm2vr.cpp", "if (g_settings.lean_gl != keep.lean_gl) {"),
                       ("vr/tasm2vr.cpp", '"1.0.1 fewer graphics calls (option lean_gl %s) over 10 s')):
        if want not in (ROOT / "src/native" / name).read_text(encoding="utf-8"):
            bad.append("%s: no %s" % (name, want))
    for b in bad:
        print("test_gl_lean: " + b)
    return not bad


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_gl_lean: the GL part SKIPPED, nothing tested there: no ANGLE or GLES headers here")
        return True
    out = ROOT / "build/tests/gl_lean"
    inc = out / "gles_include"
    (inc / "sys").mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    (inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (inc / "sys/syscall.h").write_text("#pragma once\n")
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "gl_lean_test.exe"
    native = ROOT / "src/native"
    cmd = [str(gs.LLVM / "clang++.exe"), "-std=c++20", "-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-Wno-unused-value", "-Wno-language-extension-token", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-DTVR_MV_DEPTH", "-I", str(native), "-I", str(native / "xr"), "-isystem", str(inc),
           str(ROOT / "tests/gl_lean_test.cpp"), str(native / "gl/skin_ik.cpp"), str(native / "vr/overlay.cpp"), *map(str, libs),
           "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        print("test_gl_lean: the GL test's build failed")
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    runs = {}
    for how in ("off", "on", "switched", "uniforms", "foveation"):  # (each its own process, at the same time)
        log = open(out / ("lean_%s.log" % how), "w+", encoding="utf-8", errors="replace")
        runs[how] = (subprocess.Popen([str(exe), how], env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT), log)
    good, calls = True, {}
    for how, (run, log) in runs.items():
        try:
            code = run.wait(timeout=600)
        except subprocess.TimeoutExpired:
            run.kill()
            code = "no end after 10 minutes"
        log.seek(0)
        text = log.read()
        log.close()
        for line in text.splitlines():
            if line.startswith(("FAIL", "lean ")) or (line.startswith("ok  ") and not re.match(r"ok    [a-z0-9]+_\w+( \(|$)", line)):
                print("%-9s %s" % (how, line))
        m = re.search(r"^lean calls \w+ ([\d ]+)$", text, re.M)
        if m:
            calls[how] = [int(x) for x in m.group(1).split()]
        if code != 0:
            print("FAIL  %s ended with %s" % (how, code))
            good = False
    if "off" not in calls or "on" not in calls:
        print("FAIL  no calls counted")
        return False
    for k, name in enumerate(("program switches", "uniform calls", "texture calls", "array calls", "other state")):
        a, b = calls["off"][k], calls["on"][k]
        print("      %-16s off %7d, on %7d (%.0f%%)" % (name, a, b, 100.0 * b / max(1, a)))
    a, b = sum(calls["off"]), sum(calls["on"])
    if a < 5000 or b > 0.75 * a:
        print("FAIL  the driver's calls %d -> %d: not a quarter gone" % (a, b))
        good = False
    else:
        print("ok    the driver's calls %d -> %d (%.0f%%)" % (a, b, 100.0 * b / a))
    return good


if __name__ == "__main__":
    a, b = wired(), gl()
    print("test_gl_lean: %s" % ("every case holds" if a and b else "FAILED"))
    sys.exit(0 if a and b else 1)
