# Builds tests/phone_test.cpp + src/native/vr/phone.cpp (its mesh, its hold, the fingers round it; no GL) for the PC and
# runs it (his own hand's tables and finger_points are cut out of src/native/vr/overlay.cpp, so the fingers checked are
# the ones drawn), checks that the phone's numbers agree between the native side and PhoneUi.java, then runs
# tests/PhoneJavaTest.java (the music player's order, the synthesized sounds) with the build's JDK (JDK17 overrides).
# Usage: python -I tools/test_phone.py     Exit 0 when every case holds.
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"


def java_test(out):
    classes = out / "phone_java"
    classes.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(classes), str(JAVA / "MusicQueue.java"), str(JAVA / "SfxSynth.java"),
                        str(ROOT / "tests/PhoneJavaTest.java")])
    if r.returncode != 0:
        sys.exit("test_phone: the Java test's build failed")
    return subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(classes),
                           "io.github.moistman42069.tasm2revr.vr.PhoneJavaTest"]).returncode


def his_fingers(out):
    """kHis .. finger_points of overlay.cpp, as an include for the test."""
    src = (ROOT / "src/native/vr/overlay.cpp").read_text(encoding="utf8")
    a, b = src.find("constexpr Vec3 kHis[5][4] = {"), src.find("// The middle of his palm (the hand's frame)")
    if a < 0 or b < a or "void finger_points(" not in src[a:b]:
        sys.exit("test_phone: overlay.cpp no longer has kHis .. finger_points where this looks for them")
    (out / "his_fingers.inc").write_text(src[a:b], encoding="utf8")


def same_numbers():
    """The screen's size, the camera's place on it and the answer bits: the same in phone.h / tasm2vr.cpp and PhoneUi."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    native = (ROOT / "src/native/vr/phone.h").read_text(encoding="utf8") + \
        (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    bad = 0
    for j, n in (("WIDTH", "kPhoneScreenW"), ("HEIGHT", "kPhoneScreenH"), ("CAM_TOP", "kPhoneCamTop"),
                 ("CAM_HEIGHT", "kPhoneCamHeight"), ("REDRAW", "kPhRedraw"), ("CLICK", "kPhClick"),
                 ("CLOSE", "kPhClose"), ("GAME", "kPhGame"), ("VR_MENU", "kPhVrMenu"), ("SETTINGS_CHANGED", "kPhSettings"),
                 ("CAMERA", "kPhCamera"), ("SHUTTER", "kPhShutter"), ("FLIP", "kPhFlip"), ("GAME_CLOSE", "kPhGameClose")):
        a = re.search(r"\b%s = (\d+)\b" % j, java)
        b = re.search(r"\b%s = (\d+)\b" % n, native)
        if not a or not b or a.group(1) != b.group(1):
            print("FAIL: PhoneUi.%s is %s, the native side's %s is %s" % (j, a and a.group(1), n, b and b.group(1)))
            bad += 1
    return bad


def flip_by_button_only():
    """0.6.5 (the owner): the Camera's lens flips only by its button on the glass (a finger's tap or the pointer),
    never by a stick: navigate() never calls flip(), the button is a hit that does, no stick click goes to the phone."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    native = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    bad = 0
    a = java.find("private static int navigate(int nav) {")
    b = java.find("\n    }\n", a)
    if a < 0 or b < 0 or "flip()" in java[a:b] or "NAV_FLIP" in java:
        print("FAIL: a stick still flips the Camera's lens (PhoneUi.navigate / NAV_FLIP)")
        bad += 1
    if "case A_FLIP:\n                return flip();" not in java or "A_FLIP, 0, false));" not in java:
        print("FAIL: the Camera's flip button (A_FLIP) is not a hit that flips the lens")
        bad += 1
    a = native.find("void phone_screen_frame(")
    b = native.find("\n}\n", a)
    if a < 0 or b < 0 or "_click" in native[a:b] or "kPhoneNavFlip" in native:
        print("FAIL: the phone still reads a stick click (phone_screen_frame)")
        bad += 1
    print("flip by the button only: %s" % ("ok" if bad == 0 else "FAILED"))
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_phone: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    his_fingers(out)
    exe = out / "phone_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_PHONE_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), "-I", str(out), str(ROOT / "tests/phone_test.cpp"), str(ROOT / "src/native/vr/phone.cpp"),
           "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_phone: the build failed")
    code = subprocess.run([str(exe)]).returncode
    sys.exit(java_test(out) or code or same_numbers() or flip_by_button_only())


if __name__ == "__main__":
    main()
