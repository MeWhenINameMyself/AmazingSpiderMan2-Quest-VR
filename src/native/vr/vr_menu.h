// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the in-headset actions that are the port's, not the game's, and the short notes it shows.
//
//   Both sticks clicked together      3D / big screen
//   Both sticks clicked, held 1 s     recentre the view (the headset's own recentre does it too)
//   Menu held 1 s                     the VR options (tasm2vr.cpp, InGameOptions.java); a tap is the game's Start
//
// Notes (hints, on unless the launcher turns them off) show once, the first times something is new; a hint that comes
// while another note shows waits its turn.
#pragma once

#include <cstdint>
#include <cstring>
#include <deque>
#include <string>

#include "pad.h"
#include "xr.h"

namespace tvr {

// Session 62 (item T, the owner: "the actual in game tutoirals show vr instructions properly now ... disregard any
// redundant/uneeded vr menu based tutorial pop ups"): the hints that repeat what one of the game's own cards or marked
// buttons now shows with the Quest prompts and the VR words (tools/vr_data.py, tools/touch_glyphs.py) never pop up; they
// stay on the Hints page (assets/hints.txt). Only what the game never shows pops up (VR-only: web zip and the web's own
// ways, climbing, the phone, recentre, the pause in a fight, Spider-Sense, the QTE gestures...), never in a fight, each once.
inline constexpr const char* kTaughtByTheGame[] = {
    "hint_tut_jump_067",    // the tutorial's jump/swing card (UI_TUTO_Jump / _Swing, UI_HELP_Jump_Desc)
    "hint_tut_card_067",    // a tutorial card waiting for its button: the card shows the Quest prompt
    "hint_tut_map_067",     // the map card (UI_HELP_MiniMap_Desc: Menu)
    "hint_travel_064",      // web-swing (Physics): the jump/swing cards
    "hint_travel",          // web-swing (the game's own style): the jump/swing cards
    "hint_hands_063",       // punch with a fist, web with an open hand's trigger: the fight cards (UI_HELP_MeleeAttack_Desc...)
    // (review62: not hint_reach_065 / hint_reach_both_065: the reach of open hands for a marked button is VR-only; the
    // game's prompt shows only A and none of its texts tells the reach, so those still pop up, once each, never in a fight)
    "hint_sling_065",      // a launch point the game marks (A); the Web Catapult's own card tells the slingshot
    "hint_skill_066",       // the skill card (Tutorial_19, A)
    "hint_photo_066",       // the photo card (UI_TUTO_CameraMission: hold the left stick clicked, Y)
    "hint_lift_066",        // the Web Lift skill's own cards (Skills_webleft_description_0x)
};
inline bool taught_by_the_game(const char* key) {
    for (const char* k : kTaughtByTheGame) {
        if (std::strcmp(k, key) == 0) return true;
    }
    return false;
}

struct QuickActions {
    bool recentre = false;
    bool chord_held = false;  // both sticks are down: their clicks are the port's, not the game's
};

class VrMenu {
public:
    // Each frame, with the controllers.
    QuickActions update(const quest::Controls& c, double now);
    // A note ahead of the eyes for `seconds`.
    void note(const char* text, double seconds, double now);
    // A note shown once ever (if hints are on): `key` remembers it.
    void hint(const char* key, const char* text, double now);
    // 0.6.5: how long a hint stays: long enough to read while playing (some 15 letters a second, after 2 s to notice it)
    static double hint_seconds(const char* text) {
        const double s = 2.0 + static_cast<double>(std::strlen(text)) / 15.0;
        return s < 7.0 ? 7.0 : s > 16.0 ? 16.0 : s;
    }
    // 0.6.3 (the owner: "shit kept popping up during me trying to fight"): while on, no hint shows or is spent, and one
    // that was showing goes; they come after the fight.
    void quiet(bool on) { m_quiet = on; }
    // Session 62 (item T, the owner: "disregard any redundant/uneeded vr menu based tutorial pop ups"): while one of the
    // game's own tutorial cards is up (it teaches with the Quest prompts now: pad_asks.h game_card_up), no hint shows over
    // it or is spent; one that was showing waits, as in a fight. Logged when it changes.
    void card_up(bool on);
    // No hint now: a fight, or a game card up.
    bool held() const { return m_quiet || m_card_up; }
    // What shows now is a hint (for the PC test).
    bool hint_showing(double now) const { return m_is_hint && m_text[0] != 0 && now < m_until; }
    // Shows or clears the note on the headset. `ctx` goes to the picture maker (set_card).
    void show(quest::Headset& headset, double now, void* ctx = nullptr);
    // The note's words as a picture (quest::kCardWidth x kCardHeight, GL rows), or null for the headset's own letters.
    using Card = const std::uint8_t* (*)(void* ctx, const char* text);
    void set_card(Card card) { m_card = card; }

private:
    std::deque<std::string> m_waiting;
    Card m_card = nullptr;
    bool m_both_down = false;
    double m_both_since = 0;
    bool m_long_done = false;
    char m_text[256] = {};
    double m_until = 0;
    bool m_shown = false;
    bool m_dirty = false;
    bool m_quiet = false;
    bool m_card_up = false;  // session 62: a game tutorial card is up
    bool m_is_hint = false;  // what shows is a hint (a note answers something the player did)
};

}  // namespace tvr
