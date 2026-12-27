// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101; the owner: "right stick click slows down time ... while he stays at normal speed"): HIS OWN TIME.
// The game's slow motion (spidey_sense.cpp) makes every step's milliseconds shorter and the clips' clock slower, for everybody. Two places
// give the player his own back, and nobody else:
//  - his update 0x32bf18 (player, ms): his states, his blows, his timers all count by that ms (its callees 0x2f67d4, 0x2f625c: component
//    +0x168, +0x164, +0x170, the state machine). While the slow motion is the Flash's own it gets the frame's real ms ([[0x1350430] +
//    0x324], what the slow motion's own timer counts by): no slow float, no rounding of 2 ms times 7. The PLACE he gets to does not come
//    from that ms: the mover (+0x16c, move 0x40e2f4) only notes that he moves, and the physics' step then takes him along (0x411284 ->
//    0x4105d4) by the seconds of [player + 0x240], the ms the actors' loops keep there right before they call the update (0x1dfc90,
//    0x4137c8, 0x413834, 0x4138b4, 0x413940). So that word gets his ms as well;
//  - his animator (player+0x168): its own SetSpeed 0x237ebc (comp, float: kept at +0x1c, given to the clip that runs and to each that
//    begins) at 1/factor, so a clip lasts what it lasts at full speed.
// The same SetSpeed makes his legs keep up with the super speed (not in a blow: a blow's clip is as fast as combat_speed says). Whatever speed
// the game itself gives a clip is kept as the factor's base; game_events.cpp's combat_step, which sets a blow's speed, reckons in the
// game's own through own_clip_game and own_clip_drawn: the two never multiply each other.
// THE SECOND WAY, if that hook does not run in his game (half a second without it): his own percent of the actors' loops, [player + 0x23c]
// (100 for everybody: ms * percent / 100, whole ms), put back as the slow motion ends. The log says which way ran.
#include "core/host.h"

namespace tvr {

struct OwnClip {            // pure: whose speed stands in the animator
    float own = 1, set = -1;
    // `is` the speed that stands there, `k` how much faster than the game's own he plays. True: `out` is to be set.
    bool step(float is, float k, float& out) {
        if (!(is > 0.001f && is < 100.0f)) return false;  // (a clip held still by the game stays so)
        if (set < 0 || is != set) own = is, set = -1;     // (the game's own word since)
        const float want = own * k;
        if (is == want) return false;
        set = out = want;
        return true;
    }
    void forget() { own = 1, set = -1; }
};
// The ms his update gets: `ms` the game's, `real` the frame's; `factor` percent of the slow motion that is on now, `mine` the one that is his.
inline int own_ms(int ms, int real, int factor, int mine) {
    if (ms <= 0 || real <= 0 || real > 250 || mine <= 0 || factor != mine) return ms;
    return real > ms ? real : ms;
}

// the frame: the slow motions with these percents leave him his own speed (0: none does); plays: the game runs (its hook is missed only then)
void own_time_say(int factor, int ease = 0, bool plays = true);
void own_clip_say(float k);      // the ground step, the wall: his clips this much faster (1: the game's own)
float own_clip_legs();
float own_clip_game(float is);   // the game's own speed behind the one that stands in his animator
float own_clip_drawn(float own); // ... and the other way round, for who sets one: it is told so
struct OwnTimeTold {
    long steps = 0, slowed = 0, clips = 0;  // his updates; those with his own ms; clip speeds set
    long game_ms = 0, his_ms = 0;           // ... the ms of the slowed ones, the game's and his
    float clip = 1;                         // the clip speed that stands now
    bool works = true;
    long by_percent = 0;                    // frames by the second way
};
OwnTimeTold own_time_told();     // since the last call
bool player_update_hook(Cpu& cpu);

}  // namespace tvr
