# 1.0.1 (item 59 D) a loading's end: its last picture stays on its card until the game's first drawn picture in 3D (no black
# "Loading..." card, no skyline alone, no black world). Builds and runs tests/load_card_test.cpp (vr/load_card.h with dark_cover.h,
# frame by frame as the owner's logs ran), then checks the wiring in tasm2vr.cpp and the layer's place in xr_openxr.cpp.
# Usage: python -I tools/test_load_card.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def wiring():
    bad = []
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    xr = (ROOT / "src/native/xr/xr_openxr.cpp").read_text(encoding="utf8")
    for want in ('#include "vr/load_card.h"',
                 # the step that ends it: the play flag read after it, the world drawn in it; the menu's own name, not play's
                 'if (game_screen(name) && std::strncmp(name, "_Ingame", 7) != 0) std::memcpy(g_load_menu, name, sizeof g_load_menu);',
                 "load_hold = g_load_card.menu(LoadCard::main_menu(g_load_menu), play, t_step1 - t_step0, now);",
                 "const bool film = cine.screen && g_skip_in.picture;",
                 "load_hold = g_load_card.flat(cine_wait || (cine.screen && !film), g_big_screen || film, now);",
                 'std::memcpy(g_load_menu, "-", 2);',
                 # the card: the loading's last picture kept, where it was
                 "const bool card_hide = card == kCardHide && (eyes || stage) && !load_hold;",
                 "const bool card_keep = load_hold || (!card_hide && card != kCardShow);",
                 "if (card == kCardShow && !load_hold) {",
                 "g_load_panel = panel;\n                g_load_panel.keep = g_load_panel.visible = true;",
                 # in 3D: under the covered pictures, the HUD not drawn into the same picture meanwhile
                 "if (g_load_card.in_3d(g_dark.on, game_card_up(asks_now) || asks_now.dialog, now)) {",
                 "g_load_panel.under_eyes = true;",
                 "if (!g_load_card.on && g_hud_empty_frames < 10) {",
                 # the first 3D picture after a loading over the paused world covered too
                 "if (g_load_card.on && !three_d) g_prev_stage_only = g_settings.menu_room && g_headset->backdrop_ready();",
                 # the Quest menu up meanwhile: the card stays
                 "g_headset->finish_frame(fi.should_render, true, g_load_card.on ? g_load_panel : quest::PanelLayer{});",
                 "vr: 1.0.1 a loading ends (from the game's %s", "vr: 1.0.1 the loading's picture gone in %s after"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    a = cpp.find("g_dark.step(dark_allowed")
    b = cpp.find("g_load_card.in_3d(")
    if not 0 <= a < b:
        bad.append("tasm2vr.cpp: the 3D's card decided before the cover's step")
    a = xr.find("const uint32_t eyes_at = count;")
    b = xr.find("layers[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projection);")
    c = xr.find("if (panel.under_eyes && see_through) std::rotate(layers + eyes_at, layers + count - 1, layers + count);")
    if not 0 <= a < b < c:
        bad.append("xr_openxr.cpp: the card is not put under the eyes' see-through layer")
    if "bool under_eyes = false;" not in (ROOT / "src/native/xr/xr.h").read_text(encoding="utf8"):
        bad.append("xr.h: no PanelLayer::under_eyes")
    for x in bad:
        print("FAIL " + x)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_load_card: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "load_card_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/load_card_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_load_card: tests/load_card_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_load_card: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
