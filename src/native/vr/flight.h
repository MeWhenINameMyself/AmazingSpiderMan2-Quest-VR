// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 89b): THE FLIGHT of one who has the power: what his fists, his look and his stick ask for, and how he comes
// to that speed. Pure (tests/flight_test.cpp). claims.h FlyStart begins it, vr/mix_body.inl asks, swing_drive.cpp flight_step makes the
// speed his with the game's own mover (its walls hold him). Metres, seconds; `up` a unit vector; the world as its caller has it.
//  - BOTH FISTS OUT: he flies where they point, the farther out the faster. An open hand, or one fist alone, steers nothing: it has its
//    web, its blow, its power.
//  - THE LEFT STICK: forward = where he looks (up and down too), sideways to his side. Both together add up.
//  - NEITHER: he hangs in the air.
//  - At a wall he brakes and goes along it, over the street too; from a swing or a fall he comes down to his own speed in a second or two.
#include <algorithm>
#include <cmath>

#include "vr/glide_flight.h"

namespace tvr::flight {

using quest::Vec3;

constexpr float kFast = 9.0f, kFaster = 16.0f;      // m/s: at most; ... of one who has the super speed too
constexpr float kNear = 0.30f, kFar = 0.60f;        // m from his neck: the fists ask for nothing; for all of it
constexpr float kShoulder = 0.12f;                  // m: his shoulders are this far under his neck: fists held level point level
constexpr float kPicks = 13.0f, kBrakes = 18.0f;    // m/s2
constexpr float kWallNear = 0.9f;                   // m from his chest: there he stands before a wall (the street is one: he comes down softly)
constexpr float kDead = 0.15f;                      // of the stick
constexpr float kLies = 1.15f;                      // rad: how far forward he lies at his full speed

inline float len(const Vec3& v) { return quest::length(v); }
inline bool sound(const Vec3& v) { return std::isfinite(v.x + v.y + v.z) && std::fabs(v.x) + std::fabs(v.y) + std::fabs(v.z) < 1e4f; }

// What his two fists ask for: `l`, `r` from his neck (the room, y up); a way of 0..1.
inline Vec3 fists(const Vec3& l, const Vec3& r) {
    const Vec3 mid = (l + r) * 0.5f + Vec3{0, kShoulder, 0};
    const float m = len(mid);
    if (!(m > 1e-3f) || !sound(mid)) return {};
    return mid * (std::clamp((m - kNear) / (kFar - kNear), 0.0f, 1.0f) / m);
}
// What his stick asks for: `look` where he looks, `right` to his right (unit, the room).
inline Vec3 stick(float x, float y, const Vec3& look, const Vec3& right) {
    const float r = std::sqrt(x * x + y * y);
    if (!(r > kDead) || !sound(look) || !sound(right)) return {};
    const float share = std::clamp((r - kDead) / (1 - kDead), 0.0f, 1.0f);
    const Vec3 v = look * (y / r) + right * (x / r);
    const float l = len(v);
    return l > 1e-3f ? v * (share / l) : Vec3{};
}
inline Vec3 both(const Vec3& a, const Vec3& b) {
    const Vec3 v = a + b;
    const float l = len(v);
    return l > 1 ? v * (1 / l) : v;
}

struct In {
    Vec3 up{0, 1, 0}, want;    // m/s

    float before_m = 1e9f;     // m to what is before him ...
    Vec3 before;               // ... it faces this way (unit; 0: nothing there)
    Vec3 wall;                 // what he touches faces this way (0: nothing)
};
// One step: his speed on.
inline Vec3 step(const Vec3& v, const In& in, float dt) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    const Vec3 d = in.want - v;
    const float off = len(d), rate = len(in.want) >= len(v) ? kPicks : kBrakes;
    Vec3 out = off <= rate * dt ? in.want : v + d * (rate * dt / off);
    if (len(in.before) > 0.5f) {  // (only what goes into it: along it he goes on)
        const float into = -glide::dot3(out, in.before), may = std::sqrt(2 * kBrakes * std::max(0.0f, in.before_m - kWallNear));
        if (into > may) out = out + in.before * (into - may);
    }
    if (len(in.wall) > 0.5f) if (const float into = glide::dot3(out, in.wall); into < 0) out = out - in.wall * into;
    return out;
}
// What three rays side by side (his own, one to his right, one over it) met: how it faces him, `way` theirs; {} when they tell nothing.
inline Vec3 faces(const Vec3& a, const Vec3& right, const Vec3& over, const Vec3& way) {
    const Vec3 n = glide::cross3(right - a, over - a);
    const float l = len(n);
    if (!(l > 1e-3f) || !sound(n)) return way * -1.0f;
    return n * ((glide::dot3(n, way) > 0 ? -1.0f : 1.0f) / l);
}
// How far forward he lies (rad): by his speed along where his chest points; straight up and hanging he is upright.
inline float lies(const Vec3& v, const Vec3& up, const Vec3& chest, float fast) {
    const Vec3 level = v - up * glide::dot3(v, up);
    return kLies * std::clamp(glide::dot3(level, chest) / std::max(1.0f, fast), 0.0f, 1.0f);
}

// To the drive and back (swing_drive.h).
struct Ask {
    int id = 0;                // above 0: this flight (each its own number); 0: nobody asks now (a menu over the game: he hangs there); below: none
    float want[3] = {0, 0, 0};  // the world, m/s
};
struct Told {
    int id = 0;                // of the flight he is on as of the last step; 0 none
    float speed = 0, height = NAN;
    float v[3] = {0, 0, 0};
    long steps = 0, walls = 0, braked = 0, others = 0;  // ... of this flight: at a wall, something before him, in a move of the game's own
};

}  // namespace tvr::flight
