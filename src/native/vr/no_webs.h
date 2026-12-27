// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 103): WHO HAS NO WEBS FIGHTS WITH HIS BODY. The owner: "make it so the flash and other characters who have no
// web moves/combos of course dont use those and instead have only melee based moves/combos since they dont have webs". One line says who:
// `webs = no` in assets/roster/characters.txt (option webs_for_all: everybody has them again, at once). This file is the rules, all of
// them; game_events.cpp (no_webs_game.inl) keeps the GAME from beginning a web move, tasm2vr.cpp (no_webs_play.inl) makes his web inputs
// into blows and holds.
// THE GAME'S WEB MOVES, read from its graphs (session18/controls: MCCombat, MC) and its clips' own events (anims/spiderman_anim.bdae):
// a clip with combatshoot*, combatball*, combatsealball*, webpullstart
// or an "S_...web" sound draws, sounds or pulls a web (read with work75/flash102/m103/webclips.py).
//   skill   state, how he gets there                                 without webs
//   21      a web ball: the web button (B)                           the button is a blow (X)
//   68..70  D4, D5, D6: B in a blow's window                         a blow: C1, C3 to C7 go on
//   74..76  E7, F6, F7: B after those                                as they need D4 first: gone with it; asked for by themselves: no
//   77      G7: X after F6                                           gone with F6
//   78      the wrap of a dazed one: B held                          he takes hold of him, or beats him down
//   38..42  the wrap after C3 (three in ten, IsShouldEnterStrap)     C4 goes on
//   36      a web shot on the run (no state of the graphs uses it)   no
//   56..59  the counter of one who shoots from afar: his web PULLS HIM to him     he goes there himself, as fast: the same clip meets him
//   27, 34, 37, 54   the leap at a flier, a blow and two counters in the air or backward: a web is only drawn and heard in them    the
//           move stays (nothing else reaches a flier), its web is not drawn and not heard
// The rest of his clips has no web: C1 to C7, E5, E6, D7, the counters 52, 53, 55, 60, the air's 29 to 33 and 35, the finisher 11 to 13.
// Pure: tests/no_webs_test.cpp, tools/test_no_webs.py.
#include <cmath>
#include <cstring>

namespace tvr::no_webs {

// ---- the game's side
constexpr bool barred(int skill) {  // it never begins
    return skill == 21 || skill == 36 || (skill >= 38 && skill <= 42) || (skill >= 68 && skill <= 70) || (skill >= 74 && skill <= 78);
}
constexpr bool pulls_him(int skill) { return skill >= 56 && skill <= 59; }                               // the far counters: he goes
constexpr bool unseen(int skill) { return skill == 27 || skill == 34 || skill == 37 || skill == 54; }  // it stays, its web is not shown
constexpr const char* skill_name(int s) {
    return s == 21 ? "a web ball" : s == 36 ? "a web shot on the run" : s >= 38 && s <= 42 ? "the wrap after a combo" : s >= 68 && s <= 77 ? "a web combo" : s == 78 ? "the wrap of a dazed one" : "";
}
// The files of the web he draws in a fight ("vfx_mccombat_web_fly.bdae" from a hand to an enemy, the ball in his hand, the net round one).
inline bool web_effect(const char* file) { return file != nullptr && (std::strstr(file, "web") != nullptr || std::strstr(file, "seal_shoot") != nullptr); }
// The names of what his webs sound like (the enemies' and the bosses' own have others), and what he says as he shoots one.
inline bool web_sound(const char* name) {
    if (name == nullptr) return false;
    for (const char* w : {"ev_mc_web", "ev_sfx_web_trap", "EV_VO_SPIDERMAN_WEB"}) if (std::strstr(name, w) != nullptr) return true;
    return false;
}
// The far counter: he goes to the one his web would have pulled. `from`: him, `to`: the enemy (game units); `speed`: what the game gave the
// enemy (units a second along the ground). Until the pull's end or kNear from him.
struct Dash {
    static constexpr float kNear = 100.0f;    // units: where the game's own lunge stops (0x276870)
    static constexpr float kMost = 9000.0f;   // units a second, whatever the game's sum says
    static constexpr double kLongest = 1.2;   // s
    bool on = false;
    float speed = 0;
    double at = -10;
    void begin(float s, double now) { on = s > 0 && std::isfinite(s), speed = std::fmin(s, kMost), at = now; }
    bool step(const float* from, const float* to, double now, float (&way)[3], float& go) {  // false: it is over
        if (!on) return false;
        const float x = to[0] - from[0], y = to[1] - from[1], far = std::sqrt(x * x + y * y);
        if (!(far > kNear) || !std::isfinite(far) || now - at > kLongest) return on = false;
        way[0] = x / far, way[1] = y / far, way[2] = 0, go = speed;
        return true;
    }
};

// ---- where a mission's own step needs a web: it is given one for that step, and told so (never stuck; nothing of the options changes).
// All of the game's places with a web in them (its 503 graphs, session35/coverage/work): Electro's fight (MC_BossFight_Electri: only what
// flies reaches him), what is pulled by a line (DamageElec, DamageElecBox, damageBox, dragCar, ForPullCar, QuestElectricityLeak,
// QuestNearLight, QuestPullPointForRandom, SideMission002, SideMission017: the pull bars), the car chase (quest_chase_attack), somebody
// who falls (mcwebshootingsave), and the game's own lesson of swinging (Tutorial_Fly, steps 8 and 10: the jump and the swing). The tutorial's
// steps 2 and 0x3f (its web button) are answered by a blow.
enum Lent : int { kOwnWay = 0, kLentElectro, kLentPull, kLentChase, kLentFalls, kLentLesson, kLents };
struct Needs {
    bool electro = false, pull = false, chase = false, falls = false, lesson = false;
};
// s it stays his after the game has last asked for it: its own move for it goes on after the button; the lesson goes on between its two steps.
constexpr double lent_for(int l) { return l == kLentFalls ? 3.0 : l == kLentChase ? 2.0 : l == kLentLesson ? 45.0 : 0.5; }
// The game's asks of this frame become what is lent now.
struct Lender {
    double at[kLents] = {-100, -100, -100, -100, -100, -100};
    Lent step(const Needs& n, double now) {
        const bool asks[kLents] = {false, n.electro, n.pull, n.chase, n.falls, n.lesson};
        for (int l = 1; l < kLents; l++) {
            if (asks[l]) at[l] = now;
        }
        for (int l = 1; l < kLents; l++) {
            if (now - at[l] < lent_for(l)) return static_cast<Lent>(l);
        }
        return kOwnWay;
    }
};
constexpr const char* lent_name(int l) {
    constexpr const char* k[kLents] = {"", "Electro's own fight", "something pulled by a line", "the car chase", "somebody who falls", "the game's own lesson of swinging"};
    return l > 0 && l < kLents ? k[l] : "";
}
constexpr const char* lent_card(int l) {  // (assets/hints.txt has the same words)
    constexpr const char* k[kLents] = {
        "",
        "Only what flies reaches Electro: for this fight you have webs, whoever you are. Tap a trigger for each one.",
        "This has to be pulled by a line: you have a web for it, whoever you are.",
        "A car chase: you have webs for it, whoever you are. Any trigger takes you to the next car.",
        "Somebody falls: you have a web for this, whoever you are. Look at them and pull a trigger.",
        "The game teaches the swing here: you have webs for this lesson, whoever you are."};
    return l > 0 && l < kLents ? k[l] : "";
}

// ---- his hands: an open hand's trigger in a fight. A pull is a blow at the one it points at (far off: he goes there, as the game's own
// attack does); held on, that hand takes hold of whoever comes within its reach (people_play: carried, thrown, brought down), until it is
// let go. The web button is a blow where he looks.
struct Hand {
    static constexpr double kHold = 0.30;     // s: held longer it is a hold (web_taps.h kHold: the same as the web's)
    static constexpr float kReach = 0.20f;    // m from the palm to him (claims.h PickUp::kOn is 0.12 for a grip closed on him)
    static constexpr float kSlow = 2.5f;      // m/s of the hand against him
    static constexpr double kRest = 0.12;     // s between two blows of one hand (the game takes two that wait)
    bool down = true, ours = false, holds = false;
    double at = -10, struck = -10;
    // `mine`: this pull is his blow's (claims.h kTrigStrike). True: a blow, this frame.
    bool step(bool is, bool mine, double now) {
        const bool pulled = is && !down;
        down = is;
        if (!is) ours = holds = false;
        if (!pulled || !mine) return false;
        ours = true, at = now;
        if (now - struck < kRest) return false;
        struck = now;
        return true;
    }
    // Does that hand close on him now? (`to_him`: m from its palm to the nearest of him; `speed`: the hand's.) Closed it stays so until let go.
    bool closes(float to_him, float speed, double now) {
        if (!ours) return holds = false;
        if (!holds && now - at >= kHold && to_him <= kReach && speed <= kSlow) holds = true;
        return holds;
    }
};

// ---- what he is told: a hint that teaches a web move is none for him (hint_hands_103, hint_mix_103 and hint_wall_run_103 say the same without
// one). Every hint of the code with a web, a swing or a zip in it is here or among FINE in tools/test_no_webs.py, which reads them all.
constexpr const char* kWebHints[] = {
    "hint_travel_064", "hint_travel", "hint_hands_063", "hint_web_taps_069", "hint_web_climb_101", "hint_swing_068", "hint_swing", "hint_web_building_068", "hint_web_missed_068",
    "hint_look_zip_0611", "hint_zip_two_101", "hint_lift_066", "hint_people_yank_101", "hint_phone_swing_065", "hint_mix_101", "hint_wall_run_065"};
inline bool web_hint(const char* key) {
    if (key == nullptr) return false;
    for (const char* k : kWebHints) if (std::strcmp(k, key) == 0) return true;
    return false;
}

// ---- rule 88: each web move that became something else, once per kind and character
enum Became : int { kTapBlow = 0, kButtonBlow, kHoldGrab, kComboBlow, kWrapNo, kStrapNo, kFarGoes, kWebUnseen, kWebUnheard, kTutorBlow, kSlingNo, kBecame };
constexpr const char* became_name(int b) {
    constexpr const char* k[kBecame] = {
        "a tap of an open hand's trigger (a web shot): a blow at the one it points at", "the web button: a blow where he looks",
        "the trigger held (a web on somebody): that hand takes hold of him", "a web combo in a blow's window: his fists' own combo goes on",
        "the wrap of a dazed one: none", "the wrap after the third blow: the fourth blow follows", "the counter of one who shoots from afar (a web pulls him): he goes to him",
        "a web drawn in one of his moves: not drawn", "a web's sound in one of his moves: not heard", "the tutorial's web button: a blow answers it",
        "a launch point (the web catapult): none of his, A jumps as ever"};
    return b >= 0 && b < kBecame ? k[b] : "";
}

}  // namespace tvr::no_webs
