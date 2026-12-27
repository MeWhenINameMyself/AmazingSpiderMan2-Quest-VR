// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 1.0.1 (item 40; the owner: "whenever the B prompt shows up, if you do a punch (looking at the enemies, or just a punch while
// the prompt's there), engage in combat ... engaging in combat should be easier, instead of having to click just the B
// button"; "shooting a web toward the enemies should start the combat"). Pure logic (motion.cpp and tasm2vr.cpp use it;
// tests/motion_test.cpp drives it).
// The game's prompt is HUD button 10 (BtnType.Combat), which the pad's B presses before any other (0x3b7ba4). The HUD enables
// it (0x545b1c) while he may fight (ability 0x400), is not fighting yet (player +0x30c bit 0) and has enemies near (0x27f320:
// the count +0x564 of his enemy set is not 0); let go after a tap (its +0x44) the player's update (0x32c8a0) takes the target
// and starts the fight. Nothing else of the pad starts it: a punch is X (Melee 12, off until he fights), a trigger a web.
#include <cmath>

#include "rig.h"

namespace engage {

constexpr float kSide = 0.60f;       // rad: the hand's line this far beside an enemy, seen from above, is still toward him ...
constexpr float kAbove = 0.30f;      // ... and this far above his chest (a web for a swing goes to a roof: steeper)
constexpr float kBelow = 0.80f;      // ... or below it
constexpr float kBody = 0.6f;        // m: half his height and reach, which widens all three up close
constexpr float kFar = 60.0f;        // m: farther than the game's own near ones are
constexpr float kLevelUp = 0.30f, kLevelDown = -0.60f, kAhead = 0.5f;  // their places not known: level, and where he faces

// Whether a web from `hand` along `fwd` (unit; tracking space, metres, y up) goes toward one of the `n` enemies (chests).
inline bool toward(const quest::Vec3& hand, const quest::Vec3& fwd, const quest::Vec3* who, int n) {
    const float flat = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    if (!(flat > 1e-3f)) return false;
    const float up = std::atan2(fwd.y, flat);
    for (int i = 0; i < n; i++) {
        const quest::Vec3 d{who[i].x - hand.x, who[i].y - hand.y, who[i].z - hand.z};
        const float far = std::sqrt(d.x * d.x + d.z * d.z);
        if (!std::isfinite(far) || !std::isfinite(d.y) || far > kFar) continue;
        const float wide = std::atan2(kBody, far);
        if (far > kBody) {
            const float c = (d.x * fwd.x + d.z * fwd.z) / (far * flat);
            if (std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) > kSide + wide) continue;
        }
        const float off = up - std::atan2(d.y, far);
        if (off <= kAbove + wide && off >= -(kBelow + wide)) return true;
    }
    return false;
}

// ... and where their places are not known: a line about level, the way he faces (`ahead`: flat unit).
inline bool level_ahead(const quest::Vec3& fwd, const quest::Vec3& ahead) {
    return fwd.y <= kLevelUp && fwd.y >= kLevelDown && fwd.x * ahead.x + fwd.z * ahead.z >= kAhead;
}

}  // namespace engage
