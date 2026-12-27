// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 80): what the Green Goblin fights with: pumpkin bombs from the bag at his left hip (a hand closes there, throws with the
// arm's own speed; on an enemy it goes off at once, on the street it hops, beeps faster and faster, and goes off), the glider's two guns (a
// closed hand's trigger, where that hand points) and its nose (fast enough, it rams). Pure: the world in metres; tests/glider_arms_test.cpp.
// The frame: vr/glider_fight.inl; what a hit is in the game: enemy_hurt.h (kBlast, kShot, kRammed: its own hits and defeats, item 85).
#pragma once

#include <algorithm>
#include <cmath>

#include "vr/glide_flight.h"

namespace tvr::glider_arms {

using glide::cross3;
using glide::dot3;
using quest::Vec3;

constexpr float kG = 9.8f, kBombR = 0.075f;                  // m/s2; m, the pumpkin
constexpr float kFuse = 1.15f, kFliesMost = 5.0f;            // s from its first touch of the world; s in the air at most
constexpr float kBounce = 0.38f, kDrag = 0.55f;              // what a wall gives back, what the street leaves of its way
constexpr float kBlast = 5.0f, kBlastFull = 1.6f;            // m it reaches; m of all its force
constexpr float kArm = 1.55f, kThrowLeast = 1.2f, kThrowMost = 34.0f;  // his throw is so much stronger than the player's arm; m/s: under it, it is dropped; at most
constexpr float kHelp = 0.24f;                               // rad: the aim's help
// From an open hand by its trigger (item 101): m/s; m; rad the hand's line may miss him by, with the aim's help and without; how much of
// the arm's own bomb it is worth; s from one to the next, whichever hand
constexpr float kTossFast = 20.0f, kTossFar = 40.0f, kTossHelp = 0.26f, kTossAlone = 0.09f, kTossWorth = 0.7f;
constexpr double kTossRest = 1.2;
constexpr float kBurst = 9.0f;                               // the guns' shots a second
constexpr float kRamLeast = 9.0f, kRamWide = 0.95f, kRamHigh = 1.7f;  // m/s; m aside, up and down

struct Body {  // somebody near
    int id = 0;
    bool civilian = false;
    Vec3 foot;
    float tall = 1.8f;
};
inline Vec3 middle(const Body& b, const Vec3& up) { return b.foot + up * (0.55f * b.tall); }
inline float off_body(const Body& b, const Vec3& up, const Vec3& p) {  // m from his own line, feet to head
    const Vec3 d = p - b.foot;
    return quest::length(d - up * std::clamp(dot3(d, up), 0.0f, b.tall));
}

// The throw: `hand`: the arm's speed in the world, `ride`: his own (the glider's). A little help: onto an enemy it was meant for.
inline Vec3 throw_speed(const Vec3& hand, const Vec3& ride, const Vec3& from, const Vec3& up, const Body* who, int n, bool help) {
    Vec3 v = hand * kArm;
    const float s = quest::length(v);
    if (s > kThrowMost) v = v * (kThrowMost / s);
    if (!help || s < 4.0f) return v + ride;
    const Vec3 level = v - up * dot3(v, up);
    const float fast = quest::length(level);
    if (fast < 2.5f) return v + ride;
    int best = -1;
    float least = kHelp;
    for (int i = 0; i < n; i++) {
        if (who[i].civilian) continue;
        const Vec3 d = middle(who[i], up) - from, dl = d - up * dot3(d, up);
        const float far = quest::length(dl);
        if (far < 1.0f || far > 45.0f) continue;
        const float off = std::acos(std::clamp(dot3(dl, level) / (far * fast), -1.0f, 1.0f));
        if (off < least) least = off, best = i;
    }
    if (best < 0) return v + ride;
    const Vec3 d = middle(who[best], up) - from, dl = d - up * dot3(d, up);
    const float far = quest::length(dl), t = far / fast, rises = (dot3(d, up) + 0.5f * kG * t * t) / t, mine = dot3(v, up);
    if (std::fabs(rises - mine) > 5.0f) return dl * (fast / far) + up * mine + ride;  // (his way, not his strength)
    return dl * (fast / far) + up * rises;  // (a help that finds him: the ride's speed is in the aim)
}

// Whom the line of an open hand picks: the least beside it, none beyond `far` + 1.5 m (a wall), -1 nobody.
inline int toss_at(const Vec3& from, const Vec3& way, const Vec3& up, const Body* who, int n, bool help, float far) {
    int best = -1;
    float least = help ? kTossHelp : kTossAlone;
    for (int i = 0; i < n; i++) {
        if (who[i].civilian) continue;
        const Vec3 d = middle(who[i], up) - from;
        const float l = quest::length(d);
        if (l < 0.8f || l > std::min(kTossFar, far + 1.5f)) continue;
        const float off = std::acos(std::clamp(dot3(d, way) / l, -1.0f, 1.0f)) - std::atan(0.35f / l);  // (his own width is no miss)
        if (off < least) least = off, best = i;
    }
    return best;
}
// The speed that brings it from `from` down to `to` by the low arc (Bomb::next's fall); out of reach: as far as it goes that way. `ride`:
// his own speed: a bomb never leaves him slower than he flies.
inline Vec3 toss_speed(const Vec3& from, const Vec3& to, const Vec3& ride, const Vec3& up) {
    const Vec3 d = to - from;
    const float high = dot3(d, up);
    Vec3 level = d - up * high;
    const float far = quest::length(level);
    const Vec3 at = d * (1.0f / std::max(0.1f, quest::length(d)));
    const float s = std::clamp(std::max(kTossFast, dot3(ride, at) + 12.0f), kTossFast, 60.0f), s2 = s * s;
    if (far < 0.3f) return up * std::copysign(s, high);
    level = level * (1 / far);
    const float in = s2 * s2 - kG * (kG * far * far + 2 * high * s2), t = in > 0 ? (s2 - std::sqrt(in)) / (kG * far) : s2 / (kG * far);
    const float c = 1 / std::sqrt(1 + t * t);
    return (level + up * t) * (c * s);
}

struct Bomb {
    enum State { kNone, kHeld, kFlies, kLit };
    State is = kNone;
    float worth = 1;  // (item 101: one thrown by the trigger is worth less than one thrown by the arm)
    int hand = -1, beeps = 0, hops = 0;
    Vec3 at, v;
    double since = 0, lit = 0;
    float spin = 0;
    void take(int h, double now) { *this = Bomb{}, is = kHeld, hand = h, since = now; }
    void fly(const Vec3& from, const Vec3& speed, double now) { is = kFlies, at = from, v = speed, since = now, hand = -1; }
    // Where it would be after `dt`, for the world's ray.
    Vec3 next(const Vec3& up, float dt) const { return at + v * dt - up * (0.5f * kG * dt * dt); }
    // One step in the air. `met`: the world's ray from `at` to next() met something there; `n` its way out. True: it goes off now.
    bool step(const Vec3& up, bool met, const Vec3& where, const Vec3& n, const Body* who, int count, double now, float dt) {
        if (is != kFlies && is != kLit) return false;
        const Vec3 to = met ? where + n * kBombR : next(up, dt), way = to - at;
        for (int i = 0; i < count; i++) {
            if (who[i].civilian) continue;
            const Vec3 m = middle(who[i], up) - at;
            const float l2 = dot3(way, way), k = l2 > 1e-8f ? std::clamp(dot3(m, way) / l2, 0.0f, 1.0f) : 0.0f;
            if (off_body(who[i], up, at + way * k) < 0.42f) return at = at + way * k, true;
        }
        at = to;
        v = v - up * (kG * dt);
        spin += quest::length(v) * dt * 3.0f;
        if (met) {
            const float into = dot3(v, n);
            if (into < 0) {
                const Vec3 along = v - n * into;
                v = along * kDrag + n * (into < -0.8f ? -into * kBounce : 0.0f), hops++;
            }
            if (is == kFlies) is = kLit, lit = now;
        }
        return (is == kLit && now - lit >= kFuse) || now - since > kFliesMost;
    }
    // Faster and faster: true once for each beep.
    bool beep(double now) {
        constexpr float kAt[] = {0.0f, 0.34f, 0.60f, 0.79f, 0.92f, 1.01f, 1.08f};
        if (is != kLit || beeps >= 7 || now - lit < kAt[beeps]) return false;
        return beeps++, true;
    }
};
// What of a blast's force reaches somebody (0..1), and that in the game's own punches.
inline float blast_at(float m) { return m >= kBlast ? 0.0f : m <= kBlastFull ? 1.0f : 1.0f - (m - kBlastFull) / (kBlast - kBlastFull); }
inline float blast_punches(float k) { return k <= 0 ? 0.0f : 1.0f + 4.0f * k; }

// The board's nose: he rides at `v` with his feet at `feet`: does it take this one now? Its worth in punches, 0 no.
inline float ram(const Vec3& feet, const Vec3& v, const Vec3& up, const Body& b, float dt) {
    const float s = quest::length(v);
    if (s < kRamLeast || b.civilian) return 0;
    const Vec3 f = v * (1 / s), d = middle(b, up) - (feet + up * 0.5f);
    const float on = dot3(d, f), high = dot3(d, up);
    const Vec3 aside = d - f * on - up * (high - on * dot3(f, up));
    if (on < -0.4f || on > 1.3f + s * dt || std::fabs(high - on * dot3(f, up)) > kRamHigh || quest::length(aside) > kRamWide) return 0;
    return std::clamp(1.0f + (s - kRamLeast) / 8.0f, 1.0f, 5.0f);
}

}  // namespace tvr::glider_arms
