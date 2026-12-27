"""1.0.1 (item 106b): a saved game exported by TASM2 Revived on a phone comes in by Restore from Downloads; a damaged one never does.
Then three breakages, each caught. Usage: python -I tools/test_phone_save.py"""
import os
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parent.parent
j = next((root / "src/java").rglob("SaveBackup.java")).parent
jdk = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
none = subprocess.DEVNULL


def run(changes):
    with tempfile.TemporaryDirectory() as d:
        src = []
        for f in ("SaveBackup.java", "SaveSlots.java"):
            t = (j / f).read_text(encoding="utf8")
            for a, b in changes:
                if a in t:
                    assert t.count(a) == 1, a
                    t = t.replace(a, b)
            p = Path(d) / f
            p.write_text(t, encoding="utf8")
            src.append(p)
        c = subprocess.run([jdk / "javac.exe", "--release", "8", "-encoding", "UTF-8", "-d", d, *src, root / "tests/PhoneSaveTest.java"], stdin=none, capture_output=True, text=True)
        if c.returncode:
            raise SystemExit("test_phone_save: does not build\n" + c.stderr[:2000])
        return subprocess.run([jdk / "java.exe", "-ea", "-cp", d, "io.github.moistman42069.tasm2revr.vr.PhoneSaveTest", d], stdin=none, capture_output=True, text=True)


good = run([])
assert good.returncode == 0, good.stderr[:2000]
for a, b in (("!= i * 7L % 23) return false;", "!= i * 7L % 23) continue;"), ("if (ours && phone) throw", "if (false) throw"),
             ("(d[4] ^ 0x2a) == '{'", "true")):
    assert run([(a, b)]).returncode != 0, "not caught: " + a
print("PASS a phone's exported save comes in as a copy; damaged, cut, foreign and mixed zips are refused; 3 breakages caught")
