"""0.6.11 (p68, the owner's 0.6.10 test: "all the performance"): the frame-time profiler costs nothing in normal play.

run21: its sampling (a SIGPROF timer on the game's thread, process_vm_readv + mincore for each sample) was ~3% of the samples
in play, On by default. Now:
  - the option "Frame time in the log" (profile) is Off by default in both places (Options.java, settings.h), its old default
    moved by a DEFAULT_CHANGES row (a choice the player made stays), still in the launcher's and the headset's lists and
    changing at once;
  - on: sampled for the first five minutes of 3D play, then stopped (as before); turned off while it runs: its timer stopped
    at once in the same frame (what it gathered reported), started again only when it is on again;
  - profile::stop() is safe to call twice; the layer's multiview line of a refused framebuffer is not said again unchanged
    (run21: "no way for framebuffer 19" 16 times).
Usage: python -I tools/test_profile.py     Exit 0 when all of that holds.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8", errors="replace").replace("\r\n", "\n")


def body(text, head):
    m = re.search(re.escape(head) + r"(.*?)\n\}\n", text, re.S)
    return m.group(1) if m else ""


def main():
    bad = []
    java = read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    m = re.search(r'PROFILE = new Option\(PERFORMANCE, "profile", "Frame time in the log",(.*?)\);\n', java, re.S)
    if not m or 'Store.VR, "0", ON_OFF, ONE_ZERO' not in m.group(1):
        bad.append("Options.java: Performance > Frame time in the log (profile) is not Off by default")
    elif "five minutes" not in m.group(1) or "off" not in m.group(1).lower():
        bad.append("Options.java: its text does not say it samples five minutes and can be turned off")
    version = int(re.search(r"DEFAULTS_VERSION = (\d+);", java).group(1))
    rows = re.findall(r'\{"profile", "(\d+)", "(\d+)", "(\d+)"\}', java)
    if not rows or rows[-1][:2] != ("1", "0") or int(rows[-1][2]) > version or int(rows[-1][2]) < 15:
        bad.append("Options.java DEFAULT_CHANGES: no row moving profile 1 -> 0 (version 15..DEFAULTS_VERSION %d): %s" % (version, rows))
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or not re.search(r"\bPROFILE\b", every.group(1)):
        bad.append("Options.java ALL (the launcher's and the headset's list): no PROFILE")
    if "o != PROFILE" not in java:
        bad.append("Options.java: profile no longer changes at once")
    if not re.search(r"\n    bool profile = false;", read("src/native/vr/settings.h")):
        bad.append("settings.h: bool profile is not false by default")
    if 'b("profile", s.profile);' not in read("src/native/vr/settings.cpp"):
        bad.append("settings.cpp: the headset's profile key is not read")
    cpp = read("src/native/vr/tasm2vr.cpp")
    off = cpp.find("if (!g_settings.profile && g_profile_since >= 0) {")
    on = cpp.find("if (g_settings.profile && three_d && g_profile_since < 0) {")
    if off < 0 or on < 0 or not off < on:
        bad.append("tasm2vr.cpp: turned off, the profiler is not stopped before it could start again in the same frame")
    else:
        stop = cpp[off:cpp.find("\n    }\n", off)]
        for want in ("profile::stop();", "g_profile_since = -1;", "g_profile_frames = 0;", "profile::report(", "LOGI(\"profile: sampling off"):
            if want not in stop:
                bad.append("tasm2vr.cpp: turned off, no %s" % want)
        if stop.find("profile::report(") > stop.find("profile::stop();"):
            bad.append("tasm2vr.cpp: turned off, its report comes after its timer is gone")
    if "now - g_profile_since > 300.0" not in cpp or 'LOGI("profile: stopped after five minutes of play");' not in cpp:
        bad.append("tasm2vr.cpp: on, it no longer stops after five minutes of play")
    if cpp.count("profile::start();") != 1:
        bad.append("tasm2vr.cpp: profile::start() called %d times (once: where the option is on)" % cpp.count("profile::start();"))
    prof = read("src/native/core/profile.cpp")
    if "if (!g_running) return;" not in body(prof, "\nvoid stop() {"):
        bad.append("core/profile.cpp: stop() is not safe to call twice")
    if "if (g_running || g_failed) return;" not in body(prof, "\nvoid start() {"):
        bad.append("core/profile.cpp: start() is not safe to call twice")
    gl = read("src/native/gl/gl_layer.cpp")
    ready = body(gl, "\nconst char* mv_ready(GLuint s) {")
    if "static char last_failure" not in ready or "std::strcmp(last_failure, g_mv.refused_why) != 0" not in ready:
        bad.append("gl_layer.cpp mv_ready: the refused framebuffer's line is said again unchanged")
    for b in bad:
        print("FAIL  " + b)
    if bad:
        sys.exit("test_profile: FAIL")
    print("test_profile: the profiler is Off by default (DEFAULT_CHANGES profile 1 -> 0), in both lists, changing at once; on: "
          "five minutes of 3D play; off: stopped in the same frame, its samples reported; the multiview refusal said once")


if __name__ == "__main__":
    main()
