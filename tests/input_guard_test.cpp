// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (session 56, inputs A, B): vr/input_guard.h and menu_guard.h's fight hold on the PC.
//  A  the cutscene's Skip by the pointer: a fresh pull on the panel in a cutscene is the game's Start; a pull held as the
//     cutscene began, off the panel, or outside a cutscene is none; one pull one Start; the check after 0.5 s.
//  B  nothing held across a change of the scene: the game's buttons spent until let go (PadSpent), BACK only from a B pressed
//     in the menu (BackEdge, logs 17 250.483), the scene's changes (SceneKey), the last 2 s of presses (PressLog), the Menu
//     button in a fight (a hold or two taps; logs 17 145.534).
// tools/test_inputs.py builds and runs it, then checks tasm2vr.cpp's and motion.cpp's wiring and the texts.
#include <cstdio>
#include <cstring>

#include "vr/input_guard.h"
#include "vr/menu_guard.h"

using namespace tvr;

namespace {

int g_bad = 0, g_all = 0;
void say(bool ok, const char* what) {
    g_all++;
    if (!ok) g_bad++;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

constexpr double kFrame = 1.0 / 72.0;

// A press of Menu (`seconds` held) then a moment let go; fight and busy as given. The last press told.
MenuGuardOut menu_press(MenuGuard& g, double& now, double seconds, bool busy, bool fight, double after = 0.3) {
    MenuGuardOut last;
    const int frames = static_cast<int>(seconds * 72.0 + 0.5);
    for (int i = 0; i <= frames; i++, now += kFrame) {
        MenuGuardIn in;
        in.now = now;
        in.button = i < frames;
        in.busy = busy;
        in.fight = fight;
        const MenuGuardOut o = g.update(in);
        if (o.press != kMenuNone) last = o;
    }
    for (double t = 0; t < after; t += kFrame, now += kFrame) {
        MenuGuardIn in;
        in.now = now;
        in.busy = busy;
        in.fight = fight;
        const MenuGuardOut o = g.update(in);
        if (o.press != kMenuNone) last = o;
    }
    return last;
}

}  // namespace

int main() {
    // ---------------- A: the cutscene's Skip
    {
        CineSkip k;
        double now = 50;
        int starts = 0, presses = 0;
        // play: a trigger on the HUD panel outside a cutscene is no Start
        for (int i = 0; i < 20; i++, now += kFrame) {
            const SkipOut o = k.update(SkipIn{now, false, true, i >= 5 && i < 10, 0.9f, 0.8f});
            starts += o.start;
        }
        say(starts == 0, "A: a pull on the panel outside a cutscene: no Start");
        // a cutscene: a fresh pull on the panel = Start, once for the pull however long it is held
        for (int i = 0; i < 72; i++, now += kFrame) {
            const SkipOut o = k.update(SkipIn{now, true, true, i >= 10 && i < 40, 0.88f, 0.82f});
            starts += o.start;
            presses += o.pressed;
        }
        say(starts == 1 && presses == 1, "A: a cutscene, one pull on its screen held 0.4 s: one Start, one logged press");
    }
    {
        CineSkip k;
        double now = 80;
        int starts = 0;
        // the trigger held from the swing as the cutscene begins: nothing until let go, then a fresh pull skips
        bool held_said = false;
        for (int i = 0; i < 200; i++, now += kFrame) {
            const bool cut = i >= 20;
            const bool press = i < 60 || (i >= 100 && i < 110);
            const SkipOut o = k.update(SkipIn{now, cut, true, press, 0.5f, 0.5f});
            starts += o.start;
            held_said = held_said || o.held;
            if (i == 99) say(starts == 0, "A: a trigger held from play into the cutscene: no Start while held");
        }
        say(starts == 1, "A: ... let go and pulled again: the Start");
    }
    {
        CineSkip k;
        double now = 120;
        int starts = 0, presses = 0;
        // off the panel: the press is logged, no Start
        for (int i = 0; i < 40; i++, now += kFrame) {
            const SkipOut o = k.update(SkipIn{now, true, false, i >= 5 && i < 10, 1.3f, 0.5f});
            starts += o.start;
            presses += o.pressed;
        }
        say(starts == 0 && presses == 1, "A: a pull with the dot off the panel: logged, no Start");
        // two quick pulls 0.15 s apart: one Start (kSkipAgain), the second logged as too soon
        int soon = 0;
        for (int i = 0; i < 40; i++, now += kFrame) {
            const bool press = (i >= 5 && i < 8) || (i >= 16 && i < 19);
            const SkipOut o = k.update(SkipIn{now, true, true, press, 0.9f, 0.8f});
            starts += o.start;
            soon += o.soon;
        }
        say(starts == 1 && soon == 1, "A: two pulls 0.15 s apart: one Start, the second none (no double Start)");
        // the check 0.5 s on: the cutscene ended (skipped)
        bool checked = false, ended = false;
        for (int i = 0; i < 72; i++, now += kFrame) {
            const bool press = i >= 30 && i < 33;
            const SkipOut o = k.update(SkipIn{now, i < 45, true, press, 0.9f, 0.8f});
            if (o.check) checked = true, ended = o.ended;
        }
        say(checked && ended && k.ended == 1, "A: 0.5 s after the Start the line says the cutscene is over");
    }
    // ---------------- B: the scene and what is held across it
    {
        SceneKey s;
        say(s.step(false, 0), "B: the first frame is a change (a press held at the start is spent)");
        say(!s.step(false, 0), "B: the same scene: no change");
        say(s.step(false, 1), "B: a menu opens: a change");
        say(!s.step(true, 0) && s.step(false, 1), "B: the VR options open and close over the same menu: the first frame back is a change");
        say(!s.step(false, 1) && s.step(false, 0), "B: the menu closes: a change");
    }
    {
        // R2 held (a swing) and B (the web) held as the pause opens: both spent until the port lets them go
        PadSpent p;
        double v[22] = {};
        v[2] = 1;
        v[16] = 1;
        v[3] = 0.7;  // (the stick: never spent)
        int n = p.filter(v, false);
        say(n == 0 && v[2] == 1 && v[16] == 1, "B: in play R2 and B go to the game");
        v[2] = v[16] = 1;
        v[3] = 0.7;
        n = p.filter(v, true);
        say(n == 2 && v[2] == 0 && v[16] == 0 && v[3] == 0.7, "B: the scene changes with R2 and B held: both up at once, the stick kept");
        bool kept = true;
        for (int f = 0; f < 50; f++) {
            v[2] = v[16] = 1;
            p.filter(v, false);
            kept = kept && v[2] == 0 && v[16] == 0;
        }
        say(kept, "B: ... still held 50 frames: still up (no press in the menu)");
        v[2] = 0;
        v[16] = 1;
        p.filter(v, false);
        v[2] = 1;
        v[16] = 1;
        p.filter(v, false);
        say(v[2] == 1 && v[16] == 0, "B: R2 let go and pressed again: the game's; B still held from before: still up");
        // a Start (the Skip's, a Menu tap's) still down as the cutscene ends: up at once, so it is no pause in play
        double w[22] = {};
        w[17] = 1;
        p.filter(w, false);
        w[17] = 1;
        p.filter(w, true);
        say(w[17] == 0 && p.spent(17), "B: Start still down as the cutscene ends: let go at once");
    }
    {
        // BACK: only a B pressed while the menu is up
        BackEdge b;
        bool back = b.update(false, false, true);
        back = b.update(true, false, false);  // B pressed in play (the web)
        say(!back, "B: B in play: no BACK");
        back = b.update(true, true, true);  // the pause opens with B held (logs 17 250.483)
        bool any = back;
        for (int f = 0; f < 40; f++) any = b.update(true, true, false) || any;
        say(!any, "B: B held from play into the pause menu: no BACK (no \"Main Menu?\")");
        b.update(false, true, false);
        back = b.update(true, true, false);
        say(back, "B: ... let go and pressed in the menu: BACK");
        back = b.update(true, true, false);
        say(back, "B: ... held: BACK stays down (one press)");
        back = b.update(true, false, true);
        say(!back && !b.down(), "B: the menu closes with B held: BACK let go");
        back = b.update(true, true, true);
        say(!back, "B: the VR options closed over a menu with B held (their back): no BACK");
    }
    {
        PressLog l;
        l.add(9.9, "A");
        l.add(11.2, "Start");
        l.add(11.9, "a touch at 0.10, 0.16");
        char buf[200];
        l.recent(12.0, 2.0, buf, sizeof buf);
        std::printf("     %s\n", buf);
        say(std::strstr(buf, "A ") == nullptr && std::strstr(buf, "Start 0.80 s before") != nullptr &&
                std::strstr(buf, "touch at 0.10, 0.16 0.10 s before") != nullptr,
            "B: the last 2 s of presses, oldest first, the older one left out");
        l.recent(20.0, 2.0, buf, sizeof buf);
        say(std::strcmp(buf, "none") == 0, "B: none in the last 2 s: \"none\"");
        for (int i = 0; i < 100; i++) l.add(30.0 + i * 0.01, "X");
        l.recent(31.0, 2.0, buf, 64);
        say(std::strlen(buf) < 64, "B: many presses: the line is cut to its room, never past it");
    }
    {
        // the Menu button in a fight: a short tap (a brush between blows) is no pause; held a moment or tapped twice it is
        MenuGuard g;
        double now = 200;
        MenuGuardOut o = menu_press(g, now, 0.08, true, true, 1.0);
        say(o.press == kMenuRefused && o.why == kMenuWhyQuick, "B: in a fight, a 0.08 s tap of an open, still hand: no pause (logs 17 145.534)");
        o = menu_press(g, now, 0.33, true, true);
        say(o.press == kMenuPause, "B: in a fight, Menu held 0.33 s: the pause");
        o = menu_press(g, now, 0.08, true, true, 0.2);
        const MenuGuardOut o2 = menu_press(g, now, 0.08, true, true);
        say(o.press == kMenuRefused && o2.press == kMenuPause, "B: in a fight, two taps 0.3 s apart: the pause on the second");
        o = menu_press(g, now, 0.08, true, true, 0.9);
        const MenuGuardOut o3 = menu_press(g, now, 0.08, true, true);
        say(o.press == kMenuRefused && o3.press == kMenuRefused, "B: in a fight, two taps 1 s apart: neither pauses");
        o = menu_press(g, now, 0.08, false, false);
        say(o.press == kMenuPause, "B: on his feet, no fight: a tap pauses (as before)");
        o = menu_press(g, now, 0.08, true, false);
        say(o.press == kMenuPause, "B: swinging (busy, no fight), still open hand: a tap pauses (0.6.8's way)");
        o = menu_press(g, now, 1.2, true, true);
        say(o.press == kMenuOptions, "B: in a fight, held 1 s: the VR options (as before)");
    }
    std::printf("input_guard_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
