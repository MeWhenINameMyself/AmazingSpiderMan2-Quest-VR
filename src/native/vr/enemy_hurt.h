// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 85, notes/swarm/session93/rule85.md): EVERY NEW MOVE THAT HURTS OR ENDS AN ENEMY COUNTS AS ONE OF THE
// GAME'S OWN. One table: which of the game's attacks and reactions each move is sent as, who may not be hurt, and who was ended already.
// Pure (no guest memory, no allocation); the calls into the game are enemy_hurt.cpp's.
#include <cstdint>

namespace tvr::enemy_hurt {

enum Move : int {
    kThrown = 0, kSlammed, kHitByBody, kBite, kTied, kSplat, kShock, kShot, kBlast, kRammed, kByCar, kByCrew, kZipStrike, kKicked, kSlashed, kHeavier, kEnergy, kSeared, kFrozen, kStretched, kGround, kDive, kMoves,
};

// attack: his attack id (MCCombatInfo.bin); type, special: the reaction, a row of the game's HurtData.bin (one that is not there
// takes the life and shows nothing); ends: the move takes the whole life.
struct Row {
    Move move;
    const char* name;
    int attack, type, special;
    bool ends;
};
constexpr bool electric(std::uint32_t kind) { return kind == 150001 || kind == 150011; }  // the electric batons (EnemyData.bin)
constexpr int kAreaBlow = 0x23;    // a reaction that starts a blow of its own all round: never sent
constexpr int kOnlyDamage = 1;     // no reaction (the bitten body hangs in the hand)
constexpr Row kRows[kMoves] = {
    {kThrown, "thrown", 24, 8, 0, false},          // falls, lies, gets up
    {kSlammed, "against a wall", 1, 8, 0, false},
    {kHitByBody, "hit by a thrown one", 9, 23, 0, false},  // launched away
    {kBite, "bitten", 3, kOnlyDamage, 0, true},
    {kTied, "tied", 40, 29, 5, true},              // the game's own web-up finisher
    {kSplat, "webbed over", 1, 16, 0, false},
    {kShock, "shocked", 1, 4, 0, false},
    {kShot, "shot", 1, 5, 0, false},
    {kBlast, "blown up", 24, 23, 0, false},
    {kRammed, "rammed", 24, 23, 0, false},
    {kByCar, "hit by a car", 24, 23, 0, false},
    {kByCrew, "hit by the crew", 1, 6, 0, false},
    {kZipStrike, "zip strike", 9, 8, 0, false},
    {kKicked, "kicked out of the air", 9, 23, 0, false},
    {kSlashed, "slashed", 1, 6, 0, false},
    {kHeavier, "a heavy blow", 24, 8, 0, false},
    {kEnergy, "hit by a power", 1, 5, 0, false},          // (item 89b)
    {kSeared, "seared", 1, kOnlyDamage, 0, false},       // (a beam, flames, frost on him: between two of its blows)
    {kFrozen, "frozen", 1, 16, 0, false},
    {kStretched, "the stretched arm's punch", 1, 6, 0, false},
    {kGround, "a ground blow", 24, kOnlyDamage, 0, false},  // (item 99: he lies: the game shows no reaction of one who does)
    {kDive, "an air attack", 9, 8, 0, false},              // (item 99: as the zip strike)
};
constexpr bool rows_in_order() {
    for (int i = 0; i < kMoves; i++) {
        if (kRows[i].move != i || kRows[i].type == kAreaBlow) return false;
    }
    return true;
}
static_assert(rows_in_order());

enum No : int { kOk = 0, kNoCalls, kUnread, kInScene, kGone, kCivilian, kBoss, kOtherClass, kDeadAlready, kKeptByScript, kTooSoon, kNos };
constexpr double kBossShot = 0.3;  // s between two shots a boss feels: a burst is no way round his fight
constexpr const char* kNoNames[kNos] = {
    "", "the game's own damage is off this run", "his life could not be read", "a scene or a menu", "he is gone", "not an enemy", "a boss",
    "one of the story's", "beaten already", "the mission needs him", "a boss, too soon after the last shot",
};

// A boss is hurt as by the first punch of the game's own string, and by no more than it.
constexpr Row kBossRow{kMoves, "a boss, as a punch", 1, 5, 0, false};
constexpr float kBossKeeps = 2.0f;  // punches' worth of life under which he is left to the game's own fight

// How hard a move is: in punches of the player's own (they grow with his skills, the enemies' lives with the story).
constexpr float strength(float punches, float punch, float most_life, bool boss) {
    const float one = punch > 0 ? punch : most_life * 0.12f;  // (none given yet this run)
    const float d = one * (punches < 0 ? 0 : punches > 12 ? 12 : punches);
    return boss && d > one ? one : d;
}

// What was read of him in this very step.
struct Facts {
    bool calls = false, scene = false, found = false, civilian = false, boss = false, common = false, read = false;
    bool boss_fights = false;      // a boss: he is in the player's fight now (not on a roof, not in a script)
    bool dead = false;             // the game's own word (+0x280)
    float health = 0;
    bool immune = false;           // (+0x3ec) the game gives him no damage
    float punch = 0;               // what one of the player's own punches takes now
    int least_percent = 0;         // (part+0x60) 1..100: his life never goes under it
    int least = 0;                 // (part+0x70) above 0: ... nor under this
};
constexpr No refuse(const Facts& f, bool ends) {
    if (!f.calls) return kNoCalls;
    if (f.scene) return kInScene;
    if (!f.found) return kGone;
    if (f.civilian) return kCivilian;
    if (f.boss && (ends || !f.boss_fights)) return kBoss;  // (rule 85, 4: hurt only, and only as a punch would)
    if (!f.boss && !f.common) return kOtherClass;
    if (!f.read) return kUnread;
    if (f.dead || !(f.health > 0)) return kDeadAlready;
    if (f.immune) return kKeptByScript;
    if (f.boss && !(f.health > kBossKeeps * f.punch)) return kBoss;  // (his last bit is the fight's own to take)
    if (ends && ((f.least_percent > 0 && f.least_percent <= 100) || f.least > 0)) return kKeptByScript;
    return kOk;
}

// Who was ended by a new move already (his id): the second bite counts nothing.
struct Ended {
    static constexpr int kMost = 64;
    int id[kMost] = {};
    int n = 0;  // all of them, ever
    bool has(int who) const {
        for (int i = 0; i < (n < kMost ? n : kMost); i++) {
            if (id[i] == who) return true;
        }
        return false;
    }
    bool add(int who) {  // false: he was in it
        if (has(who)) return false;
        id[n++ % kMost] = who;
        return true;
    }
    void clear() { n = 0; }  // (a load: the game's ids begin again)
    void alive(int who) {    // the game says he lives: that id is somebody else now
        for (int i = 0; i < (n < kMost ? n : kMost); i++) {
            if (id[i] == who) id[i] = 0;
        }
    }
};

// ---- the guest half (enemy_hurt.cpp). Asked on the frame's thread, done in the hook at 0x331168 (enemy_hurt::step), a few a step.
struct Result {
    long no = 0;                  // what ask() gave
    int id = 0;
    Move move = kThrown;
    No why = kOk;                 // kOk: the game took the blow
    float before = 0, after = 0;  // his life
    bool ended = false;           // he is out: life 0 and the game's dead byte
    bool counted = false;         // ... and by the player's own sweep (combo, kills, trophies), not only the quest's byte
    int left = 0;                 // enemies of this fight still up
    bool guarded = false;         // (item 99) his guard was up and took it: his life is as it was
    int guard = 0;                // ... the points it has left
};
// `punches`: how hard, in the player's own punches (a row that ends takes it all). 0: the queue is full or the move is off.
long hurt(int id, Move move, float punches, bool quiet = false);  // quiet: the life alone, no reaction (he hangs in a hand, he flies)
bool answered(long no, Result& out);         // ... whether that one was given or refused already (the last 32)
long end(int id, Move move);                 // (a row that ends; the same id twice: nothing, kDeadAlready)
void may(bool now);                          // each frame: in play, no scene, no menu, no takedown
int take_results(Result* out, int most);     // each frame
bool ended(int id);                          // by one of ours
bool works();                                // the game's damage may be called in this run
struct Stats {                               // since the last call (rule 88)
    long blows = 0, ended = 0, by_byte = 0, no[kNos] = {}, odd = 0;
    float took = 0, us_most = 0;             // life taken; the dearest blow
};
Stats take_stats();
void step();                                 // game_events.cpp step_hook
bool inside();                               // the game runs a blow of ours right now (its hit is no fist's: game_events.cpp)
void note_hit(std::uint32_t info);           // one of the player's own hits (0x2be7fc's r1): how hard he strikes
float punch_now();                           // 0: not known yet

}  // namespace tvr::enemy_hurt
