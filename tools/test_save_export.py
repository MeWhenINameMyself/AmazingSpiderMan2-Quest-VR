# 1.0.0: the saves + suits copy that survives an uninstall (Download, MediaStore) and its restore by the file picker
from pathlib import Path
import os, subprocess, sys, tempfile
here=Path(__file__).resolve().parents[1]
root=Path(sys.argv[1]) if len(sys.argv)>1 else here
j=next((root/"src/java").rglob("LauncherActivity.java")).parent
ui=(j/"LauncherActivity.java").read_text(encoding="utf8")
log=(j/"LogExport.java").read_text(encoding="utf8")
# 1.0.1: the zip carries every save slot (SaveSlots.zipAll/unzip, tools/test_save_slots.py) and goes by id (item 47)
assert "ACTION_OPEN_DOCUMENT" in ui and "PICK_SAVES" in ui and ("SaveBackup.unzip(" in ui or "SaveSlots.unzip(" in ui) \
    and ("SaveBackup.zip(" in ui or "zipAll(" in ui), "launcher: no Download copy / picker restore"
assert "Copy to Downloads" in ui and "Restore from Downloads" in ui
assert ("saveData(" in log or "saveKept(" in log) and "application/zip" in ui
jdk=Path(os.environ.get("JDK17","C:/RACQuest/toolchain/jdk17"))/"bin"
with tempfile.TemporaryDirectory() as d:
    subprocess.run([jdk/"javac.exe","--release","8","-encoding","UTF-8","-d",d,j/"SaveBackup.java",root/"tests/SaveExportTest.java"],check=True,stdin=subprocess.DEVNULL)
    subprocess.run([jdk/"java.exe","-ea","-cp",d,"io.github.moistman42069.tasm2revr.vr.SaveExportTest",d],check=True,stdin=subprocess.DEVNULL)
print("PASS save copy to Download as a zip, unzip checked, restore on a fresh install with no saves, bad zips refused")
