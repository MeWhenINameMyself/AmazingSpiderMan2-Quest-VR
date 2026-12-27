// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 1.0.1 (session 93; the owner: "during combat, we can shoot webs by tapping trigger, and also actually shoot a long web/normal
// swinging web by holding trigger"): where an open hand points in a fight, and so what a pull of its trigger is. Pure logic
// (motion.cpp and tasm2vr.cpp use it; tests/web_hold_test.cpp drives it).
//  - a TAP is a web shot, whatever the hand points at (web_taps.h), as it was.
//  - a pull HELD past web_taps::kHold is, toward an enemy, what it was (B: the wrap of a stunned one); well past every enemy and
//    toward something a web can hold, the long web of a swing.
//  - a hand that points CLEARLY away from every enemy as it pulls shoots the long web at once (Physics: no web is wasted on the
//    nearest enemy first); let go within a tap's time it was a tap after all, and the web shot is given then.
#include <cmath>

#include "rig.h"

namespace web_hold {

enum Aim : int {
    kUnknown = 0,  // his enemies' places not read: the pull is what it was
    kAtEnemy = 1,  // toward one, or not far enough past them
    kPast = 2,     // past them all: a hold is a long web, a tap a web shot
    kClear = 3,    // far past them all: a long web as he pulls
};

// rad: how far beside every enemy (seen from above) or above them the hand's line is. The game picks a web shot's enemy up to 1.05
// from the hand's line, a hand toward an enemy is within 0.60 (engage.h): between that and kClear a tap is still at them.
constexpr float kPastSide = 0.70f, kPastAbove = 0.45f;
constexpr float kClearSide = 0.87f, kClearAbove = 0.61f;
constexpr float kHotSide = 1.30f, kHotAbove = 0.90f;  // ... while he taps or punches (within kHotFor s of the last): the arms fly
constexpr double kHotFor = 0.6;
constexpr float kBody = 0.6f;    // m: half an enemy's height and reach, which widens all of it up close
constexpr float kFar = 60.0f;    // m: farther than the game's own near ones are
constexpr float kLevel = 0.0f;   // the line's up part at least, for the web at the pull ...
constexpr float kLow = -0.35f;   // ... and for the held one (a building below a roof's edge)
constexpr double kOwnWait = 0.20;  // s: the game's own swing style: a clear pull is a jump and a swing only once held this long

// How far past the `n` enemies (chests; tracking space, metres, y up) the line from `hand` along `fwd` (unit) goes; n < 0: not read.
inline Aim aim_of(const quest::Vec3& hand, const quest::Vec3& fwd, const quest::Vec3* who, int n, bool hot) {
    const float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
    if (n < 0 || !(len > 0.5f) || !std::isfinite(len)) return kUnknown;
    const float flat = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    const float up = std::atan2(fwd.y, flat);
    const float cs = hot ? kHotSide : kClearSide, ca = hot ? kHotAbove : kClearAbove;
    Aim best = fwd.y >= kLevel * len ? kClear : fwd.y >= kLow * len ? kPast : kAtEnemy;
    for (int i = 0; i < n && best > kAtEnemy; i++) {
        const quest::Vec3 d{who[i].x - hand.x, who[i].y - hand.y, who[i].z - hand.z};
        const float far = std::sqrt(d.x * d.x + d.z * d.z);
        if (!std::isfinite(far) || !std::isfinite(d.y)) return kUnknown;  // (one of them could be anywhere)
        if (far > kFar) continue;
        const float wide = std::atan2(kBody, far);
        float side = 3.15f;  // (right by him: beside and above count alike)
        if (far > kBody && flat > 1e-3f) {
            const float c = (d.x * fwd.x + d.z * fwd.z) / (far * flat);
            side = std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) - wide;
        } else {
            side = 0;
        }
        const float above = up - std::atan2(d.y, far) - wide;
        // (near straight up "beside", seen from above, says little: the angle between the two lines must be that much too)
        const float all = std::sqrt(far * far + d.y * d.y);
        const float off = all > 1e-3f ? std::acos(std::fmax(-1.0f, std::fmin(1.0f, (d.x * fwd.x + d.y * fwd.y + d.z * fwd.z) / (all * len)))) - wide : 0.0f;
        const Aim a = (side >= cs || above >= ca) && off >= ca                       ? kClear
                      : (side >= kPastSide || above >= kPastAbove) && off >= kPastAbove ? kPast
                                                                                        : kAtEnemy;
        if (a < best) best = a;
    }
    return best;
}

// Why a hold was no long web (rule 88: the log)
enum NoLong : int { kLong = 0, kHoldAtEnemy, kDrawnBack, kNoneToHold, kMayNotLeave, kNotRead, kSwitchedOff };
inline const char* no_long(int why) {
    return why == kHoldAtEnemy   ? "at an enemy: the web stays on him, a pull brings him"
           : why == kDrawnBack   ? "drawn back from an enemy: that pull is his"
           : why == kNoneToHold  ? "past them, but no building on its line within 100 m"
           : why == kMayNotLeave ? "he may not leave this fight"
           : why == kNotRead     ? "his enemies' places are not read"
           : why == kSwitchedOff ? "the option \"Swing out of a fight\" is Off"
                                 : "";
}
// A hand that has come back this far along the line it shot at an enemy pulls at him, wherever it points by then (the wrist tips up as the
// arm comes home: that was a web into the sky)
constexpr float kDrawn = 0.08f;  // m

// Whether what a ray of the world met is something for a long web (not the street or the roof he fights on): metres; `rise` its
// height over his feet, `far` how far from the hand.
constexpr float kNear = 6.0f, kRise = 1.0f, kDrop = 4.0f;
inline bool holds(float far, float rise) {
    return std::isfinite(far) && std::isfinite(rise) && far >= kNear && (rise >= kRise || rise <= -kDrop);
}

// What the world's rays said for a hand, kept while its line stays about the same and for a moment
struct Seen {
    double at = -10;
    quest::Vec3 way{0, 0, 0};
    bool there = false;
    static constexpr double kKeep = 0.25;
    static constexpr float kSame = 0.985f;  // (cos of 10 degrees)
    void heard(double now, const quest::Vec3& w, bool t) { at = now, way = w, there = t; }
    bool ask(double now, const quest::Vec3& w) const {
        return there && now >= at && now - at <= kKeep && way.x * w.x + way.y * w.y + way.z * w.z >= kSame;
    }
};

}  // namespace web_hold
