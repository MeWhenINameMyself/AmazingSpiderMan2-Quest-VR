// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 62d): the cheats, every one Off until he turns it on (page Cheats). None touches a save or a mission's own
// rules: a boss, and an enemy a mission needs alive, stay as the game has them. All in the game's thread, by the game's own switches:
//  - endless health: his fighter part's "takes no damage" (+0x118, a guarded flag: 0x1fc1cc drops the damage), and his life kept full;
//  - one hit: "takes all of it" (+0x118 of the blow's record), set as his blow lands (0x2be7fc runs before the damage is counted);
//  - enemies stand still: their own "awake" byte (+0x147, their update 0x2f625c does nothing without it) while nothing happens to them.
// The stronger swing and the lighter fall are factors on his own settings (tasm2vr.cpp), nothing here.
#pragma once

#include <cstdint>

namespace tvr::cheats {

struct Ask {
    bool health = false, one_hit = false, still = false;
    bool may = false;  // in play, no scene
};
void frame(const Ask& ask);   // the frame's
void step();                  // once a game step, after people_hold::step (his web's people are its own)
void blow_lands(std::uint32_t info, std::uint32_t victim);  // in the hook at 0x2be7fc, his own blow
void blow_taken();            // in the hook at 0x2e2fd4, before the game looks whether he is beaten
bool froze(int id);           // stands still by the cheat, not by a script
// 1.0.1 (item 89b) the shield on his forearm (the power, no cheat): while it is up a blow from where it faces takes no life. `faces`: the
// way it stands to (the world, unit).
void shield(bool up, const float faces[3]);       // the frame's
void shield_meets(const float* from);             // in the hook at 0x2e2fd4: from where the blow comes (the world, unit; nullptr: not known, taken as the front)
bool shield_up();
constexpr float kShieldWide = 0.26f;              // cos: 75 degrees to each side of where it faces
struct ShieldSeen { long held = 0, past = 0; float life = 0, by = 0; };  // held on it; past it, the last one by this much (cos); the life it kept him
ShieldSeen shield_seen();                         // since the last call

struct Stats {
    long full = 0, kept = 0, one = 0, spared = 0, odd = 0;  // life filled up, blows he took and kept his life in, one-hit blows, left as the game has them
    int still = 0;                                          // how many stand still now
};
Stats take_stats();

}  // namespace tvr::cheats
