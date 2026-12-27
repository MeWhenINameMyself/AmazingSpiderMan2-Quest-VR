"""1.0.1 (item 59 B): gl/twin_look.h, the smooth cut edges and each eye's own reflections, and their options' wiring.

Builds tests/twin_look_test.cpp, runs its cases (each eye's place read from its matrix), has it write the game's shaders'
twins with them and compiles those with the reference compiler (glslangValidator). The pictures' proof is
tools/test_gl_stereo.py "twin_look" and "smooth_cuts". Usage: python -I tools/test_twin_look.py
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
GLSLANG = Path("C:/RACQuest/toolchain/android/emulator/lib64/vulkan/glslangValidator.exe")
EFFECTS = ROOT / "re/data/x/effects"
if not EFFECTS.is_dir():
    EFFECTS = Path("C:/TASM2Quest/re/data/x/effects")


def text(path):
    return (ROOT / path).read_text(encoding="utf8")


def compiles(path):
    r = subprocess.run([str(GLSLANG), str(path)], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    return r.returncode == 0, (r.stdout + r.stderr).strip()


def wiring():
    bad = []

    def need(where, got, *wants):
        for want in wants:
            if want not in got:
                bad.append("%s: no %s" % (where, want))

    java = text("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    for name, key in (("SMOOTH_CUTS", "smooth_cuts"), ("EYE_REFLECTIONS", "eye_reflections")):
        m = re.search(r'%s = new Option\(VIEW, "%s",(.*?)\);\n' % (name, key), java, re.S)
        if not m or 'Store.VR, "1", ON_OFF, ONE_ZERO' not in m.group(1):
            bad.append("Options.java: no View option %s, On" % key)
        if not re.search(r"List<Option> ALL = Arrays\.asList\((?:(?!\);).)*\b%s\b" % name, java, re.S):
            bad.append("Options.java: %s is not in ALL" % name)
        need("settings.h", text("src/native/vr/settings.h"), "bool %s = true;" % key)
        need("settings.cpp", text("src/native/vr/settings.cpp"), 'b("%s", s.%s);' % (key, key))
    cpp = text("src/native/vr/tasm2vr.cpp")
    need("tasm2vr.cpp", cpp, "g_settings.smooth_cuts != keep.smooth_cuts", "g_settings.eye_reflections != keep.eye_reflections",
         "bool known = g_settings.eye_reflections;", "glx::set_eye_places(known ? place : nullptr);", "1.0.1 picture edges and reflections",
         "glx::sun_map_now(sun_dots, sun_own);", "1.0.1 picture shadows")
    if cpp.count("glx::set_smooth_cuts(g_settings.smooth_cuts);") != 2:
        bad.append("tasm2vr.cpp: smooth_cuts not given at the start and live")
    need("gl_layer.cpp", text("src/native/gl/gl_layer.cpp"), "smooth_cut_twin(fs.text)", "eye_place_twin(vs.text)",
         "p.twin_no_look = true;", "mv_prove_cuts(g_mv.way)")
    for b in bad:
        print("FAIL  " + b)
    return not bad


def main():
    if not wiring():
        sys.exit("test_twin_look: FAIL (the wiring)")
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "twin_look_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"),
           str(ROOT / "tests/twin_look_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("test_twin_look: the build failed")
    work = ROOT / "build/twin-look"
    have = EFFECTS.is_dir() and GLSLANG.is_file()
    r = subprocess.run([str(exe)] + ([str(EFFECTS), str(work)] if have else []), capture_output=True, text=True,
                       stdin=subprocess.DEVNULL)
    print(r.stdout.strip())
    if r.returncode != 0:
        sys.exit("test_twin_look: FAIL (its own cases)")
    if not have:
        print("test_twin_look: no game shaders or no reference compiler here: its own cases only")
        return
    tested = broken = alone = 0
    for f in sorted(work.glob("*.*")):
        if ".base." in f.name:
            continue
        stem = f.name.rsplit(".", 2)[0]
        if not compiles(work / ("%s.base.%s" % (stem, f.suffix[1:])))[0]:
            alone += 1  # (needs the engine's own switches to compile at all)
            continue
        tested += 1
        ok, log = compiles(f)
        if not ok:
            broken += 1
            print("BROKEN %s\n%s" % (f.name, log[:600]))
    print("test_twin_look: %d of the game's twins compile with them, %d do not, %d not compilable alone" % (tested - broken, broken, alone))
    sys.exit(1 if broken or tested < 6 else 0)


if __name__ == "__main__":
    main()
