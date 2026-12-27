# Builds a test of tests/ with its own copies of some sources of src/native (mutations) against tests/people_game.h: a clock the test
# moves, a jni.h of nothing. For tools/test_enemy_hurt.py and tools/test_people_hold.py.
import subprocess
from pathlib import Path

CLOCK = """#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <vector>
extern double g_test_time;
namespace std::chrono {
struct tvr_test_clock {
    static time_point<system_clock, duration<double>> now() {
        return time_point<system_clock, duration<double>>(duration<double>(g_test_time));
    }
};
}
#define steady_clock tvr_test_clock
"""


_objects = {}  # this run's: (source, its text, flags) -> [({header of ours: its text}, object)]: a mutation compiles only what it changes


def _object(d, path, text, headers, flags):
    for used, obj in _objects.setdefault((path.name, text, tuple(flags)), []):
        if all(headers.get(h) == t for h, t in used.items()): return obj, ""
    n = sum(len(v) for v in _objects.values())
    obj, deps = d / ("%s_%d.obj" % (path.stem, n)), d / (path.stem + ".d")
    c = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        "-Wno-missing-braces", "-Wno-missing-field-initializers", "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(d)] + flags +
                       ["-include", str(d / "clock.h"), "-MD", "-MF", str(deps), "-c", str(path), "-o", str(obj)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode: return None, c.stderr[:3000]
    seen = deps.read_text(encoding="utf-8", errors="replace").replace("\\", "/")
    mine = str(d).replace("\\", "/")
    _objects[(path.name, text, tuple(flags))].append(({h: t for h, t in headers.items() if mine + "/" + h in seen}, obj))
    return obj, ""


def build_game(root, test, sources, tag, more=()):
    """(exe, "") or (None, why). `sources`: {path under src/native: its text for this build}"""
    d = Path(root) / "build/tests" / tag
    (d / "src").mkdir(parents=True, exist_ok=True)
    (d / "jni.h").write_text("#pragma once\ntypedef int jint;\nstruct JavaVM;\nstruct JNIEnv;\n", encoding="utf-8")
    (d / "clock.h").write_text(CLOCK, encoding="utf-8")
    files, headers = [], {n: t for n, t in sources.items() if n.endswith(".h")}
    for name, text in sources.items():
        p = d / name if name.endswith(".h") else d / "src" / name.replace("/", "_")
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8", newline="\n")
        if not name.endswith(".h"): files.append((p, text))
    exe, objects = d / (test + ".exe"), []
    main = Path(root) / "tests" / (test + ".cpp")
    for p, text in [(main, main.read_text(encoding="utf-8"))] + files:
        obj, why = _object(d, p, text, headers, ["-I", str(Path(root) / "src/native"), "-I", str(Path(root) / "src/native/xr")] + list(more))
        if obj is None: return None, why
        objects.append(str(obj))
    c = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe"] + objects + ["-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    return (None, c.stderr[:3000]) if c.returncode else (exe, "")
