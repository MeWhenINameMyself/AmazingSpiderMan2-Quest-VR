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
#include <map>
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
    "hint_dialog_066",      // 1.0.1 (item 59 B): a talk's own panel shows A for the next line and Menu to skip it; the hint
                            // lay across it (the owner's video ...-20261220-011542)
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
    // (1.0.1: `moment`, what it is about: moment_over(moment) ends it before its time)
    void note(const char* text, double seconds, double now, const char* moment = "");
    // A note shown once ever (if hints are on): `key` remembers it.
    // 1.0.1 (item 53, review86; the owner: what is told "stops when it no longer applies ... never shows when he is already
    // doing it") `moment`: a hint about a prompt up now (the engage prompt, a car or a helicopter sign in reach, a fall):
    // never waits behind another (not spent: it comes the next time), and goes, never kept for later, when a fight or a game
    // card takes it away or its moment ends (moment_over).
    // 1.0.1 (item 59 D, rev_world): a hint counts as told (and never comes again) once it was up kTold s in all, or began kTimes
    // times; up to here it was as it was asked for: one a fight took after a blink, or that still waited its turn as he closed
    // the game, never came again.
    void hint(const char* key, const char* text, double now, bool moment = false);
    // 1.0.1 (item 63): what the character he plays has of their own (assets/roster/characters.txt, "tip"): once for each text.
    void tip(const std::string& text, double now);
    void moment_over(const char* key);
    // 1.0.1 (item 53, session 91; the owner: what is told "never shows when he is already doing it"): he did what this hint
    // teaches: it waits no more, goes if it shows, and never comes.
    void done(const char* key);
    // 1.0.1 (item 53, session 91): between two hints that waited (up to six after a fight, till now one on the other's heels), s
    static constexpr double kBreath = 1.5;
    // 1.0.1 (item 59 E): something he must know (a feature off for this start after a crash), whatever the Hints option says:
    // the next to show, a hint's time, never in a fight nor over a game card (it waits, as a hint does), and once more from
    // the start if a note of the moment ("View recentred") took its place before its time was up.
    void tell(const char* text);
    // 0.6.5: how long a hint stays: long enough to read while playing (some 15 letters a second, after 2 s to notice it)
    // 1.0.1 (item 3, the owner: our cards "linger a little bit too long ... max ... 7 seconds ... then it'll go away"): at most
    // kHintMost s (1.0.0: 7 to 16 s), at least kHintLeast for a short one; the Hints option still turns them all off.
    static constexpr double kHintLeast = 5.0, kHintMost = 7.0;
    static constexpr double kTold = 3.0;
    static constexpr int kTimes = 3;
    static double hint_seconds(const char* text) {
        const double s = 2.0 + static_cast<double>(std::strlen(text)) / 15.0;
        return s < kHintLeast ? kHintLeast : s > kHintMost ? kHintMost : s;
    }
    // 0.6.3 (the owner: "shit kept popping up during me trying to fight"): while on, no hint shows or is spent, and one
    // that was showing goes; they come after the fight.
    void quiet(bool on) { m_quiet = on; }
    // 1.0.1 (item 103, no_webs.h): he has none: a hint that teaches a web move does not come (nor is it spent)
    void no_webs(bool on) { m_no_webs = on; }
    // Session 62 (item T, the owner: "disregard any redundant/uneeded vr menu based tutorial pop ups"): while one of the
    // game's own tutorial cards is up (it teaches with the Quest prompts now: pad_asks.h game_card_up), no hint shows over
    // it or is spent; one that was showing waits, as in a fight. Logged when it changes.
    void card_up(bool on);
    // 1.0.1 (item 59 D): while on (a cutscene, the game's menu over play), a hint that waited its turn goes on waiting, and one
    // of play's that was showing goes and comes after it: a tip on swinging came up over the film's faces or the pause. One the
    // film or the menu itself brings (hint_cine_3d_069) shows (session 91: of_theirs; one of play's first asked for while it is on
    // came up over the VR options: it waits its turn now).
    void wait_on(bool on) {
        m_wait_on = on;
        if (!on) m_cut.clear();
    }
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
    struct Hint { std::string key, text; };
    struct Part { double up = 0; int begun = 0; };  // of a hint not told yet: how long it was up, how often it began
    void begin(const Hint& hint, double now, bool moment);
    void cut();
    std::deque<Hint> m_waiting;
    std::map<std::string, Part> m_part;
    std::string m_key;       // 1.0.1: of the hint that shows
    std::string m_cut;       // 1.0.1: one about a prompt up now that wait_on took away: not again while it is on
    double m_last = 0;       // 1.0.1: the last show()
    double m_gone = -10;     // 1.0.1: when the last card went (kBreath)
    Card m_card = nullptr;
    bool m_both_down = false;
    double m_both_since = 0;
    bool m_long_done = false;
    char m_text[256] = {};
    double m_until = 0;
    bool m_shown = false;
    bool m_dirty = false;
    bool m_quiet = false;
    bool m_no_webs = false;  // 1.0.1 (item 103)
    bool m_card_up = false;  // session 62: a game tutorial card is up
    bool m_is_hint = false;  // what shows is a hint (a note answers something the player did)
    bool m_wait_on = false;  // 1.0.1: wait_on
    bool m_of_this = false;  // 1.0.1: what shows came while it was on
    std::string m_moment;    // 1.0.1: the key of the hint about a prompt up now that shows ("": none)
    std::string m_tell;      // 1.0.1: what tell() was given last
};

}  // namespace tvr
