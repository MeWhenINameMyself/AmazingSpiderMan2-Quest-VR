# 1.0.0 (hud74; the owner's two 0.6.10 videos and his words on the Skip button and the subtitles): how the HUD looks.
#  - tests/hud_look_test.cpp: the HUD's sheet settles centred (vr/hud_follow.h), the Skip button comes and goes (skip_button.h);
#  - the game's facts behind its hook 0x56a848 (the spoken lines' component and clip, the Skip's, "_alpha") in the game's binary;
#  - the wiring in tasm2vr.cpp / game_events.cpp (which no PC test builds) and the option "subtitles" (Off, live, both menus);
#  - the game's texts made readable in the UI movie (tools/vr_data.py bigger_text, when the base APK is here).
# Usage: python -I tools/test_hud_look.py     Exit 0 when every case holds.
import os
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS"]
bad = []


def need(ok, what):
    if not ok:
        bad.append(what)
    return ok


def pure():
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "hud_look_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-I", str(ROOT / "src/native"), str(ROOT / "tests/hud_look_test.cpp"),
           "-o", str(exe)]
    if not need(subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode == 0, "tests/hud_look_test.cpp did not build"):
        return
    need(subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=120).returncode == 0, "tests/hud_look_test.cpp failed")


class Elf:
    def __init__(self, path):
        self.d = d = path.read_bytes()
        ph, = struct.unpack_from("<I", d, 0x1C)
        size, n = struct.unpack_from("<HH", d, 0x2A)
        self.seg = [struct.unpack_from("<8I", d, ph + i * size) for i in range(n)]

    def at(self, va):
        for t, off, v, _, filesz, _, _, _ in self.seg:
            if t == 1 and v <= va < v + filesz:
                return off + va - v
        raise ValueError(hex(va))

    def word(self, va):
        return struct.unpack_from("<I", self.d, self.at(va))[0]

    def text(self, va):
        o = self.at(va)
        return self.d[o:self.d.index(b"\0", o)].decode("latin-1")

    def literals(self, a, b):
        """The strings `ldr rX,[pc,#n]; add rX,pc,rX` names in [a, b)."""
        regs, out = {}, []
        for pc in range(a, b, 4):
            i = self.word(pc)
            if i & 0x0F7F0000 == 0x051F0000:
                n = i & 0xFFF
                regs[(i >> 12) & 15] = self.word(pc + 8 + (n if i & 0x800000 else -n))
            elif i & 0x0FFF0FF0 == 0x008F0000 and (i & 15) in regs:
                try:
                    out.append(self.text((regs[i & 15] + pc + 8) & 0xFFFFFFFF))
                except (ValueError, UnicodeDecodeError):
                    pass
        return out


def game():
    so = ROOT / "re/bin/libtasm2arm32.so"
    if not so.is_file():
        so = Path("C:/TASM2Quest/re/bin/libtasm2arm32.so")
    e = Elf(so)
    need(e.word(0x1303F00 + 0x14) == 0x56A848, "the spoken lines' update is not 0x56a848")
    need({"txt_living", "txt_living._txt", "txt_living.livingBG"} <= set(e.literals(0x570BCC, 0x570C70)),
         "the spoken lines' clips are not txt_living's")
    init = e.word(0x12FCF88 + 0x10)
    need("Skip" in e.literals(init, init + 0x40), "the Skip's component has another clip")
    need(e.word(0x1EDC60) == 0xE5836108, "the Skip is not the HUD's component 66 (+0x108)")
    need(e.text(0x11FACE8) == "_alpha", "no _alpha at 0x11face8")
    need(e.word(0x56A848) == 0xE92D4FF0 and e.word(0x56A84C) == 0xE3E02000, "the hook's two words differ")


def wiring():
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8").replace("\r\n", "\n")
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8").replace("\r\n", "\n")
    st = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    sh = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    for want in ("g_hud_follow.update(quest::tracking_yaw(head.orientation)",
                 "set_hud_clips(g_settings.subtitles, g_skip_known ? g_skip_out.alpha : 1.0f);",
                 "(!g_skip_rules || g_skip_button.takes(hand, g_skip_in))",
                 "g_skip_known ? g_skip_rules && g_skip_button.takes(g_pointer_hand, g_skip_in)",
                 "if (g_skip_rules && g_skip_out.alpha < 0.5f) layers.beam = layers.dot = false;",
                 "1.0.0 the cutscene's Skip button"):
        need(want in cpp, "tasm2vr.cpp: not there: " + want)
    call, ptr = cpp.find("else skip_button_frame("), cpp.find("pointer_trigger = pointer(env, fi, screen")
    need(0 < call < ptr, "tasm2vr.cpp: the Skip button not judged before the pointer")
    need("{0x56a848," in ev and "call(kClipVisible, lines, 0, 0, 2);" in ev, "game_events.cpp: the lines are not hidden")
    need("call(kClipVisible, skip" not in ev, "game_events.cpp: the Skip made invisible to the game: its Start would miss it")
    need('b("subtitles", s.subtitles);' in st, "settings.cpp: no subtitles")
    need("bool subtitles = false;" in sh, "settings.h: subtitles not Off")
    o = java[java.find("Option SUBTITLES"):][:600]
    need('"subtitles"' in o and 'Store.VR, "0", ON_OFF, ONE_ZERO' in o, "Options.java: no subtitles option, Off by default")
    need("CUTSCENES, SUBTITLES," in java, "Options.java: Subtitles not next to Cutscenes on the page")
    ctl = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    hints = (ROOT / "assets/hints.txt").read_text(encoding="utf8")
    need("goes by itself: point either controller at its place" in ctl and "\nSubtitles | " in ctl,
         "controls.txt: no row for the Skip that comes and goes or for Subtitles")
    need("Its Skip goes by itself" in hints and "> Subtitles" in hints, "hints.txt: no hint for the Skip or Subtitles")


def texts():
    apk = os.getenv("TASM2_BASE_APK", "D:/Downloads/revived-1.10/TASM2Revived.apk")
    sys.path.insert(0, str(ROOT / "tools"))
    import obb
    import swf_read
    import vr_data
    if not need(hasattr(vr_data, "bigger_text"), "vr_data.py: no bigger_text"):
        return
    with zipfile.ZipFile(apk) as z, z.open("assets/obb/main.obb") as main_obb:
        before = obb.read_entry(main_obb, "Iphone5_Ingame.xxx")
    after = vr_data.bigger_text(before)
    need(len(after) == len(before), "the movie's length changed")
    a, b = vr_data.text_sizes(before), vr_data.text_sizes(after)
    need(a.keys() == b.keys(), "the movie's text fields changed")
    grown = {k for k in a if a[k] != b[k]}
    lines, tips = vr_data.big_fields(swf_read.Swf(before))
    need(grown == lines | tips and lines and tips, "other fields than the spoken lines and the prompts changed")
    # the letters' height on the sheet at its default place (1.25 m wide at 1.5 m, the movie 640 high): a capital is 0.72 em
    import math
    deg = lambda px: math.degrees(0.72 * px / 640 * (1.25 * 640 / 1136) / 1.5)
    for k in lines:
        need(deg(b[k]) >= 1.1, "the spoken lines' letters are %.2f degrees high" % deg(b[k]))
    for k in tips:
        need(deg(b[k]) >= 0.9, "a prompt's letters are %.2f degrees high" % deg(b[k]))
    swf_read.Swf(after)  # (it still reads)


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_hud_look: no clang++ at %s" % LLVM)
    for part in (wiring, game, pure, texts):
        part()
    for b in bad:
        print("FAIL " + b)
    print("test_hud_look: " + ("every case holds" if not bad else "FAILED"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
