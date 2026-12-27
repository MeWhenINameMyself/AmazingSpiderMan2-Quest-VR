# 1.0.1 (the owner: "is every log saved?"): each run's log in its own file in Download, the file with everything always
# the same one (1.0.0 after a fresh install made a new numbered one a minute up to Android's "(31)", then saved nothing)
from pathlib import Path
import os, subprocess, sys, tempfile
here=Path(__file__).resolve().parents[1]
root=Path(sys.argv[1]) if len(sys.argv)>1 else here
j=next((root/"src/java").rglob("LauncherActivity.java")).parent
log=(j/"LogExport.java").read_text(encoding="utf8")
hooks=(j/"GameHooks.java").read_text(encoding="utf8")
assert (j/"LogCopies.java").is_file(), "no LogCopies: the copies go by name only (1.0.0)"
assert "LogCopies.runs(" in log and "LogCopies.all(" in log and 'append ? "wa" : "wt"' in log
assert "logsSaid(LogExport.auto(app, false))" in hooks and "logsSaid(LogExport.auto(app, true))" in hooks
jdk=Path(os.environ.get("JDK17","C:/RACQuest/toolchain/jdk17"))/"bin"
with tempfile.TemporaryDirectory() as d:
    subprocess.run([jdk/"javac.exe","--release","8","-encoding","UTF-8","-d",d,j/"LogCopies.java",root/"tests/LogCopiesTest.java"],check=True,stdin=subprocess.DEVNULL)
    subprocess.run([jdk/"java.exe","-Xmx256m","-cp",d,"io.github.moistman42069.tasm2revr.vr.LogCopiesTest",d],check=True,stdin=subprocess.DEVNULL)
print("PASS every run's log in its own file, only what is new written, one file with everything, after any reinstall")
