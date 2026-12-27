// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 1.0.1 (item 11; the owner: climb a web with the web trigger too, when that hand is on it; "I love how swinging feels": nothing
// of the swing changes). Pure logic (tasm2vr.cpp phys_web_hands, motion.cpp; tests/web_climb_test.cpp drives it).
// Until 1.0.0 only a closing grip took hold of the web the other hand holds; a trigger pulled there shot a new web.
// Now an open hand's trigger takes hold of it as the grip does, but only where that pull can mean nothing else: the hand ON
// the strand (a few cm, not the grip's 20) and
//  - while he is calm (on his feet, hanging, or climbing it already): the hand pointing along the web, or round it as round a
//    rope (the controller's handle along it; not already climbing it, the hand has to rest there a moment);
//  - while he swings: pointing at the very place that web goes to (a new web there would be the same web).
// Any other pull shoots, as ever: a shot aimed beside the web, or from a hand off the strand, is never taken from him.
#include <algorithm>
#include <cmath>

#include "rig.h"

namespace web_climb {

constexpr float kOnIt = 0.09f;        // m from the strand, calm ...
constexpr float kOnItFast = 0.06f;    // ... and in a swing
constexpr float kAlong = 0.70f;       // rad (40 degrees): pointing along it
constexpr float kRound = 0.65f;       // rad (37 degrees): the handle along it, either way up
constexpr float kSamePlace = 0.35f;   // rad (20 degrees): in a swing, the place it goes to
constexpr double kRest = 0.12;        // s on it, before the first take by a hand round it
constexpr float kReachLow = 0.12f, kReachHigh = 1.6f;  // m up the web from the hand that holds it (side by side, as both
                                                       // hands shoot for a zip, is never a hold)
constexpr float kSlow = 3.0f;         // m/s: hanging, once for kSlowFor
constexpr double kSlowFor = 0.4;
constexpr float kClimbSpeed = 7.0f;   // m/s: climbing (a hard pull) ...
constexpr double kClimbing = 2.5;     // ... this long after a hand last took hold of it

// How a hand lies to the web from `low` (the hand that holds it) to `end`. Room space, metres.
struct Lie {
    bool known = false;
    float dist = 1e9f, along = 0;         // m from the strand, m above the hand that holds it
    float aim = 3.2f, handle = 3.2f;      // rad: the way it points off the web's way; its handle off the web (either way up)
};
inline float dot3(const quest::Vec3& a, const quest::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float angle(const quest::Vec3& a, const quest::Vec3& b) {
    const float l = quest::length(a) * quest::length(b);
    return l > 1e-6f ? std::acos(std::clamp(dot3(a, b) / l, -1.0f, 1.0f)) : 3.2f;
}
inline Lie lie(const quest::Vec3& hand, const quest::Vec3& aim, const quest::Vec3& handle, const quest::Vec3& low,
               const quest::Vec3& end) {
    Lie r;
    const quest::Vec3 d = end - low;
    const float len = quest::length(d);
    if (!(len > 0.5f) || !std::isfinite(len) || !std::isfinite(hand.x + hand.y + hand.z)) return r;
    const quest::Vec3 way = d * (1.0f / len);
    r.along = dot3(hand - low, way);
    r.dist = quest::length(hand - low - way * r.along);
    r.aim = angle(aim, end - hand);
    const float h = angle(handle, way);
    r.handle = std::min(h, 3.14159265f - h);
    r.known = r.along >= kReachLow && r.along <= std::min(kReachHigh, len);
    return r;
}

// Both hands' state, a frame at a time.
struct Climb {
    double slow_since = -1, climbed_at = -10, on_since[2] = {-1, -1};
    bool calm = false, climbing = false;
    // `held`: a web of his holds; `feet`: he stands; `speed` his m/s; `taken`: the web is in both hands now.
    void step(bool held, bool feet, float speed, bool taken, double now) {
        if (!held) climbed_at = -10;
        if (taken) climbed_at = now;
        if (!(speed < kSlow)) slow_since = -1;
        else if (slow_since < 0) slow_since = now;
        climbing = held && now - climbed_at <= kClimbing && speed < kClimbSpeed;
        calm = climbing || feet || (slow_since >= 0 && now - slow_since >= kSlowFor);
    }
    // Whether hand `h`'s trigger takes hold of the web it lies at so (asked each frame; none: `r.known` false).
    bool takes(int h, const Lie& r, double now) {
        const bool on = r.known && r.dist <= kOnIt;
        if (!on) on_since[h] = -1;
        else if (on_since[h] < 0) on_since[h] = now;
        if (!on) return false;
        if (!calm) return r.dist <= kOnItFast && r.aim <= kSamePlace;
        return r.aim <= kAlong || (r.handle <= kRound && (climbing || now - on_since[h] >= kRest));
    }
};

// Whether a hand that took hold of a web still has it: by its grip while that is closed, by its trigger while that is held
// (or the fist it has closed on it since).
inline bool keeps(bool by_trigger, float grip, float trigger) { return grip >= 0.35f || (by_trigger && trigger >= 0.3f); }

}  // namespace web_climb
