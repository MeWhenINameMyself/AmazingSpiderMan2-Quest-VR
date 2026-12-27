# TASM2 Quest VR 1.0.1 (item 59 E, reliability; the owner: "no option may ever switch itself off quietly"): a crash inside one
# of the port's own calls into the game turned that feature (Physics swinging, climbing by hand, the Spider-Sense, ...) off
# at EVERY start after it: the record (vr_native_crash.txt) stays in the folder and each start read it again.
# The start's own code (core/crash.cpp, from the last record's reading to install()) is built for the PC as it is and run
# once per start, over a folder of its own, for every guarded call:
#   the first start after the crash: that feature off (and nothing else), told in the headset's words, the option untouched;
#   the second and every later start: on again, the record still there for the launcher's report;
#   a new crash: off for one start again; the marker that cannot be written: never off;
#   a record of an older version, of another build of this version, or of a crash elsewhere: nothing off, ever.
# Usage: python -I tools/test_crash_guard.py     Exit 0 when every case holds.
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")

HARNESS = r"""
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <io.h>
#include <atomic>
#include "core/crash.h"
#define TASM2VR_VERSION "1.0.1"
#define CLOCK_MONOTONIC 1
#define fsync(fd) _commit(fd)
#define fileno(f) _fileno(f)
static int clock_gettime(int, timespec*) { return 0; }
static void logw(const char* fmt, ...) { va_list a; va_start(a, fmt); std::printf("LOG "); std::vprintf(fmt, a); std::printf("\n"); va_end(a); }
#define LOGW(...) logw(__VA_ARGS__)
#define LOGI(...) logw(__VA_ARGS__)
struct Act {};
static int sigaction(int, const void*, Act*) { return 0; }
namespace tvr::crash {
namespace {
constexpr int kNum = 1;
constexpr int kSignals[] = {11};
struct Slot { Act original; } g_slot[1];
std::atomic<bool> g_installed{false};
char g_path[600]; char g_log[600];
char g_build_id[48] = "?";
timespec g_start{};
const char* g_this_build = "?";
void read_build_id() { snprintf(g_build_id, sizeof g_build_id, "%s", g_this_build); }
void reinstall(int) {}
}
@CODE@
}
int main(int argc, char** argv) {
    using namespace tvr::crash;
    g_this_build = argv[2];
    install(argv[1]);
    const char* tags[] = {kPhaseAimCall, kPhaseSceneCall, kPhaseSenseCall, kPhaseSwingCall, kPhaseWebLineCall, kPhaseClimbCall,
                          kPhaseResolution, kPhaseUiSearch, kPhaseHudClips, kPhaseProgramCache, kPhaseCombatFxCall, kPhaseSuitCall,
                          kPhaseMods, kPhaseLeaveCall, kPhaseHurtCall, kPhasePeopleCall, kPhaseSpawnCall, kPhaseTrophyCall};
    if (argc > 3) { std::printf("%s\n", tags[atoi(argv[3])]); return 0; }
    std::printf("OFF");
    for (int i = 0; i < 18; i++) if (last_crash_in(tags[i])) std::printf(" %d", i);
    std::printf("\n");
#ifdef HAS_NOTE
    std::printf("NOTE %s\n", off_note());
#endif
    return 0;
}
"""
KINDS = 18
BUILD, OTHER = "aabbccdd00112233", "99887766ffeeddcc"


def main():
    bad = []
    cpp = (ROOT / "src/native/core/crash.cpp").read_text(encoding="utf8")
    head = (ROOT / "src/native/core/crash.h").read_text(encoding="utf8")
    a, b = cpp.find('static char g_last_phase[512] = "";'), cpp.find("\nvoid interpose(")
    if a < 0 or b < a:
        print("FAIL  crash.cpp: the last record's reading and install() are not found (change this test with them)")
        return 1
    # the record's head as record() writes it
    for want in ('"TASM2 Quest VR: native crash record\\n"', '"TASM2 Quest VR %s, libtasm2.so build %s\\n"',
                 '"the port was: %s\\n"', '"time since the library loaded: %ld.%03ld s; the port\'s frame %ld\\n"'):
        if want not in cpp:
            bad.append(f"crash.cpp record(): no longer writes {want} (this test's record is made the same way)")
    # every phase that something asks last_crash_in for has its words for the player, and the other way round
    asked = set()
    for f in sorted(p for p in (ROOT / "src/native").rglob("*.*") if p.suffix in (".cpp", ".inl")):
        asked |= set(re.findall(r"last_crash_in\((?:crash::)?(kPhase\w+)\)", f.read_text(encoding="utf8", errors="replace")))
    table = re.search(r"kGuarded\[\] = \{(.*?)\n\};", head, re.S)
    told = set(re.findall(r"\{(kPhase\w+),", table.group(1))) if table else set()
    if asked != told:
        bad.append(f"crash.h kGuarded: turned off after a crash but not told: {sorted(asked - told)}; told, never off: "
                   f"{sorted(told - asked)}")
    if len(asked) != KINDS:
        bad.append(f"{len(asked)} guarded calls, this test tries {KINDS}: add the new one to its list")
    vr = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    if "g_menu.tell(crash::off_note());" not in vr:
        bad.append("tasm2vr.cpp: what a crash turned off is not told in the headset")
    tmp = Path(tempfile.mkdtemp(prefix="crash_guard_"))
    try:
        src = tmp / "start.cpp"
        src.write_text(HARNESS.replace("@CODE@", cpp[a:b]), encoding="utf8")
        exe = tmp / "start.exe"
        r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-D_CRT_NONSTDC_NO_DEPRECATE"]
                           + (["-DHAS_NOTE"] if "off_note" in head else [])
                           + ["-I", str(ROOT / "src/native"), str(src), "-o", str(exe)], stdin=subprocess.DEVNULL)
        if r.returncode != 0:
            print("FAIL  the start's code does not build")
            return 1
        spare = tmp / "none"
        spare.mkdir()
        phases = [subprocess.run([str(exe), str(spare), BUILD, str(i)], capture_output=True, text=True,
                                 stdin=subprocess.DEVNULL).stdout.splitlines()[-1] for i in range(KINDS)]

        def start(folder, build=BUILD):
            out = subprocess.run([str(exe), str(folder), build], capture_output=True, text=True, stdin=subprocess.DEVNULL).stdout
            off = [int(x) for x in re.search(r"^OFF(.*)$", out, re.M).group(1).split()]
            note = re.search(r"^NOTE (.*)$", out, re.M)
            return off, note.group(1) if note else "", out

        def crash(folder, phase, version="1.0.1", build=BUILD, ms=12345):
            (folder / "vr_native_crash.txt").write_bytes((
                f"TASM2 Quest VR: native crash record\nTASM2 Quest VR {version}, libtasm2.so build {build}\n"
                f"time since the library loaded: {ms // 1000}.{ms % 1000:03d} s; the port's frame 900\nthread 4242 (GLThread)\n"
                f"the port was: {phase}\nhow it came here: no handler in front of this record\n\nthe fault: SIGSEGV\n").encode())

        for i, phase in enumerate(phases):
            d = tmp / f"k{i}"
            d.mkdir()
            crash(d, phase)
            off, note, out = start(d)
            if off != [i]:
                bad.append(f"call {i}: the start after the crash has off {off}, not [{i}]")
            if not note or "Off this once" not in note or "On again at the next start" not in note:
                bad.append(f"call {i}: not told in the headset: {note!r}")
            if len(note) > 171:  # (a notice shows 7 s at most: no longer than the longest hint there is)
                bad.append(f"call {i}: {len(note)} letters, too long to read in its 7 s: {note!r}")
            for n in (2, 3, 4):
                off, note, out = start(d)
                if off or note:
                    bad.append(f"call {i}: still off at start {n} after the crash: for good ({phase[:60]}...)")
                    break
            if not (d / "vr_native_crash.txt").is_file():
                bad.append(f"call {i}: the record is gone: the launcher's crash report has nothing to read")
            crash(d, phase, ms=99001)  # it crashed again, once it was on again
            if start(d)[0] != [i] or start(d)[0]:
                bad.append(f"call {i}: a second crash: not off for exactly one start")
        swing = phases[3]
        d = tmp / "old"
        d.mkdir()
        for version, build, why in (("1.0.0", OTHER, "of 1.0.0"), ("1.0.1", OTHER, "of another build of 1.0.1"),
                                    ("1.0.10", BUILD, "of 1.0.10")):
            crash(d, swing, version, build)
            if start(d)[0] or start(d)[0]:
                bad.append(f"after an update: a record {why} keeps Physics swinging off")
        crash(d, "the game's step")
        off, note, out = start(d)
        if off or note:
            bad.append("a crash in the game's own step turns something off")
        d = tmp / "ro"
        d.mkdir()
        crash(d, swing)
        (d / "vr_crash_seen.txt").mkdir()  # nothing can be written there
        if any(start(d)[0] for _ in range(3)):
            bad.append("the marker cannot be written: Physics swinging is off at every start (it must stay on)")
        d = tmp / "clean"
        d.mkdir()
        if start(d)[0] or list(d.iterdir()):
            bad.append("no crash: something off, or a file left")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for b in bad:
        print("FAIL ", b)
    print("test_crash_guard:", "FAIL" if bad else f"PASS ({KINDS} guarded calls, off for one start each, told, then on again)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
