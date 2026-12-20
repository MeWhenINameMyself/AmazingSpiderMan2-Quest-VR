# 1.0.0 (r73, the one review of the release candidate against 0.6.10): its findings, each checked here.
#  1. GameHooks.java keeps 0.6.10's line ends (LF; the save guard's change had turned every line CRLF).
#  2. Close the collar (neck_closed) is counted in play: its one line comes at the eyes' first frame, before his head was ever
#     drawn closed, so it says "collar posed this frame 0" even when the collar works; the 10 s line "his body shown" names the
#     choice of Body shown (a change in the VR menu shows within 10 s) and the frames with the collar closed / not posed yet.
#  3. Close the collar's text names the two options it needs by their own names in the menus.
# Usage: python -I tools/test_review_100.py [tree]     Exit 0 when every check holds.
import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
VR = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


# 1
hooks = (VR / "GameHooks.java").read_bytes()
check(b"\r" not in hooks, "GameHooks.java: LF line ends as in 0.6.10 (no CR)")

# 2
cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8").replace("\r\n", "\n")
lid_at = cpp.find("glx::skin::body_core(core);")
check(lid_at >= 0, "tasm2vr.cpp: the collar (lid) is decided in corr_from_camera")
after = cpp[lid_at:lid_at + 900]
counted = re.search(r"if \(his_eyes && g_settings\.neck_closed && g_settings\.body_fade && g_settings\.near_fade && "
                    r"g_lid_frame != g_frames\) \{\s*g_lid_frame = g_frames;\s*\(lid \? g_lid_frames : g_lid_waits\)\+\+;", after)
check(counted is not None, "tasm2vr.cpp: each first-person frame counted once: collar closed (lid) or asked and not posed yet")
line = cpp.find('"vr: 1.0.0 his body shown: %s (body_parts %d); his collar %s: closed in %ld frames, not posed yet in %ld"')
check(line >= 0, "tasm2vr.cpp: the 10 s line names Body shown's choice and the collar's frames")
tail = cpp[line:line + 700]
check("glx::skin::parts_name(g_settings.body_parts), g_settings.body_parts" in tail and "g_lid_frames, g_lid_waits);" in tail
      and "g_lid_frames = g_lid_waits = 0;" in tail, "tasm2vr.cpp: its arguments in order, the counts reset after it")
ten_s = cpp.find("LOGI(\"vr: 0.6.10 his body near the eyes %s")
check(0 <= ten_s < line < ten_s + 1200, "tasm2vr.cpp: said with the 10 s lines of his body near the eyes")
first = cpp.find("collar posed this frame %d")
check(first >= 0 and "the 10 s line" in cpp[first:first + 200], "tasm2vr.cpp: the first frame's line says where the count is")

# 3
java = (VR / "Options.java").read_text(encoding="utf8").replace("\r\n", "\n")


def label(name):
    m = re.search(r"static final Option " + name + r' = new Option\(\w+, "\w+", "([^"]+)"', java)
    return m.group(1) if m else None


m = re.search(r'static final Option NECK_CLOSED = new Option\(\w+, "neck_closed", "[^"]+",\s*(.*?)Store\.VR', java, re.S)
text = "".join(re.findall(r'"([^"]*)"', m.group(1))) if m else ""
for opt in ("BODY_FADE", "NEAR_FADE"):
    name = label(opt)
    check(name is not None and name in text, "Options.java: Close the collar's text names %s (\"%s\")" % (opt, name))

if fails:
    sys.exit("test_review_100: %d FAILED" % len(fails))
print("test_review_100: every check holds")
