# Builds tests/web_lift_test.cpp (vr/web_lift.h: the game's Web Lift skill with Physics swinging) for the PC and runs it,
# then checks the port's use of it: only a yank in the air reads the skill (a launch from his feet stays as it is), the
# controls, the hint and the game's own skill cards tell it.
# Usage: python -I tools/test_web_lift.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def body(source, head):
    """The text of the function whose definition starts with `head` (up to its closing brace at column 0)."""
    i = source.find(head)
    if i < 0:
        return None
    j = source.find("\n}\n", i)
    return source[i:j + 3] if j > 0 else None


def source_checks():
    bad = []
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    hands = body(src, "void phys_web_hands(")
    if hands is None:
        return ["tasm2vr.cpp has no phys_web_hands"]
    # the skill is read and applied in the yank of phys_web_hands only, and only in the air
    uses = [m.start() for m in re.finditer(r"web_lift_(throw|now)\(", src)]
    outside = [p for p in uses if not (src.find(hands) <= p < src.find(hands) + len(hands))
               and not src.startswith("web_lift_now() {", p)]
    if outside:
        bad.append("tasm2vr.cpp applies Web Lift outside phys_web_hands' yank (%d places)" % len(outside))
    # 0.6.8: a yank in the air is the zip along his swing (swing_drive_boost), never a launch: the skill is on it alone
    # (a launch or a zip toward the web is from his feet or a wall now, never his skill's)
    if hands.count("web_lift_throw(") != 1:
        bad.append("phys_web_hands: Web Lift not on the zip in the air alone (%d)" % hands.count("web_lift_throw("))
    else:
        at = hands.find("web_lift_throw(")
        boost = hands.find("swing_drive_boost(", at)
        if boost < 0 or hands.find("swing_drive_launch(", at, boost) >= 0 or hands.find("swing_drive_zip(", at, boost) >= 0:
            bad.append("phys_web_hands: Web Lift is not on the zip in the air (swing_drive_boost)")
    if not re.search(r"const bool launch = !air && web\.rope\.surface && launch_from\(", hands):
        bad.append("phys_web_hands: a yank in the air can still launch him at where the web sticks (the grapple)")
    if "const int lift_level = air ? web_lift_now() : 0;" not in hands:
        bad.append("phys_web_hands: the level is not read only in the air")
    air = re.search(r"bool air = \(g_body_state == kMoveAir \|\| g_body_state == kMoveSwinging\) && !g_climb_has && "
                    r"g_up_known;", hands)
    if not air or "air = !drv.stood && !(std::isfinite(drv.height) && drv.height < 0.3f);" not in hands:
        bad.append("phys_web_hands: 'in the air' is not his feet off the ground, off a wall")
    # a launch from his feet stays as it is (the owner's rule): no Web Lift in the pull from the feet, the throw itself,
    # the climb's launches or the swing's own physics
    for name, text in (("phys_webs_pulled", body(src, "void phys_webs_pulled(")),
                       ("launch_from", body(src, "bool launch_from(")),
                       ("climb.cpp", (ROOT / "src/native/vr/climb.cpp").read_text(encoding="utf8")),
                       ("swing_physics.h", (ROOT / "src/native/vr/swing_physics.h").read_text(encoding="utf8")),
                       ("swing_drive.cpp", (ROOT / "src/native/vr/swing_drive.cpp").read_text(encoding="utf8"))):
        if text is None:
            bad.append("no %s to check" % name)
        elif "web_lift" in text:
            bad.append("%s uses Web Lift (a launch from the feet must stay as it is)" % name)
    # taught: the controls, the hint in play (the same words in hints.txt), the game's own cards
    controls = (ROOT / "assets/controls.txt").read_text(encoding="utf8")
    if not re.search(r"^Web Lift \(the game's skill\) \| .*Web Fluid Upgrade", controls, re.M):
        bad.append("controls.txt has no Web Lift line")
    if 'g_menu.hint("hint_lift_066"' not in hands:
        bad.append("no hint in play for a yank the skill pulled up")
    sys.path.insert(0, str(ROOT / "tools"))
    import vr_data
    for k in ("01", "02", "03"):
        text = vr_data.TEXTS.get("SKILL/Skills_webleft_description_" + k, "")
        if not re.search(r"yank", text) or re.search(r"JUMP|double|tap", text, re.I):
            bad.append("the game's Web Lift card %s does not tell the port's pull: %r" % (k, text))
        if len(text) > 90:
            bad.append("the game's Web Lift card %s is longer than its box holds (%d)" % (k, len(text)))
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_lift: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_lift_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_OVERLAY_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/web_lift_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_web_lift: the build failed")
    code = subprocess.run([str(exe)]).returncode
    bad = source_checks()
    for b in bad:
        print("FAIL:", b)
    print("test_web_lift: %s" % ("every case holds" if code == 0 and not bad else "FAILED"))
    sys.exit(0 if code == 0 and not bad else 1)


if __name__ == "__main__":
    main()
