# Builds tests/gl_stereo_test.cpp (it includes src/native/gl/gl_layer.cpp whole) with src/native/gl/skin_ik.cpp for the PC
# (LLVM for Windows' clang++) and runs it on a real OpenGL ES 3 driver: ANGLE's libEGL.dll and libGLESv2.dll, which VS
# Code (or any Electron app) has, on its software Vulkan device. Each case draws the same frames of a small fake game
# through the layer and with plain GL calls, once for each eye, and compares the pictures dot by dot.
# Usage: python -I tools/test_gl_stereo.py [--list] [--out FOLDER (pictures of what differs)] [--gl d3d11] [case ...]
# Without arguments every case runs, in four parts at the same time.
# ANGLE_DIR: the folder of the two DLLs. GL_LAYER_SRC: another src/native to take the layer from (an older one, to see
# the cases that failed on it). Exit 0 when every case holds, or (said so) when there is no ANGLE here.
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
HEADERS = Path(os.environ.get("GLES_HEADERS", "C:/SM2Quest/toolchain/android/ndk/29.0.14206865/toolchains/llvm/prebuilt/"
                              "windows-x86_64/sysroot/usr/include"))
NATIVE = Path(os.environ.get("GL_LAYER_SRC", ROOT / "src/native"))
DLLS = ("libEGL.dll", "libGLESv2.dll")


def find_angle():
    if os.environ.get("ANGLE_DIR"):
        folders = [Path(os.environ["ANGLE_DIR"])]
    else:
        folders = []
        home = Path(os.environ.get("LOCALAPPDATA", "C:/none"))
        for base in (home / "Programs/Microsoft VS Code", Path("C:/Program Files/Microsoft VS Code")):
            if base.is_dir():
                folders += [base] + sorted(p for p in base.iterdir() if p.is_dir())
    for f in folders:
        if all((f / d).is_file() for d in DLLS) and (f / "vk_swiftshader.dll").is_file():
            return f
    return None


def import_library(dll, out):
    r = subprocess.run([str(LLVM / "llvm-readobj.exe"), "--coff-exports", str(dll)], capture_output=True, text=True)
    names = re.findall(r"^\s+Name: ((?:gl|egl)[A-Z]\w*)$", r.stdout, re.M)
    if not names:
        sys.exit("test_gl_stereo: no exports read from %s" % dll)
    d = out / (dll.stem + ".def")
    d.write_text("LIBRARY %s\nEXPORTS\n%s\n" % (dll.name, "\n".join(names)))
    lib = out / (dll.stem + ".lib")
    subprocess.run([str(LLVM / "llvm-dlltool.exe"), "-m", "i386:x86-64", "-d", str(d), "-l", str(lib)], check=True)
    return lib


def in_parts(exe, env, parts=4):
    """Every case, in parts that run at the same time (each case makes its own GL and its own layer: none needs another).
    It holds when every part ends well and every case of --list, and the early draws' and the eyes' own, has said ok."""
    listed = subprocess.run([str(exe), "--list"], env=env, capture_output=True, text=True, timeout=120).stdout.splitlines()
    names = [n for n in listed if re.fullmatch(r"[A-Za-z0-9_]+", n)]
    if len(names) < 150:
        print("test_gl_stereo: only %d cases listed: all of them in one run" % len(names), flush=True)
        return subprocess.run([str(exe)], env=env, timeout=1200).returncode
    runs = []
    for k in range(parts):
        log = open(exe.parent / ("gl_stereo_part%d.log" % k), "w+", encoding="utf-8", errors="replace")
        args = names[k::parts] + (["--early"] if k == 0 else [])
        runs.append((subprocess.Popen([str(exe), *args], env=env, stdout=log, stderr=subprocess.STDOUT), log))
    bad, said = 0, {}
    for run, log in runs:
        try:
            code = run.wait(timeout=1200)
        except subprocess.TimeoutExpired:
            run.kill()
            code = "no end after 20 minutes"
        log.seek(0)
        text = log.read()
        log.close()
        print(text, end="")
        for word, name in re.findall(r"^(ok|FAIL)\s+(\w+)", text, re.M):
            said[name] = "FAIL" if "FAIL" in (word, said.get(name)) else "ok"
        if code != 0:
            bad += 1
            print("test_gl_stereo: a part ended with %s" % code)
    want = set(names) | {"the_eyes_not_swapped"}
    if "EarlyLens" in (NATIVE / "vr/eye_frustum.h").read_text(encoding="utf-8"):
        want |= {"early_draws_before", "early_draws_game_camera", "early_draws_still"}
    missing, failed = sorted(want - set(said)), sorted(n for n in said if said[n] != "ok")
    for n in missing:
        print("FAIL  %s: never ran" % n)
    print("test_gl_stereo: %d cases in %d parts, %d FAILED, %d never ran" % (len(said), parts, len(failed), len(missing)))
    return 1 if bad or missing or failed else 0


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_gl_stereo: no clang++ at %s" % LLVM)
    angle = find_angle()
    if angle is None or not (HEADERS / "GLES3/gl32.h").is_file():
        print("test_gl_stereo: SKIPPED, nothing tested: no %s here" %
              ("ANGLE (libEGL.dll, libGLESv2.dll, vk_swiftshader.dll: VS Code has them; or set ANGLE_DIR)" if angle is None
               else "GLES headers (%s)" % HEADERS))
        sys.exit(0)
    out = ROOT / "build/tests"
    inc = out / "gles_include"
    (inc / "sys").mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(HEADERS / d, inc / d, dirs_exist_ok=True)
    # (Android's: sizes and offsets are "long", 64 bits there, 32 on Windows)
    khr = inc / "KHR/khrplatform.h"
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    # what Android has and Windows has not, as far as gl_layer.cpp asks
    (inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (inc / "sys/syscall.h").write_text("#pragma once\n")
    libs = [import_library(angle / d, out) for d in DLLS]
    exe = out / "gl_stereo_test.exe"
    cmd = [str(LLVM / "clang++.exe"), "-std=c++20", "-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-Wno-language-extension-token", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES",
           "-I", str(NATIVE), "-I", str(NATIVE / "xr"), "-isystem", str(inc), str(ROOT / "tests/gl_stereo_test.cpp"),
           str(NATIVE / "gl/skin_ik.cpp"), str(NATIVE / "vr/overlay.cpp"), *map(str, libs), "-o", str(exe)]
    # (0.6.10 collide67: the hands' touch, vr/overlay.cpp with its GL, end to end against the layer's depth copies)
    if "dots_begin" not in (NATIVE / "gl/gl_layer.h").read_text(encoding="utf-8"):  # (0.6.6's: an older layer has none)
        cmd.insert(1, "-DTVR_NO_DOTS")
    if "EarlyLens" not in (NATIVE / "vr/eye_frustum.h").read_text(encoding="utf-8"):  # (0.6.6's first draws: none older)
        cmd.insert(1, "-DTVR_NO_EARLY")
    if "set_head_follow" not in (NATIVE / "gl/gl_layer.h").read_text(encoding="utf-8"):  # (0.6.8's: none older)
        cmd.insert(1, "-DTVR_NO_FOLLOW")
    if "set_lens(" not in (NATIVE / "gl/gl_layer.h").read_text(encoding="utf-8"):  # (0.6.9 selfie_live: none older)
        cmd.insert(1, "-DTVR_NO_SELFIE_LIVE")
    if "kMvChipMs" in (NATIVE / "gl/gl_layer.cpp").read_text(encoding="utf-8"):  # (0.6.10: the depth's ways; 0.6.9's has none)
        cmd.insert(1, "-DTVR_MV_DEPTH")
    if (NATIVE / "gl/obj_writes.h").is_file():  # (1.0.1 item 19: draws kept by their bytes; 1.0.0's layer: by buffer)
        cmd.insert(1, "-DTVR_OBJ_BYTES")
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_gl_stereo: the build failed")
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    if len(sys.argv) == 1:
        sys.exit(in_parts(exe, env))
    try:
        r = subprocess.run([str(exe), *sys.argv[1:]], env=env, timeout=1200)
    except subprocess.TimeoutExpired:
        sys.exit("test_gl_stereo: no end after 20 minutes")
    sys.exit(r.returncode)


if __name__ == "__main__":
    main()
