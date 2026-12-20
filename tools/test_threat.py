# Builds tests/threat_feel_test.cpp (vr/threat_feel.h: the warning and the blows felt on their side, option
# haptic_direction) for the PC and runs it, then checks that its option is the same one in the launcher and in the
# headset, on by default, and told of in the texts.
# Usage: python -I tools/test_threat.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
KEY = "haptic_direction"


def option_checks():
    """What is wrong with the option's wiring (nothing: an empty list)."""
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s",(.*?)\);' % KEY, java, re.S)
    if not m:
        return ["Options.java has no option " + KEY]
    if m.group(2) != "HANDS":
        bad.append("its page is " + m.group(2))
    if not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO$', m.group(3).strip()):
        bad.append("Options.java: not an On/Off option of the VR settings, on by default")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or m.group(1) not in re.split(r"[\s,]+", every.group(1)):
        bad.append("Options.java: not in ALL (the launcher and the headset would not show it)")
    if not re.search(r"^\s*bool %s = true;" % KEY, (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8"), re.M):
        bad.append("settings.h: no bool %s = true" % KEY)
    if 'b("%s", s.%s);' % (KEY, KEY) not in (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp does not read it")
    for name, want in (("controls.txt", "Feel where it comes from | "),
                       ("hints.txt", "Feel where it comes from (VR options, "), ("whats_new.txt", "Feel where it comes from (")):
        if want not in (ROOT / "assets" / name).read_text(encoding="utf8"):
            bad.append("assets/%s does not tell of it: %r" % (name, want))
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_threat: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "threat_feel_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), str(ROOT / "tests/threat_feel_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_threat: the build failed")
    bad = option_checks()
    for b in bad:
        print("FAIL: " + b, flush=True)
    code = subprocess.run([str(exe)]).returncode
    sys.exit(code if code != 0 else 1 if bad else 0)


if __name__ == "__main__":
    main()
