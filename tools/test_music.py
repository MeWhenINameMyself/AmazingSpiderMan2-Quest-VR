# 0.6.9 (the owner: "a Music section to import your own songs into the phone app ... straight from your files"): the
# launcher's Music page on the PC. tests/MusicImportTest.java runs MusicImport.java (safe names, the streamed copy and
# its clean-up, the list, remove) with the build's JDK (JDK17 overrides) on a real folder, then the sources are checked:
# the launcher picks with the system file picker (audio, several at once) and copies off the main thread into the very
# folder the phone's Music app reads (no permission), the phone and the launcher read one list of song files, no new
# permission, and the texts (Controls, Hints, What's new, the phone's empty Music screen) tell of it.
# Usage: python -I tools/test_music.py [tree]     (tree: the sources to check; this tree by default)  Exit 0 when all hold.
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


def read(p):
    return p.read_text(encoding="utf8") if p.is_file() else ""


def java_test():
    out = HERE / "build/tests/music_import"
    shutil.rmtree(out, ignore_errors=True)
    for d in ("classes", "work"):
        (out / d).mkdir(parents=True)
    src = JAVA / "MusicImport.java"
    if not src.is_file():
        ok(False, "MusicImport.java (the launcher's import, plain Java) is missing")
        return 1
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(out / "classes"), str(src), str(HERE / "tests/MusicImportTest.java")])
    if r.returncode != 0:
        ok(False, "the Java test's build")
        return 1
    code = subprocess.run([str(JDK / "bin/java.exe"), "-Dfile.encoding=UTF-8", "-cp", str(out / "classes"),
                           "io.github.moistman42069.tasm2revr.vr.MusicImportTest", str(out / "work")]).returncode
    shutil.rmtree(out / "work", ignore_errors=True)
    return code


def between(text, start, end):
    a = text.find(start)
    b = text.find(end, a + len(start)) if a >= 0 else -1
    return text[a:b] if a >= 0 and b >= 0 else ""


def sources():
    launcher, music, ui = read(JAVA / "LauncherActivity.java"), read(JAVA / "PhoneMusic.java"), read(JAVA / "PhoneUi.java")
    build = read(ROOT / "tools/build.py")
    # the launcher's Music page
    tabs = re.search(r"TABS = \{([^}]*)\}", launcher)
    ok(bool(tabs) and '"Music"' in tabs.group(1) and "case MUSIC: showMusic(); break;" in launcher,
       "the launcher has a Music page (its rail)")
    m = re.search(r"TABS = \{([^}]*)\};\s*private static final int ([^;]*);", launcher)
    if m:
        names = [n.strip().strip('"') for n in m.group(1).split(",")]
        consts = {k.strip(): int(v) for k, v in (c.split("=") for c in m.group(2).split(","))}
        ok(all(0 <= v < len(names) for v in consts.values()) and len(set(consts.values())) == len(names)
           and names[consts.get("MUSIC", -1)] == "Music" and names[consts.get("LOGS", -1)] == "Logs"
           and names[consts.get("PLAY", -1)] == "Play" and names[consts.get("ABOUT", -1)] == "About",
           "every page's number names its own tab (%s)" % ", ".join(names))
    else:
        ok(False, "the launcher's TABS and their numbers")
    pick = between(launcher, "private void pickSongs() {", "\n    }\n")
    ok("Intent.ACTION_OPEN_DOCUMENT" in pick and 'setType("audio/*")' in pick and "Intent.CATEGORY_OPENABLE" in pick
       and "Intent.EXTRA_ALLOW_MULTIPLE, true" in pick and "startActivityForResult(" in pick,
       "Add songs opens the system file picker: songs (audio/*), several at once, openable ones")
    ok("Intent.ACTION_GET_CONTENT" in pick and pick.find("ACTION_GET_CONTENT") > pick.find("ACTION_OPEN_DOCUMENT"),
       "where the headset has no document picker, the content picker; where neither, the page says how else")
    result = between(launcher, "protected void onActivityResult(", "\n    }\n")
    ok("getClipData()" in result and "getData()" in result and "PICK_SONGS" in result,
       "the songs picked are read from the picker's answer (several: its ClipData; one: its data)")
    work = between(launcher, "private void importSongs(", "\n    }\n")
    thread = between(work, "new Thread(", '"vr-music-import")')
    ok("MusicImport.copy(" in thread and "openInputStream(" in thread and "OpenableColumns.DISPLAY_NAME" in thread
       and "MusicImport.safeName(" in thread and "t.start();" in work,
       "the copy runs off the main thread: each song's name made safe, its bytes streamed by MusicImport.copy")
    ok("importing.compareAndSet(false, true)" in work and "importing.set(false);" in thread,
       "one import at a time")
    ok("takePersistableUriPermission(" in thread and "releasePersistableUriPermission(" in thread,
       "each picked file stays readable for its copy (Play closing the launcher meanwhile) and is given back after")
    folder = between(launcher, "private File musicFolder() {", "\n    }\n")
    ok("getExternalFilesDir(Environment.DIRECTORY_MUSIC)" in folder and "musicFolder()" in work
       and "getExternalFilesDir(Environment.DIRECTORY_MUSIC)" in between(music, "private static File ownFolder() {",
                                                                          "\n    }\n")
       and "File own = ownFolder();" in between(music, "private static List<File> folders() {", "\n    }\n"),
       "the songs go into the very folder the phone's Music app reads (the app's own Music folder: no permission)")
    remove = between(launcher, "private void removeSong(File song) {", "\n    }\n")
    ok("MusicImport.remove(" in remove and "REMOVE_MS" in remove and "removeArmed" in remove,
       "Remove takes one song off, only on a second press within a few seconds (no removal by a stray click)")
    page = between(launcher, "private void showMusic() {", "\n    }\n")
    ok("MusicImport.songs(dir)" in page and "removeSong(f)" in page and "pickSongs()" in page,
       "the page shows what is there, each with its Remove, and Add songs")
    ok("stopImport = true;" in page and thread.count("if (stopImport) {") == 2 and "stopImport = false;" in work,
       "Stop copying ends the copy under way (its part deleted) and the songs after it")
    # the phone
    ok("EXTENSIONS = MusicImport.EXTENSIONS" in music and 'Arrays.asList("mp3"' not in music,
       "the phone's Music app and the launcher read one list of song files")
    collect = between(music, "private static void collect(File folder, int depth, List<Track> out) {", "\n    }\n")
    ok('name.startsWith(".")' in collect and "depth < 3" in collect,
       "the phone never plays a copy under way (hidden: a dot first) and looks as deep as the launcher's list")
    ok(re.search(r"if \(a == APP_MUSIC\) \{\s*PhoneMusic\.watchAccess\(\);\s*PhoneMusic\.rescan\(\);", ui) is not None,
       "the phone's Music app reads its folders again each time it opens (songs added while the game runs)")
    ok("launcher's Music page" in ui, "the phone's empty Music screen points at the launcher's Music page")
    # the manifest: no new permission (the picker and the app's own folder need none)
    perms = sorted(set(re.findall(r'uses-permission android:name="([^"]+)"', build)))
    ok(not any(p.endswith(("WRITE_EXTERNAL_STORAGE", "MANAGE_EXTERNAL_STORAGE", "READ_MEDIA_AUDIO")) for p in perms),
       "no new storage permission in the manifest (%s)" % ", ".join(p.rsplit(".", 1)[-1] for p in perms))
    # the texts
    controls = read(ROOT / "assets/controls.txt")
    line = next((l for l in controls.splitlines() if l.startswith("Your music |")), "")
    ok("launcher's Music page" in line and "Add songs" in line and "Remove" in line and "shuffle" in line,
       "the Controls list tells of the Music page (Add songs, Remove, shuffle)")
    ok(re.search(r"^Your own songs: add them on the launcher's Music page", read(ROOT / "assets/hints.txt"), re.M)
       is not None, "the Hints tell of the Music page")
    news = read(ROOT / "assets/whats_new.txt")
    news = (news[re.search(r"^0\.6\.9:", news, re.M).start():] if re.search(r"^0\.6\.9:", news, re.M) else "").split("\n\n")  # (0.6.10 vis67: a newer block stands over 0.6.9's)
    first = "\n\n".join(news[:2]) if news else ""
    ok(news and news[0].startswith("0.6.9") and "Music page" in first and "Add songs" in first,
       "What's new (0.6.9) tells of the Music page")


def main():
    code = java_test()
    sources()
    print("test_music: %s" % ("every case holds" if code == 0 and bad == 0 else "FAILED (%d source checks)" % bad))
    sys.exit(1 if code or bad else 0)


if __name__ == "__main__":
    main()
