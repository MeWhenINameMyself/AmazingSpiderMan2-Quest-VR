# 1.0.1 (item 107): vr/house_shadow.h (tests/house_shadow_test.cpp): what houses hide, counted only. A second reckoning of the rule in Python
# (work75/perf109's, by which the plan was made) on a made-up town and, where the PC has them, on the game's own 486 boxes; what the count
# is wired to; breakages it must notice. Usage: python -I tools/test_house_shadow.py [quick]
import math
import random
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
OWN = Path("C:/TASM2Quest/work75/ghid93/data/lv/level_01.docc")
H = (ROOT / "src/native/vr/house_shadow.h").read_text(encoding="utf8")
C = (ROOT / "src/native/vr/house_count.cpp").read_text(encoding="utf8")


def hit(e, p, b):
    t0, t1 = 0.0, 1.0
    for a in range(3):
        d = p[a] - e[a]
        if abs(d) < 1e-9:
            if e[a] < b[a] or e[a] > b[a + 3]:
                return False
            continue
        u, v = sorted(((b[a] - e[a]) / d, (b[a + 3] - e[a]) / d))
        t0, t1 = max(t0, u), min(t1, v)
        if t0 > t1:
            return False
    return True


def cases(name, boxes, path, places, foot):
    r = random.Random(112)
    out = ["%s %d" % (name, len(boxes))] + [" ".join("%.3f" % v for v in b) for b in boxes]
    done = 0
    while done < places:
        b = r.choice(boxes)
        x, y = (b[0] + b[3]) / 2 + r.uniform(-6000, 6000), (b[1] + b[4]) / 2 + r.uniform(-6000, 6000)
        if any(q[0] - 101 < x < q[3] + 101 and q[1] - 101 < y < q[4] + 101 for q in boxes):
            continue
        done += 1
        e, yaw = (x, y, foot + r.choice((170, 2000, 5000))), r.uniform(-math.pi, math.pi)
        ax, ay = math.cos(yaw), math.sin(yaw)

        def seen(u, v):
            f, s = (u - x) * ax + (v - y) * ay, -(u - x) * ay + (v - y) * ax
            return f > 0 and abs(s) < 1.43 * f

        occ = [q for q in boxes if math.hypot(max(q[0] - x, 0, x - q[3]), max(q[1] - y, 0, y - q[4])) < 40000 and seen((q[0] + q[3]) / 2, (q[1] + q[4]) / 2)]
        occ.sort(key=lambda q: -(q[5] - q[2]) * (q[3] - q[0] + q[4] - q[1]) / (10000 + ((q[0] + q[3]) / 2 - x) ** 2 + ((q[1] + q[4]) / 2 - y) ** 2))
        occ, things = occ[:16], []
        while len(things) < 40:
            u, v, w = x + r.uniform(-20000, 20000), y + r.uniform(-20000, 20000), r.choice((150, 150, 900))
            if seen(u, v):
                t = [float("%.2f" % q) for q in (u - w, v - w, foot, u + w, v + w, foot + 200)]
                hid = any(all(hit(e, (t[i], t[j], t[k]), q) for i in (0, 3) for j in (1, 4) for k in (5, 2)) for q in occ)
                things.append(" ".join("%.2f" % q for q in t) + " %d" % hid)
        out.append("%.4f %.4f %.4f %.7f %.7f %d" % (*e, ax, ay, len(things)))
        out += things
    path.write_text("\n".join(out) + "\n")


def town():
    r, out = random.Random(5), []
    for i in range(14):
        for j in range(14):
            x, y = i * 6000 - 42000, j * 5000 - 35000
            out.append((x + r.uniform(0, 500), y + r.uniform(0, 500), 0, x + r.uniform(2500, 4500), y + r.uniform(2500, 3800), r.uniform(1500, 12000)))
    return out


def own():
    d = OWN.read_bytes()
    n = struct.unpack_from("<I", d, 8)[0]
    out, askew = [], 0
    for i in range(n):
        f = struct.unpack_from("<24f", d, 12 + i * 96)
        c = [f[k * 3:k * 3 + 3] for k in range(8)]
        lo, hi = [min(p[a] for p in c) for a in range(3)], [max(p[a] for p in c) for a in range(3)]
        if any(min(abs(p[a] - lo[a]), abs(p[a] - hi[a])) > 2 for p in c for a in range(3)):
            askew += 1
        else:
            out.append((*lo, *hi))
    return out, n, askew


def build(tag, header, count=None):  # the rule's test; with `count` the test of the game's side
    test = "house_shadow_test" if count is None else "house_count_test"
    d = ROOT / "build/tests" / ("house_" + tag)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    (d / "vr/house_shadow.h").write_text(header, encoding="utf8", newline="\n")
    if count is not None:
        (d / "vr/house_count.cpp").write_text(count, encoding="utf8", newline="\n")
        (d / "jni.h").write_text("#pragma once\ntypedef int jint;\nstruct JavaVM;\nstruct JNIEnv;\n", encoding="utf8")
    exe = d / (test + ".exe")
    r = subprocess.run([str(CLANG), "-std=c++20", "-O2", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(d), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests" / (test + ".cpp")), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if r.returncode or "warning" in r.stderr:
        print(r.stderr[-3000:])
    return exe if r.returncode == 0 else None


def wired():
    def rd(p):
        return (ROOT / p).read_text(encoding="utf8")
    n = "src/native/vr/"
    count, play, tv, ev, sets = rd(n + "house_count.cpp"), rd(n + "house_play.inl"), rd(n + "tasm2vr.cpp"), rd(n + "game_events.cpp"), rd(n + "settings.cpp")
    hook = count[count.index("bool list_hook("):count.index("void frame(")]
    checks = {
        "the hook is set where the game culls its city, and always lets the game go on": '{0x4c2198, "what houses hide (counted)", &house_list_hook, 0xe92d4ff0, 0xe1a08000}' in ev and "return true" not in hook,
        "Off: the hook returns before anything else": re.search(r"list_hook\(Cpu& cpu\) \{\n    if \(!g_on\.load\(std::memory_order_relaxed\)\) return false;", hook) is not None,
        "nothing of the game's is written": "guest_write" not in count and "guest_ptr" not in count and re.search(r"\br\[\d+\]\s*=[^=]", count) is None,
        "it runs with the test recorder's option": "houses::frame(g_settings.test_recorder," in play and 'b("test_recorder", s.test_recorder);' in sets,
        "every frame, before the game's step": "    houses_frame(env, now);" in tv and tv.index("    houses_frame(env, now);") < tv.index("    game_step(env, cls);\n", tv.index("    houses_frame(env, now);")),
        "its Java class is found, its source built": 'vr/HouseFile"' in tv and '"src/native/vr/house_count.cpp"' in rd("tools/build.py"),
    }
    for name, ok in checks.items():
        if not ok:
            print("FAIL  " + name)
    print("test_house_shadow: %d places it is wired at, %d missing" % (len(checks), sum(not v for v in checks.values())))
    return all(checks.values())


BREAK = [
    ("one eye alone", "for (int e = 0; e < 2 && all; e++)", "for (int e = 0; e < 1 && all; e++)"),
    ("one corner is enough", "for (int k = 0; k < 8 && all; k++) all = behind(b,", "for (int k = 0; k < 1 && all; k++) all = behind(b,"),
    ("his way left out", "thing.lo - P{grown, grown, grown}, hi = thing.hi + P{grown, grown, grown}", "thing.lo, hi = thing.hi + P{0 * grown, 0, 0}"),
    ("beyond the thing, too", "float from = 0, to = 1;\n", "float from = 0, to = 9;\n"),
    ("a house he stands in", " || holds(b, l.eye[0], kClear) || holds(b, l.eye[1], kClear)) continue;", ") continue;"),
    ("houses behind his back", "if (before <= 0 || beside > 1.43f * before) continue;", "(void)beside;"),
    ("not the biggest", "size[static_cast<std::size_t>(k - 1)] < s; k--", "size[static_cast<std::size_t>(k - 1)] > s; k--"),
    ("askew ones read as straight", "if (along && seen == 255) out.push_back(b);", "if (seen <= 255) out.push_back(b);"),
    ("no look at the file's size", " || n != 12 + std::size_t{many} * 96", " || n < 12"),
    ("what is out of the picture counted", "if (!in_picture(p, t.box)) continue;", "(void)p;"),
    ("a plane the wrong way round", "p[0] * (p[0] < 0 ? b.hi.x : b.lo.x)", "p[0] * (p[0] < 0 ? b.lo.x : b.hi.x)"),
    ("each half a picture of its own", "if (picture != now_) next(picture, l);", "next(picture, l);"),
    ("looked at in every picture", "|| picture >= looked_at_ + kEvery ||", "|| picture > looked_at_ ||"),
    ("never looked at again", "again_ = looked_at_ >= 0 && picture == looked_at_ + kBack;", "again_ = false;"),
    ("put elsewhere is a way", "if (way_ > 400) way_ = 0, known_ = 1;", "if (way_ > 1e9f) way_ = 0;"),
    ("the old list not looked at", "} else if (known_ > 2 && hidden(old_,", "} else if (known_ > 9 && hidden(old_,"),
]
BREAK_C = [
    ("Off does not hold", "if (!g_on.load(std::memory_order_relaxed)) return false;", ""),
    ("the first plane read as the second", "std::copy(f + 3, f + 7, p.far_)", "std::copy(f + 7, f + 11, p.far_)"),
    ("another camera's list is his", "if (w[3] != node + kNodePlanes && std::memcmp(f, main, sizeof main) != 0) return void(g_others++);", "(void)main;"),
    ("a copy of the main camera's is another", " && std::memcmp(f, main, sizeof main) != 0) return", ") return"),
    ("the node a word further", "kCamNode = 0x38", "kCamNode = 0x3c"),
    ("a list that is none is followed", " || (w[1] - w[0]) / sizeof(Thing) > kMostThings) return void(g_count.told.strange++)", ") return void(g_count.told.strange++)"),
    ("one line only", "    g_count.told = Told{}, g_lists = g_others = g_unread = 0, g_draws = 0, g_draws_n = 0;\n}", "}"),
    ("each picture the same number", "g_picture.fetch_add(1, std::memory_order_relaxed);", ""),
]

if __name__ == "__main__":
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    files = [out / "house_cases_town.txt"]
    cases("made-up-town", town(), files[0], 120, 0)
    ok = True
    if OWN.is_file():
        boxes, n, askew = own()
        files.append(out / "house_cases_own.txt")
        cases("the-game's-own-houses", boxes, files[1], 120, sorted(b[2] for b in boxes)[len(boxes) // 2])
        why = "%d in the file, %d askew" % (n, askew)
        ok = (n, askew) == (486, 7)
        print("%s  the game's own houses: %s" % ("ok  " if ok else "FAIL", why))
    exe = build("now", H)
    ok = wired() and exe is not None and subprocess.run([str(exe)] + [str(f) for f in files], stdin=subprocess.DEVNULL).returncode == 0 and ok
    exe = build("now", H, C)
    ok = exe is not None and subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0 and ok
    if "quick" not in sys.argv[1:]:
        missed = 0
        for i, (name, a, b) in enumerate(BREAK):
            if H.count(a) != 1:
                print("FAIL  the breakage '%s' finds its place %d times" % (name, H.count(a)))
                missed += 1
                continue
            e = build("broken", H.replace(a, b))
            r = None if e is None else subprocess.run([str(e)] + [str(f) for f in files], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120)
            first = "" if r is None else next((q[6:110] for q in r.stdout.splitlines() if q.startswith("FAIL")), "" if r.returncode in (0, 1) else "it crashes")
            if r is None or not first:
                missed += 1
            print("%s  %s: %s" % ("found " if first else "MISSED", name, first or ("it does not build" if r is None else "nothing noticed")))
        for name, a, b in BREAK_C:
            e = build("broken", H, C.replace(a, b)) if C.count(a) == 1 else None
            r = None if e is None else subprocess.run([str(e)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120)
            first = "" if r is None else next((q[6:110] for q in r.stdout.splitlines() if q.startswith("FAIL")), "" if r.returncode in (0, 1) else "it crashes")
            missed += not first
            print("%s  %s: %s" % ("found " if first else "MISSED", name, first or "its place or its build is wrong, or nothing noticed"))
        print("test_house_shadow: %d of %d breakages found" % (len(BREAK) + len(BREAK_C) - missed, len(BREAK) + len(BREAK_C)))
        ok = ok and missed == 0
    print("test_house_shadow: %s%s" % ("PASS" if ok else "FAILED", "" if OWN.is_file() else " (the game's own houses are not on this PC: the made-up town alone)"))
    sys.exit(0 if ok else 1)
