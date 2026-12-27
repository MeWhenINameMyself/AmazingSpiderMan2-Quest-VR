# 0.6.6: what the game waits for from its pad outside its quick-time events (vr/pad_asks.h) played through the port's input path
# on the PC: builds tests/pad_asks_test.cpp with src/native/vr/motion.cpp (LLVM for Windows' clang++) and runs it (the car chase
# of MainMission001, a boss's target, the cards, the skill button, the photo mode, the mail), then checks the wiring and texts.
# Usage: python -I tools/test_pad_asks.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def wiring():
    """What is wrong with how the headset reads and answers them, and with the texts (nothing: an empty list)."""
    bad = []
    src = ROOT / "src/native/vr"
    tasm2vr = (src / "tasm2vr.cpp").read_text(encoding="utf8")
    events = (src / "game_events.cpp").read_text(encoding="utf8")
    camera = (src / "engine_camera.cpp").read_text(encoding="utf8")
    for want in ("const PadAsks asks_now = play_3d && !g_opts_shown ? pad_asks() : PadAsks{};", "in.asks = asks_now;",
                 "in.mail = mail_up;", "room_of(w, asks_now.at) - fi.hand_aim[h].position", "pad_asks_told(in, mev, now);"):
        if want not in tasm2vr:
            bad.append("tasm2vr.cpp: not there: " + want)
    if "(engine_camera_play_held() || g_cine_3d || (asks_now.dialog && !player_fighting()))" not in tasm2vr:
        bad.append("tasm2vr.cpp: the pointer does not touch a quest's dialog on")
    if "&& !asks_now.photo && !taps_up &&" not in tasm2vr:
        bad.append("tasm2vr.cpp: the pointer on the HUD is not off in the photo mode (its trigger is the shutter)")
    # read only: no store through a guest pointer, no call into the game
    block = re.search(r"PadAsks pad_asks\(\) \{.*?\n\}\r?\n.*?bool game_screen\(.*?\n\}", events, re.S)
    if not block:
        bad.append("game_events.cpp: pad_asks / game_screen not found")
    elif re.search(r"guest_ptr<(?!const )", block.group(0)) or "Cpu::call" in block.group(0):
        bad.append("game_events.cpp: pad_asks / game_screen must only read the game's memory")
    # the hold flag: out until it has been down, never for the whole run (read_gate)
    if "HoldTrust g_flag_trust[kHoldCount]" not in camera or "g_flag_bad" in camera:
        bad.append("engine_camera.cpp: a hold flag up for one frame in which he moved is left out for the whole run")
    texts = {n: (ROOT / "assets" / n).read_text(encoding="utf8") for n in ("controls.txt", "hints.txt", "whats_new.txt")}
    for label in ("Jump from car to car |", "Someone falling |", "Take a photo in a mission |", "A skill you do not have |",
                  "Next and previous mail |", "Boss target |", "When they talk |", "Zip onto a helicopter |"):
        if label not in texts["controls.txt"]:
            bad.append("assets/controls.txt has no line " + label)
    for key in ("hint_chase_101", "hint_fall_066", "hint_photo_066", "hint_skill_066", "hint_dialog_066", "hint_dock_101"):
        if 'g_menu.hint("%s"' % key not in tasm2vr:
            bad.append("tasm2vr.cpp: no hint " + key + " (each is taught in play)")
    # 1.0.1 the chase: its sign at the car's true place while it is asked for (0x571930's call of 0x18c3bc alone), what to do
    # told at once in every try, a line for each car
    if "engine_camera_dock_true(play_3d && mev.chase_ask)" not in tasm2vr:
        bad.append("tasm2vr.cpp: the car's sign is not put at its true place while the next car is asked for")
    if "kDockSignCall = 0x5719bc" not in camera or "(r[14] & ~1u) == kDockSignCall + kGameLoadBias" not in camera:
        bad.append("engine_camera.cpp: the edge marker hook does not know a dock point's sign by its caller")
    if "chase_told(a, s_was, mev, now)" not in tasm2vr or 'g_menu.note("Car chase!' not in tasm2vr:
        bad.append("tasm2vr.cpp: the chase does not say what to do as it begins")
    whats = texts["whats_new.txt"]
    at = whats.find("\n\n0.6.6")  # (0.6.7: the newer versions' sections above it)
    new = (whats[at + 2:] if at >= 0 else whats).split("\n\n0.6.5")[0]
    for word in ("car to car", "photo", "falling"):
        if not new.startswith("0.6.6") or word not in new:
            bad.append("assets/whats_new.txt 0.6.6 does not tell of: " + word)
    # (reveye, session 40) a hand points at a car in first person only (point_way): the car's hint tells third person's way
    hint = re.search(r'g_menu\.hint\("hint_chase_101",((?:\s*"(?:[^"\\]|\\.)*")+)', tasm2vr)
    said = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', hint.group(1))) if hint else ""
    if "asks_now.at_known && g_first_person" in tasm2vr and not re.search(r"third person: click the right stick", said):
        bad.append("tasm2vr.cpp hint_chase_101: in third person no hand points at a car (point_way is first person's); "
                   "it must tell the right stick's click: %r" % said)
    # the game's own photo cards (tools/vr_data.py, shown where its photo tutorial opens the camera): the headset's way in
    sys.path.insert(0, str(ROOT / "tools"))
    import vr_data
    for key in ("UI/UI_TUTO_CameraMission", "PUB/Controller_UI_Tuto_Open_camera"):
        text = vr_data.TEXTS.get(key, "")
        if "left stick" not in text or not re.search(r"\bY\b", text):
            bad.append("tools/vr_data.py: the game's card %s does not tell how the camera opens in the headset (the left "
                       "stick's click held, Y): %r" % (key, text))
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_pad_asks: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "pad_asks_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/pad_asks_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("test_pad_asks: the build failed")
    played = subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode
    bad = wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    if not bad:
        print("PASS the wiring, the hints, the Controls lines and What's new", flush=True)
    print("test_pad_asks: %s" % ("all hold" if played == 0 and not bad else "FAILED"), flush=True)
    sys.exit(1 if played != 0 or bad else 0)


if __name__ == "__main__":
    main()
