# 1.0.1 item 47 (the owner: "New logs stopped generating and saving when I had approximately 40 files ... Logging should
# never silently fail"): every file of ours in Download by its id (1.0.0 looked them up by name: after a reinstall it ran
# out of Android's names and saved nothing, silently), each kind kept to its last few, the app's own folder when Download
# refuses, and every outcome said (the Logs page, a toast, the VR menu, the game's log).
from pathlib import Path
import os, subprocess, sys, tempfile
here = Path(__file__).resolve().parents[1]
root = Path(sys.argv[1]) if len(sys.argv) > 1 else here
j = next((root / "src/java").rglob("LauncherActivity.java")).parent
ui = (j / "LauncherActivity.java").read_text(encoding="utf8")
log = (j / "LogExport.java").read_text(encoding="utf8")
crash = (j / "CrashReport.java").read_text(encoding="utf8")
menu = (j / "InGameOptions.java").read_text(encoding="utf8")
assert (j / "LogCopies.java").is_file(), "no LogCopies: the files go by name (1.0.0)"
assert "saveMediaStore" not in log and "DISPLAY_NAME + \"=? AND \"" not in log, "a file still looked up by its name"
assert "LogCopies.kept(new MediaShelf(context)" in log and "fallback(context)" in log and "note(context" in log
assert "static LogCopies.Saved saveCrash(" in log and "LogCopies.CRASH" in log and "LogCopies.SAVED_LOG" in log
assert "copy.place()" in crash, "the crash summary names where the report really went"
assert "LogExport.saveAllSaid(c)" in menu and "note(LogCopies.told(said));" in menu, "the VR menu's save says why it failed"
launcher = (j / "LauncherActivity.java").read_text(encoding="utf8")
assert "Toast.makeText(this, LogCopies.told(done), Toast.LENGTH_LONG)" in launcher, "the launcher's save says why it failed, or where instead"
for name, text in (("LogExport", log), ("LogCopies", (j / "LogCopies.java").read_text(encoding="utf8"))):
    assert "getUsableSpace() <" not in text and "getFreeSpace" not in text, name + ": a log is not saved for want of space nobody asked Android about"
assert "LogExport.saveLog(c2, shown" in ui and "LogExport::saveAllSaid" in ui and "LogExport.lastNote(this)" in ui
assert "LogCopies.told(done)" in ui and "LogExport.auto(app, true, true)" in ui and '"The logs: " + said' in ui
assert "LogCopies.SAVES" in ui and "LogExport.saveData(" not in ui
jdk = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
with tempfile.TemporaryDirectory() as d:
    subprocess.run([jdk / "javac.exe", "--release", "8", "-encoding", "UTF-8", "-d", d, j / "LogCopies.java",
                    root / "tests/LogShelfTest.java"], check=True, stdin=subprocess.DEVNULL)
    subprocess.run([jdk / "java.exe", "-Xmx256m", "-cp", d, "io.github.moistman42069.tasm2revr.vr.LogShelfTest", d],
                   check=True, stdin=subprocess.DEVNULL)
print("PASS every file in Download by id after 40+ files of other installs, each kind bounded, a fallback folder, never silent")
