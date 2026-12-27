# 1.0.1 (item 68): the picture mods.
#  1. tests/ModsTest.java: the launcher's side, the very Mods.java and Etc.java: good mods, broken ones, zips that mean harm;
#  2. tests/mods_test.cpp: the game's side: vr/mods.cpp and the reading of packs (gl/picture_mods.h), broken in 40,000 ways;
#  3. tests/mods_gl_test.cpp: gl/gl_layer.cpp whole on a real OpenGL ES 3 driver (ANGLE): what shows, off and on, and what the
#     launcher made of a PNG, dot by dot;
#  4. the sources: the options in both menus, started before the game's first picture, the guard, the files in the APK.
# Usage: python -I tools/test_mods.py     Exit 0 when every case holds (part 3 skipped, said so, with no ANGLE here).
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
OUT = ROOT / "build/tests/mods"
NONE = subprocess.DEVNULL
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what, flush=True)


def launcher():
    src = [JAVA / (n + ".java") for n in ("Mods", "Etc", "Options", "Tables", "MusicImport")] + sorted((ROOT / "tests/android_draw/android").rglob("*.java"))
    r = subprocess.run([str(JDK / "bin/javac.exe"), "-encoding", "UTF-8", "-nowarn", "-d", str(OUT / "classes")] + [str(s) for s in src + [ROOT / "tests/ModsTest.java"]], stdin=NONE)
    if r.returncode:
        return False
    return subprocess.run([str(JDK / "bin/java.exe"), "-Xmx700m", "-Djava.awt.headless=true", "-Dfile.encoding=UTF-8", "-cp", str(OUT / "classes"),
                           "io.github.moistman42069.tasm2revr.vr.ModsTest", str(OUT / "work"), str(ROOT / "assets/pictures.txt")], stdin=NONE, timeout=300).returncode == 0


STUBS = {"core/crash.h": """#pragma once
namespace tvr::crash {
inline constexpr const char* kPhaseMods = "mods";
bool last_crash_in(const char* phase);
}
"""}


def reading():
    for name, text in STUBS.items():
        p = OUT / "stub" / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf8")
    exe = OUT / "mods_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-g", "-fsanitize=address", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_MODS_TEST_FILES", "-D_DISABLE_STL_ANNOTATION",
           "-I", str(OUT / "stub"),
           "-I", str(ROOT / "src/native"), str(ROOT / "tests/mods_test.cpp"), str(ROOT / "src/native/vr/mods.cpp"), "-o", str(exe)]
    if subprocess.run(cmd, stdin=NONE).returncode != 0:
        cmd.remove("-fsanitize=address")
        print("      (no address sanitizer here: built without it)")
        if subprocess.run(cmd, stdin=NONE).returncode != 0:
            return False
    env = dict(os.environ)
    for d in sorted(Path("C:/Program Files/LLVM/lib/clang").glob("*/lib/windows")):  # (the sanitizer's own library)
        env["PATH"] = str(d) + os.pathsep + env.get("PATH", "")
    (OUT / "native").mkdir()
    return subprocess.run([str(exe), str(OUT / "work/gl/pack.pak"), str(ROOT / "assets/pictures.txt"), str(OUT / "native")], stdin=NONE, env=env, timeout=300).returncode == 0


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("the GL part SKIPPED, nothing tested there: no ANGLE or GLES headers here")
        return True
    out = OUT / "gl"
    inc = out / "gles_include"
    (inc / "sys").mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    (inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (inc / "sys/syscall.h").write_text("#pragma once\n")
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "mods_gl_test.exe"
    native = ROOT / "src/native"
    cmd = [str(gs.LLVM / "clang++.exe"), "-std=c++20", "-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-Wno-unused-value", "-Wno-language-extension-token", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-DTVR_MV_DEPTH", "-I", str(native), "-I", str(native / "xr"), "-isystem", str(inc),
           str(ROOT / "tests/mods_gl_test.cpp"), str(native / "gl/skin_ik.cpp"), str(native / "vr/overlay.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd, stdin=NONE).returncode != 0:
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    r = subprocess.run([str(exe), str(OUT / "work/gl/pack.pak"), str(OUT / "work/gl/want.bin")], env=env, stdin=NONE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    text = r.stdout.decode("utf-8", "replace")
    for line in text.splitlines():
        if line.startswith(("ok  ", "FAIL")) or r.returncode not in (0, 1):
            print(line)
    return r.returncode == 0 and text.count("ok  ") > 30


def sources():
    read = lambda p: (ROOT / p).read_text(encoding="utf8")  # noqa: E731
    vr, cpp, crash, build = read("src/native/vr/tasm2vr.cpp"), read("src/native/vr/settings.cpp"), read("src/native/core/crash.h"), read("tools/build.py")
    java, igo, act = (JAVA / "Options.java").read_text(encoding="utf8"), (JAVA / "InGameOptions.java").read_text(encoding="utf8"), (JAVA / "LauncherActivity.java").read_text(encoding="utf8")
    at = vr.index("mods_start();")
    ok(vr.index("glx::set_lean_gl(g_settings.lean_gl);") < at < vr.index("g_headset->start(xs, why)"), "the packs are read before the game's first picture")
    ok(re.search(r"void reload_settings\(\) \{\s*const Settings keep = g_settings;\s*settings_load\(\);\s*mods_options\(\);", vr) is not None, "on and off reach the game as they are changed")
    ok('key.compare(0, 4, "mod.") == 0 && v == "0"' in cpp and 'b("picture_names", s.picture_names);' in cpp and 'new Option(MODS, "picture_names"' in java, "the options, the same keys on both sides")
    ok("Mods.list(Mods.folder(context().getFilesDir()))" in igo and "Mods.option(m)" in igo and "showMods();" in act, "a row for each mod in both menus")
    ok("{kPhaseMods," in crash, "a crash while a mod's picture is put up turns them off for the next run, and the notice says so")
    ok('"src/native/vr/mods.cpp"' in build and '"pictures.txt"' in build, "mods.cpp and pictures.txt are built in")
    gl_cpp = read("src/native/gl/gl_layer.cpp")
    for fn, first in (("h_glTexImage2D", "mods_image("), ("h_glCompressedTexImage2D", "mods_image("), ("h_glTexSubImage2D", "mods_part("), ("h_glCompressedTexSubImage2D", "mods_part("), ("h_glGenerateMipmap", "mods_mips(")):
        body = gl_cpp[re.search(r"void %s\([^;{]*\) \{" % fn, gl_cpp).start():]
        body = body[:body.index("\n}\n")]
        real = "\n    %s(" % fn[2:]
        ok(first in body and body.index(first) < body.index(real), fn + " asks the mods before the driver")


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    for d in ("classes", "work"):
        (OUT / d).mkdir(parents=True)
    ok(launcher(), "ModsTest: the launcher's side")
    ok(reading(), "mods_test: the game's side")
    ok(gl(), "mods_gl_test: on the driver")
    sources()
    print("PASS" if not bad else "%d FAILED" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
