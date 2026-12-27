# 1.0.1 (item 11): climbing a web by the web trigger: tests/web_climb_test.cpp (vr/web_climb.h with the real motion.cpp) and how
# tasm2vr.cpp uses it.  Usage: python -I tools/test_web_climb.py     Exit 0 when every check holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def body(src, head):
    i = src.find(head)
    j = src.find("\n}\n", i)
    return src[i:j] if i >= 0 and j > i else ""


def wiring():
    bad = []
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    pulled, hands = body(src, "void phys_webs_pulled("), body(src, "void phys_web_hands(")
    for where, text, want, why in (
            ("phys_webs_pulled", pulled, "if (!hand_over(h)) {", "a web let go with the other hand on it is not handed over"),
            ("phys_webs_pulled", pulled, "!web_climb::keeps(p.by_trigger, g_grip_now[h], g_trig_now[h])) &&\n            !hand_over(h)",
             "a web held from the other hand drops when that hand lets go, or is not kept by its trigger"),
            ("phys_web_hands", hands, "t.by_trigger ? web_climb::keeps(true, g_grip_now[h], g_trig_now[h]) : closed",
             "a web taken by the trigger is not held by it"),
            ("phys_web_hands", hands, "mev.web_take[h] && can && hands", "the trigger's pull takes no web"),
            ("phys_web_hands", hands, "g_web_climb.takes(h, lie, now)", "the rule is not asked"),
            ("tasm2vr.cpp", src, "in.web_at[h] = g_take[h].may;", "the motion is not told that a hand is on the web")):
        if want not in text:
            bad.append(where + ": " + why)
    motion = (ROOT / "src/native/vr/motion.cpp").read_text(encoding="utf8")
    if not re.search(r"in\.web_at\[h\] && trig\[h\] > 0\.55f && !m_trig_spent\[h\]", motion):
        bad.append("motion.cpp: a pull on the web is no hold of it")
    # 1.0.1 (item 53, review86): the hint never tells him to climb his web once he took hold of it himself
    if "g_teach.web_taken = true;" not in hands or not re.search(
            r"g_teach\.swings >= 5 && !g_teach\.web_taken\)\s*\{\s*g_menu\.hint\(\"hint_web_climb_101\"", src):
        bad.append("tasm2vr.cpp: the web-climb hint shows after he already took hold of his web")
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    if not re.search(r"^Climb a web \|.*trigger", controls, re.M):
        bad.append("assets/controls.txt: Climb a web does not tell the trigger")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_climb: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_climb_test.exe"
    r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
                        "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
                        str(ROOT / "tests/web_climb_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)])
    if r.returncode != 0:
        sys.exit("test_web_climb: the build failed")
    failed = subprocess.run([str(exe)]).returncode != 0
    bad = wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    print("test_web_climb: %s" % ("FAILED" if failed or bad else "every check holds"))
    sys.exit(1 if failed or bad else 0)


if __name__ == "__main__":
    main()
