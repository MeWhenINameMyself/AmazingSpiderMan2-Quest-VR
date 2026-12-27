# 1.0.1 (item 59 E, reliability; "never black"): what the game does when the headset cannot show it any more. The code itself, cut
# from vr/tasm2vr.cpp (leave, the end of start_headset, the start of j_init_gl and of j_step), over a model headset and activity:
#  - the headset does not start at once: tried again, the game plays; never: the game leaves and the launcher is told why;
#  - the GL context lost and made anew: the game leaves, no step on pictures that are gone; the first context is no loss;
#  - the runtime ends the session: it leaves, with why; the player quits: it leaves, and nothing is told.
# Usage: python -I tools/test_game_left.py [tree]     Exit 0 when every case holds.
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")

HARNESS = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <io.h>
#define fsync(fd) _commit(fd)
#define fileno(f) _fileno(f)
#define LOGI(...) (void)0
#define LOGW(...) (void)0
#define LOGE(...) (void)0
#define logf(...) (void)0
enum { kError, kWarn, kInfo };
typedef void* jobject; typedef void* jclass; typedef void* jmethodID;
int g_finish = 0, g_steps = 0, g_frames_drawn = 0, g_slept_ms = 0, g_starts = 0, g_fail_starts = 0;
struct JNIEnv {
    jclass GetObjectClass(jobject) { return this; }
    jmethodID GetMethodID(jclass, const char* n, const char*) { return std::strcmp(n, "finishAndRemoveTask") == 0 ? this : nullptr; }
    void CallVoidMethod(jobject, jmethodID) { g_finish++; }
    void ExceptionClear() {}
    void DeleteLocalRef(jclass) {}
};
void usleep(int us) { g_slept_ms += us / 1000; }
bool web_voice(const char*) { return true; }  // 1.0.2 (the web sound, read before his first)
namespace quest {
struct XrSettings {};
struct Headset {
    bool exit = false; const char* w = "";
    bool start(const XrSettings&, std::string& why) { g_starts++; if (g_fail_starts > 0) { g_fail_starts--; why = "no headset"; return false; } return true; }
    void stop() {}
    bool wants_exit() const { return exit; }
    const char* exit_why() const { return w; }
};
Headset* make_headset(void (*)(int, const char*)) { return new Headset; }
}
std::string g_folder;
const char* log_folder() { return g_folder.c_str(); }
quest::Headset* g_headset = nullptr;
jobject g_activity = &g_folder;
bool g_xr_tried = false;
struct Any { void reset() {} } g_overlay;
namespace glx { void enter_gl_thread() {} }
namespace crash { void thread_init() {} void set_phase(const char*) {} }
void tell_hooks_frame(JNIEnv*) {} void find_fields(JNIEnv*) {}
int eglGetCurrentDisplay() { return 0; } void eglSwapInterval(int, int) {}
void game_step(JNIEnv*, jclass) { g_steps++; }
quest::Headset* make_vr_headset() { return quest::make_headset(nullptr); }
std::string g_no_headset;
bool start_headset(JNIEnv* env) {
    g_xr_tried = true;
    quest::XrSettings xs;
    g_headset = make_vr_headset();
@START@
    return true;
}
@LEAVE@
void init_gl(JNIEnv* env) {
@INIT@
}
void step(JNIEnv* env, jclass cls) {
@STEP@
    g_frames_drawn++;
    game_step(env, cls);
}
int g_bad = 0;
void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); g_bad += ok ? 0 : 1; }
std::string note() { std::ifstream f(g_folder + "/vr_game_left.txt"); return std::string(std::istreambuf_iterator<char>(f), {}); }
int main(int argc, char** argv) {
    JNIEnv e; g_folder = argv[1]; const int which = std::atoi(argv[2]);
    g_fail_starts = which == 1 ? 1 : which == 2 ? 99 : 0;
    init_gl(&e);
    for (int i = 0; i < 5; i++) step(&e, nullptr);
    const int steps = g_steps;
    if (which == 0) check(g_frames_drawn == 5 && g_finish == 0 && note().empty(), "a plain start (its first GL context): plays, nothing told");
    if (which == 1) check(g_frames_drawn == 5 && g_starts == 2 && g_finish == 0 && note().empty(), "the headset not ready at the first try: started at the second, plays");
    if (which == 2) check(g_frames_drawn == 0 && g_starts <= 3 && g_slept_ms <= 3000 && g_finish > 0 && note().find("could not start: no headset") != std::string::npos,
                          "the headset never starts: the game leaves (no black for ever), the launcher told why");
    if (which == 3) {
        init_gl(&e);
        for (int i = 0; i < 5; i++) step(&e, nullptr);
        check(g_frames_drawn == 5 && g_steps == steps && g_finish > 0 && note().find("graphics were reset") != std::string::npos,
              "the GL context lost: the game leaves, not one step more, the launcher told why");
    }
    if (which == 4 || which == 5) {
        g_headset->exit = true;
        g_headset->w = which == 5 ? "the headset ended the game's session" : "";
        for (int i = 0; i < 5; i++) step(&e, nullptr);
        if (which == 4) check(g_finish > 0 && note().empty(), "the player quits from the Quest's menu: the game leaves, nothing told");
        else check(g_finish > 0 && note() == "the headset ended the game's session\n", "the session lost: the game leaves, the launcher told why");
    }
    return g_bad;
}
"""


def cut(text, start, end, after=0):
    a = text.index(start, after)
    return text[a:text.index(end, a)]


def main():
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8").replace("\r\n", "\n")
    at = cpp.index("\nbool start_headset(JNIEnv* env) {")
    start = cut(cpp, "    std::string why;\n", "    configure_motion();", at)
    leave = re.search(r"\n(bool g_context_lost = false;\n.*?)?\nvoid leave\(JNIEnv\* env.*?\n}\n", cpp, re.S).group(0)
    init = cut(cpp, "    glx::enter_gl_thread();\n", "    g_phone_gl.reset();", cpp.index("\nvoid j_init_gl("))
    step = cut(cpp, "    glx::enter_gl_thread();\n", "    apply_resolution(now_seconds());", cpp.index("\nvoid j_step("))
    code = HARNESS.replace("@START@", start).replace("@LEAVE@", leave).replace("@INIT@", init).replace("@STEP@", step)
    ok = True
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "t.cpp").write_text(code, encoding="utf8")
        exe = Path(d) / "t.exe"
        if subprocess.run([str(CLANG), "-std=c++20", "-w", "-D_CRT_SECURE_NO_WARNINGS", str(Path(d) / "t.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL).returncode != 0:
            print("test_game_left: it did not build")
            return 1
        for which in range(6):
            folder = Path(d) / str(which)
            folder.mkdir()
            ok = subprocess.run([str(exe), str(folder), str(which)], stdin=subprocess.DEVNULL, timeout=30).returncode == 0 and ok
    print("test_game_left: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
