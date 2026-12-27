"""TASM2 Quest VR 1.0.1 (item 23d): the waypoint toward the crime he chose on the phone (vr/crime_waypoint.h): the red
mark on the wrist map's rim, and the game's arrow turned to the crime for its own update alone (third person). Host test
(tests/crime_waypoint_test.cpp), the game's code it stands on (when the game's library is there: re/bin/libtasm2arm32.so), the
wrist's shader (when a glslangValidator is there), and the wiring.

    python -I tools/test_crime_waypoint.py
"""
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
GLSLANG = Path("C:/RACQuest/toolchain/android/emulator/lib64/vulkan/glslangValidator.exe")


def pure():
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I" + str(ROOT / "src/native"),
               "-I" + str(ROOT / "src/native/xr"),
               str(ROOT / "tests/crime_waypoint_test.cpp"), "-o", str(exe)]
        if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
            print("FAIL tests/crime_waypoint_test.cpp did not build")
            return False
        return subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0


def game_code():
    so = ROOT / "re/bin/libtasm2arm32.so"
    if not so.exists():
        print("(the game's library is not here: its code not compared)")
        return True
    data = so.read_bytes()
    phoff = struct.unpack_from("<I", data, 0x1C)[0]
    es, n = struct.unpack_from("<HH", data, 0x2A)
    loads = [struct.unpack_from("<IIIII", data, phoff + i * es) for i in range(n)]

    def word(va):
        for t, off, v, _, size in loads:
            if t == 1 and v <= va < v + size:
                return struct.unpack_from("<I", data, off + va - v)[0]
        return None
    want = {0x21EB34: (0xEB099A5F, "each step: the quests' manager's update ..."),
            0x485594: (0xEAFFFF53, "... on to 0x4852e8 ..."),
            0x485334: (0xEBFF6532, "... and to 0x45e804, which points the arrow in free roam"),
            0x45E988: (0xE5941018, "a mission's start: that entity's own id (+0x18) ..."),
            0x45E9A0: (0xEAFB51A7, "... to the setter, kind 0"),
            0x45E9FC: (0xE3550001, "the story's missions first (type 1)"),
            0x333060: (0xEAFFFF42, "the setter: the three stores, then the arrow's colour, and no more"),
            0x333EE8: (0xE5D432F2, "the arrow's update: is a target set ..."),
            0x333EEC: (0xE3530000, "... not 0 is (the port's 2 is one)"),
            0x333EF4: (0xE59492F4, "its id"),
            0x33421C: (0xEB037BC3, "looked up in the entities' map (0x413130)"),
            0x3342A0: (0x15C492F2, "not in it: forgotten"),
            0x33A424: (0xE3530000, "the arrow's drawing: not 0 is a target there too"),
            0x3330C8: (0xE3530000, "and in 0x333064, which clears it"),
            0x1FE5BC: (0xE5D331AC, "the map takes no waypoint: the byte at +0x1ac"),
            0x45E608: (0xE5900224, "nor with the manager's +0x224 0")}
    h = (ROOT / "src/native/vr/crime_waypoint.h").read_text(encoding="utf8")
    words = re.search(r"kSetterWords\[7\] = \{([^}]*)\}", h)
    for i, w in enumerate(re.findall(r"0x[0-9a-f]+", words.group(1) if words else "")):
        want[0x333044 + 4 * i] = (int(w, 16), "the setter's code as the header has it")
    ok = len(want) == 23
    for va, (w, what) in want.items():
        if word(va) != w:
            print("FAIL the game's code at %#x is %s, not %#x: %s" % (va, word(va) and hex(word(va)), w, what))
            ok = False
    return ok


def shader():
    mm = (ROOT / "src/native/vr/minimap.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    m = re.search(r'kWristFs = R"\((.*?)\)"', mm, re.S)
    if m is None or "u_way" not in m.group(1):
        print("FAIL the wrist map's shader has no mark")
        return False
    consts = ("\nprecision highp float;\nconst vec2 kStage = vec2(1136.0, 640.0);\nconst vec2 kCentre = vec2(107.0, 105.0);\n"
              "const float kInner = 104.0;\nconst float kOuter = 110.0;\nconst float kCornerX = 256.0;\n"
              "const float kCornerY0 = 8.0;\nconst float kCornerY1 = 208.0;\nconst int kSamples = 11;\nconst int kCovered = 3;\n")
    text = m.group(1).replace("%s", consts, 1)
    if m.group(1).count("%") != 1 or len(text) > 2047:
        print("FAIL the wrist map's shader does not fit link()'s buffer (%d of 2047), or has a %% of its own" % len(text))
        return False
    if not GLSLANG.is_file():
        print("(no glslangValidator: the wrist's shader not compiled)")
        return True
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / "wrist.frag"
        p.write_text(text, encoding="utf8", newline="\n")
        r = subprocess.run([str(GLSLANG), str(p)], capture_output=True, text=True, stdin=subprocess.DEVNULL)
        if r.returncode != 0:
            print("FAIL the wrist map's shader: " + r.stdout)
        return r.returncode == 0


def wiring():
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    ui = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/PhoneUi.java").read_text(encoding="utf8")
    cam = (ROOT / "src/native/vr/engine_camera.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    pm = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/PhoneMap.java").read_text(encoding="utf8")
    want = [
        (cpp, "crime_waypoint_frame(now, in_combat(now) || player_fighting());", "looked at in play, a fight known"),
        (cpp, "        g_crimes.clear();\n        crime_waypoint_frame(now, false);\n        return;", "off with the alerts' option"),
        (cpp, "[](int id) { return g_crime_book.told_of(id); }", "only a crime the phone tells of"),
        (cpp, "    engine_camera_arrow_to(fight ? minimap::kNoId : g_crime_waypoint.on(), g_frames);\n}", "the arrow asked for each frame, never in a fight"),
        (cam, "    if (!g_plan.own || held_camera() || g_wrote_frame != g_frame) {\n        // 1.0.1 (item 23d", "turned only where the arrow shows"),
        (cam, "g_frame - g_arrow_crime_frame <= 1 &&", "... and only as the last frame asked"),
        (cam[cam.index("void engine_camera_after_step() {"):cam.index("write_inputs(g_node, g_game_in);")], "    g_arrow_turn.back(", "the game's own target back after every step"),
        (cpp, "env->NewFloatArray(10)", "the phone's answer has his choice"),
        (cpp, "env->GetFloatArrayRegion(g_phone_map_out, 0, 10, g_phone_map_view);", "... read"),
        (cpp, "minimap::draw_wrist_disc(tex, w, ht, hud, g_mm_glance.alpha, marked ? way : nullptr);", "the wrist's mark"),
        (cpp, "now - g_map_way_at < 0.5 && !in_combat(now) && !player_fighting() &&", "no mark in a fight"),
        (ui, "map.choice(out);", "his choice handed over"),
        (pm, "chosen = a.id;", "his choice kept"),
    ]
    ok = True
    for text, s, what in want:
        if s not in text:
            print("FAIL not there: %s: %s" % (what, s))
            ok = False
    # his tap or A alone: nothing else in the phone's code shows an alert on the Map, and nothing but it chooses one
    if "write_target" in cpp or cam.count("g_arrow_turn.turn(") != 1:
        print("FAIL the game's target is written somewhere else than round the arrow's own update")
        ok = False
    if len(re.findall(r"map\.show\(", ui)) != 2 or cpp.count("g_crime_waypoint.chosen(") != 1:
        print("FAIL a crime may be chosen by more than his tap (PhoneUi map.show, tasm2vr.cpp chosen)")
        ok = False
    return ok


def main():
    ok = True
    for part in (wiring, game_code, shader, pure):
        try:
            ok = part() and ok
        except OSError as e:
            print("FAIL %s: %s" % (part.__name__, e))
            ok = False
    print("test_crime_waypoint: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
