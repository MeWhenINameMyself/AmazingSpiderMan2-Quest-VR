// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.8 (move44, move46): no menu opens by accident in 3D play (vr/menu_guard.h) on the PC: the Menu button's
// press as a busy player makes it by accident (a brush while the left hand clenches a landing, a swing, a blow) and as he
// makes it on purpose (a still, open left hand, anywhere; anything on his feet, as 0.6.7), the controller's speed, the HUD
// minimap's square the pointer never begins a touch on in play, and what opened a menu (the one log line).
// tools/test_menu_guard.py builds and runs it, then checks tasm2vr.cpp's wiring (which no PC test builds).
#include <cstdio>

#include "vr/menu_guard.h"

using namespace tvr;

namespace {

int g_bad = 0, g_all = 0;
void say(bool ok, const char* what) {
    g_all++;
    if (!ok) g_bad++;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

// A press of the Menu button: `seconds` held, frames of 1/72 s; `busy`, the left grip and the controller's speed meanwhile.
// What came of it (the last press the guard told).
MenuGuardOut press(MenuGuard& g, double& now, double seconds, bool busy, float grip, float speed, int* frames_told = nullptr) {
    MenuGuardOut last;
    int told = 0;
    const int frames = static_cast<int>(seconds * 72.0 + 0.5);
    for (int i = 0; i <= frames + 1; i++) {
        MenuGuardIn in;
        in.now = now;
        in.button = i < frames;
        in.busy = busy;
        in.grip = grip;
        in.speed = speed;
        const MenuGuardOut o = g.update(in);
        if (o.press != kMenuNone) last = o, told++;
        now += 1.0 / 72.0;
    }
    // a moment let go
    for (int i = 0; i < 20; i++, now += 1.0 / 72.0) {
        MenuGuardIn in;
        in.now = now;
        const MenuGuardOut o = g.update(in);
        if (o.press != kMenuNone) last = o, told++;
    }
    if (frames_told != nullptr) *frames_told = told;
    return last;
}

}  // namespace

int main() {
    say(!options_can_transfer(false, false, true), "offhand held at setup entry cannot become a click");
    say(options_can_transfer(false, false, false), "after release the other pointer can take over for a fresh press");
    say(!options_can_transfer(false, true, false), "drag stays on its original hand");
    char what[200];
    double now = 100;
    // ---- on his feet (not busy): every press as 0.6.7 had it, a clench or a moving hand too
    {
        MenuGuard g;
        int told = 0;
        MenuGuardOut o = press(g, now, 0.12, false, 0.0f, 0.0f, &told);
        say(o.press == kMenuPause && told == 1, "a tap on his feet: the game's pause, once");
        o = press(g, now, 0.12, false, 0.95f, 3.0f);
        say(o.press == kMenuPause, "a tap on his feet with the grip squeezed and the hand moving: the pause (0.6.7's way)");
        o = press(g, now, 1.3, false, 0.9f, 0.0f, &told);
        say(o.press == kMenuOptions && told == 1, "held 1 s on his feet: the VR options, once, nothing on its let-go");
    }
    // ---- busy (swinging, in the air, on a wall, holding one or a web, fighting): brushes are no press
    for (const float grip : {0.65f, 0.8f, 1.0f}) {
        for (const double held : {0.02, 0.06, 0.15, 0.4}) {
            MenuGuard g;
            const MenuGuardOut o = press(g, now, held, true, grip, 0.3f);
            std::snprintf(what, sizeof what, "busy, the left grip at %.2f, the button down %.0f ms: no pause (refused: %s)", grip,
                          held * 1000, menu_why_name(o.why));
            say(o.press == kMenuRefused && o.why == kMenuWhyClench, what);
        }
    }
    for (const float speed : {1.6f, 2.5f, 5.0f}) {
        MenuGuard g;
        const MenuGuardOut o = press(g, now, 0.1, true, 0.1f, speed);
        std::snprintf(what, sizeof what, "busy, the open left hand moving at %.1f m/s (a swing, a landing): no pause", speed);
        say(o.press == kMenuRefused && o.why == kMenuWhyMoving, what);
    }
    {
        MenuGuard g;
        const MenuGuardOut o = press(g, now, 1.2, true, 0.9f, 0.2f);
        say(o.press == kMenuRefused, "busy, held 1 s with the grip squeezed: no VR options");
    }
    // a press that begins on his feet and goes on as he leaves them (a jump), and one squeezed for a frame only
    {
        MenuGuard g;
        MenuGuardIn in;
        in.now = now, in.button = true;
        g.update(in);
        in.now += 0.03, in.busy = true, in.grip = 0.9f;
        g.update(in);
        in.now += 0.03, in.busy = false, in.grip = 0.0f;
        g.update(in);
        in.now += 0.03, in.button = false;
        const MenuGuardOut o = g.update(in);
        say(o.press == kMenuRefused && o.why == kMenuWhyClench, "busy for a frame of the press with the grip squeezed: no pause");
        now = in.now + 1;
    }
    // ---- a deliberate press while busy: a still, open left hand
    for (const double held : {0.08, 0.2, 0.6}) {
        MenuGuard g;
        int told = 0;
        const MenuGuardOut o = press(g, now, held, true, 0.2f, 0.4f, &told);
        std::snprintf(what, sizeof what, "busy, a still open left hand taps %.0f ms: the pause, once", held * 1000);
        say(o.press == kMenuPause && told == 1, what);
    }
    {
        MenuGuard g;
        const MenuGuardOut o = press(g, now, 1.2, true, 0.1f, 0.2f);
        say(o.press == kMenuOptions, "busy, a still open left hand holds it 1 s: the VR options");
    }
    // ---- the controller's speed (the frames' poses, m/s)
    {
        HandSpeed hs;
        double t = 0;
        float x = 0;
        for (int i = 0; i < 40; i++, t += 1.0 / 72.0, x += 2.0f / 72.0f) hs.update(true, quest::Vec3{x, 1, 0}, t);
        std::snprintf(what, sizeof what, "a controller moving 2 m/s: %.2f m/s", hs.speed());
        say(hs.speed() > 1.9f && hs.speed() < 2.1f, what);
        for (int i = 0; i < 40; i++, t += 1.0 / 72.0) hs.update(true, quest::Vec3{x, 1, 0}, t);
        say(hs.speed() < 0.01f, "... still again: 0");
        hs.update(false, quest::Vec3{}, t);
        say(hs.speed() == 0, "... not tracked: 0");
    }
    // ---- the HUD's minimap (the interface's 1136 x 640 stage, the clip at 107, 105)
    {
        const auto uv = [](float x, float y, float& u, float& v) { u = x / 1136.0f, v = y / 640.0f; };
        float u, v;
        bool ok = true;
        for (const float dx : {-100.0f, 0.0f, 100.0f})
            for (const float dy : {-100.0f, 0.0f, 100.0f}) uv(107 + dx, 105 + dy, u, v), ok = ok && hud_on_minimap(u, v);
        say(ok, "the minimap's disc, ring and its square's corners: on it");
        uv(568, 320, u, v);
        bool off = !hud_on_minimap(u, v);
        uv(107 + 125, 105, u, v);
        off = off && !hud_on_minimap(u, v);
        uv(1000, 560, u, v);
        off = off && !hud_on_minimap(u, v);
        uv(107, 105 + 130, u, v);
        off = off && !hud_on_minimap(u, v);
        say(off, "the middle, beside it, below it and the far corner: off it");
    }
    // ---- what opened it: the port's last press within 1.5 s, else the game itself
    {
        MenuCause c;
        say(c.recent(10) == nullptr, "nothing pressed: the game itself");
        c.set("the Menu button's tap", 10);
        say(c.recent(11.4) != nullptr && c.recent(11.6) == nullptr, "a press 1.4 s ago names it, 1.6 s ago no more");
    }
    // ---- 0.6.10 the menu's card as the menu goes (logs_19 77.5: the map's 40 or so things, fading, the world alone, the
    // step that ends it, 3D play)
    {
        MenuCard c;
        double t = 10;
        bool ok = true;
        for (int i = 0; i < 20; i++, t += 0.05) ok = ok && c.step(true, false, 40, t) == kCardShow;
        say(ok, "a menu on the card: the game's picture, every frame");
        const bool alone = c.step(true, false, 0, t) == kCardKeep, two = c.step(true, false, 1, t + 0.13) == kCardKeep;
        say(alone && two, "its interface gone, the world alone: the menu's last picture kept");
        say(c.step(true, true, 12, t + 0.25) == kCardHide, "the step that ended it (the game's own view and HUD): no card");
        say(c.step(false, true, 0, t + 0.3) == kCardShow, "3D play: nothing held");
        // the next menu: its first pictures have no interface yet, nothing of the last menu is kept for them
        say(c.step(true, false, 0, t + 5) == kCardShow, "a menu coming up: the game's picture from its first frame");
        // a page between two others, and a film (one thing drawn) in a menu
        for (int i = 0; i < 5; i++) c.step(true, false, 30, t + 6);
        say(c.step(true, false, 2, t + 6.1) == kCardKeep && c.step(true, false, 25, t + 6.2) == kCardShow,
            "between two pages: the last one kept, then the next");
        say(c.step(true, false, 1, t + 6.5) == kCardKeep && c.step(true, false, 1, t + 6.7) == kCardShow &&
                c.step(true, false, 1, t + 9) == kCardShow, "a film in a menu: shown after 0.4 s, and goes on");
        MenuCard few;  // a small box alone: never taken for a page
        few.step(true, false, 4, 1);
        say(few.step(true, false, 1, 1.1) == kCardShow, "a menu of few things: never held");
        MenuCard off;
        say(off.step(false, true, 0, 1) == kCardShow && off.step(false, false, 50, 2) == kCardShow, "no menu: nothing held");
    }
    std::printf("menu_guard_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
