# TASM2 Quest VR 1.0.1 (items 70, 76, 82): the one VR menu on the PC: the very Java of the headset's menu drawn with java.awt and
# driven as the game drives it (tests/MenuPagesTest.java says what it checks); its pictures in build/tests/menu_pages/pictures.
# Then the sources: the launcher and the headset are built from the one table (Pages.java), the lists from Tables.java, and
# the numbers of the game's side's buttons are the same in Java and in C++ (vr/menu_link.h).
# Usage: python -I tools/test_menu_pages.py [tree]     (tree: the sources to check; this tree by default)  Exit 0: all hold.
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ROOT = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else HERE
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what)


def run_java():
    out = HERE / "build/tests/menu_pages"
    shutil.rmtree(out, ignore_errors=True)
    for d in ("classes", "work", "pictures"):
        (out / d).mkdir(parents=True)
    src = [JAVA / (n + ".java") for n in ("InGameOptions", "Pages", "Tables", "Options", "Mods", "Etc", "MusicImport")]
    config = (JAVA / "Config.java").read_text(encoding="utf8")
    counted, n = re.subn(r"\b(\w+)\.renameTo\((\w+)\)", r"MenuPagesTest.replace(\1, \2)", config)
    ok(n >= 2, "Config.java's renames are the test's (Windows refuses one over an open file, Android never)")
    (out / "work/Config.java").write_text(counted, encoding="utf8")
    src.append(out / "work/Config.java")
    # 1.0.1: the title's version: the real Updater.shown, without the rest of that class (downloads, installs)
    shown = re.search(r"    static String shown\(String version\) \{.*?\n    \}\r?\n", (JAVA / "Updater.java").read_text(encoding="utf8"), re.S).group(0)
    (out / "work/Updater.java").write_text("package io.github.moistman42069.tasm2revr.vr;\nfinal class Updater {\n" + shown +
        "    static String version(android.content.Context c) {\n        return \"" + (HERE / "VERSION").read_text(encoding="utf8").strip() + "\";\n    }\n}\n", encoding="utf8")
    src.append(out / "work/Updater.java")
    src += sorted((HERE / "tests/android_draw").rglob("*.java")) + [HERE / "tests/MenuPagesTest.java"]
    r = subprocess.run([str(JDK / "bin/javac.exe"), "-encoding", "UTF-8", "-nowarn", "-d", str(out / "classes")] + [str(s) for s in src],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        return 1
    r = subprocess.run([str(JDK / "bin/java.exe"), "-Djava.awt.headless=true", "-cp", str(out / "classes"),
                        "io.github.moistman42069.tasm2revr.vr.MenuPagesTest", str(out / "work"), str(ROOT / "assets"), str(out / "pictures")],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120)
    print(r.stdout + r.stderr, end="")
    return r.returncode


ok(run_java() == 0, "the menu itself (MenuPagesTest)")
pages = (JAVA / "Pages.java").read_text(encoding="utf8")
launcher = (JAVA / "LauncherActivity.java").read_text(encoding="utf8")
ok("Pages.shown(false)" in launcher and "Pages.options(optionsPage)" in launcher and "Options.PAGES" not in launcher,
   "the launcher's option pages come from the one table")
ok("Tables.of(this, option.table)" in launcher, "the launcher's lists come from Tables.java")
link = ROOT / "src/native/vr/menu_link.h"
text = link.read_text(encoding="utf8") if link.is_file() else ""
want = {m.group(1): int(m.group(2)) for m in re.finditer(r"\b([A-Z][A-Z_0-9]+) = (\d+)", pages) if int(m.group(2)) >= 10}
for name, number in want.items():
    camel = "k" + "".join(w.capitalize() for w in name.lower().split("_"))
    ok(re.search(r"\b%s = %d\b" % (camel, number), text) is not None, "menu_link.h has %s = %d, as Pages.java's %s" % (camel, number, name))
print("PASS" if not bad else "%d FAILED" % bad)
sys.exit(1 if bad else 0)
