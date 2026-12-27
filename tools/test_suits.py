# TASM2 Quest VR 1.0.1 (items 69, 106): the suits of the VR menu. Builds tests/suits_test.cpp with the very src/native/vr/suits.cpp
# (small stand-ins for the headers of the runtime) for the PC and runs it, also after a crash and in a game without Revived's two
# rows. Then the sources: the hook, the crash guard, the table in both APKs, the option in both menus; and Revived's own runtime:
# the two suits it adds are the ones assets/suits.txt names by 8 and 9. Then breakages: each must be caught.
# Usage: python -I tools/test_suits.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")

STUBS = {
    "core/host.h": """#pragma once
#include <cstdint>
#include <cstring>
namespace tvr {
struct Cpu { std::uint32_t r[24]; };
using GuestHook = bool (*)(Cpu&);
struct Host { std::uint32_t (*cpu_call)(std::uint32_t, const std::uint32_t*, unsigned long) = nullptr; };
extern Host g_host;
extern std::uint8_t* g_mem;
constexpr std::uint32_t kGameLoadBias = 0x1000000;
inline std::uint32_t* guest_regs(Cpu& c) { return c.r; }
template <typename T> inline T* guest_ptr(std::uint32_t a) { return a == 0 ? nullptr : reinterpret_cast<T*>(g_mem + a); }
}
""",
    "game/guest.h": """#pragma once
#include "core/host.h"
namespace tvr::guest {
inline std::uint32_t read_u32(std::uint32_t a) { return a < 0x10000u ? 0 : *guest_ptr<std::uint32_t>(a); }
}
""",
    "vr/player.h": """#pragma once
#include "core/host.h"
namespace tvr {
inline bool guest_read(std::uint32_t a, void* to, std::uint32_t n) { return a >= 0x10000u && (std::memcpy(to, g_mem + a, n), true); }
}
""",
    "core/crash.h": """#pragma once
#include <string>
namespace tvr { extern bool g_crashed_before; }
namespace tvr::crash {
inline constexpr const char* kPhaseSuitCall = "suit";
struct Phase { explicit Phase(const char*) {} };
inline bool last_crash_in(const char*) { return g_crashed_before; }
}
""",
    "core/log.h": """#pragma once
#include <cstdio>
#include <string>
namespace tvr { extern std::string g_logged; }
#define TVR_SAY(...) do { char t_[600]; std::snprintf(t_, sizeof t_, __VA_ARGS__); std::printf("      | %s\\n", t_); tvr::g_logged += t_; tvr::g_logged += "\\n"; } while (0)
#define LOGI(...) TVR_SAY(__VA_ARGS__)
#define LOGW(...) TVR_SAY(__VA_ARGS__)
#define TVR_LOG_LIMITED(n, level, ...) do { static int s_ = 0; if (s_++ < (n)) TVR_SAY(__VA_ARGS__); } while (0)
""",
}
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what)


def main():
    out = ROOT / "build/tests/suits"
    for name, text in STUBS.items():
        p = out / "stub" / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf8")
    none = subprocess.DEVNULL
    def build(cpp, exe, inc):
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(out / "stub"), "-I", str(inc), "-I",
               str(ROOT / "src/native"), str(ROOT / "tests/suits_test.cpp"), str(cpp), "-o", str(exe)]
        return subprocess.run(cmd, stdin=none, capture_output=True, text=True)
    table = str(ROOT / "assets/suits.txt")
    made = build(ROOT / "src/native/vr/suits.cpp", out / "suits_test.exe", out)
    if made.returncode != 0:
        sys.exit("test_suits: suits_test does not build\n" + made.stderr[:3000])
    for how in ([], ["eight"], ["crashed"]):
        ok(subprocess.run([str(out / "suits_test.exe"), table] + how, stdin=none).returncode == 0, "suits_test " + " ".join(how))
    # breakages of the sources, each caught by a run
    breaks = (
            ("suits.cpp", "!suit_row_there([](std::uint32_t a) { return guest::read_u32(a); }, owner, to)", "false"),
            ("suits.cpp", "        g_shop.store(true, std::memory_order_relaxed);\n", ""),
            ("suits.cpp", "call(kSavePart, &part, 1);", "(void)part;"),
            ("suits.h", "row[0] < '0' + kGameSuits", "row[0] < '8'"),
            ("suits.h", "if (a.wait != nullptr || !a.feet)", "if (!a.feet)"),
            ("web_colour.h", "i < n && i < 64", "i < 8"))

    def broken(job):
        k, (f, a, b) = job
        d = out / ("bad%d" % k) / "vr"
        d.mkdir(parents=True, exist_ok=True)
        for g in ("suits.h", "suits.cpp", "web_colour.h"):
            t = (ROOT / "src/native/vr" / g).read_text(encoding="utf8")
            if g == f and t.count(a) != 1:
                sys.exit("test_suits: breakage %d: its line is not there once" % k)
            (d / g).write_text(t.replace(a, b) if g == f else t, encoding="utf8")
        exe = d.parent / "t.exe"
        made = build(d / "suits.cpp", exe, d.parent)
        runs = [] if made.returncode else [subprocess.run([str(exe), table] + h, stdin=none, capture_output=True).returncode for h in ([], ["eight"])]
        return (made.returncode == 0 and any(runs), "breakage %d is caught (%s: %s)" % (k, f, a[:50].strip()) + (made.stderr[:300] if made.returncode else ""))

    with ThreadPoolExecutor(3) as pool:
        for good, what in pool.map(broken, enumerate(breaks)):
            ok(good, what)

    read = lambda p: (ROOT / p).read_text(encoding="utf8")  # noqa: E731
    events, crash, build = read("src/native/vr/game_events.cpp"), read("src/native/core/crash.h"), read("tools/build.py")
    ok(re.search(r"push_back\(\{0x52d9b0, \"[^\"]+\", &suit_save_hook, 0xe92d47f0, 0xe3a01b02\}\)", events) is not None, "the hook at 0x52d9b0 is in, its words checked")
    ok("{0x51e794," not in events, "a suit's row by its id (0x51e794) is left to Revived's own hook")
    so = ROOT / "re/bin/libtasm2.so"
    if so.is_file():
        b, t = so.read_bytes(), read("assets/suits.txt")
        ok(all(n in b for n in (b"mc_special_suit_bigtime_mesh.bdae\0", b"mc_special_suit_bagman_mesh.bdae\0", b"BigTime_Spider_suit\0")), "Revived's runtime brings both suits")
        ok(re.search(r"\[bigtime\][^\[]*suit = 8\b", t) is not None and re.search(r"\[bagman\][^\[]*suit = 9\b", t) is not None, "Big Time is 8, Bag-Man 9, as Revived has them")
    step = events[events.index("bool step_hook(Cpu& cpu) {"):]
    ok(step.index("suits_step();") < step.index("swing_drive_step();"), "the suit goes on before anything else of his in the step")
    ok("{kPhaseSuitCall," in crash, "a crash while a suit is put on turns it off for the next run, and the notice says so")
    ok('"src/native/vr/suits.cpp"' in build and '"suits.txt"' in build, "suits.cpp and suits.txt are built in")
    options, cpp, vr = read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), read("src/native/vr/settings.cpp"), read("src/native/vr/tasm2vr.cpp")
    ok('new Option(CHARACTERS, "suit"' in options and 'w("suit", s.suit)' in cpp and "o == SUIT" in options, "the option in both menus, kept by its key, no page's reset takes it")
    ok("suit_frame(env, wait," in vr and vr.index("suit_frame(env, wait,") < vr.index("game_step(env, cls)", vr.index("suit_frame(env, wait,")),
       "asked each frame before the game's step")
    print("PASS" if not bad else "%d FAILED" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
