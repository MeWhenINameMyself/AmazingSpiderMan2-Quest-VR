# 1.0.1 items 46 + 24 (the owner: "game save slots into the launcher ... choose a save slot and go from there, or delete one
# ... make sure all current progress people made is saved"; saves and suits survive an uninstall): SaveSlots (slots, the
# first-run migration with a backup first, a switch cut short, a damaged slot) and the copy of every slot in Download,
# made by itself, restored exactly on a fresh install and never replacing progress. FAILS on 1.0.0 (no slots, no copy
# by itself, no restore offer).
from pathlib import Path
import os, subprocess, sys, tempfile
here = Path(__file__).resolve().parents[1]
root = Path(sys.argv[1]) if len(sys.argv) > 1 else here
j = next((root / "src/java").rglob("LauncherActivity.java")).parent
assert (j / "SaveSlots.java").is_file(), "no save slots (1.0.0)"
assert (j / "SaveAuto.java").is_file(), "no automatic copy of the saves (1.0.0: by hand only)"
ui = (j / "LauncherActivity.java").read_text(encoding="utf8")
hooks = (j / "GameHooks.java").read_text(encoding="utf8")
auto = (j / "SaveAuto.java").read_text(encoding="utf8")
# the launcher: slots set up (backup first) each open with the game closed and save.guard held; the slot rows; Delete asks twice
assert "SaveAuto.openLauncher(app, look)" in ui and "tryLock()" in ui and "setUp(SaveAuto.before(app)" in ui
assert "s.setUp(before(c)" in auto and "openSaves(false);" in ui[ui.index("protected void onResume()"):][:400]
assert "x.use(n, now)" in ui and "x.copy(s.n, now)" in ui and "x.delete(s.n)" in ui and "x.make()" in ui
assert "delete.setEnabled(!busy && !s.active)" in ui, "the slot in use (the game's own files) is never deleted"
assert '"Delete slot "' in ui and "setPositiveButton(\"Delete\"" in ui, "a delete asks a second time"
assert "SaveSlots.unzip(" in ui and "x.restore(" in ui and "Find my saves" in ui and "READ_EXTERNAL_STORAGE" in ui
assert "zipAll(slot(\"export\")" in ui, "Copy to Downloads carries every slot"
# the copy by itself: the launcher, and the game after its saves (debounced) and at pause, only while it holds save.guard
assert "LogCopies.SAVES_AUTO" in auto and "zipAll(" in auto and "SaveSlots.COPIED" in auto
assert "SaveAuto.changed(" in hooks and "SaveAuto.now(" in hooks and "saveGuard != null" in hooks
# 1.0.1 (item 59 E): a new install's offer stays after a first Play, its own copies are never offered as the earlier install's,
# a restore is what Play goes on with; Play pressed while the launcher looks at the saves goes on right after; a switch cut
# short is finished by the game too, before it reads a save
assert "s.looking()" in auto and "LogExport.notOurs(c, earlier(), since)" in auto and "o.fuller = SaveSlots.fuller(" in auto
assert "return SaveSlots.notOurs(files, ours, since);" in (j / "LogExport.java").read_text(encoding="utf8")
assert "earlierCard()" in ui[ui.index("private void showPlay()"):][:4500] and "if (x.active() != n) x.use(n, now);" in ui
play = ui[ui.index("private void play() {"):][:700]
assert "playWaits = true;" in play and "playAfterSaves();" in play, "Play pressed while the saves are looked at does nothing"
start = hooks[hooks.index("public static void onCreate("):]
assert -1 < start.index(".lock()") < start.index("checkData(activity)") < start.index("SaveAuto.finishCut(") < start.index("installed = true")
jdk = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
with tempfile.TemporaryDirectory() as d:
    subprocess.run([jdk / "javac.exe", "--release", "8", "-encoding", "UTF-8", "-d", d, j / "SaveBackup.java", j / "SaveSlots.java",
                    root / "tests/SaveSlotsTest.java"], check=True, stdin=subprocess.DEVNULL)
    subprocess.run([jdk / "java.exe", "-ea", "-Xmx256m", "-cp", d, "io.github.moistman42069.tasm2revr.vr.SaveSlotsTest", d],
                   check=True, stdin=subprocess.DEVNULL)
print("PASS save slots (progress = slot 1, backup first; play, new, copy, delete; cut-short switch; damaged slot) + every slot "
      "copied to Download by itself, restored exactly on a fresh install, never replacing progress")
