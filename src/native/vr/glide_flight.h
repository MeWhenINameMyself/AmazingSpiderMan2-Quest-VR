// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 67; the owner: "adding gliding is another option, off by default ... optional web wings"): how he flies with his arms
// out wide. Speed for height and height for speed, nothing given: what he brings from a swing or a zip carries him on and wears off
// slowly; left alone he settles to an easy glide that sinks a little; a dive makes speed; pulling up spends it and never brings him
// higher than what he had is worth. claims.h GlideStart begins it, swing_drive.cpp steps it as his speed in the air (the game's own
// mover carries him: walls and the ground are the game's as in every fall). Pure: tests/glide_flight_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>

#include "rig.h"

namespace tvr::glide {

using quest::Vec3;

constexpr float kGravity = 14.0f;     // m/s2 along his way (the port's falls: 15 rising, 22 falling; a wing bears the rest)
constexpr float kTrim = 16.0f;        // m/s: the easy glide's speed ...
constexpr float kTrimSink = 0.19f;    // ... and its way down, rad (11 degrees: 5 m on for 1 m down)
constexpr float kDrag = kGravity * 0.18886f / kTrim;  // 1/s: at kTrim, kTrimSink down, speed holds (sin 0.19 = 0.18886)
constexpr float kDive = 0.98f;        // rad down with both hands forward (56 degrees)
constexpr float kPullUp = 0.50f;      // rad up with both hands back (29 degrees), while the speed lasts
constexpr float kSlow = 9.0f, kStall = 6.0f;  // m/s: from kSlow on a wing lifts less; under kStall not at all
constexpr float kFastest = 70.0f;     // m/s
constexpr float kPitchRate = 1.9f;    // rad/s: how fast his way bends up or down
constexpr float kTurnRate = 1.25f;    // rad/s at a full bank and kTrim
constexpr float kLookRate = 0.55f;    // rad/s: how much his look alone turns him
constexpr float kBlend = 0.40f;       // s: the wings take hold

// What bears him: his arms' net (as ever), or a cape in both his fists (item 104): heavier, it sinks more by itself and settles slower;
// it dives steeper and pulls up steeper out of it.
struct Wing {
    float trim = kTrim, sink = kTrimSink, drag = kDrag, dive = kDive, pull = kPullUp, slow = kSlow, stall = kStall, turn = kTurnRate;
    float fast = 1;  // past `trim` only this share of the drag grows on: what he brings from a cable or a dive stays his longer
};
constexpr Wing kArms{};
constexpr Wing kCape{14.0f, 0.24f, kGravity * 0.23770f / 14.0f, 1.08f, 0.58f, 8.0f, 5.0f, 1.15f, 0.55f};  // (sin 0.24 = 0.23770)

struct In {
    Wing wing;
    Vec3 up{0, 0, 1};     // the world's, unit
    Vec3 look{0, 1, 0};   // where he looks, world, unit
    float right = 1;      // +1: the world's axes are right-handed (up x forward = left), -1: not
    float bank = 0;       // -1 .. 1: his right hand lower than his left (to the right), and how much
    float pitch = 0;      // -1 .. 1: hands forward (a dive) .. back or raised (slower, up)
    float height = 1e9f;  // m over what is under him
    float stick[3] = {0, 0, 0};  // the walking stick, a level way in the world, 0..1
};
struct State {
    Vec3 v;               // m/s, world
    float t = -1;         // s since it began, < 0: he does not glide
    float turn = 0;       // rad/s as of the last step (his wings' tips, the lean)
    float down = 0;       // rad his way points down
    bool on() const { return t >= 0; }
};

inline float dot3(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross3(const Vec3& a, const Vec3& b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline bool sound(const Vec3& a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

// The hands' part, from their places against his neck (claims.h Place: m to his right, up, ahead) and his reach (m).
inline void hands_steer(float left_up, float right_up, float left_ahead, float right_ahead, float reach, float& bank, float& pitch) {
    const float r = std::clamp(reach, 0.45f, 0.95f);
    const auto past = [](float x, float dead) { return x > dead ? x - dead : x < -dead ? x + dead : 0.0f; };  // (hands are never quite level)
    bank = std::clamp(past(left_up - right_up, 0.05f) / (0.75f * r), -1.0f, 1.0f);
    const float ahead = (left_ahead + right_ahead) * 0.5f, up = (left_up + right_up) * 0.5f;
    // ahead of his chest: a dive; swept back or lifted above the shoulders: slower
    pitch = std::clamp(-past(ahead - 0.06f, 0.07f) / (0.42f * r) + std::max(0.0f, up - 0.06f) / (0.30f * r), -1.0f, 1.0f);
}

// ... and the move stick's, on top of them (COVERAGE M1): sideways it turns him, forward is the dive, back slows.
inline void stick_steer(float x, float y, float& bank, float& pitch) {
    const auto past = [](float v) { return !std::isfinite(v) || std::fabs(v) < 0.18f ? 0.0f : (v - std::copysign(0.18f, v)) / 0.82f; };
    bank = std::clamp(bank + past(x), -1.0f, 1.0f), pitch = std::clamp(pitch - past(y), -1.0f, 1.0f);
}

// Fists tremble, and close with a jerk: what they steer follows them within a tenth of a second.
inline float soft(float was, float want, float dt) {
    if (!std::isfinite(was)) was = 0;
    return std::isfinite(want) ? was + (want - was) * (1 - std::exp(-std::clamp(dt, 0.0f, 0.05f) / 0.09f)) : was;
}

// What his fists feel of the cape they hold (0..1), `t` s after he took it, at `clock` s (h: 0 left, 1 right): a swelling buzz as it fills
// with air, over in half a second, then the cloth's own flutter, two beats that never quite meet, stronger with the speed (`fast` 0..1).
inline float cape_feel(float t, double clock, int h, float fast) {
    const float x = std::clamp(t / 0.50f, 0.0f, 1.0f), fills = 0.42f * std::sin(3.14159f * std::sqrt(x));
    const double a = clock * 6.283185307 * (1.0 + 0.35 * static_cast<double>(fast));
    const float beat = 0.5f + 0.3f * static_cast<float>(std::sin(9.0 * a + 1.9 * h)) + 0.2f * static_cast<float>(std::sin(13.7 * a + 0.7 * h));
    return std::clamp(fills + (0.04f + 0.13f * fast) * beat * std::min(1.0f, t / 0.3f), 0.0f, 0.6f);
}

// It begins: with all the speed he has.
inline void begin(State& s, const Vec3& v, const In& in) {
    s = State{};
    s.t = 0;
    s.v = sound(v) ? v : Vec3{};
    // (from a stand in the air, or straight down: ahead is where he looks)
    const float fast = quest::length(s.v);
    if (fast < 3.0f) {
        Vec3 f = in.look - in.up * dot3(in.look, in.up);
        const float l = quest::length(f);
        if (l > 1e-3f) s.v = s.v + f * (3.0f / l);
    }
    const float sp = std::max(0.5f, quest::length(s.v));
    s.down = std::asin(std::clamp(-dot3(s.v, in.up) / sp, -1.0f, 1.0f));
}

inline void step(State& s, const In& in, float dt) {
    if (!s.on() || !(dt > 0)) return;
    dt = std::min(dt, 0.05f);
    const Wing& wing = in.wing;
    s.t += dt;
    const float hold = std::clamp(s.t / kBlend, 0.0f, 1.0f), bear = hold * hold * (3 - 2 * hold);
    float speed = std::clamp(quest::length(s.v), 0.5f, kFastest);
    Vec3 level = s.v - in.up * dot3(s.v, in.up);
    Vec3 look = in.look - in.up * dot3(in.look, in.up);
    const float ll = quest::length(look);
    look = ll > 0.05f ? look * (1.0f / ll) : Vec3{};
    const float lv = quest::length(level);
    // (falling straight down he has no way on the level: it is his look's)
    if (lv > 0.02f * speed) level = level * (1.0f / lv);
    else if (ll > 0.05f) level = look;
    else level = lv > 1e-4f ? level * (1.0f / lv) : std::fabs(in.up.x) < 0.9f ? cross3(in.up, Vec3{1, 0, 0}) : cross3(in.up, Vec3{0, 1, 0});
    level = level * (1.0f / std::max(1e-4f, quest::length(level)));

    // ---- his way round: the bank, a little his look and the stick; a fast wing turns wider
    const float agile = std::clamp(wing.trim / speed, 0.45f, 1.25f);
    const Vec3 left = cross3(in.up, level) * in.right;
    const auto side = [&](const Vec3& w) {  // -1 .. 1: to the right of his way; behind him: all the way round that side
        const float r = -dot3(w, left);
        return dot3(w, level) >= 0 ? r : r >= 0 ? 1.0f : -1.0f;
    };
    float want = in.bank * wing.turn * agile;
    if (ll > 0.05f) want += kLookRate * std::clamp(side(look) * 1.6f, -1.0f, 1.0f) * (1.0f - 0.6f * std::fabs(in.bank));
    const Vec3 st{in.stick[0], in.stick[1], in.stick[2]};
    if (sound(st) && quest::length(st) > 0.2f) want += 0.7f * side(st);
    want = std::clamp(want, -1.9f, 1.9f) * bear;
    s.turn += (want - s.turn) * std::min(1.0f, 7.0f * dt);
    float a = s.turn * dt;  // (to the right)
    // (hardly any way on the level yet: it comes round to his look at once, before it is worth much)
    if (ll > 0.05f) a += 5.0f * std::max(0.0f, 1.0f - lv / (0.35f * speed)) * side(look) * dt;
    level = level * std::cos(a) - left * std::sin(a);

    // ---- up and down
    const float lift = std::clamp((speed - wing.stall) / (wing.slow - wing.stall), 0.0f, 1.0f);
    float down = in.pitch < 0 ? wing.sink + (wing.dive - wing.sink) * -in.pitch : wing.sink - (wing.sink + wing.pull) * in.pitch;
    down = down > wing.sink ? down : down * lift + (wing.sink + 0.55f * (1 - lift)) * (1 - lift);  // too slow to be borne: he sinks
    down += 0.10f * std::min(1.0f, std::fabs(s.turn));                                              // a turn costs height
    if (in.height < 6.0f && in.height > -1.0f) {  // near the street the wings catch the air: a landing, no crash
        const float soft = 0.10f + 0.50f * std::max(0.0f, in.height) / 6.0f;
        if (in.pitch > -0.6f) down = std::min(down, soft);
    }
    // (the way bends; out of a fall straight down it takes the time a wing needs)
    const float most = (kPitchRate * (0.35f + 0.65f * std::clamp(speed / wing.trim, 0.0f, 1.0f))) * bear * dt;
    const float was = s.down;  // (thrown up steeper than wings pull: that wears off, it is not cut)
    s.down += std::clamp(down - s.down, -most, most);
    s.down += (1 - bear) * std::cos(s.down) * kGravity / std::max(4.0f, speed) * dt;  // (till they hold he still falls)
    s.down = std::clamp(s.down, std::min(-wing.pull, was), 1.55f);

    // ---- speed for height
    const float felt = wing.fast < 1 && speed > wing.trim ? wing.trim + (speed - wing.trim) * wing.fast : speed;
    speed += (kGravity * std::sin(s.down) - wing.drag * felt * bear) * dt;
    speed = std::clamp(speed, 0.5f, kFastest);
    s.v = level * (speed * std::cos(s.down)) - in.up * (speed * std::sin(s.down));
}

// How far the view leans (radians, to the right) turning at `turn` rad/s: 12 degrees at most, reached and left in about half a second.
inline float lean(float was, float turn, bool on, float dt) {
    constexpr float kMost = 0.21f;
    const float want = on && std::isfinite(turn) ? std::clamp(0.30f * turn, -kMost, kMost) : 0.0f;
    if (!std::isfinite(was)) was = 0;
    const float now = was + (want - was) * (1 - std::exp(-std::clamp(dt, 0.0f, 0.05f) / 0.18f));
    return want == 0 && std::fabs(now) < 1e-3f ? 0.0f : now;
}

// The wind he hears at `speed` m/s (below 0: he does not glide), turning at `turn` rad/s: how loud (0..1), how high it sings.
inline void wind_sound(float speed, float turn, float& gain, float& rate) {
    if (!(speed >= 0) || !std::isfinite(speed)) return void(gain = 0);
    const float x = std::clamp((speed - 4.0f) / 46.0f, 0.0f, 1.0f), side = std::isfinite(turn) ? std::min(1.0f, std::fabs(turn)) : 0.0f;
    gain = std::min(1.0f, 0.10f + 0.62f * x * (1.4f - 0.4f * x) + 0.08f * side * x);
    rate = 0.78f + 0.62f * x + 0.05f * side;
}

// What he has: metres of height his speed is worth (it never grows while he glides).
inline float worth(const Vec3& v, float height) { return height + dot3(v, v) / (2 * kGravity); }

}  // namespace tvr::glide
