# 0.6.9 cars and people in SpaceWarp's motion (warp_objects; the owner: "cars, people and his webs judder"). Four parts:
#  1. the wiring: the option warp_objects (On) read (settings.h/.cpp), shown on the launcher's and the headset's Performance
#     page and changed at once (Options.java: WARP_OBJECTS in ALL, live in nextStart), handed to the GL layer at each
#     frame's start with smoother motion making that frame's motion (tasm2vr.cpp: glx::set_warp_objects(option &&
#     g_warp_on)), its log lines at the start and on a change, the frame's draws handed to SpaceWarp only with it on (else
#     null: 0.6.8's way), the 10 s line telling of them; the GL layer keeps nothing and notes no buffer write with it off
#     (its default); the motion pass's rule (kObjFs: the scene's depth its own within 5 cm + 2%, both ways) and the depth
#     not written; whats_new.txt's 0.6.9 block tells of it;
#  2. tests/warp_objects_test.cpp with src/native/vr/space_warp_math.cpp (LLVM for Windows' clang++): the keys, moved or
#     still, the matching (moved on, parked, alike too near, apart, a leap, new, drawn twice, people), the caps nearest
#     first, each vertex's motion (a still thing's the world pass's own; a moved one's; a person skinned both ways);
#  3. tests/warp_objects_gl_test.cpp (space_warp.cpp whole) on a real OpenGL ES 3 driver, ANGLE, as tools/test_gl_stereo.py
#     finds it: both eyes' motion images and depths with and without a car and a person, dot by dot, upright and upside down;
#  4. (the GL layer's side, what it keeps of the game's draws: tests/gl_stereo_test.cpp objects_kept_for_the_motion, run by
#     tools/test_gl_stereo.py.)
# Usage: python -I tools/test_warp_objects.py     Exit 0 when every case holds (part 3 skipped, said so, with no ANGLE here).
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def body(text, head):
    m = re.search(re.escape(head) + r"(.*?)\n\}\n", text, re.S)
    return m.group(1) if m else ""


def wiring():
    bad = []
    native = ROOT / "src/native"
    head = (native / "vr/settings.h").read_text(encoding="utf8")
    if "bool warp_objects = true;" not in head:
        bad.append("settings.h: no bool warp_objects = true;")
    if 'b("warp_objects", s.warp_objects);' not in (native / "vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp: warp_objects is not read")
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    if not re.search(r'static final Option WARP_OBJECTS = new Option\(PERFORMANCE, "warp_objects", "[^"]+",.*?Store\.VR, "1", '
                     r'ON_OFF, ONE_ZERO\);', java, re.S):
        bad.append("Options.java: no Performance option warp_objects, On")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or not re.search(r"\bSPACE_WARP,\s*WARP_OBJECTS,\s*WARP_EDGES,", every.group(1)):
        bad.append("Options.java ALL: WARP_OBJECTS is not right under Smoother motion (the launcher and the headset's menu)")
    if "o != WARP_OBJECTS" not in body(java, "static boolean nextStart(Option o) {"):
        bad.append("Options.java nextStart: warp_objects does not change at once")
    cpp = (native / "vr/tasm2vr.cpp").read_text(encoding="utf8")
    rel = body(cpp, "\nvoid reload_settings() {")
    if "if (g_settings.warp_objects != keep.warp_objects) {" not in rel or "cars and people %s, from the next frame" not in rel:
        bad.append("tasm2vr.cpp reload_settings: no log line for a live change of warp_objects")
    start = body(cpp, "\nbool start_headset(JNIEnv* env) {")
    if "cars and people %s (Performance > Smooth cars and people)" not in start:
        bad.append("tasm2vr.cpp start_headset: no log line at the start")
    # handed to the GL layer at each frame's start: the option on AND this frame's motion going to the headset (else the
    # layer looks at nothing: no work while smoother motion stands by or is off), after g_warp_on, before begin_frame
    hand = "glx::set_warp_objects(g_settings.warp_objects && g_warp_on);"
    at, warp_on, begin = cpp.find(hand), cpp.find("    g_warp_on = three_d && "), cpp.find("glx::begin_frame(three_d ? ")
    if cpp.count("glx::set_warp_objects(") != 1 or at < 0 or not (warp_on < at < begin) or warp_on < 0:
        bad.append("tasm2vr.cpp: warp_objects not handed to the GL layer once, each frame, after g_warp_on and before "
                   "begin_frame (option && smoother motion this frame)")
    for want in ("const ObjFrame objs = glx::object_frame();",
                 "g_warp.frame(*g_headset, warp_view(glx::camera()), warp_body(), depth, res.drew, &webs,\n"
                 "                             g_settings.warp_objects ? &objs : nullptr);",
                 "const WarpObjStats os = g_warp.object_stats();",
                 "cars and people %s: own motion in %ld frames"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: no " + want.split("\n")[0])
    layer_h = (native / "gl/gl_layer.h").read_text(encoding="utf8")
    for want in ("void set_warp_objects(bool on);", "ObjFrame object_frame();"):
        if want not in layer_h:
            bad.append("gl_layer.h: no " + want)
    layer = (native / "gl/gl_layer.cpp").read_text(encoding="utf8")
    if "g_obj_on = g_obj_want.load(std::memory_order_relaxed) && g_mode == Mode::kStereo" not in layer:
        bad.append("gl_layer.cpp begin_frame: the draws are not kept only with the option on, in stereo")
    if "if (!g_obj_on || !stereo || held || !g_cam_candidate.valid) {" not in body(layer, "\nvoid finish_objects(bool stereo, bool held) {"):
        bad.append("gl_layer.cpp finish_objects: kept with the option off, in mono, or held")
    if "std::atomic<bool> g_obj_want{false};" not in layer:
        bad.append("gl_layer.cpp: the layer keeps draws before it is told to (g_obj_want's default is not false)")
    # 0.6.10: + whole (feel64); 1.0.1 (item 19): `how` and the bytes written (gl/obj_writes.h)
    if not body(layer, "\nvoid obj_note_write(GLenum target, int how, GLintptr offset = 0, GLsizeiptr size = 0) {").startswith(
            "\n    if (!g_obj_on) return;"):
        bad.append("gl_layer.cpp obj_note_write: buffer writes looked at with nothing kept (0.6.8's way off)")
    sw = (native / "vr/space_warp.cpp").read_text(encoding="utf8")
    fs = re.search(r'const char\* kObjFs = R"\((.*?)\)";', sw, re.S)
    if not fs:
        bad.append("space_warp.cpp: no kObjFs")
    else:
        if "if (abs(metres(scene) - ahead) > 0.05 + 0.02 * ahead) discard;" not in fs.group(1):
            bad.append("space_warp.cpp kObjFs: the rule is not the scene's depth = its own within 5 cm + 2% (both ways)")
        if "gl_FragDepth" in fs.group(1):
            bad.append("space_warp.cpp kObjFs: writes depth (the scene's own is the truth)")
    if "draw_objects(t, m, eye, flipped, objects);" not in sw or sw.find("draw_objects(t, m, eye, flipped, objects);") > sw.find("draw_webs(t, eye, webs);  //"):
        bad.append("space_warp.cpp draw: the things are not drawn after the world and before his webs")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    block = (news[re.search(r"^0\.6\.9:", news, re.M).start():] if re.search(r"^0\.6\.9:", news, re.M) else "").split("\n\n0.6.8")[0]  # (0.6.10 vis67: a newer block stands over 0.6.9's)
    if not block.startswith("0.6.9") or "Smooth cars and people" not in block:
        bad.append("assets/whats_new.txt's 0.6.9 block does not tell of Smooth cars and people")
    for b in bad:
        print("test_warp_objects: " + b)
    return not bad


def math():
    out = ROOT / "build/tests/warp_objects"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "warp_objects_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/warp_objects_test.cpp"), str(ROOT / "src/native/vr/space_warp_math.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_warp_objects: the math test's build failed")
        return False
    return subprocess.run([str(exe)]).returncode == 0


def gl():
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_warp_objects: the GL part SKIPPED, nothing tested there: no %s" %
              ("ANGLE (libEGL.dll, libGLESv2.dll, vk_swiftshader.dll; or set ANGLE_DIR)" if angle is None
               else "GLES headers (%s)" % gs.HEADERS))
        return True
    out = ROOT / "build/tests/warp_objects"
    inc = out / "gles_include"
    inc.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"  # (Android's sizes are "long", 64 bits there, 32 on Windows: as test_gl_stereo.py)
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "warp_objects_gl_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-g", "-Wno-language-extension-token", "-DNOMINMAX",
           "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           "-isystem", str(inc), str(ROOT / "tests/warp_objects_gl_test.cpp"),
           str(ROOT / "src/native/vr/space_warp_math.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_warp_objects: the GL test's build failed")
        return False
    env = dict(os.environ)
    env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
    try:
        r = subprocess.run([str(exe)], env=env, timeout=600)
    except subprocess.TimeoutExpired:
        print("test_warp_objects: the GL test did not end in 10 minutes")
        return False
    return r.returncode == 0


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_warp_objects: no clang++ at %s" % LLVM)
    ok = wiring()
    ok = math() and ok
    ok = gl() and ok
    print("test_warp_objects: " + ("ALL PASS" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
