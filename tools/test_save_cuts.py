# 1.0.1 (item 59 E, the review): the saves and the slots at every single file operation: the app ended there (a write half done), the storage
# full from there on, that one refused. SaveSlots.java and SaveBackup.java as they are, their java.io calls counted (Cut in
# tests/SaveCutTest.java). Usage: python -I tools/test_save_cuts.py [tree] [all]     Exit 0 when no story is lost anywhere. "all": every slot is put in
# use after each cut, more slots there (5 minutes: once in the review, 908 cuts, no loss).
from pathlib import Path
import os, re, subprocess, sys, tempfile
here = Path(__file__).resolve().parents[1]
root = Path(sys.argv[1]) if len(sys.argv) > 1 else here
j = next((root / "src/java").rglob("SaveSlots.java")).parent
jdk = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"


def receiver(t, dot):
    """where the expression before the dot at `dot` begins ("new File(dir, NEW)", "slot(active())", "to.getParentFile()", "f")"""
    i = dot
    while i > 0:
        c = t[i - 1]
        if c == ")":
            deep = 0
            while True:
                i -= 1
                deep += (t[i] == ")") - (t[i] == "(")
                if deep == 0:
                    break
        elif c.isalnum() or c in "_.":
            i -= 1
        else:
            break
    return i - 4 if t[i - 4:i] == "new " else i


def counted(t):
    n = 0
    for call, name in ((".renameTo(", "rename"), (".delete()", "del"), (".mkdirs()", "mkdirs")):
        at = 0
        while (at := t.find(call, at)) >= 0:
            i = receiver(t, at)
            t = t[:i] + f"SaveCutTest.Cut.{name}(" + t[i:at] + (", " if name == "rename" else ")") + t[at + len(call):]
            at, n = at + 20, n + 1
    for a, b in (("new FileOutputStream(", "new SaveCutTest.Cut.Out("), ("Files.move(", "SaveCutTest.Cut.move("),
                 ("Files.createDirectories(", "SaveCutTest.Cut.dirs("), ("File.createTempFile(", "SaveCutTest.Cut.temp(")):
        n += t.count(a)
        t = t.replace(a, b)
    assert t.count("new SaveCutTest.Cut.Out(to)") + t.count("new SaveCutTest.Cut.Out(f)") + t.count("new SaveCutTest.Cut.Out(part)") >= 2
    return t.replace("out.getFD().sync();", ""), n  # (that it is there: below; the PC's own disk is not what is tried)


with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    files = [here / "tests/SaveCutTest.java"]
    for name, syncs in (("SaveSlots.java", 1), ("SaveBackup.java", 2)):  # every file is on the storage before it takes a name that counts
        assert (j / name).read_text(encoding="utf8").count("out.getFD().sync();") >= syncs, name + ": a save's file is renamed before it is on the storage"
    for name in ("SaveSlots.java", "SaveBackup.java"):
        t, n = counted((j / name).read_text(encoding="utf8"))
        assert n >= 15, f"{name}: only {n} file operations found (change this test with it)"
        (d / name).write_text(t, encoding="utf8")
        files.append(d / name)
    subprocess.run([jdk / "javac.exe", "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d", d / "cls", *files], check=True, stdin=subprocess.DEVNULL)
    r = subprocess.run([jdk / "java.exe", "-Xmx256m", "-cp", d / "cls", "io.github.moistman42069.tasm2revr.vr.SaveCutTest", d, *sys.argv[2:3]], stdin=subprocess.DEVNULL)
print("test_save_cuts:", "PASS (no story lost, whatever file operation it is stopped at)" if r.returncode == 0 else "FAIL")
sys.exit(1 if r.returncode else 0)
