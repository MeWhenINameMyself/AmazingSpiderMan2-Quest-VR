// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59 D; the check of item 5: "about 1.5 s of night skyline before the opening cutscene"). What the
// owner's videos show as a loading ends (155430 at 17.3 to 21 s, 145621 at 1.6 to 5.5 s, 230905 at 15.1 to 18.4 s) and what the
// logs say of it (34 loadings, every one): the game's step that hands over to play leaves the game's own black "Loading..." on
// its picture, and the next step, the first of 3D play, takes 1.1 to 2.1 s: that black card (in a quest loaded from play: no
// card at all, the old place dimmed) stood there all that time; then the port's calm place alone (the dusk skyline) for 0.8 to
// 1.6 s, as the cutscene waited for the game's projection and its opening is black dot for dot; and over a paused world the
// first 3D pictures were not covered: 0.3 s of plain black. Here: the loading's own last picture stays on its card from that
// step on, through the wait and through the game's black, until the first drawn picture of the 3D fades in over it
// (dark_cover.h's cross-fade: the card lies under the eyes' layer then).
//  - a loading: a menu of the game's that ends into play with its main menu's name (_MainMenu, _Controller, or none known), or
//    within kRecent of a step of kLongStep s. The pause menu let go of (no such step in any log) stays 0.6.10's: no card.
//  - never stuck: a 2D frame with neither menu nor wait gives it up after kMostFlat s, 3D after kMost3d, and a card or a talk of
//    the game's in 3D at once (its HUD must be seen); the big screen shows the game's picture from its next frame on.
// Pure: tests/load_card_test.cpp (tools/test_load_card.py), with dark_cover.h, frame by frame as the logs' loadings ran.
#pragma once

#include <cstring>

namespace tvr {

struct LoadCard {
    static constexpr double kLongStep = 0.7;  // seconds: a game step this long under a menu is a loading's
    static constexpr double kRecent = 2.0;    // ... for this long after it
    static constexpr double kMostFlat = 4.0;  // 2D frames of neither a menu nor a wait
    static constexpr double kMost3d = 12.0;   // 3D frames whose picture never came

    bool on = false;         // the loading's last picture stays on its card this frame
    double since = -1;       // from when
    double long_until = -100;  // the last long step's end under a menu

    // The game's screen named `name` (game_events.h game_screen; "" none known yet): one a loading ends from.
    static bool main_menu(const char* name) {
        return name[0] == 0 || std::strncmp(name, "_MainMenu", 9) == 0 || std::strncmp(name, "_Controller", 11) == 0;
    }

    // After the step of a frame begun as a menu's (the loading is one): `play_now` the game's play flag after it, the world
    // drawn in it too (the next frame is 3D play); `step_s` how long it took. True: its picture is not the loading's any more
    // (the game's black "Loading..."): the card keeps the one before.
    bool menu(bool main, bool play_now, double step_s, double now) {
        const double end = now + step_s;
        if (step_s >= kLongStep) long_until = end;
        const bool loads = play_now && (main || end - long_until <= kRecent);
        if (loads && !on) since = end;
        on = loads;
        return on;
    }
    // A frame of the game's 2D that is no menu's: `wait` the 3D not shown yet by the port or the film's screen still black,
    // `own` the game's own picture is the one to see: the big screen he chose, or a film on the screen that is lit.
    bool flat(bool wait, bool own, double now) {
        on = on && !own && (wait ? now - since <= kMost3d : now - since <= kMostFlat);
        return on;
    }
    // A 3D frame: `covered` its picture still under the cover (dark_cover.h, fading in too), `wanted` something of the game's
    // HUD waits for him.
    bool in_3d(bool covered, bool wanted, double now) {
        on = on && covered && !wanted && now - since <= kMost3d;
        return on;
    }
};

}  // namespace tvr
