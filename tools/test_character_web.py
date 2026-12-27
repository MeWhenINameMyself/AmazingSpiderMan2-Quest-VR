# 1.0.1 (item 87): the webs' colour by character (Venom's black): builds tests/character_web_test.cpp (vr/character_web.h and
# overlay.cpp's own web shader on ANGLE, as tools/test_warp_webs.py finds it) and checks the wiring (tasm2vr.cpp, settings, menus,
# the table's words). Usage: python -I tools/test_character_web.py [sheet.ppm]     Exit 0 when all holds.
import importlib.util, os, re, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wiring():
    bad = []
    read = lambda p: (ROOT / p).read_text(encoding="utf8").replace("\r\n", "\n")
    main_cpp, java, table = read("src/native/vr/tasm2vr.cpp"), read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java"), read("assets/roster/characters.txt")
    held, his, drawn = main_cpp.find("ov.silk_rgb = g_web_colour.step("), main_cpp.find("const SilkLook silk = silk_look(ov.silk_rgb, other, other ? who->web"), main_cpp.find("web_strands(ov.web, webs_drawn, now, ")
    if not 0 < held < his < drawn or "const chars::Character* who = chars::drawn();" not in main_cpp or "ov.silk_rgb = silk.rgb, ov.silk_sheen = silk.sheen;" not in main_cpp:
        bad.append("tasm2vr.cpp: the character's web colour does not reach the picture")
    if '"u_lay"), frame.cable ? 420.0f : 95.0f);' not in read("src/native/vr/overlay.cpp"):
        bad.append("overlay.cpp: a web is not wound as before (95), only the grapple's cable tighter")
    if 'i("web_tint", s.web_tint, 0, 10);' not in read("src/native/vr/settings.cpp") or "int web_tint = 0;" not in read("src/native/vr/settings.h"):
        bad.append("settings: web_tint")
    names = re.search(r"WEB_TINT_NAMES = \{(.*?)\};", java, re.S)
    tints = re.search(r"kWebTints\[\] = \{(.*?)\};", read("src/native/vr/character_web.h"), re.S)
    if not names or not tints or len(re.findall(r'"', names.group(1))) // 2 != len(tints.group(1).split(",")) + 1:
        bad.append("the ten colours: Options.java and character_web.h do not agree")
    if java.count(" WEB_TINT,") != 1:
        bad.append("Options.java: Web colour is not in the menus")
    rows = dict(re.findall(r"^\[([\w-]+)\]\n(.*?)(?=^\[|\Z)", table, re.S | re.M))
    for key in ("venom", "symbiote"):
        w = re.search(r"^web = ([0-9A-Fa-f]{6})$", rows.get(key, ""), re.M)
        if not w or max(bytes.fromhex(w.group(1))) > 0x30:
            bad.append("characters.txt: %s has no black web" % key)
    return bad


def main():
    bad = wiring()
    for b in bad:
        print("FAIL " + b)
    spec = importlib.util.spec_from_file_location("gl_stereo_tools", ROOT / "tools/test_gl_stereo.py")
    gs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gs)
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        sys.exit("test_character_web: no ANGLE or GLES headers here")
    out = ROOT / "build/tests/character_web"
    inc = out / "gles_include"
    inc.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, inc / d, dirs_exist_ok=True)
    khr = inc / "KHR/khrplatform.h"
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    text = (ROOT / "src/native/vr/overlay.cpp").read_text(encoding="utf8").replace("\r\n", "\n")
    fs = re.search(r'const char\* kWebFs = R"\((.*?)\)";', text, re.S).group(1)
    vs = re.findall(r'const char\* \w+ = R"\((.*?)\)";', text[:text.find("const char* kWebFs")], re.S)[-1]
    old = fs
    for line in ("uniform float u_sheen;", "        float up = max(cos(a), 0.0);", "        wet = max(wet,", "    wet = mix("):
        old, n = re.subn(r"^%s[^\n]*\n" % re.escape(line), "", old, flags=re.M)
        if n != 1: sys.exit("test_character_web: overlay.cpp's web shader has not the line: " + line)
    old = old.replace(", wet = 0.0;", ";").replace(" + u_sheen * wet * vec3(0.62, 0.68, 0.85)", "")
    if "wet" in old or "u_sheen" in old: sys.exit("test_character_web: the shine is not only in its own lines")
    (out / "web_shader.h").write_text('const char* kVs = R"(%s)";\nconst char* kFs = R"(%s)";\nconst char* kOldFs = R"(%s)";\n' % (vs, fs, old), encoding="utf8")
    libs = [gs.import_library(angle / d, out) for d in gs.DLLS]
    exe = out / "character_web_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES",
           "-I", str(ROOT / "src/native"), "-I", str(out), "-isystem", str(inc), str(ROOT / "tests/character_web_test.cpp"), *map(str, libs), "-o", str(exe)]
    if subprocess.run(cmd).returncode:
        sys.exit("test_character_web: the build failed")
    env = dict(os.environ, PATH=str(angle) + os.pathsep + os.environ.get("PATH", ""))
    code = subprocess.run([str(exe), *sys.argv[1:2]], env=env, timeout=170).returncode
    print("test_character_web: %s" % ("PASS" if code == 0 and not bad else "FAILED"))
    sys.exit(1 if code or bad else 0)


if __name__ == "__main__":
    main()
