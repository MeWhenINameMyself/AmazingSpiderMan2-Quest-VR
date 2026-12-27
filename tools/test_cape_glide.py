# 1.0.1 (item 104): Batman glides on his own cape: tests/cape_glide_test.cpp (claims.h CapeStart, vr/glide_play.inl as it is with
# vr/glide_flight.h), its wiring, and mutations.   Usage: python -I tools/test_cape_glide.py [quick]     Exit 0 when every case holds.
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JNI = """#pragma once
typedef int jint;
typedef float jfloat;
typedef void* jclass;
typedef void* jmethodID;
struct JavaVM;
struct JNIEnv {
    void CallStaticVoidMethod(jclass, jmethodID, jfloat, jfloat) {}
    bool ExceptionCheck() { return false; }
    void ExceptionClear() {}
};
"""


def text(p):
    return (ROOT / p).read_text(encoding="utf-8").replace("\r\n", "\n")


def run(tag, changed=None):
    """(exit code or None, what it said) with `changed` {file: text} in place of the tree's own."""
    d = ROOT / "build/tests" / ("cape_glide_" + tag)
    (d / "vr").mkdir(parents=True, exist_ok=True)
    for name in ("claims.h", "glide_flight.h"):
        (d / "vr" / name).write_text((changed or {}).get(name) or text("src/native/vr/" + name), encoding="utf-8", newline="\n")
    (d / "glide_play_inl.h").write_text((changed or {}).get("glide_play.inl") or text("src/native/vr/glide_play.inl"), encoding="utf-8", newline="\n")
    (d / "jni.h").write_text(JNI, encoding="utf-8")
    exe = d / "t.exe"
    c = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers", "-Wno-missing-braces", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS",
                        '-DTVR_GLIDE_INL="glide_play_inl.h"', "-I", str(d), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests"), str(ROOT / "tests/cape_glide_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace")
    if c.returncode:
        return None, c.stderr[:4000]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, c.stderr[:2000] + r.stdout


def wired():
    tasm, drive, motion, claims, gun, told = (text("src/native/vr/" + n) for n in ("tasm2vr.cpp", "swing_drive.cpp", "motion.cpp", "claims_play.inl", "grapple_play.inl", "play_told.inl"))
    java, sets, texts = text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), text("src/native/vr/settings.cpp"), text("assets/controls.txt")
    order = [tasm.find(x) for x in ("        claims_frame(in, fi);", "        glide_frame(in, fi, cam, now, dt);", "in.fist_shoots[h] = g_cape_fist[h];", "        cape_play(in, now);", "        mev = gamepad(env, *fg, in);")]
    checks = {
        "asked after today's claims, its fists told to the motion before the motion's frame": min(order) > 0 and order == sorted(order),
        "his option: On, in the launcher, in its list, in the headset's settings": re.search(r'CAPE_GLIDE = new Option\(SWINGING, "cape_glide",.*?Store\.VR, "1"', java, re.S) is not None and " CAPE_GLIDE," in java
            and 'b("cape_glide", s.cape_glide);' in sets and "bool cape_glide = true;" in text("src/native/vr/settings.h"),
        "the drive flies him with his cape's numbers": "in.wing = ask.cape ? glide::kCape : glide::kArms;" in drive,
        "a trigger in the fist that held it shoots": "(body && m_hand[h].fist && !in.fist_shoots[h])" in motion and "f.fist = g_motion.fist(h) && !g_cape_fist[h];" in claims and "(!g_motion.fist(h) || g_cape_fist[h])" in gun,
        "a glide asked for and not given is told": "no cape glide: his arms" in told and "Cape::no(b, reach, now - s_air)" in told,
        "his controls say how": "his cape" in texts.lower() or "your cape" in texts.lower(),
    }
    for name, ok in checks.items():
        if not ok:
            print("FAIL  " + name)
    print("test_cape_glide: %d places it is wired at, %d missing" % (len(checks), sum(not ok for ok in checks.values())))
    return all(checks.values())


MUT = [("claims.h", "one fist is enough", "if (l.grip < kGripShut || r.grip < kGripShut) n |= kNoFist;", "if (l.grip < kGripShut && r.grip < kGripShut) n |= kNoFist;"),
       ("claims.h", "no width asked", "if (l.at.side > -w || r.at.side < w) n |= kNoWide;", ""),
       ("claims.h", "any height", "if (std::fmax(l.at.up, r.at.up) > kHigh || std::fmin(l.at.up, r.at.up) < kLow) n |= kNoHigh;", ""),
       ("claims.h", "a jump is a fall", "(!b.air || air_for < kFalls ? kNoFall : 0)", "(!b.air ? kNoFall : 0)"),
       ("claims.h", "no rest after a wall", " || b.now < rest_until) return since = -1, false;", ") return since = -1, false;"),
       ("claims.h", "a lost hand at once", "if (b.now - lost_since[h] > kLost) return 6;", "return 6;"),
       ("claims.h", "a trigger is nothing", "if (k.trigger > kTrigEasy) return 3 + h;", ""),
       ("claims.h", "folded arms are nothing", "< kApart ? 5 : 0", "< -9 ? 5 : 0"),
       ("glide_play.inl", "Off is On", "const bool caped = g_grapple && g_settings.cape_glide;", "const bool caped = g_grapple;"),
       ("glide_play.inl", "both glides", "if (!may || caped) s_start.clear();", "if (!may) s_start.clear();"),
       ("glide_play.inl", "the arms' numbers", "g_drive.cape = g_cape_glides;", "g_drive.cape = false;"),
       ("glide_play.inl", "the cape not told", "l.held = g_cape_glides;", ""),
       ("glide_play.inl", "the shut fist shoots nothing", "(g_cape_fist[h] && b.hand[h].trigger > 0.2f)", "false"),
       ("glide_play.inl", "fists that shake him", "if (g_cape_glides) g_drive.glide_bank = glide::soft(", "if (false) g_drive.glide_bank = glide::soft("),
       ("glide_play.inl", "it falls unheard", "g_cape_says = 2;", ""), ("glide_play.inl", "his eyes always see it", "l.unseen = glx::cape::out_of_sight(", "l.unseen = false && glx::cape::out_of_sight("),
       ("glide_play.inl", "a net of web", "const bool want = !g_grapple && ", "const bool want = "),
       ("glide_flight.h", "no buzz as it fills", "fills = 0.42f *", "fills = 0.0f *"),
       ("glide_flight.h", "it sinks as his arms do", "constexpr Wing kCape{14.0f, 0.24f,", "constexpr Wing kCape{14.0f, 0.10f,")]


def mutate(k):
    name, what, a, b = MUT[k]
    t = text("src/native/vr/" + name)
    if t.count(a) != 1:
        return "%s: %d times there: %s" % (what, t.count(a), a[:70])
    code, said = run("m%d" % k, {name: t.replace(a, b)})
    return "%s: NOT FOUND" % what if code == 0 else "%s: does not build: %s" % (what, said[:300]) if code is None else None


if __name__ == "__main__":
    ok = wired()
    code, said = run("now")
    print(said.strip()[-5000:])
    ok = ok and code == 0
    if ok and len(sys.argv) < 2:
        with ThreadPoolExecutor(2) as ex:
            left = [x for x in ex.map(mutate, range(len(MUT))) if x]
        print("%d of %d breakages found" % (len(MUT) - len(left), len(MUT)))
        for x in left:
            print("FAIL  " + x)
        ok = not left
    print("test_cape_glide: %s" % ("PASS" if ok else "FAILED"))
    sys.exit(0 if ok else 1)
