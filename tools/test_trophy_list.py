# 1.0.1 (item 102): the phone's Achievements app: tests/TrophyListTest.java on TrophyList.java (and on it with a line broken), and that the
# phone, the native side, the option and the texts fit together.  python -I tools/test_trophy_list.py
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA, NAT = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr", ROOT / "src/native/vr"
OUT = ROOT / "build/tests/trophy_list"
P = "io.github.moistman42069.tasm2revr.vr."
rd = lambda p: p.read_text(encoding="utf-8")
SRC = rd(JAVA / "TrophyList.java")


def run(tag, text):
    d = OUT / tag
    (d / "c").mkdir(parents=True, exist_ok=True)
    (d / "TrophyList.java").write_text(text, encoding="utf-8")
    c = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d", str(d / "c"), str(d / "TrophyList.java"),
                        str(ROOT / "tests/TrophyListTest.java")], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return 9, c.stderr
    try:
        r = subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(d / "c"), P + "TrophyListTest"], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        return 1, "FAIL it never ends"
    return r.returncode, r.stdout


BREAK = [("reach", "            } else if (r.reach == CAN) {\n                all++;", "            } else {\n                all++;"),
         ("near", "!r.done() && r.reach == CAN && l.nearest", "l.nearest"), ("order", "out.get(at - 1).share < r.share", "false"), ("part", "r.done() ? 1 : r.reach == CAN ? 0 : 2", "0"),
         ("unknown", "have < 0 ||", ""), ("percent", "? \" %\" : \"\"", "? \"\" : \"\""), ("best", "if (less) {", "if (false) {"),
         ("heads", "if (!w[i + 1].trim().isEmpty()) {", "if (true) {"), ("bad", "r.kind >= KINDS ? null : r", "false ? null : r"), ("steps", "one ? (done() ? 3 : 0) :", ""),
         ("mark", "word.equals(\" \") || word.equals(\"|\")", "word.equals(\" \")"), ("long", "while (ruler.width(line) > width && line.length() > 1) {", "while (line.length() > 99999) {"), ("won", "            if (done()) {\n                return \"Done\";\n            }\n", ""),
         ("why", "l.cheat |= w[1].equals(\"cheat\");", "")]
code, said = run("now", SRC)
print(said.strip())
bad = code != 0
for tag, a, _ in BREAK:
    if SRC.count(a) != 1:
        sys.exit("test_trophy_list: the line to break is not there once: " + tag)
with ThreadPoolExecutor(2) as pool:
    for (tag, _, _), (code, said) in zip(BREAK, pool.map(lambda t: run(t[0], SRC.replace(t[1], t[2])), BREAK)):
        print("%s %s: %s" % ("ok  " if code == 1 else "FAIL", tag, (said or "").strip().split("\n")[0][:140]))
        bad |= code != 1

ui, art, opts, synth = rd(JAVA / "PhoneUi.java"), rd(JAVA / "TrophyArt.java"), rd(JAVA / "Options.java"), rd(JAVA / "SfxSynth.java")
tv, play, tr = rd(NAT / "tasm2vr.cpp"), rd(NAT / "trophies_play.inl"), rd(NAT / "trophies.h")
hidden = {int(x) for x in re.findall(r"id == (\d+)", tr[tr.index("constexpr Reach reach"):tr.index("return kHidden")])}
signs = {int(x) for x in re.findall(r"case (\d+):", art[art.index("private static void sign(int id)"):art.index("private static void cup()")])} | {44, 46, 47}
settings, native_opt = rd(NAT / "settings.h"), rd(NAT / "settings.cpp")
for ok, what in [
        ("MAP = 1024, TROPHIES = 2048;" in ui and "constexpr int kPhTrophies = 2048;" in tv, "the app's bit is the same on both sides"),
        ("public static void trophies(String lines)" in ui and 'find(g_phone_cls, "trophies", "(Ljava/lang/String;)V")' in tv, "the list's way to the phone"),
        ("public static void trophyCard(String words, int id, int tier, int many)" in ui and 'find(g_phone_cls, "trophyCard", "(Ljava/lang/String;III)V")' in tv, "the card's way to the phone"),
        ("t.add(APP_TROPHIES);" in ui and "drawTrophies(c);" in ui, "it is on Home and draws"),
        (signs >= set(range(84)) - hidden, "each has its own picture: without: %s" % sorted(set(range(84)) - hidden - signs)),
        ('new Option(VIEW, "phone_trophies", "Achievement cards"' in opts and "PHONE_ALERTS, PHONE_TROPHIES," in opts and re.search(r'PHONE_TROPHIES = new Option\(.*?Store\.VR, "1", ON_OFF, ONE_ZERO\);', opts, re.S) is not None,
         "the option in the launcher, On"),
        ("bool phone_trophies = true;" in settings and 'b("phone_trophies", s.phone_trophies);' in native_opt, "... and in the headset, the same key and default"),
        ('port_sound(env, "trophy"' in play and re.search(r'"trophy"[,}]', synth) is not None and 'case "trophy": {' in synth, "its chime is there"),
        ("Achievements (phone) |" in rd(ROOT / "assets/controls.txt"), "in the Controls list"),
        (re.search(r'g_menu\.hint\("hint_trophies_102", "([^"]+)"', play).group(1) in rd(ROOT / "assets/hints.txt"), "the hint is on the Hints page too"),
        ("Achievement cards" in rd(ROOT / "assets/whats_new.txt"), "in What's new")]:
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    bad |= not ok
print("test_trophy_list: " + ("FAILED" if bad else "PASS"))
sys.exit(1 if bad else 0)
