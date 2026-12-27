# 1.0.1 (item 99): builds and runs tests/fight_signs_gl_test.cpp: the fight's signs by the real overlay.cpp's shader on a real GLES 3
# driver (ANGLE), both eyes, near and far, day and night. Usage: python -I tools/test_fight_signs_gl.py [--out FOLDER] [NAME]
# (--out: the pictures as PNG go there, to be looked at.)
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-unused-parameter", "-D_CRT_SECURE_NO_WARNINGS"]


def png(ppm):
    raw = ppm.read_bytes()
    m = re.match(rb"P6 (\d+) (\d+) 255\n", raw)
    w, h = int(m[1]), int(m[2])
    d = raw[m.end():]
    rows = b"".join(b"\0" + d[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda k, b: struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b))
    ppm.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))
    ppm.unlink()


def main():
    args = sys.argv[1:]
    pics = None
    if "--out" in args:
        i = args.index("--out")
        pics = Path(args[i + 1])
        pics.mkdir(parents=True, exist_ok=True)
        del args[i:i + 2]
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_fight_signs_gl: SKIPPED, nothing tested: no ANGLE or no GLES headers")
        return 0
    out = ROOT / "build/tests/fight_signs_gl"
    inc = out / "gles_include"
    inc.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "fight_signs_gl.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-Wno-language-extension-token", "-DNOMINMAX", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests"), "-isystem", str(inc), str(ROOT / "tests/fight_signs_gl_test.cpp"),
           str(ROOT / "src/native/vr/overlay.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        print("test_fight_signs_gl: FAILED (the build)")
        return 1
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    if pics is not None:
        env["FIGHT_SIGNS_OUT"] = str(pics)
    ok = subprocess.run([str(exe), *args], env=env, stdin=subprocess.DEVNULL, timeout=900).returncode == 0
    if pics is not None:
        for p in pics.glob("*.ppm"):
            png(p)
    print("test_fight_signs_gl: " + ("ALL PASS" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
