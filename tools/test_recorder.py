# 1.0.1 (item 88): the recorder and the one zip to send. Builds and runs tests/recorder_test.cpp (the real recorder.cpp and its
# thread), reads its file back with tools/read_trace.py, runs tests/SendZipTest.java, and checks the wiring in the frame.
# Usage: python -I tools/test_recorder.py
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import read_trace  # noqa: E402

CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
V = ROOT / "src/native/vr"
J = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"


def read_all(folder):
    return "\n".join(p.read_text(encoding="utf8") for p in sorted(folder.glob("*.cpp")) + sorted(folder.glob("*.inl")))


def main():
    out = ROOT / "build/tests/recorder"
    shutil.rmtree(out, ignore_errors=True)
    (out / "stubs").mkdir(parents=True)
    # the C library's file calls under their POSIX names, for the real recorder.cpp on this PC
    (out / "stubs/unistd.h").write_text("#pragma once\n#include <io.h>\n#include <windows.h>\n#undef min\n#undef max\n"
                                        "inline int usleep(unsigned us) { Sleep(us / 1000); return 0; }\ninline int fsync(int fd) { return _commit(fd); }\n")
    (out / "stubs/dirent.h").write_text(
        "#pragma once\n#include <io.h>\n#include <string>\nstruct dirent { char d_name[260]; };\nstruct DIR { intptr_t h; _finddata_t f; bool first; dirent e; };\n"
        "inline DIR* opendir(const char* p) { DIR* d = new DIR{}; d->h = _findfirst((std::string(p) + \"/*\").c_str(), &d->f); d->first = true;"
        " if (d->h == -1) { delete d; return nullptr; } return d; }\n"
        "inline dirent* readdir(DIR* d) { if (!d->first && _findnext(d->h, &d->f) != 0) return nullptr; d->first = false; strcpy(d->e.d_name, d->f.name); return &d->e; }\n"
        "inline int closedir(DIR* d) { _findclose(d->h); delete d; return 0; }\n")
    exe = out / "recorder_test.exe"
    if subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-deprecated-declarations", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS",
                       "-D_CRT_NONSTDC_NO_DEPRECATE", "-DNOMINMAX", "-I", str(out / "stubs"), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                       str(ROOT / "tests/recorder_test.cpp"), str(V / "recorder.cpp"), "-o", str(exe)]).returncode:
        sys.exit("test_recorder: the build failed")
    bad = []
    if subprocess.run([str(exe), str(out)]).returncode:
        bad.append("recorder_test")
    # what the log says of play (vr/play_log.h)
    say = out / "play_log_test.exe"
    if subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), str(ROOT / "tests/play_log_test.cpp"),
                       "-o", str(say)]).returncode or subprocess.run([str(say)]).returncode:
        bad.append("play_log_test")
    # ... the recording read back by the tool, by the head the file carries
    app, names, size, rows = read_trace.frames((out / "vr_trace_20270101_000000.bin").read_bytes())
    at = {n: i for i, n in enumerate(names)}
    rows = list(rows)
    r = rows[777]
    if app != "test" or len(rows) != 40000 or sum("r_punch" in x[at["did"]] for x in rows) != 400:
        bad.append("read_trace: %s, %d frames" % (app, len(rows)))
    if abs(r[0] - 777 / 72) > 1e-3 or abs(r[at["head.x"]] - 0.777) > 1e-3 or abs(r[at["head.qw"]] - 1) > 1e-3 or r[at["moment"]] != 3 or r[at["owner"]] != -1 or \
            abs(r[at["ms"]] - 13.9) > 0.01 or r[at["state"]] != frozenset(["play"]) or abs(r[at["lx"]] + 1) > 1e-6:
        bad.append("read_trace: a frame's values: %s" % r)
    jdk = re.search(r'JDK = Path\(os.environ.get\("JDK17", "([^"]+)"', (ROOT / "tools/test_menu_pages.py").read_text(encoding="utf8"))
    jdk = Path(jdk.group(1)) if jdk else None
    if jdk is None or not (jdk / "bin/javac.exe").is_file():
        bad.append("no JDK found: SendZipTest was not run")
    else:
        c = subprocess.run([str(jdk / "bin/javac.exe"), "-encoding", "UTF-8", "-nowarn", "-d", str(out / "classes"), str(J / "SendZip.java"), str(J / "LogCopies.java"),
                            str(ROOT / "tests/SendZipTest.java")])
        if c.returncode or subprocess.run([str(jdk / "bin/java.exe"), "-Djava.awt.headless=true", "-cp", str(out / "classes"),
                                           "io.github.moistman42069.tasm2revr.vr.SendZipTest", str(out)]).returncode:
            bad.append("SendZipTest")
    # every buzz goes through the one door that counts it; every sound of the game's asked by the port has its answer told
    door = re.findall(r"g_headset->haptic\(", read_all(V))
    if len(door) != 1:
        bad.append("a buzz is given beside haptic(): %d places" % len(door))
    # a limit a run counts up to by hand goes dark in a long test: core/log.h LogRoom
    dark = re.findall(r"s_lines\+\+ *<|s_told\+\+ *< *\d{2,}", read_all(V))
    if len(dark) > 1:
        bad.append("lines with a limit for the whole run: %s" % dark)
    # the frame
    read = lambda p: p.read_text(encoding="utf8")
    cpp, inl, rep = read(V / "tasm2vr.cpp"), read(V / "recorder_play.inl"), read(J / "LogExport.java")
    a, b, c = cpp.find("trace_begin(fi, now);"), cpp.find("if (fi.focused) menu_button(env, fi, now, busy);"), cpp.find("trace_note(in, mev);")
    if not 0 < a < b < c or cpp.find("claims_told(mev, in, now);") > c:
        bad.append("tasm2vr.cpp: the frame is not taken before anything touches it, or not noted after the motion")
    if not c < cpp.find("play_told(in, mev, fi, now);"):
        bad.append("tasm2vr.cpp: play is not told")
    # (rev101: a moment of the port's own is noted after its frame was written: the next frame carries it; the powers of item 89b)
    if "g_tr.moment = marked != written ? marked : 0;" not in inl or 'rec::moment_file(run_stamp(), n, e)' not in inl or "g_trace.unwritten()" not in inl:
        bad.append("recorder_play.inl: the port's own moments, the pictures' names or refused writes")
    if any('{"%s", ' % w not in inl for w in ("flies", "shield", "l_stream", "r_stream", "super")) or not all(w in inl for w in ('"l_power"', '"fly_x"')):
        bad.append("recorder_play.inl: his powers are not in the recording")
    for name, names in re.findall(r'p\.bits\("(\w+)", \{(.*?)\}\);', inl, re.S):  # (rev102: "r_arm_not" was the 33rd of "state": never written)
        if len(re.findall(r'\{"\w+",', names)) > 32:
            bad.append("recorder_play.inl: more than 32 bits in \"%s\": the last ones are lost" % name)
    if any(w not in inl for w in ('p.bits("fight_is"', '"l_dive", e.dive[0]', '"r_ground", e.ground[1]', '"sign_on"', '"sign_rank"', '"ring_on"', '"l_heavy"')):
        bad.append("recorder_play.inl: the fight's moves and signs are not in the recording")
    if "t.in.fi = nullptr, t.in.foes = nullptr;" not in inl:
        bad.append("recorder_play.inl: a pointer of a frame gone by is kept")
    if "crash::set_last_words([] { g_trace.last_words(); });" not in inl or "if (void (*last)() = g_last_words.exchange(nullptr)) last();" not in read(ROOT / "src/native/core/crash.cpp"):
        bad.append("the last frames before a crash are not written")
    mark = cpp[cpp.find("void menu_button("):]
    mark = mark[:mark.find("const bool m = fi.controls.menu;")]
    if "fi.controls.menu = fi.controls.a = false;" not in mark or "g_menu_guard = {};" not in mark or "fi.controls.menu || a_now" not in mark:
        bad.append("tasm2vr.cpp: Menu and A mean something else too while a moment is marked")
    if 'b("test_recorder", s.test_recorder);' not in read(V / "settings.cpp") or '"src/native/vr/recorder.cpp"' not in read(ROOT / "tools/build.py"):
        bad.append("settings.cpp or build.py")
    if "LogExport.auto(app, true, true)" not in read(J / "LauncherActivity.java") or "(zip ? zipSaid(context, data) : \"\")" not in rep or "auto(context, all, false)" not in rep:
        bad.append("the zip is not the launcher's and the button's alone")
    for x in bad:
        print("FAIL " + x)
    print("test_recorder: %s" % ("FAILED" if bad else "PASS"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
