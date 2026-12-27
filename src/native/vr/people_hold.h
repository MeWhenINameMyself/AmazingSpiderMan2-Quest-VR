// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (items 65, 73): somebody of the game's, an enemy or a passer-by, on the player's web or in his hand, thrown, and
// given back to the game. people_motion.h says how he moves, people_hold.cpp puts him there. tasm2vr.cpp (people_play.inl) asks.
//  - while he is ours the game thinks nothing for him (object +0x147 = 0: no walking, no attacks, no mover): he stays in the fight's list,
//    his life is the game's (enemy_hurt.h).
//  - let go he flies, falls, lies; an enemy alive is given back by the game's own fall (its lying, its getting up), a beaten one lying,
//    a passer-by stands up again.
//  - never: a boss, one of the story's, one the mission keeps alive, a flier, one tied or beaten; nothing in a scene.
#include <cstdint>

#include "vr/people_bites.h"

namespace tvr::react { struct Cause; }
namespace tvr {
struct Cpu;
}

namespace tvr::people_hold {

enum How : int { kNone = 0, kLine, kHand, kFly, kLie, kRise, kHows };
enum No : int { kOk = 0, kNoCalls, kInScene, kNobody, kGone, kBoss, kStory, kNeeded, kDown, kFlier, kFull, kTooFar, kHandBusy, kNos };
constexpr const char* kNoNames[kNos] = {
    "", "taking people is off this run", "a scene or a menu", "nobody there", "he is gone", "a boss", "one of the story's",
    "the mission needs him", "beaten already", "he flies", "too many at once", "too far", "that hand holds somebody",
};

struct HandNow {
    bool valid = false;
    float from_player[3] = {};  // the palm, from the player's own point (world, game units)
    float v[3] = {};            // its speed over the player (world, m/s) ...
    float a[3] = {};            // ... and what that gains (m/s2)
    float turn = 0;             // rad/s about the world's up
    bool web_flies = false;     // its web is not on him yet: nothing holds him, he stands
};
struct FrameIn {
    bool may = false;           // in play, his own controls: no scene, no menu, no takedown
    float per_metre = 100;
    HandNow hand[2];
};
void frame(const FrameIn& in);  // each frame, before the game's step

struct Near {
    int id = 0;
    std::uint32_t object = 0;
    bool civilian = false;
    float far = 1e9f;           // m
    float at[3] = {};           // the nearest of him (world)
    No why = kNobody;           // kOk: he may be taken
    float off = 0;              // m beside the line (on_line, seen)
    // rule 88: nobody on the line: who came nearest to it (miss_id 0: nobody about), and a wall before him (m from the hand; 0 none)
    int miss_id = 0;
    float miss_far = 0, miss_off = 0, wall = 0;
};
// How a hold began: what its start rule looked at (rule 88, the log).
struct Began {
    bool fight = false;
    float speed = 0;            // the hand's, m/s
    float off = 0;              // m beside the hand's line; for the hand itself: m from the palm to him
    float held = 0;             // s the trigger had been held (a fight)
    float back = 0;             // m/s of the pull that made it a line
    float to_wall = 1e9f;       // m
};
Near nearest(const float palm[3], float reach_m);                      // to a palm (world)
Near on_line(const float from[3], const float to[3], float wide_m);    // the first one a line meets
Near who(int id);                                                      // that one, by the game's id (what the web shot's enemy is)
// Whom a hand points at, nothing of the world before him: asked by the frame, answered by the next step (the world's ray is the game's).
// `beside` (rad, a fight): nobody on the line, then the enemy who may be taken nearest beside it, within that much of it and as far as `to`.
void look(int hand, const float from[3], const float to[3], float wide_m, float beside = 0);  // each frame it matters
Near seen(int hand);                                                        // what the last step found (id 0: nobody)

// Takes him: on the hand's web, or in the hand (where the palm is on him). kOk: he is that hand's from the next step on.
No take(int hand, const Near& n, How how, const float palm[3], const Began& began = {});
void yank(int hand, float pulled_mps, float strength, float took_ms = 0, bool goes_on = false);  // a pull on the web (took_ms: from its first movement; goes_on: the same pull, faster now)
bool works();                                          // the game's own calls it needs may be made in this run
void let_go(int hand, float strength, bool gently);     // gently: just let go of (a scene, the hand lost), no throw

struct View {
    How how = kNone;
    int id = 0;
    bool civilian = false, dead = false, taut = false, stands = false;
    float chest[3] = {}, head[3] = {}, feet[3] = {};  // world
    float far = 0;    // m from the hand
    float pull = 0;   // m/s2 in the hand
    float speed = 0;  // m/s
    int bites = 0;
};
View view(int hand);
// 1.0.1 (item 78, vr/pistol_play.inl): who stands near a line from `from` along `way` (unit), within `reach` m: enemies, bosses, passers-by
// drawn now and not beaten; the nearest first. World places. Reads alone, the frame's thread.
struct Stands {
    int id = 0;
    bool civilian = false, low = false;  // low: he lies or kneels
    float feet[3] = {};
    float along = 0;                     // m
};
int standing(const float from[3], const float way[3], float reach, Stands* out, int most);
// 1.0.1 (item 79, vr/powers_play.inl): ... who stands within `reach` m of a place (his middle), the nearest first; `along`: how far.
int around(const float at[3], float reach, Stands* out, int most);
// Where somebody's trunk is as drawn (world): hips, neck, head, and the way he faces. False: he is gone, or not known.
struct Trunk {
    float hips[3] = {}, neck[3] = {}, head[3] = {}, face[3] = {0, 1, 0};
    bool joints = false;                 // his own joints (else his upright line)
};
bool trunk(int id, Trunk& out);
bool boss(int id);  // 1.0.1 (item 79)
// 1.0.1 (item 79, the camouflage): every enemy within `reach` m of the player who may be held (no boss, nobody of the story) loses sight of
// him: he stands where he is, looking about, his turn to attack is the others'. Again now and then for those who come. How many have lost
// him now (`bosses`: ... and how many near him never do). unfool(): they are the game's again. One who is taken or beaten is let go of alone.
int fool(float reach, int* bosses);
void unfool();
int fooled();
int frightened();  // 1.0.1 (item 88): how many passers-by are in fear of a shot now
int held_id(int hand);      // 0 none
bool has(int id);           // ours in any way (held, flying, lying)
int holding();              // how many are ours

enum What : int { kTook = 0, kOffFeet, kWall, kGround, kPerson, kLost, kLetGo, kBack, kBitten, kWhats };
struct Event {
    What what = kTook;
    int hand = -1;              // whose he is, or was
    int id = 0;
    float hard = 0;             // m/s of a bump
    float at[3] = {};           // world
    bool civilian = false;
};
int take_events(Event* out, int most);

// ---- the bites (item 73; people_bites.h)
struct Bitten {
    bool ok = false;
    bool first = false;         // the first of him: he is dead by it
    bool whole = false;         // nothing worth a bite is left: he is gone from the hand
    int bites = 0;
};
Bitten bite(int hand, const float mouth[3]);  // world
void heal(float share);                       // that share of the player's most life back, at the next step (alive, never over it)
using BitesShown = void (*)(const bites::Drawn* bodies, int n, float per_metre);
void show_bites_by(BitesShown fn);            // called in step() while somebody bitten is ours, and once after

struct Stats {
    long taken = 0, yanks = 0, thrown = 0, bumps = 0, bowled = 0, back = 0, lost = 0, kept = 0, bitten = 0, eaten = 0;
    // rule 88
    long by_hand = 0, no[kNos] = {}, odd = 0;   // of `taken`; refusals by reason; wrong things found
    long gaps = 0, jumps = 0;                   // steps with somebody in a hand; the drawn body went over 25 cm more than his speed says
    float gap_sum = 0, gap_most = 0, jump_most = 0;  // m: where he is held, as drawn, off the palm
    long steps = 0, calls = 0;                  // steps with somebody ours; the game's functions called in them
    float us_sum = 0, us_most = 0;              // of the CPU, a step
};
Stats take_stats();  // since the last call

void step();                    // game_events.cpp step_hook, after enemy_hurt::step
// 1.0.1 (item 82, vr/fright.h): a shot or a blast heard at `from` that ended at `met` (nullptr: nowhere near): the city's passers-by
// there take fright, by the game's own fear. Nobody of ours (on a web, in a hand, dead), nobody a mission made. How many are frightened.
int frighten(const float from[3], const float* met, const char* by);
// 1.0.1 (item 91, vr/react.h): one look at the street with what frightens there: how many were near, ran, stood, had their back turned;
// `fresh` those who began now, `voice` the nearest of them (his id) and how near.
struct React { int near = 0, runs = 0, stands = 0, unseen = 0, fresh = 0, voice = 0; float nearest = 1e9f; };
React react_look(const react::Cause& c);
bool holds_civilian();
long eaten_ever();
extern bool (*g_put_to_sleep)(int id);  // 1.0.1 (item 62d, vr/cheats.h): he stands still by the port's own cheat: he may be taken
bool fright_hook(Cpu& cpu);     // 0x24d094: one of them asks whether an enemy is near
bool remove_hook(Cpu& cpu);     // 0x4192f0: a mission takes away its own; one of ours goes when he is let go

}  // namespace tvr::people_hold
