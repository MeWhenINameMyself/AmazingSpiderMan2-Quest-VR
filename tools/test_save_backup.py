from pathlib import Path
import os, subprocess, sys, tempfile
here=Path(__file__).resolve().parents[1]
root=Path(sys.argv[1]) if len(sys.argv)>1 else here
j=next((root/"src/java").rglob("LauncherActivity.java")).parent
ui=(j/"LauncherActivity.java").read_text(encoding="utf8")
hooks=(j/"GameHooks.java").read_text(encoding="utf8")
assert "savesCard()" in ui and "gamePid(true) != 0" in ui and "tryLock()" in ui
assert "setPositiveButton(label" in ui and "save.guard" in hooks and "save.guard" in ui
assert ".getChannel().lock()" in hooks and "starting || saving.get()" in ui
jdk=Path(os.environ.get("JDK17","C:/RACQuest/toolchain/jdk17"))/"bin"
with tempfile.TemporaryDirectory() as d:
    subprocess.run([jdk/"javac.exe","--release","8","-encoding","UTF-8","-d",d,j/"SaveBackup.java",here/"tests/SaveBackupTest.java"],check=True)
    subprocess.run([jdk/"java.exe","-ea","-cp",d,"io.github.moistman42069.tasm2revr.vr.SaveBackupTest",d],check=True)
print("PASS save backup, restore, undo, empty and damaged copies, unrelated files and game guards")
