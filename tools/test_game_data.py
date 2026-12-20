# The launcher's side of a release's two APKs (full and update), on the PC: tests/GameDataTest.java runs GameFiles.java
# and UpdatePolicy.java (the JDK of the build; JDK17 overrides), then the sources are checked: tools/build.py and the
# launcher name the same files, and no way to start the game goes past the data's check.
# Usage: python -I tools/test_game_data.py     Exit 0 when every case holds.
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what)


def java_test():
    out = ROOT / "build/tests/game_data"
    shutil.rmtree(out, ignore_errors=True)
    for d in ("classes", "work"):
        (out / d).mkdir(parents=True)
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(out / "classes"), str(JAVA / "GameFiles.java"), str(JAVA / "UpdatePolicy.java"),
                        str(ROOT / "tests/GameDataTest.java")])
    if r.returncode != 0:
        sys.exit("test_game_data: the Java test's build failed")
    return subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(out / "classes"),
                           "io.github.moistman42069.tasm2revr.vr.GameDataTest", str(out / "work")]).returncode


def read(p):
    return p.read_text(encoding="utf8")


def method(text, head):
    """The body of the one method whose declaration holds `head`."""
    a = text.find(head)
    b = text.find("\n    }\n", a)
    if a < 0 or b < 0 or text.count(head) != 1:
        sys.exit("test_game_data: no single %s" % head)
    return text[a:b]


def same_names():
    files, policy, build = read(JAVA / "GameFiles.java"), read(JAVA / "UpdatePolicy.java"), read(ROOT / "tools/build.py")
    patch = re.search(r'String PATCH = "([^"]+)"', files).group(1)
    names = re.search(r"NAMES = \{(.*?)\};", files, re.S).group(1).replace("{PATCH,", '{"%s",' % patch)
    ours = re.findall(r'\{"([^"]+)", "([^"]+)"\}', names)
    theirs = eval(re.search(r"GAME_DATA = (\[.*?\])", build).group(1),
                  {"PATCH_OBB": re.search(r'PATCH_OBB = "([^"]+)"', build).group(1)})
    ok(["assets/" + a for a, _ in ours] == theirs and len(ours) == 3, "GameFiles.java and build.py know the same data files")
    left = re.findall(r'"([^"]+)"', re.search(r"UPDATE_LEAVES_OUT = \[(.*?)\]", build).group(1))
    ok(sorted(left + ["assets/" + patch]) == sorted(theirs), "the update APK leaves out all of it but patch.obb")
    ok("assets/" + re.search(r'String LIST = "([^"]+)"', files).group(1) ==
       re.search(r'GAME_DATA_LIST = "([^"]+)"', build).group(1), "the list is written where it is read")
    ok('f"TASM2QuestVR-{ver_name}.apk"' in build and 'full.stem + "-update.apk"' in build
       and '"TASM2QuestVR-" + tag.substring(1) + ".apk"' in policy and '+ "-update.apk"' in policy,
       "the updater looks for the files build.py makes")
    setup = ROOT / "build/smali-src/smali_classes2/com/redmemories/asm2/SetupActivity.smali"
    if setup.is_file():
        pairs = re.findall(r'const-string v1, "(obb/[^"]+)"\s+const-string v2, "([^"]+)"', read(setup))
        ok([(a, b.replace("com.redmemories.amazingspiderman2", "%s")) for a, b in pairs] == ours,
           "and they are SetupActivity's own (its smali)")


def every_start():
    """Play, and a start past the launcher: both look at the data first."""
    launcher, hooks, build = read(JAVA / "LauncherActivity.java"), read(JAVA / "GameHooks.java"), read(ROOT / "tools/build.py")
    all_java = {p.name: read(p) for p in JAVA.glob("*.java")}
    ok([n for n, t in sorted(all_java.items()) if '"com.redmemories.asm2.SetupActivity"' in t] == ["LauncherActivity.java"]
       and '"com.redmemories.asm2.SetupActivity"' in method(launcher, "private void startGame()"),
       "only the launcher's startGame() starts the game")
    prepare = method(launcher, "private void prepareData()")
    ok(launcher.count("startGame();") == 1 and "startGame();" in prepare, "startGame() is called by prepareData() alone")
    thread, after = prepare.find("new Thread("), prepare.find("if (problem == null)")
    ok(0 < thread < prepare.find("GameData.prepare(app)") < prepare.find("handler.post(() ->") < after <
       prepare.find("startGame();"), "prepareData(): the data off the UI thread, the game only when nothing is wrong")
    ok("prepareData();" in method(launcher, "private void play()")
       and "prepareData();" in method(launcher, "private void waitForGameToEnd(")
       and method(launcher, "private void play()").find("if (starting) {") < 60, "Play goes through it, once at a time")
    start = method(hooks, "public static void onCreate(Activity activity)")
    ok(0 < start.find("checkData(activity);") < start.find("stamp(app);"), "the game's own start checks the data first")
    check = method(hooks, "private static void checkData(")
    ok(0 < check.find("GameData.notReady(activity)") < check.find("startActivity(new Intent(activity, LauncherActivity.class)")
       < check.find("finishAndRemoveTask()") < check.find("killProcess("), "wrong data: the launcher opens, the game ends")
    ok("hook + super_call" in build and "GameHooks;->onCreate(Landroid/app/Activity;)V" in build,
       "build.py puts that check before any of the game runs")


def main():
    code = java_test()
    same_names()
    every_start()
    print("test_game_data: %s" % ("every case holds" if not bad and not code else "FAILED"))
    sys.exit(code or bad != 0)


if __name__ == "__main__":
    main()
