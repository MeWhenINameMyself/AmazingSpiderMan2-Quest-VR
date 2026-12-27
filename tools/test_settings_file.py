# 1.0.1 (item 59 E, reliability): files/vr_settings.txt. Until 1.0.0 it was renamed into place without being put on the storage:
# a power cut soon after a change could leave it empty or cut short, and every option (the setup and the measured body too) was
# back at its default; the launcher and the game wrote one temporary file with no lock between them; and on a fresh install a
# choice made before the first Play that was an old version's default was moved to the new one (the Spider-Sense Off = On).
# tests/SettingsFileTest.java drives the real Config.java; vr/settings_file.h (what the game reads with) is built for the PC
# and must read each broken file as Config does. Usage: python -I tools/test_settings_file.py [tree]
from pathlib import Path
import os, re, subprocess, sys, tempfile
here = Path(__file__).resolve().parents[1]
root = Path(sys.argv[1]) if len(sys.argv) > 1 else here
j = next((root / "src/java").rglob("Config.java")).parent
jdk = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
clang = Path("C:/Program Files/LLVM/bin/clang++.exe")
bad = []
MAIN = r"""
#include <cstdio>
#include "vr/settings_file.h"
int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        std::map<std::string, std::string> kv;
        const bool copy = tvr::settings_file::from_copy(argv[i], kv);
        const auto now = tvr::settings_file::read(std::string(argv[i]) + "/vr_settings.txt");
        if (!copy && now.usable && now.end) kv = now.pairs;
        std::printf("== %d %s %s %s\n", copy ? 1 : 0, kv["body_eye"].c_str(), kv["resolution"].c_str(), kv["hints"].c_str());
    }
}
"""
with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    cls = d / "cls"
    cls.mkdir()
    config = (j / "Config.java").read_text(encoding="utf8")
    if config.count("if (!tmp.renameTo(f)) {") != 1:
        sys.exit("FAIL Config.save no longer ends with tmp.renameTo(f) (change this test with it)")
    # (the wait for the other's change: 0.2 s on the headset, where one takes a few ms; Windows refuses to replace a file that is
    # open, its sync above all, so that here one can take seconds with the lock held: -Dwaits)
    # (each file operation of its own goes through SettingsFileTest's, which counts it: the power gone at every one of them)
    counted = re.sub(r"\b(\w+)\.renameTo\((\w+)\)", r"SettingsFileTest.rename(\1, \2)", config)
    counted = re.sub(r"new FileOutputStream\((\w+)\)", r"SettingsFileTest.out(\1, false)", counted)
    counted = counted.replace("new FileOutputStream(f, true)", "SettingsFileTest.out(f, true)").replace("new FileInputStream(f)", "SettingsFileTest.in(f)")
    counted = re.sub(r"\b(\w+)\.getFD\(\)\.sync\(\)", r"SettingsFileTest.sync(\1)", counted)
    if any(w in counted for w in ("new FileOutputStream(", "new FileInputStream(", ".renameTo(", "Files.move(")):
        sys.exit("FAIL Config has a file operation this test does not count (add it)")
    (cls / "Config.java").write_text(counted
                                     .replace("held == null && i < 20;", "held == null && i < Integer.getInteger(\"waits\", 20);"), encoding="utf8")
    stub = here / "tests/android_stub/android/content"
    subprocess.run([jdk / "javac.exe", "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d", cls, stub / "Context.java",
                    stub / "SharedPreferences.java", cls / "Config.java", j / "Options.java", here / "tests/SettingsFileTest.java"],
                   check=True, stdin=subprocess.DEVNULL)
    java = [jdk / "java.exe", "-cp", cls, "io.github.moistman42069.tasm2revr.vr.SettingsFileTest"]
    slow = [java[0], "-Dwaits=6000", *java[1:]]
    if subprocess.run(java + [d], stdin=subprocess.DEVNULL).returncode != 0:
        bad.append("the options' file loses options (above)")
    # two processes changing different options at once (the launcher left open beside the game's VR menu)
    two = d / "two"
    two.mkdir()
    ps = [subprocess.Popen(slow + [two, "many", k], stdin=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True) for k in "ab"]
    errs = [p.communicate()[1] for p in ps]
    text = (two / "vr_settings.txt").read_text(encoding="utf8") if (two / "vr_settings.txt").is_file() else ""
    if any(p.returncode for p in ps) or "hints=1" not in text or "left_handed=1" not in text:
        bad.append("two processes changing options at once: a change lost or refused " + str([p.returncode for p in ps])
                   + " " + " | ".join(e.strip().splitlines()[0] for e in errs if e.strip()))
    # the launcher stopped (or put to sleep) in the middle of its own write, the lock in its hand: the game's change is not
    # refused, and not written into the launcher's half-written file
    mid = d / "mid"
    mid.mkdir()
    p = subprocess.Popen(java + [mid, "stuck"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True)
    p.stdout.readline()
    q = subprocess.run(java + [mid, "many", "b", "4"], stdin=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    (mid / "done").write_text("")
    p.communicate()
    now = (mid / "vr_settings.txt").read_text(encoding="utf8") if (mid / "vr_settings.txt").is_file() else ""
    half = (mid / "vr_settings.txt.tmp").read_text(encoding="utf8") if (mid / "vr_settings.txt.tmp").is_file() else "gone"
    if q.returncode or "left_handed=1" not in now or "# end" not in now or half != "hints=0\n":
        bad.append("the launcher stopped in the middle of its write: the game's change refused, or in the launcher's file "
                   + str(q.returncode) + " " + repr(half[:40]) + " " + (q.stderr.strip().splitlines() or [""])[0])
    if "Config.own = \".game\";" not in (j / "GameHooks.java").read_text(encoding="utf8"):
        bad.append("the game's process does not take names of its own (GameHooks.onCreate)")
    # what the game reads: the same rule
    if not (root / "src/native/vr/settings_file.h").is_file():
        bad.append("the game reads the options' file as it is, cut short or not (no vr/settings_file.h)")
    else:
        (d / "m.cpp").write_text(MAIN, encoding="utf8")
        subprocess.run([clang, "-std=c++20", "-O1", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-I", root / "src/native", d / "m.cpp",
                        "-o", d / "m.exe"], check=True, stdin=subprocess.DEVNULL)
        body = "# o\ndefaults=22\nbody_eye=1.64\nresolution=150\nhints=0\n"
        whole = body + "# end\n"
        newer = whole.replace("1.64", "1.70")
        cases = [  # the file, the copy, the copy is used, body_eye, resolution, hints
            (newer, whole, "1", "1.70", "0"), (body.replace("1.64", "1.70"), whole, "0", "1.70", "0"),
            ("", whole, "1", "1.64", "0"), (None, whole, "1", "1.64", "0"), (newer[:30], whole, "1", "1.64", "0"),
            (newer[:-8], whole, "1", "1.64", "0"), ("# o\ndefaults=22\n", whole, "1", "1.64", "0"),
            (newer[:24] + "\0" * 40, whole, "1", "1.64", "0"), (body[:-4], None, "0", "1.64", ""), (body, None, "0", "1.64", "0"),
            (None, None, "0", "", ""), (newer, "# o\ndefaults", "0", "1.70", "0")]
        cases[0] = (newer, whole, "0", "1.70", "0")
        dirs = []
        for i, (f, k, *_rest) in enumerate(cases):
            at = d / f"c{i}"
            at.mkdir()
            if f is not None:
                (at / "vr_settings.txt").write_bytes(f.encode())
            if k is not None:
                (at / "vr_settings.txt.kept").write_bytes(k.encode())
            dirs.append(at)
        out = [l.split(" ") for l in subprocess.run([d / "m.exe"] + dirs, capture_output=True, text=True,
                                                    stdin=subprocess.DEVNULL).stdout.splitlines()]
        for i, (f, k, copy, eye, hints) in enumerate(cases):
            got = (out[i][1], out[i][2], out[i][4])
            if got != (copy, eye, hints):
                bad.append(f"settings_file.h case {i}: {f!r} with the copy {k!r}: {got}, not {(copy, eye, hints)}")
        cpp = (root / "src/native/vr/settings.cpp").read_text(encoding="utf8")
        if "settings_file::from_copy(s.data_folder, kv)" not in cpp:
            bad.append("settings.cpp does not use it")
    if "getFD().sync()" not in config:
        bad.append("the options' file is never put on the storage")
for b in bad:
    print("FAIL ", b)
print("test_settings_file:", "FAIL" if bad else "PASS (cut short, empty, zeros, gone; two processes at once; an update; a first "
      "choice before the first Play; the game reads as the launcher does)")
sys.exit(1 if bad else 0)
