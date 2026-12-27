"""TASM2 Quest VR 1.0.1 (item 59 D): what he is told and shown in play, by name (vr/world_told.h, vr/hud_ray.h):
 - "Falling! Look at them ..." only while someone falls (HUD button 3), never at the Survey sign;
 - no thin white pointer ray from his hand in a fight, and a log line that names what drew a white line in one;
 - the first 3D cutscene's Skip there in its first frame (the HUD's place known before it is asked for).
Host test (tests/world_told_test.cpp) and the wiring in tasm2vr.cpp.

    python -I tools/test_world_told.py
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def pure():
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-I" + str(ROOT / "src/native"),
               "-I" + str(ROOT / "src/native/xr"), str(ROOT / "tests/world_told_test.cpp"), "-o", str(exe)]
        if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
            print("FAIL tests/world_told_test.cpp did not build")
            return False
        return subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0


def order(text, *wants):
    """each text once or more, the first of each after the one before it"""
    at = 0
    for w in wants:
        k = text.find(w, at)
        if k < 0:
            return w
        at = k + 1
    return None


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    # the hint: by the fall's own sign
    if "g_menu.hint(\"hint_fall_066\"" not in cpp or not re.search(
            r"const bool fall_sign = someone_falls\(a\.falling, hud_a_buttons\(\)\) &&\s*\n\s*fall_point\([^\n]*kGameLoadBias\) != 0;\s*\n"
            r"\s*if \(fall_sign\) \{\s*\n"
            r"\s*g_menu\.hint\(\"hint_fall_066\"", cpp):
        bad.append("tasm2vr.cpp: the Falling! hint not by the fall's own sign (HUD button 3)")
    if 'if (!fall_sign) g_menu.moment_over("hint_fall_066");' not in cpp:
        bad.append("tasm2vr.cpp: the Falling! hint not gone as the sign goes")
    # the ray: left out in a fight, after the ray is made and before it is shown
    w = order(cpp, "pointer_trigger = pointer(env, fi, g_hud_last, g_hud_last_w, g_hud_last_h, layers);",
              "if (HudRayGate::fight_hides_ray(in_combat(now) || player_fighting(), g_cine_3d) && layers.beam) {\n"
              "                layers.beam = false;",
              "g_headset->show_pointer(layers);", "fight_lines_told(ov, layers,")
    if w:
        bad.append("tasm2vr.cpp: not there, or not in this order: " + w)
    if cpp.count("g_headset->show_pointer(") != 1:
        bad.append("tasm2vr.cpp: a pointer shown elsewhere too: the fight's line does not count it")
    if "vr: 1.0.1 the white lines of this fight" not in cpp:
        bad.append("tasm2vr.cpp: no log line of a fight's white lines")
    # the phone's ray cannot be in a fight: phone_frame puts it away as one is on, before its screen's ray is asked for
    w = order(cpp, "in_combat(now) || player_fighting()", "phone_screen_frame(")
    if w:
        bad.append("tasm2vr.cpp: the phone not put away in a fight before its ray: " + w)
    # 4b: the HUD's place before the Skip is asked for
    w = order(cpp, "if (g_cine_3d && !g_hud_last_valid) {\n        g_hud_last = hud_pose(fi.head, 0.0, false);",
              "g_hud_last_valid = true;", "if (!g_cine_3d) skip_button_frame(", "skip_button_frame(fi, g_hud_last_valid,")
    if w:
        bad.append("tasm2vr.cpp: the first cutscene's Skip without the HUD's place in its first frame: " + w)
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    ok = wiring()
    ok = pure() and ok
    print("test_world_told: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
