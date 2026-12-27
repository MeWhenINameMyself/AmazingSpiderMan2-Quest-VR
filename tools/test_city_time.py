# 1.0.1 (item 72): VR menu > City > Time of day.
#  1. its wiring: the three options in the launcher and the headset with the same choices, off by default, driven before each frame;
#  2. tests/city_time_test.cpp: the hours' lights and the city's clock (vr/city_clock.h, gl/day_look.h);
#  3. tests/day_gl_test.cpp: the light in the game's materials, gl/gl_layer.cpp whole on a real OpenGL ES 3 driver (ANGLE).
#  4. tests/night_gl_test.cpp: lit rooms and no sun by night (gl/night_city.h) in the game's own city shader (needs re/data).
# Usage: python -I tools/test_city_time.py     Exit 0 when every case holds (part 3 skipped, said so, with no ANGLE here).
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wired():
    bad = []
    def text(name):
        return (ROOT / name).read_text(encoding="utf-8")
    java = text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    clock, day = text("src/native/vr/city_clock.h"), text("src/native/gl/day_look.h")
    m = re.search(r'CITY_TIME = new Option\(CITY, "city_time",.*?Store\.VR, "0",\s*new String\[\] \{(.*?)\},', java, re.S)
    if not m or len(re.findall(r'"[^"]+"', m.group(1))) != 7 or not m.group(1).startswith('"The game\'s own"'):
        bad.append("Options.java: Time of day has not its seven choices, the game's own first")
    if not re.search(r"enum DayChoice \{ kDayOwn, kDayMorning, kDayNoon, kDaySunset, kDayNight, kDayHour, kDayRuns, kDayChoices \};", clock):
        bad.append("city_clock.h: the choices are not the launcher's, in its order")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S).group(1)
    for name in ("CITY_TIME", "CITY_HOUR", "CITY_DAY", "NIGHT_WINDOWS", "NIGHT_NO_SUN"):
        if name not in re.split(r"[\s,]+", every):
            bad.append("Options.java: %s is not in ALL" % name)
    for name, want in (("src/native/vr/settings.h", "int city_time = 0;"), ("src/native/vr/settings.cpp", 'i("city_time", s.city_time, 0, 6);'),
                       ("src/native/vr/settings.cpp", 'i("city_hour", s.city_hour, 0, 23);'), ("src/native/vr/settings.cpp", 'i("city_day", s.city_day, 0, 6);'),
                       ("src/native/vr/settings.cpp", 'b("night_windows", s.night_windows);'), ("src/native/vr/settings.cpp", 'b("night_no_sun", s.night_no_sun);'),
                       ("src/native/vr/settings.h", "bool night_windows = true;"), ("src/native/vr/settings.h", "bool night_no_sun = true;"),
                       ("src/native/vr/tasm2vr.cpp", "glx::set_night(rooms, no_sun,"), ("src/native/gl/gl_layer.cpp", "night_picture(w, h, bytes, data);"),
                       ("src/native/vr/tasm2vr.cpp", 'menu::say("daytime", t);'), ("src/native/vr/tasm2vr.cpp", '"vr: 1.0.1 time of day: %s (choice %d)"'),
                       ("src/java/io/github/moistman42069/tasm2revr/vr/Pages.java", 'new Line(Options.CITY, "daytime",'),
                       ("src/native/gl/gl_layer.cpp", "p->day.clear();")):
        if want not in text(name):
            bad.append("%s: no %s" % (name, want))
    vr = text("src/native/vr/tasm2vr.cpp")
    if not re.search(r"city_time_frame\(three_d, dt\);[^\n]*\n\s*glx::begin_frame\(", vr):
        bad.append("tasm2vr.cpp: the hour is not given right before the frame begins")
    # every one of the game's ways to set a tone goes through day_in before the driver or the records see it
    gl = text("src/native/gl/gl_layer.cpp")
    for fn in ("3f", "4f", "3fv", "4fv"):
        body = re.search(r"^void h_glUniform%s\(.*$" % fn, gl, re.M).group(0)
        if "day_in(" not in body or body.index("day_in(") > body.index("lean_uniform("):
            bad.append("gl_layer.cpp: h_glUniform%s does not map the hour first" % fn)
    if "kOwn = {{{0.980f, 0.897f, 0.865f}" not in day:  # (the game's data: GlobalMaterialParams.xml)
        bad.append("day_look.h: the game's own tones changed")
    for b in bad:
        print("FAIL  " + b)
    print("%s  the options and the wiring" % ("ok  " if not bad else "FAIL"))
    return not bad


def sums():
    out = ROOT / "build/tests/city_time"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "city_time_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"),
           str(ROOT / "tests/city_time_test.cpp"), "-o", str(exe)]
    return subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode == 0 and subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("the GL part SKIPPED, nothing tested there: no ANGLE or GLES headers here")
        return True
    out = ROOT / "build/tests/day_gl"
    inc = out / "gles_include"
    (inc / "sys").mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    (inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (inc / "sys/syscall.h").write_text("#pragma once\n")
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    native = ROOT / "src/native"
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    good = True
    effects = ROOT / "re/data/x/effects"
    texts = out / "texts"
    texts.mkdir(exist_ok=True)
    tests = [("day_gl_test", [["values"], ["frames"]])]
    if (effects / "lightmap_fp.glsl").is_file():
        tests.append(("night_gl_test", [["text", str(effects), str(texts)], ["frames", str(effects)]]))
    else:
        print("the night's part SKIPPED, nothing tested there: the game's shaders are not here")
    for name, runs in tests:
        good = one(gs, name, runs, out, inc, native, libs, env) and good
    return good and glslang(texts)


# the texts as the layer hands them over, and their twins for both eyes at once, through the reference compiler
def glslang(texts):
    files = sorted(texts.glob("night_*"))
    spec = importlib.util.spec_from_file_location("shader_check_tool", ROOT / "tools/shader_check.py")
    sc = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sc)
    if not files or not sc.GLSLANG.is_file():
        return True
    bad = 0
    for f in files:
        text = f.read_text(encoding="utf8")
        if not text.lstrip().startswith("#version"):
            f = f.with_name("es1_" + f.name)
            f.write_text("#version 100\n" + text, encoding="utf8", newline="\n")
        r = subprocess.run([str(sc.GLSLANG), str(f)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
        if r.returncode != 0:
            bad += 1
            print("FAIL  %s: %s" % (f.name, r.stdout[:600]))
    print("%s  the reference compiler takes the %d texts of the city by night" % ("ok  " if bad == 0 else "FAIL", len(files)))
    return bad == 0


def one(gs, name, runs, out, inc, native, libs, env):
    exe = out / (name + ".exe")
    cmd = [str(gs.LLVM / "clang++.exe"), "-std=c++20", "-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-Wno-unused-value", "-Wno-language-extension-token", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-DTVR_MV_DEPTH", "-I", str(native), "-I", str(native / "xr"), "-isystem", str(inc),
           str(ROOT / "tests" / (name + ".cpp")), str(native / "gl/skin_ik.cpp"), str(native / "vr/overlay.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        print("FAIL  %s: the build" % name)
        return False
    good = True
    for how in runs:
        r = subprocess.run([str(exe), *how], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
        for line in r.stdout.decode("utf-8", "replace").splitlines():
            if line.startswith(("ok  ", "FAIL")):
                print(line)
        if r.returncode != 0:
            print("FAIL  %s %s ended with %s" % (name, how[0], r.returncode))
            good = False
    return good


if __name__ == "__main__":
    a, b, c = wired(), sums(), gl()
    print("test_city_time: %s" % ("PASS" if a and b and c else "FAILED"))
    sys.exit(0 if a and b and c else 1)
