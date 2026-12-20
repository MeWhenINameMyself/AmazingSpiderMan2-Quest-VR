# TASM2 Quest VR 0.6.11 (x68, session 69): what a player would notice in the 0.6.10 videos and logs (notes/swarm/session68/
# vid/report_a.md, report_b.md; log68_report.md 16c). Each part fails on 0.6.10 and holds on the fix:
#  1. his shadow while swinging: log 21 had none of him in the light's pass in 258 of 327 swinging frames (and the whole
#     city's shadows off): the game's own "EnableNoShadowsWhenSwinging", set by the default Shadows "Off while
#     swinging" (2). The default is On (1) in both menus, a DEFAULT_CHANGES row moves 2 to 1 once, and the game is then
#     handed EnableNoShadowsWhenSwinging 0 (vr/game_options.cpp).
# Usage: python -I tools/test_video_fixes.py [tree]     Exit 0 when every case holds.
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if len(sys.argv) > 1:
    ROOT = Path(sys.argv[1])
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8", errors="replace")


def shadow_while_swinging(bad):
    h = read("src/native/vr/settings.h")
    m = re.search(r"\bint shadows = (\d+);", h)
    if not m or m.group(1) != "1":
        bad.append("1 settings.h: shadows' default is %s, not 1 (On, also while swinging)" % (m.group(1) if m else "?"))
    java = (JAVA / "Options.java").read_text(encoding="utf8")
    m = re.search(r'static final Option SHADOWS = new Option\(GAME, "shadows",.*?Store\.VR, "(\d)"', java, re.S)
    if not m or m.group(1) != "1":
        bad.append("1 Options.java: SHADOWS' default is %s, not \"1\"" % (m.group(1) if m else "?"))
    if '{"shadows", "2", "1", ' not in java:
        bad.append("1 Options.java: no DEFAULT_CHANGES row moving shadows 2 (off while swinging) to 1 (On)")
    go = read("src/native/vr/game_options.cpp")
    if 'v->emplace_back("EnableNoShadowsWhenSwinging", s.shadows == 2 ? 1 : 0, "Shadows");' not in go:
        bad.append("1 game_options.cpp: EnableNoShadowsWhenSwinging no longer follows Shadows (2 only)")
    if 'v->emplace_back("ShadowMapping", s.shadows != 0 ? 1 : 0, "Shadows");' not in go:
        bad.append("1 game_options.cpp: ShadowMapping no longer follows Shadows")
    cpp = read("src/native/vr/tasm2vr.cpp")
    if "game drops every shadow while he swings" not in cpp:
        bad.append("1 tasm2vr.cpp: the 10 s shadow line does not name \"Off while swinging\" as the cause of frames without him")


def pad_labels(bad):
    # 2. the pad pictures (Welcome, Help): labels wrap at ~20 characters (video 0.6.10 at 24 s); Y's callout is 36 px
    #    above B's (touch_glyphs.ENDS), less than two lines: Y's label must be one line or it prints over B's
    text = read("tools/vr_data.py")
    m = re.search(r"'PUB/Controller_UI_Dodge': '([^']*)'", text)
    if not m:
        bad.append("2 vr_data.py: no PUB/Controller_UI_Dodge line")
    elif len(m.group(1)) > 19 or "\\n" in m.group(1):
        bad.append("2 vr_data.py: Y's pad label \"%s\" is more than one line (19 characters): it prints over B's" % m.group(1))
    glyphs = read("tools/touch_glyphs.py")
    ends = re.search(r'"Y": \(500, ([\d.]+)\), "B": \(500, ([\d.]+)\)', glyphs)
    if not ends or float(ends.group(2)) - float(ends.group(1)) >= 46:
        bad.append("2 touch_glyphs.py: Y and B callouts moved: recheck the one-line rule")


def main():
    bad = []
    shadow_while_swinging(bad)
    pad_labels(bad)
    for b in bad:
        print("FAIL " + b)
    print("test_video_fixes: " + ("every case holds" if not bad else "FAILED (%d)" % len(bad)))
    sys.exit(0 if not bad else 1)


if __name__ == "__main__":
    main()
