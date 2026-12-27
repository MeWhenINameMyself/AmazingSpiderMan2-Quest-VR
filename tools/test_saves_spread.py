# 1.0.1 (item 59 E, reliability): the automatic copies of the saves in Download. 1.0.1's first version kept the last 3, made 30 s
# after every save the game writes (22 to 26 a run in the owner's logs): a New game over the story, or a damaged save, pushed
# every good copy out within minutes. tests/SavesSpreadTest.java: days of play through the real LogCopies.kept (Download, and
# the app's own folder when Download refuses); here the wiring. Usage: python -I tools/test_saves_spread.py [tree]
from pathlib import Path
import os, subprocess, sys, tempfile
here = Path(__file__).resolve().parents[1]
root = Path(sys.argv[1]) if len(sys.argv) > 1 else here
j = next((root / "src/java").rglob("LogCopies.java")).parent
jdk = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
with tempfile.TemporaryDirectory() as d:
    subprocess.run([jdk / "javac.exe", "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d", d, j / "LogCopies.java",
                    here / "tests/SavesSpreadTest.java"], check=True, stdin=subprocess.DEVNULL)
    r = subprocess.run([jdk / "java.exe", "-Xmx256m", "-cp", d, "io.github.moistman42069.tasm2revr.vr.SavesSpreadTest", d],
                       stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        print("FAIL the automatic saves copies: a good copy lost")
        sys.exit(1)
auto = (j / "SaveAuto.java").read_text(encoding="utf8")
copies = (j / "LogCopies.java").read_text(encoding="utf8")
kept = copies.replace("\r\n", "\n")
kept = kept[kept.index("    static Saved kept("):]
order = [kept.find(x) for x in ("m.put(CUT, id);", "m.save();", "m.file.getFD().sync();", "shelf.write(id, false)")]
assert -1 not in order and order == sorted(order), "the zip begun is not on the storage in the list before its first byte: cut by a power cut it counts as a copy"
assert "yyyy-MM-dd HH-mm-ss" in auto, "two copies in one minute take each other's place"
assert "again < 3" in auto and "due == 0) due =" in auto, "a copy the game's own save disturbed is not tried again"
print("PASS the automatic saves copies: a New game, a damaged save or a cut-short copy never pushes out the last good one")
