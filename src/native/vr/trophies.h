// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 102): the game's own 84 achievements: what he did counted, told and listed. The game counts them (0x38d1a0:
// "trophy id, so many"), unlocks bronze, silver and gold, pays Spider Points for each and saves them itself; none of it needs a store.
// Here (trophies.cpp is the game's side):
//  - every count of the game's is seen as it is made, logged, and refused where it was not earned: the people of the Spawn page, the
//    cheats, the suits given by "Unlock all suits". Nothing is given: the port
//    asks the game's counter itself for one thing only, a picture taken with the phone (photo);
//  - what he does by hand counts as the game's own does: a wall climbed hand over hand is "without stopping" (Crawl), somebody tied up by
//    hand was sealed in the web and a bomb's blast is a wide blow (as_attack.h);
//  - the game's own card of an unlock (TrophyTips, over the fight) never shows: ours does, after the fight or the scene (Cards), if the
//    option "Achievement cards" is on;
//  - all of it for the phone's Achievements app (snapshot).
// The part in this file is plain C++ (tests/trophies_test.cpp).
#pragma once

#include <cstdint>
#include <string>

#include "core/host.h"

namespace tvr::trophies {

constexpr int kCount = 84, kKinds = 6;  // the game's kinds: 0 exploration, 1 battle, 2 shopper, 3 social, 4 special, 5 quest
constexpr std::uint32_t kCounter = 0x38d1a0, kCard = 0x1eee80;  // (the game's file addresses: its counter; its card put in the line)
constexpr const char* kTierNames[3] = {"bronze", "silver", "gold"};

// ---- which can still be reached. The friends' ones needed Gameloft's servers and the Arena its weekly events: both are gone; the three
// "all of them" need those. The game's page hides the last kind itself.
enum Reach : int { kCan = 0, kFriends, kArena, kNeedsAll, kHidden };
constexpr Reach reach(int id) {
    if (id == 25 || id == 26 || id == 27 || id == 30 || id == 35 || id == 36 || id == 56 || id == 57 || id == 74 || id == 75 || id == 76) return kHidden;
    if (id == 21 || id == 22 || id == 23 || id == 58 || id == 59) return kFriends;
    if (id == 24 || id == 60) return kArena;
    if (id == 62 || id == 63 || id == 64) return kNeedsAll;
    return kCan;
}

// ---- what does not count
enum Farm : int { kAnyway = 0, kFight, kMove, kSuit };
constexpr Farm farm(int id) {
    if ((id >= 9 && id <= 20) || id == 73 || id == 83) return kFight;
    if (id >= 0 && id <= 4) return kMove;
    if (id >= 37 && id <= 41) return kSuit;
    return kAnyway;
}
enum No : int { kCounts = 0, kSpawned, kFightCheat, kMoveCheat, kSuitsGiven, kNos };
constexpr const char* kNoWhy[kNos] = {"", "one of the Spawn page's", "a cheat for fights is on", "a cheat for the swing is on", "Unlock all suits is on"};
struct Now {
    bool fight_cheat = false;   // endless health, one hit, enemies stand still, Infinite Spidey
    bool move_cheat = false;    // super swing, light gravity, Infinite Spidey
    bool suits_given = false;   // Unlock all suits
};
constexpr No refuse(int id, const Now& now, bool spawned) {
    const Farm f = farm(id);
    if (f == kFight) return spawned ? kSpawned : now.fight_cheat ? kFightCheat : kCounts;
    if (f == kMove) return now.move_cheat ? kMoveCheat : kCounts;
    if (f == kSuit) return now.suits_given ? kSuitsGiven : kCounts;
    return kCounts;
}

constexpr bool less_is_better(int id) { return id == 83 || id == 25; }

// ---- "Wall-crawl without stopping": the game begins again at any step in which he hardly moves, and a hand climbs in pulls. While his
// hands climb, a rest no longer than kRest is no stop.
struct Crawl {
    static constexpr double kRest = 2.0;
    float had = 0;           // game units, as of the last step
    double moved = -1e9;
    long kept = 0;
    // `now_has`: the game's count after its own step. True: `put` goes back into it.
    bool step(bool on_wall, bool by_hand, float now_has, double now, float& put) {
        if (!(now_has >= 0 && now_has < 1e7f) || !on_wall) return had = 0, false;
        if (now_has > had) return had = now_has, moved = now, false;
        if (now_has < had && by_hand && now - moved <= kRest) return put = had, kept++, true;
        if (now_has < had) had = now_has, moved = now;
        return false;
    }
};

// ---- one trophy as the app shows it
struct Trophy {
    int id = -1, kind = 0;
    bool one = false;                  // no tiers: done or not
    bool got[3] = {false, false, false};
    int goal[3] = {0, 0, 0}, pay[3] = {0, 0, 0};
    int count = 0;                     // the game's own count (the ones it adds up)
    int best = 0;                      // the best he showed in one go, seen by the port (the ones it does not keep)
    int next() const {                 // the step he is on: 0..2; 3: all of it
        if (got[2]) return 3;
        if (one) return 2;
        return !got[0] ? 0 : !got[1] ? 1 : 2;
    }
};
// How far he is on the way to the next step: `have` of `of`. -1: not known yet (the game does not keep it and he has not shown it since).
// A best that says "done" where the game says "not yet" is another save's: left out.
int have(const Trophy& t);
float share(const Trophy& t);  // 0..1, for the bar and for "next up" (0 where it is not known)
// Those nearest to their next step, the nearest first, their places in `all`: only what can be reached, is begun and is not done.
int next_up(const Trophy* all, int n, int* out, int most);
// The game's words with the number in them ("%s" and "%d": `goal`, "%%": %).
std::string filled(const std::string& text, int goal);

// ---- the cards: one at a time, after the fight, the film or the pause, and a moment later
struct Got {
    int id = -1, tier = 0;
    bool paid = false;
};
struct Cards {
    static constexpr double kCalm = 1.5, kApart = 4.5;
    static constexpr int kMost = 24, kOneByOne = 3;
    Got wait[kMost];
    int n = 0;
    double busy_at = -1e9, told_at = -1e9;
    int held_said = 0;
    void add(const Got& g) {
        for (int i = 0; i < n; i++) if (wait[i].id == g.id) {
            if (g.tier > wait[i].tier) wait[i].tier = g.tier, wait[i].paid = wait[i].paid || g.paid;
            return;
        }
        if (n < kMost) wait[n++] = g;
    }
    // 0: nothing now; 1: `out`; more: so many at once (one card says how many, the list is on the phone).
    int step(bool on, bool busy, double now, Got& out) {
        if (busy) busy_at = now;
        if (!on) return n = 0, 0;
        if (n == 0 || busy || now - busy_at < kCalm || now - told_at < kApart) return 0;
        told_at = now;
        out = wait[0];
        if (n > kOneByOne) {
            const int all = n;
            return n = 0, all;
        }
        for (int i = 1; i < n; i++) wait[i - 1] = wait[i];
        n--;
        return 1;
    }
};

// What a card says: one (`name` may be empty: not read), or `many` at once.
std::string card_words(const Got& got, int many, const std::string& name, int pay, bool one_step);

// `text` with every byte that is no UTF-8 (and every letter JNI has no way for) left out, tabs and line ends as spaces.
std::string clean(const char* text, std::size_t most);

// ---- trophies.cpp, the game's side -------------------------------------------------------------------------------------------------
struct Ask {
    Now now;
    std::string folder;     // where vr_trophies.txt is (what the game does not keep: his best in one go)
};
void frame(const Ask& ask);
void step();                // once a game step (the hook at 0x331168)
bool count_hook(Cpu& cpu);  // 0x38d1a0 (r0 the list, r1 the trophy, r2 so many, r3 added or as it is): true: it does not count
bool card_hook(Cpu& cpu);   // 0x1eee80 (r1 the trophy, r2 0 bronze..2 gold): true: the game's card does not come (while frame() runs, which has ours)
int take(Got* out, int most);       // what was unlocked since
void want();                        // the app opens (or a card needs a name): read the game's texts afresh
void look(bool open);               // the app is on the glass: new lines as something changes, four times a second at most
bool snapshot(long& seen, std::string& out);  // the lines for PhoneUi.trophies, if there are newer ones than `seen`
std::string name_of(int id);        // in the game's language ("": not read yet)
int pay_of(int id, int tier);       // Spider Points (0: not read yet)
bool one_step(int id);              // done or not: no bronze, silver, gold
void photo();                       // a picture taken with the phone's camera: "Take 20 pictures" counts it as the game's own do
struct Told {
    long counts = 0, refused = 0, unlocked = 0, kept = 0;
};
Told told();

}  // namespace tvr::trophies
