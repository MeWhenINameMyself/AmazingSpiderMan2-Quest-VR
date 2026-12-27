// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: a flat straight white ribbon for a frame or two as he shot his first web;
// his log 21 at 98.204: "a game tutorial card is gone" and, the same frame, "the HUD pointer came in play with the left / right
// trigger held"): as a card's tutorial step ends the game still holds its play for a moment, so the HUD pointer came in play
// (tasm2vr.cpp, the HUD in 3D) and its ray was drawn from his hand while he was already shooting a web. Its ray and dot are
// drawn only once the HUD pointer has been in play for kSettle s, and never from a hand whose trigger was held as it came
// (that trigger stays the game's until let go: menu_guard.h's rule). The pointer itself (its touch) works as before.
#pragma once

namespace tvr {

struct HudRayGate {
    // Log 21, 417.364: a held frame after the tutorial stole a combat shot.
    static bool allow_held(bool fighting, bool cinema, bool card) {
        return !fighting || cinema || card;
    }
    // 1.0.1 (item 38; the owner's video 014429: "the pointer shows on the right hand" while an NPC talks, "lets get rid of that"):
    // in a quest's talk the game's own pad prompts carry the line on (A: the next line, Menu: skip the talk), so the HUD pointer's
    // ray and dot are not drawn there (its touch works as before, and the triggers stay no webs); a card, tutorial or skill
    // pop-up over the talk (something to tap) keeps them, a cutscene's Skip keeps them, and option talk_pointer shows them always.
    static bool talk_hidden(bool dialog, bool card, bool cinema, bool option_on) {
        return dialog && !card && !cinema && !option_on;
    }
    // 1.0.1 (item 8, "a white strand in fights"; session 68's video B at 422 s: a thin white line from his hand to the HUD's minimap
    // while a card of the game's was up in a fight): no ray from his hand in a fight, whatever is up; its dot alone says where he
    // points (its touch as before). A cutscene's Skip keeps it.
    static bool fight_hides_ray(bool fight, bool cinema) { return fight && !cinema; }
    static constexpr double kSettle = 0.25;
    double from = -1;  // when the HUD pointer came in play (-1: not in play)
    // Each frame the HUD pointer is in play in 3D: `fresh` it was not the frame before, `stale` the pointing hand's trigger held
    // since it came. True: its ray and dot are drawn.
    bool shown(bool fresh, bool stale, double now) {
        if (fresh || from < 0) from = now;
        return !stale && now - from >= kSettle;
    }
    void out() { from = -1; }
};

}  // namespace tvr
