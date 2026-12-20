# TASM2 Quest VR 0.6.7 (the owner's 0.6.6 test on the Quest 3: "I switched it to 150%. I didn't really see any noticeable
# difference ... be sure the actual resolution works. I can raise it. It looks crisp"):
# 1. tests/resolution_test.cpp (gl/scene_size.h): the whole way from the game's drawing to the eyes' pictures at 60..200%,
#    dot for dot from 100% up, the swapchain within the headset's largest, the dots a degree in the middle (a table);
# 2. tests/ResolutionJavaTest.java (Config.java, Options.java on tests/android_stub): a choice made in the headset's VR menu
#    never written over by a stale copy (the launcher, the phone), 0.6.8: 110% the default (0.6.7's 150% and 0.6.6's 100%
#    left at their defaults moved to it once), a
#    choice of one's own kept (sharpening Off too), the Resolution and the sharpening at once (no "next start");
# 3. the wiring: settings.h's default, the headset's frame makes the Resolution at once between frames, the sharpening at
#    once, the start's log line of the whole way, the swapchain size from one rule;
# 4. (the review's P3) a crash while a Resolution chosen in the VR menu is made: the next START uses the one in force before
#    it (or 100%), once, never the one that was being made; the options' file not written (vr/resolution_start.h: the
#    cases in resolution_test.cpp, the wiring here).
# (The GL layer's part, the game's surfaces made again at the new size between frames: tools/test_gl_stereo.py
# "resolution_changed_*".)  Usage: python -I tools/test_resolution.py     Exit 0 when every case holds.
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


def chain(out):
    exe = out / "resolution_test.exe"
    r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS",
                        "-I", str(ROOT / "src/native"), str(ROOT / "tests/resolution_test.cpp"), "-o", str(exe)])
    if r.returncode != 0:
        print("FAIL  resolution_test: the build failed (gl/scene_size.h has no picture_chain / eye_image_size, or no "
              "vr/resolution_start.h?)")
        return 1
    return subprocess.run([str(exe), str(out)]).returncode


def java(out):
    classes = out / "resolution_java"
    if classes.is_dir():
        shutil.rmtree(classes)
    classes.mkdir(parents=True)
    stub = ROOT / "tests/android_stub/android/content"
    # Config.java as it is, but for its save's last step: Android's rename replaces the file (rename(2)), Windows' does not
    # (File.renameTo fails over a file there), so the PC's copy replaces it the way Android does
    config = (JAVA / "Config.java").read_text(encoding="utf8")
    if config.count("if (!tmp.renameTo(f)) {") != 1:
        print("FAIL  ResolutionJavaTest: Config.save no longer ends with tmp.renameTo(f) (change this test with it)")
        return 1
    config = config.replace("if (!tmp.renameTo(f)) {", "if (!ResolutionJavaTest.replace(tmp, f)) {")
    (classes / "Config.java").write_text(config, encoding="utf8")
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(classes), str(stub / "Context.java"), str(stub / "SharedPreferences.java"),
                        str(classes / "Config.java"), str(JAVA / "Options.java"), str(ROOT / "tests/ResolutionJavaTest.java")])
    if r.returncode != 0:
        print("FAIL  ResolutionJavaTest: the build failed")
        return 1
    return subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(classes),
                           "io.github.moistman42069.tasm2revr.vr.ResolutionJavaTest"]).returncode


def wiring():
    bad = []
    head = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    if not re.search(r"^\s*int resolution = 120;", head, re.M):
        bad.append("settings.h: the Resolution's default is not 120 (0.6.9: the anti-aliasing on the chip pays for it)")
    if 'i("resolution", s.resolution, 50, 200);' not in (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp: the Resolution is not read up to 200%")
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    reload = re.search(r"\nvoid reload_settings\(\) \{(.*?)\n\}\n", cpp, re.S)
    body = reload.group(1) if reload else ""
    if "g_res_want = g_settings.resolution;" not in body or "set_sharpen(g_settings.sharpen)" not in body:
        bad.append("tasm2vr.cpp reload_settings: the Resolution or the sharpening is not taken at once")
    if "g_settings.sharpen = keep.sharpen;" in body:
        bad.append("tasm2vr.cpp reload_settings: the sharpening is still kept until the next start")
    step = re.search(r"\nvoid j_step\(JNIEnv\* env, jclass cls\) \{(.*?)\n\}\n", cpp, re.S)
    sbody = step.group(1) if step else ""
    a, b = sbody.find("apply_resolution("), sbody.find("g_headset->begin_frame(fi)")
    if a < 0 or b < 0 or a > b:
        bad.append("tasm2vr.cpp j_step: the Resolution is not made between frames (before begin_frame)")
    apply = re.search(r"\nvoid apply_resolution\(double now\) \{(.*?)\n\}\n", cpp, re.S)
    abody = apply.group(1) if apply else ""
    for want in ("resize_eyes(want, why)", "size_scene()", "crash::kPhaseResolution", "g_warp.none();", "log_picture_way(",
                 # res42: not while the selfie lens has the next frame; the handed columns scaled with the kept pictures; the
                 # change's line and the drawn-dots count after it
                 "if (g_selfie_next) return;", "g_drawn_dots[e][k] = ", "g_dots_next = 0;", "g_res_changed_frame = g_frames;",
                 "at once, between two frames"):
        if want not in abody:
            bad.append("tasm2vr.cpp apply_resolution: no " + want)
    dots = re.search(r"\nvoid eyes_dots\(.*?\n\}\n", cpp, re.S)
    if not dots or "after the Resolution's change" not in dots.group(0) or "g_res_changed_frame = -1;" not in dots.group(0):
        bad.append("tasm2vr.cpp eyes_dots: no line of each eye drawn after a live change of the Resolution")
    if "xs.resolution_percent = g_settings.resolution;" not in cpp:
        bad.append("tasm2vr.cpp start_headset: the Resolution's percent is not given to the headset (its [vr-perf] line)")
    end = re.search(r"\nvoid selfie_frame_end\(JNIEnv\* env\) \{(.*?)\n\}\n", cpp, re.S)
    if not end or "same ? GL_NEAREST : GL_LINEAR" not in end.group(1):
        bad.append("tasm2vr.cpp selfie_frame_end: the left eye's kept picture is not put back at another size")
    if cpp.count("log_picture_way(\"as the game starts\")") != 1:
        bad.append("tasm2vr.cpp: no start's log line of the picture's way")
    xr = (ROOT / "src/native/xr/xr_openxr.cpp").read_text(encoding="utf8")
    if xr.count("tvr::glx::eye_image_size(") != 2:
        bad.append("xr_openxr.cpp: the eyes' pictures are not sized by eye_image_size at the start and on a change")
    if "m_sharpen_extension = has(XR_FB_COMPOSITION_LAYER_SETTINGS_EXTENSION_NAME);" not in xr or \
            ("if (const int sharp = sharpening_now(m_sharpen_extension, m_settings.sharpen); sharp > 0) {" not in xr and
             # 0.6.8 (perf44): the flags of the eyes' layer from the option as it is each frame (xr.h eye_layer_flags)
             "m_layer_flags_given = eye_layer_flags(m_sharpen_extension, m_auto_filter_extension, m_settings.sharpen,"
             not in xr) or \
            "m_settings.sharpen = std::clamp(level, 0, 2);" not in xr:
        bad.append("xr_openxr.cpp: the sharpening cannot change at once")
    gl = (ROOT / "src/native/gl/gl_layer.cpp").read_text(encoding="utf8")
    if "(once a run)" in gl or "rescale_scene_surfaces();" not in gl:
        bad.append("gl_layer.cpp: the scene's size still kept once a run")
    size = re.search(r"\nbool set_scene_size\(int width, int height\) \{(.*?)\n\}\n", gl, re.S)
    if not size or "rescale_scene_surfaces() && targets_follow()" not in size.group(1) or \
            "eglGetCurrentContext() == g_context" not in size.group(1):
        bad.append("gl_layer.cpp set_scene_size: the eyes' targets do not follow a change at once (kept pictures), or not "
                   "only in the context they were made in")
    if "bool remake_targets_keeping()" not in gl or "glBlitFramebuffer(0, 0, ow, oh, 0, 0, nw, nh" not in gl:
        bad.append("gl_layer.cpp: the eyes' targets are not made again holding their last pictures")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8").split("\n\n0.6.6")[0]
    if "150%" not in news or "200%" not in news or "at once" not in news:
        bad.append("assets/whats_new.txt: the newest block does not tell of 150%, 200% and the Resolution at once")
    if 'info("[vr-perf] the headset\'s own counters (" + picture_words() + "): " + measured);' not in xr or \
            '"Resolution " + std::to_string(m_settings.resolution_percent)' not in xr or "sharpening " not in xr:
        bad.append("xr_openxr.cpp: the GPU's counters do not say the Resolution, the eyes' size and the sharpening")
    if "the headset's own counters until now, " not in xr:
        bad.append("xr_openxr.cpp resize_eyes: the GPU's counters at the old size are not told before the change")
    # 4. (the review's P3) the start after a crash in a live change (vr/resolution_start.h)
    if '#include "vr/resolution_start.h"' not in cpp:
        bad.append("tasm2vr.cpp: vr/resolution_start.h not used")
    sres = re.search(r"\nvoid start_resolution\(\) \{(.*?)\n\}\n", cpp, re.S)
    srbody = sres.group(1) if sres else ""
    for want in ("resolution_note_read(path, text)", "crash::last_crash_in(crash::kPhaseResolution)", "resolution_at_start(",
                 "if (s.forget) resolution_note_forget(path);", "if (!s.note_used) return;",
                 "resolution_note_write(path, resolution_note_text(TASM2VR_VERSION, true, s.percent, chosen))",
                 "g_settings.resolution = s.percent;", "LOGW(\"vr: the Resolution %d%% chosen, this run starts at %d%%: "):
        if want not in srbody:
            bad.append("tasm2vr.cpp start_resolution: no " + want)
    if "vr_settings" in srbody or "settings_load" in srbody:
        bad.append("tasm2vr.cpp start_resolution: touches the options' file")
    head_start = re.search(r"\nbool start_headset\(JNIEnv\* env\) \{(.*?)\n\}\n", cpp, re.S)
    hbody = head_start.group(1) if head_start else ""
    a, b = hbody.find("start_resolution();"), hbody.find("xs.resolution = ")
    if a < 0 or b < 0 or a > b or hbody.count("start_resolution();") != 1:
        bad.append("tasm2vr.cpp start_headset: the start's Resolution is not chosen (once) before the headset is given it")
    if cpp.count("start_resolution();") != 1:
        bad.append("tasm2vr.cpp: start_resolution called elsewhere than at the start")
    keep = abody.find("resolution_note_write(resolution_note_path(g_settings.data_folder), "
                      "resolution_note_text(TASM2VR_VERSION, false, was, want));")
    order = [abody.find("if (want == was || g_headset == nullptr) return;"), abody.find("if (s_blocked) {"), keep,
             abody.find("crash::Phase phase(crash::kPhaseResolution);"), abody.find("resize_eyes(want, why)")]
    if min(order) < 0 or order != sorted(order) or abody.count("resolution_note_write(") != 1:
        bad.append("tasm2vr.cpp apply_resolution: the Resolution in force not kept once, for a live change only, before its "
                   "crash phase and its risky work")
    after = dots.group(0).split("after the Resolution's change", 1)[1] if dots else ""
    if "resolution_note_forget(resolution_note_path(g_settings.data_folder));" not in after.split("\n        }\n", 1)[0]:
        bad.append("tasm2vr.cpp eyes_dots: the Resolution before a change still kept once it is made and drawn")
    writers = []
    for p in sorted((ROOT / "src/native").rglob("*")):
        if p.suffix in (".cpp", ".h") and '"/vr_settings.txt"' in p.read_text(encoding="utf8", errors="replace"):
            writers.append(p.name)
    native_settings = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    if writers != ["settings.cpp"] or native_settings.count('"/vr_settings.txt"') != 1 or \
            'read_pairs(s.data_folder + "/vr_settings.txt")' not in native_settings:
        bad.append("src/native: the options' file is used other than read by settings.cpp (%s)" % ", ".join(writers))
    for b in bad:
        print("FAIL  " + b)
    return len(bad)


def main():
    if not CLANG.is_file():
        sys.exit("test_resolution: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    fails = 0
    fails += 1 if chain(out) != 0 else 0
    fails += 1 if java(out) != 0 else 0
    fails += 1 if wiring() != 0 else 0
    print("test_resolution: %s" % ("every part holds" if fails == 0 else "%d part(s) FAILED" % fails))
    sys.exit(0 if fails == 0 else 1)


if __name__ == "__main__":
    main()
