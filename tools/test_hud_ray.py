# 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: a flat straight white ribbon for a frame or two as he shot his first web;
# log 21 98.204: the card gone and the HUD pointer in play in one frame, both triggers held): vr/hud_ray.h keeps the HUD
# pointer's ray and dot back for its first moment in play and from a hand whose trigger was held as it came. Two parts:
# tests/hud_ray_test.cpp and the wiring in tasm2vr.cpp (which no PC test builds).
# Usage: python -I tools/test_hud_ray.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS"]


def pure():
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "hud_ray_test.exe"
    cmd = [str(LLVM / "clang++.exe"), *FLAGS, "-I", str(ROOT / "src/native"), str(ROOT / "tests/hud_ray_test.cpp"),
           "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        print("test_hud_ray: tests/hud_ray_test.cpp did not build")
        return False
    return subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=120).returncode == 0


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ('#include "vr/hud_ray.h"', "HudRayGate g_hud_ray;"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    call = "pointer_trigger = pointer(env, fi, g_hud_last, g_hud_last_w, g_hud_last_h, layers);"
    gate = ("if (!g_hud_ray.shown(!hud_ptr_was, g_ptr_stale[g_pointer_lock >= 0 ? g_pointer_lock : g_pointer_hand], now)) {\r\n"
            "                layers.beam = layers.dot = false;")
    i, j = cpp.find(call), cpp.find(gate.replace("\r\n", "\n"))
    if j < 0:
        j = cpp.find(gate)
    if i < 0 or j < 0 or j < i or j - i > 400:
        bad.append("tasm2vr.cpp: the HUD pointer's ray not gated right after pointer() in the HUD in 3D")
    if "vr: 0.6.11 the HUD pointer's ray not drawn in its first %.2f s in play" not in cpp:
        bad.append("tasm2vr.cpp: no log line of the gate")
    if "HudRayGate::allow_held(player_fighting(), g_cine_3d, game_card_up(asks_now))" not in cpp[:i]:
        bad.append("held HUD takes web trigger in a fight")
    # 1.0.1 (item 38): in a talk the ray and dot are hidden right after the gate (the touch kept: pointer() ran), once logged
    talk = ("if (HudRayGate::talk_hidden(asks_now.dialog, game_card_up(asks_now), g_cine_3d, g_settings.talk_pointer) &&")
    k = cpp.find(talk)
    if k < 0 or not (0 <= j < k < j + 1200) or "layers.beam = layers.dot = false;" not in cpp[k:k + 300]:
        bad.append("tasm2vr.cpp: the ray and dot not hidden in a talk (item 38) right after the gate")
    if "vr: 1.0.1 the pointer's ray and dot hidden while someone talks" not in cpp:
        bad.append("tasm2vr.cpp: no 1.0.1 log line for the talk's hidden pointer")
    st = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    sh = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    oj = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    if 'b("talk_pointer", s.talk_pointer);' not in st or "bool talk_pointer = false;" not in sh or \
            '"talk_pointer", "Pointer while people talk"' not in oj or "SUBTITLES, TALK_POINTER," not in oj:
        bad.append("option talk_pointer (Off) not in both menus")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not (LLVM / "clang++.exe").is_file():
        sys.exit("test_hud_ray: no clang++ at %s" % LLVM)
    ok = wiring()
    ok = pure() and ok
    print("test_hud_ray: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
