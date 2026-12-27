# 1.0.1 (item 62): a character drawn in his body's place, on a real OpenGL ES 3 driver (tests/roster_gl_test.cpp: the harness of
# tests/gl_stereo_test.cpp round the whole of gl/gl_layer.cpp). Usage: python -I tools/test_roster_gl.py [--out FOLDER] [--say]
import importlib.util, os, re, shutil, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("gls", ROOT / "tools/test_gl_stereo.py"); gls = importlib.util.module_from_spec(spec); spec.loader.exec_module(gls)
angle = gls.find_angle()
if angle is None or not (gls.HEADERS / "GLES3/gl32.h").is_file():
    print("test_roster_gl: SKIPPED, nothing tested: no ANGLE or no GLES headers here"); sys.exit(0)
out = ROOT / "build/tests/roster_gl"; inc = out / "gles_include"; (inc / "sys").mkdir(parents=True, exist_ok=True)
for d in ("EGL", "GLES3", "KHR"):
    shutil.copytree(gls.HEADERS / d, inc / d, dirs_exist_ok=True)
khr = inc / "KHR/khrplatform.h"
khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
(inc / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n"); (inc / "sys/syscall.h").write_text("#pragma once\n")
exe = out / "roster_gl_test.exe"
cmd = [str(gls.LLVM / "clang++.exe"), "-std=c++20", "-O1", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-DTVR_MV_DEPTH", "-DTVR_OBJ_BYTES",
       "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests"), "-isystem", str(inc), str(ROOT / "tests/roster_gl_test.cpp"),
       str(ROOT / "src/native/vr/overlay.cpp"), *(str(gls.import_library(angle / d, out)) for d in gls.DLLS), "-o", str(exe)]
if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
    sys.exit("test_roster_gl: the build failed")
env = dict(os.environ); env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
r = subprocess.run([str(exe), str(ROOT / "assets/roster"), *sys.argv[1:]], env=env, stdin=subprocess.DEVNULL, timeout=1200)
print("test_roster_gl: " + ("every case holds" if r.returncode == 0 else "FAILED")); sys.exit(r.returncode)
