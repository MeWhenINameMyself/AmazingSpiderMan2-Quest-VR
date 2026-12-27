// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 104; the owner: "working similar to the webs but with more of an actual grapple pull to them when you web zip
// with both triggers"): both triggers at once and the guns' motors haul him up their cables for as long as both are held: a tenth of a
// second taut, then a strong and steady pull straight to the hooks, faster and longer than a web zip; under an edge he goes up and over it.
// Pure: tests/grapple_pull_test.cpp. When: grapple_play.inl. On the game's steps: swing_drive.cpp ride.
#include <algorithm>
#include <cmath>
#include "xr.h"

namespace tvr::grapple {

using quest::Vec3;

constexpr double kPullTogether = 0.30;  // s, both triggers begun within this ...
constexpr double kPullHeld = 0.60;      // ... or both cables held this long (hand over hand on a swing overlaps less)
constexpr double kPullTaut = 0.12;      // s from its beginning to the pull itself
constexpr float kPullForce = 38;        // m/s2 along the cable
constexpr float kPullMost = 34;         // m/s; both times the zip strength's own growth
constexpr float kPullFall = 3.4f;       // m/s2: what is left of his weight
constexpr float kPullSide = 0.35f;      // s in which his way across the cable fades
constexpr float kPullNear = 2.2f, kPullAhead = 0.08f;  // m from the hooks it ends at, and s of his way more
constexpr float kPullFeet = 9.0f;       // (his feet leave the street as a pull on a web has it)

// Whether it is on. `held`: that hand's trigger is down and its line (a gun's) is his; `bites`: its hook holds.
struct Puller {
    struct In {
        double now = 0;
        bool may = false;
        bool held[2] = {false, false}, bites[2] = {false, false};
    };
    double down[2] = {-10, -10}, both = -10, at = -10;
    bool was[2] = {false, false}, on = false, spent = false;
    // 1 it begins, -1 it ends, 0 as it was
    int step(const In& in) {
        for (int h = 0; h < 2; h++) {
            if (in.held[h] && !was[h]) down[h] = in.now;
            was[h] = in.held[h];
        }
        const bool two = in.held[0] && in.held[1], any = in.bites[0] || in.bites[1];
        if (!two) spent = false;
        if (!(two && in.bites[0] && in.bites[1])) both = in.now;
        if (on) {
            if (in.may && two && any) return 0;
            on = false;
            return -1;
        }
        const bool together = two && any && std::fabs(down[0] - down[1]) <= kPullTogether;
        if (!in.may || spent || !(together || in.now - both >= kPullHeld)) return 0;
        on = true, at = in.now;
        return 1;
    }
    // It is over by itself (at the hooks): not again before a trigger was let go.
    void done() { on = false, spent = true; }
    bool hauls(double now) const { return on && now - at >= kPullTaut; }
};

struct Hauled {
    Vec3 v, move;     // his speed after the step, and what to move him at in it
    float left = 0;   // m to the hooks before it
};
// `to`: from his hands to the hooks (metres), `big`: swing_physics.h zip_big.
inline Hauled haul(const Vec3& v, const Vec3& to, const Vec3& up, float dt, float big, bool wall, const Vec3& wall_out) {
    Hauled r;
    r.v = r.move = v;
    r.left = quest::length(to);
    if (!(dt > 1e-5f) || !(r.left > 1e-3f) || !std::isfinite(r.left + v.x + v.y + v.z)) return r;
    const auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    const Vec3 way = to * (1 / r.left);
    const float most = kPullMost * big, force = kPullForce * big, a0 = std::max(0.0f, dot(v, way));
    const Vec3 s0 = v - way * dot(v, way), fall = up * -kPullFall, g = fall - way * dot(fall, way);
    const float a1 = a0 >= most ? a0 : std::min(most, a0 + force * dt), t = a0 >= most ? dt : std::min(dt, (a1 - a0) / force);
    const float gone = 0.5f * (a0 + a1) * t + a1 * (dt - t);
    const float e = std::exp(-dt / kPullSide), q = kPullSide * (1 - e);
    r.v = way * a1 + s0 * e + g * q;
    r.move = way * (std::min(gone, std::max(0.0f, r.left - 0.8f)) / dt) + (s0 * q + g * (kPullSide * (dt - q))) * (1 / dt);
    if (wall) {  // (along the wall he goes up it, not into it)
        const float in = dot(r.v, wall_out), im = dot(r.move, wall_out);
        if (in < 0) r.v = r.v - wall_out * in;
        if (im < 0) r.move = r.move - wall_out * im;
    }
    return r;
}
inline float pull_near(float speed) { return kPullNear + kPullAhead * std::max(0.0f, speed); }

// Up and over an edge whose top is `rise` m above his feet, going `ahead` (unit, level) at `speed`; `g` what the air makes him fall at.
inline Vec3 over(float rise, const Vec3& ahead, const Vec3& up, float speed, float g) {
    const float h = std::clamp(rise + 0.9f, 1.0f, 8.0f);
    return up * std::sqrt(2 * std::max(1.0f, g) * h) + ahead * std::clamp(0.42f * speed, 5.0f, 13.0f);
}

}  // namespace tvr::grapple
