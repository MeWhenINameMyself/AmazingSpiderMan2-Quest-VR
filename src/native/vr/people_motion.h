// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (items 65, 73): how somebody moves whom the player has on his web or in his hand, and after he lets go. Pure:
// metres, seconds, the world's axes with z up; the world is a ray the caller gives. people_hold.cpp puts what comes out into the game.
//  - on the web: a weight on a line. The line only pulls (never a push, never a reel by itself): a yank gives him speed toward the hand,
//    and the line stays as short as he has come, so the hand can swing him round.
//  - in the hand: he hangs from where he was taken, with weight: a damped pendulum, turned with the hand.
//  - let go: his own speed and the hand's; he turns over in the air, meets walls, the ground and other people, slides and lies.
#include <algorithm>
#include <cmath>

#include "xr/rig.h"

namespace tvr::people_motion {

using quest::Quat;
using quest::Vec3;

constexpr float kGravity = 9.81f;
constexpr float kMiddle = 1.0f;       // m: his weight's middle over his feet
constexpr float kTall = 1.8f;
constexpr float kRound = 0.30f;       // m: half his thickness, for the walls
constexpr float kFlat = 0.16f;        // m: his middle over the ground as he lies
constexpr float kLongest = 30.0f;     // m: a line longer than this takes nobody
constexpr float kShortest = 1.3f;     // m: the line gets no shorter than this (he never lands in the player's face)
constexpr float kFastest = 24.0f;     // m/s
constexpr float kSpinMost = 9.0f;     // rad/s
constexpr float kInertia = 0.45f;     // m: how far his weight lies from its middle

inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline bool finite(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline Vec3 unit(Vec3 a, Vec3 other = Vec3{0, 0, 1}) {
    const float l = quest::length(a);
    return l > 1e-5f && std::isfinite(l) ? a * (1.0f / l) : other;
}
inline Vec3 no_longer(Vec3 a, float most) {
    const float l = quest::length(a);
    return l > most ? a * (most / l) : a;
}
inline Quat tidy(Quat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-6f && std::isfinite(l) ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{0, 0, 0, 1};
}
inline Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}
inline Quat turned(Quat q, Vec3 spin, float dt) {
    const float w = quest::length(spin);
    return w * dt > 1e-6f ? tidy(about(spin * (1.0f / w), w * dt) * q) : q;
}
inline Quat from_to(Vec3 a, Vec3 b) {  // the shortest turn of one unit way onto another
    const float c = std::clamp(dot(a, b), -1.0f, 1.0f);
    if (c < -0.9999f) return about(unit(cross(a, std::fabs(a.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0})), 3.14159265f);
    const Vec3 x = cross(a, b);
    return tidy(Quat{x.x, x.y, x.z, 1.0f + c});
}

// His body: the game's own axes: +y the way he faces, +z from his feet to his head.
struct Body {
    Vec3 middle{0, 0, 0}, v{0, 0, 0};  // his weight's middle and its speed
    Quat q{0, 0, 0, 1};                // his axes in the world
    Vec3 spin{0, 0, 0};                // rad/s, the world's axes
    Vec3 up() const { return quest::rotate(q, Vec3{0, 0, 1}); }
    Vec3 face() const { return quest::rotate(q, Vec3{0, 1, 0}); }
    Vec3 feet() const { return middle - up() * kMiddle; }
    void stand(Vec3 feet_at, Vec3 facing) {
        facing.z = 0;
        const Vec3 f = unit(facing, Vec3{0, 1, 0});
        q = about(Vec3{0, 0, 1}, std::atan2(-f.x, f.y));
        middle = feet_at + Vec3{0, 0, kMiddle};
        v = spin = Vec3{0, 0, 0};
    }
};
inline bool good(const Body& b) { return finite(b.middle) && finite(b.v) && finite(b.spin) && std::isfinite(b.q.x + b.q.y + b.q.z + b.q.w); }

// The world: 1 the ray from a to b met something (at `hit`), 0 nothing, -1 it cannot say.
struct World {
    int (*ray)(void* ctx, Vec3 a, Vec3 b, Vec3& hit) = nullptr;
    void* ctx = nullptr;
    int cast(Vec3 a, Vec3 b, Vec3& hit) const { return ray != nullptr ? ray(ctx, a, b, hit) : -1; }
};

struct Bump {
    float hard = 0;       // m/s lost against it (0: nothing met)
    bool ground = false;
    Vec3 at{0, 0, 0}, normal{0, 0, 1};
    void more(const Bump& b) {
        if (b.hard > hard) *this = b;
    }
};

// What lies round a point met by a ray along `way`: two more rays beside it; the plane of the three. Else straight back.
inline Vec3 normal_at(const World& w, Vec3 from, Vec3 way, Vec3 hit) {
    const Vec3 a = unit(cross(way, std::fabs(way.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0})), b = cross(way, a);
    const float far = quest::length(hit - from) + 0.4f;
    Vec3 h1, h2;
    Vec3 n = way * -1.0f;
    if (w.cast(from + a * 0.12f, from + a * 0.12f + way * far, h1) == 1 && w.cast(from + b * 0.12f, from + b * 0.12f + way * far, h2) == 1) {
        const Vec3 x = cross(h1 - hit, h2 - hit);
        if (quest::length(x) > 1e-4f) n = unit(x);
        if (dot(n, way) > 0) n = n * -1.0f;
        if (dot(n, way) > -0.05f) n = way * -1.0f;
    }
    return n;
}

// How high his middle is over the ground as he is turned now.
inline float clear_of_ground(const Body& b) { return kFlat + (kMiddle - kFlat) * std::fabs(b.up().z); }

// One step of a body the world may stop: moves the middle by its speed; what it met.
inline Bump move(Body& b, const World& w, float dt, float bounce, float rub) {
    Bump out;
    float left = 1;
    for (int k = 0; k < 2 && left > 0.01f; k++) {  // (along a wall for the rest of the step)
        const Vec3 go = b.v * (dt * left);
        const float far = quest::length(go);
        if (far < 1e-5f) break;
        const Vec3 way = go * (1.0f / far);
        const float thick = way.z < 0 ? kRound + (kFlat - kRound) * -way.z : kRound;  // (down: he lies flatter than he is wide)
        Vec3 hit;
        if (w.cast(b.middle, b.middle + way * (far + thick), hit) != 1) {
            b.middle = b.middle + go;
            break;
        }
        const Vec3 n = normal_at(w, b.middle, way, hit);
        const float free = std::max(0.0f, quest::length(hit - b.middle) - thick);
        b.middle = b.middle + way * std::min(free, far);
        const float into = -dot(b.v, n);
        if (into > 0) {
            Bump m{into, n.z > 0.6f, hit, n};
            out.more(m);
            const Vec3 along = b.v + n * into;
            b.v = along * (1.0f - rub) + n * (into * bounce);
            b.spin = no_longer(b.spin + cross(n, along) * 0.8f, kSpinMost) * 0.7f;
        }
        left -= std::min(free, far) / far;
    }
    // ... and never into the ground
    Vec3 g;
    const float clear = clear_of_ground(b);
    if (w.cast(b.middle + Vec3{0, 0, 0.6f}, b.middle - Vec3{0, 0, clear}, g) == 1 && g.z <= b.middle.z + 0.5f) {
        b.middle.z = g.z + clear;
        if (b.v.z < 0) {
            Bump m{-b.v.z, true, g, Vec3{0, 0, 1}};
            out.more(m);
            b.v.z = -b.v.z * bounce;
            if (b.v.z < 0.8f) b.v.z = 0;
        }
    }
    return out;
}

// ---- on the web
struct Line {
    float length = 0;     // how far the line lets him go
    bool taut = false;
    float pull = 0;       // m/s2 it gives him this step (the hand feels it)
    bool stands = true;   // on his feet, webbed: nothing pulls him yet
};
constexpr float kTakesOff = 2.2f;     // m/s of a pull that takes him off his feet

// `pulled`: the hand's own speed back along the line this moment (m/s, 0 none), given once a pull; `strength`: the slider.
inline float yank_speed(float pulled, float strength) { return std::clamp((3.0f + 1.9f * pulled) * std::clamp(strength, 0.25f, 3.0f), 0.0f, kFastest); }
inline void yank(Body& b, Line& l, Vec3 hand, float pulled, float strength) {
    const Vec3 to = hand - b.middle;
    const float far = quest::length(to);
    const float speed = yank_speed(pulled, strength) * std::clamp(far / 4.0f, 0.45f, 1.0f);  // (near: a tug, not a cannon)
    const Vec3 way = unit(to);
    const float had = dot(b.v, way);
    if (had < speed) b.v = b.v + way * (speed - had);
    if (l.stands) b.v.z += std::min(2.6f, 0.35f * speed), b.spin = cross(Vec3{0, 0, 1}, way) * 2.0f;  // (off his feet)
    l.stands = false;
}
inline Bump line_step(Body& b, Line& l, Vec3 hand, Vec3 hand_v, const World& w, float dt) {
    l.pull = 0;
    const float now = quest::length(b.middle - hand);
    if (l.length <= 0) l.length = std::max(kShortest, now);
    if (l.stands) {
        // he holds against it: a hand that walks away drags him off his feet
        const float over = now - l.length;
        l.taut = over > 0.05f;
        if (over < 0.35f) return {};
        l.stands = false;
        b.v = unit(hand - b.middle) * std::min(4.0f, quest::length(hand_v) + 1.0f);
    }
    l.length = std::clamp(std::min(l.length, now + 0.05f), kShortest, kLongest);  // (never longer again: that is the swing)
    b.v.z -= kGravity * dt;
    b.v = b.v * (1.0f - 0.25f * dt);
    const Vec3 before = b.v;
    // the line: after this step no farther than it is long, no faster outward than the hand goes
    const Vec3 next = b.middle + b.v * dt, hand_next = hand + hand_v * dt;
    const Vec3 out = next - hand_next;
    const float far = quest::length(out);
    l.taut = far >= l.length;
    if (l.taut) {
        const Vec3 way = unit(out);
        const float away = dot(b.v - hand_v, way);
        const float back = std::min(6.0f, (far - l.length) * 12.0f);  // (what it is over: taken back softly)
        if (away > -back) b.v = b.v - way * (away + back);
        b.v = no_longer(b.v, kFastest);
        l.pull = quest::length(b.v - before) / std::max(dt, 1e-3f);
    }
    // his body trails behind the line: feet away from the hand, his back to the ground
    const Vec3 to = unit(hand - b.middle);
    const Vec3 up = b.up();
    const float take = l.taut ? 26.0f : 3.0f;
    b.spin = b.spin + cross(up, to) * (take * dt);
    b.spin = no_longer(b.spin * std::max(0.0f, 1.0f - 2.6f * dt), kSpinMost);
    b.q = turned(b.q, b.spin, dt);
    return move(b, w, dt, 0.25f, 0.25f);
}

// ---- in the hand
struct Grab {
    Vec3 at{0, 0, 0};     // where he is held, in his own axes from his feet (it follows the joint)
    float pull = 0;       // m/s2 the hand carries
};
// The hand at `hand`, going `hand_v`, speeding up by `hand_a`; `hand_turn`: how fast it turns about the world's up (rad/s).
inline void hand_step(Body& b, Grab& g, Vec3 hand, Vec3 hand_v, Vec3 hand_a, float hand_turn, const World& w, float dt) {
    const Vec3 r = quest::rotate(b.q, Vec3{0, 0, kMiddle} - g.at);  // from the hand to his middle
    const Vec3 down = Vec3{0, 0, -kGravity} - no_longer(hand_a, 60.0f);
    const float arm2 = dot(r, r) + kInertia * kInertia;
    b.spin = b.spin + cross(r, down) * (dt / arm2);
    const float still = std::max(0.0f, 1.0f - 1.9f * dt);
    b.spin = Vec3{b.spin.x * still, b.spin.y * still, b.spin.z + (hand_turn - b.spin.z) * std::min(1.0f, 10.0f * dt)};
    b.spin = no_longer(b.spin, 1.6f * kSpinMost);
    b.q = turned(b.q, b.spin, dt);
    // the ground: what hangs lower than it lies on it, away from the hand
    const auto rests = [&](Vec3 point, float over) {
        const Vec3 p = quest::rotate(b.q, point - g.at);
        const float l = quest::length(p);
        Vec3 hit;
        if (l < 0.25f || p.z > -0.05f || w.cast(hand, hand + p + Vec3{0, 0, -over}, hit) != 1) return;
        const float high = std::max(0.0f, hand.z - hit.z - over);
        if (hit.z > hand.z - 0.05f || high >= -p.z) return;
        Vec3 flat{p.x, p.y, 0};
        if (quest::length(flat) < 0.02f) flat = b.face() * -1.0f, flat.z = 0;
        const float wide = std::sqrt(std::max(0.0f, l * l - high * high));
        const Vec3 want = unit(unit(flat, Vec3{0, 1, 0}) * wide + Vec3{0, 0, -high});
        b.q = tidy(from_to(p * (1.0f / l), want) * b.q);
        b.spin = b.spin * 0.6f;
    };
    rests(Vec3{0, 0, 0}, 0.05f);
    rests(Vec3{0, 0, kTall}, 0.12f);
    rests(Vec3{0, 0, kMiddle}, kFlat);
    const Vec3 now = quest::rotate(b.q, Vec3{0, 0, kMiddle} - g.at);
    b.middle = hand + now;
    b.v = no_longer(hand_v + cross(b.spin, now), kFastest);
    g.pull = quest::length(no_longer(hand_a, 60.0f) + Vec3{0, 0, kGravity});
}

// ---- let go
constexpr float kThrowMore = 1.35f;   // a throw is felt weak at the hand's own speed: he is heavy, the hero is strong
inline void let_go(Body& b, Vec3 hand_v, float strength, bool from_hand) {
    const float k = kThrowMore * std::clamp(0.5f + 0.5f * strength, 0.6f, 2.0f);
    if (from_hand) {
        b.v = no_longer(hand_v * k, kFastest);
    } else {  // off the line: his own speed, and what the hand gives along it
        const Vec3 way = unit(b.v, Vec3{0, 0, 0});
        b.v = no_longer(b.v * std::min(k, 1.35f) + way * std::max(0.0f, dot(hand_v, way)) * 0.6f, kFastest);
    }
    b.spin = no_longer(b.spin + cross(Vec3{0, 0, 1}, b.v) * 0.35f, kSpinMost);
}

struct Flight {
    double still = 0;      // s he has hardly moved on the ground
    double for_s = 0;
    bool ground = false;   // he touched it this step
};
constexpr float kRestSpeed = 0.7f;
constexpr double kRestFor = 0.18, kFlightMost = 12.0;
// True: he lies.
inline bool fly_step(Body& b, Flight& f, const World& w, float dt, Bump& met) {
    f.for_s += dt;
    b.v.z -= kGravity * dt;
    b.v = no_longer(b.v * (1.0f - 0.10f * dt), kFastest);
    b.q = turned(b.q, b.spin, dt);
    met = move(b, w, dt, 0.28f, 0.18f);
    Vec3 g;
    const bool low = w.cast(b.middle, b.middle - Vec3{0, 0, clear_of_ground(b) + 0.06f}, g) == 1;
    f.ground = low && b.v.z < 0.9f;
    if (f.ground) {
        // on the ground: he slides out and comes to lie flat, on his back or his front as he fell
        b.v.x *= std::max(0.0f, 1.0f - 4.5f * dt), b.v.y *= std::max(0.0f, 1.0f - 4.5f * dt);
        const Vec3 up = b.up();
        Vec3 flat{up.x, up.y, 0};
        if (quest::length(flat) < 0.05f) flat = quest::length(Vec3{b.v.x, b.v.y, 0}) > 0.1f ? Vec3{b.v.x, b.v.y, 0} : b.face() * -1.0f, flat.z = 0;
        const Vec3 want = unit(flat, Vec3{1, 0, 0});
        const Vec3 off = cross(up, want);
        b.q = tidy(about(unit(off), std::min(1.0f, 9.0f * dt) * std::asin(std::min(1.0f, quest::length(off)))) * b.q);
        b.spin = b.spin * std::max(0.0f, 1.0f - 9.0f * dt);
        f.still = quest::length(b.v) < kRestSpeed && std::fabs(b.up().z) < 0.35f ? f.still + dt : 0;
    } else {
        f.still = 0;
    }
    return f.still >= kRestFor || f.for_s > kFlightMost;
}

// How much a blow against something is worth, in punches of the player's own.
inline float punches(float hard) { return hard < 3.5f ? 0.0f : std::min(9.0f, (hard - 2.0f) * 0.55f); }

}  // namespace tvr::people_motion
