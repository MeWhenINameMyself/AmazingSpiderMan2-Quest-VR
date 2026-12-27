// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101; the owner: "make the running feel as smooth as can be ... auto clamber over things, run up walls"): how
// the Flash runs. Pure (tests/speed_test.cpp). In the game: climb.cpp (the ground step, the wall) with vr/climb_speed.inl; in the frame:
// speed_play.inl and sprint_play.inl. The game's own step still runs him (his turn, his clips, its kerbs); this has his pace, what he does
// at something in his way, and the way round people.
#include <algorithm>
#include <cmath>

#include "vr/climb_physics.h"

namespace tvr::speed {

using quest::Vec3;

constexpr float kFast = 31.0f;      // m/s on the street (the sprint's 18, the others' super speed 27)
constexpr float kPicks = 30.0f;     // m/s2 at most as he gets there ...
constexpr float kSlows = 60.0f;     // ... and as he lets go
constexpr float kJerk = 150.0f, kJerkSlow = 400.0f;  // m/s3: neither comes at once
constexpr float kLetGo = 7.5f;      // m/s: slowed to this the game stops him, as from any run
constexpr double kCoast = 0.9;      // s: the slowing lasts this long at most
constexpr float kClip = 18.0f;      // m/s: what the game's own sprint clip is made for: faster, it plays faster
constexpr float kClipMost = 1.8f;

// His pace from step to step: it goes to `want` with no jolt at either end.
struct Pace {
    float v = 0, a = 0;
    double at = -10;                // the last step (the game's own milliseconds do not stop at a hop: the clock's)
    static constexpr double kKept = 1.2;  // s: a kerb, a hop, a landing: he goes on with what he had
    bool fresh(double now) const { return now - at > kKept; }
    void stop() { v = a = 0, at = -10; }
    float step(float is, float want, double now, float dt) {
        if (!std::isfinite(is) || !std::isfinite(want) || !(dt > 0)) return v;
        if (fresh(now)) v = is, a = 0;
        at = now;
        const float to = std::clamp((want - v) * 5.0f, -kSlows, kPicks);
        a += std::clamp(to - a, -kJerkSlow * dt, (a < 0 ? kJerkSlow : kJerk) * dt);
        const float next = v + a * dt;
        v = std::max(0.0f, (want - v) * (want - next) < 0 ? want : next);  // (never past it)
        return v;
    }
};
// The walking stick while his super speed is on: no waiting for a sprint, and as far as he pushes it so fast he goes. Let go he runs out, the
// stick held for him in his last way until he is slow enough for the game to stop him.
struct Stick {
    static constexpr float kFrom = 0.45f, kFromFight = 0.75f, kUntil = 0.38f, kAll = 0.92f;  // of the stick's way
    static constexpr float kSlowest = 9.0f;  // m/s at kFrom
    struct Out {
        bool on = false, began = false, ended = false;
        float x = 0, y = 0;     // what the game gets
        float want = 0;         // m/s; 0: he runs out
    };
    // `pace`: how fast he goes now; `feet`: on the ground (in the air the stick is his own)
    Out step(float x, float y, float dt, bool feet, bool fight, float pace) {
        Out o;
        o.x = x, o.y = y;
        const float r = std::sqrt(x * x + y * y);
        if (!std::isfinite(r)) return stop(o);
        if (!m_on && r < (fight ? kFromFight : kFrom)) return o;
        if (!m_on) m_on = o.began = true, m_left = 0;
        if (r >= kUntil) {
            m_x = x / r, m_y = y / r, m_left = 0;
            o.want = kSlowest + (kFast - kSlowest) * std::clamp((r - kFrom) / (kAll - kFrom), 0.0f, 1.0f);
        } else {
            m_left += std::clamp(dt, 0.0f, 0.1f);
            if ((feet && pace < kLetGo) || m_left > static_cast<float>(kCoast)) return stop(o);
        }
        o.on = true;
        if (feet) o.x = m_x, o.y = m_y;
        return o;
    }
    bool on() const { return m_on; }
    void reset() { m_on = false, m_left = 0; }

private:
    Out stop(Out o) {
        o.ended = m_on;
        reset();
        return o;
    }
    bool m_on = false;
    float m_x = 0, m_y = 1, m_left = 0;
};
inline float clip_speed(float v) { return std::clamp(v / kClip, 1.0f, kClipMost); }

// ---- something in his way, as the world's rays have it (climb_speed.inl casts them)
constexpr float kStep = 0.45f;      // m: lower is a kerb or a stair: the game's own step takes it
constexpr float kOver = 2.7f;       // m: up to here he goes over it, higher it is a wall
constexpr float kFall = 25.0f;      // m/s2 in a hop
constexpr float kClear = 0.30f;     // m over its edge
constexpr float kLookS = 0.42f;     // s ahead he looks
constexpr float kWallS = 0.045f;    // s before a wall he goes up it ...
constexpr float kDrawn = 12.0f;     // ... m/s to it until he touches it
constexpr float kHopMost = 13.0f;   // m/s up
struct Ahead {
    bool met = false;               // something stands there, higher than a kerb
    float far = 0;                  // m to it
    float high = 0;                 // m over his feet its top is (over kOver: a wall)
    Vec3 n;                         // out of it
    float thin = 0;                 // a lamp post, a tree: round it, to the left (+1) or to the right (-1)
};
enum What { kRunOn = 0, kHop, kUp };
// s before it he has to leave the street: so that the top of the hop is over its edge
inline float hop_time(float high) { return std::sqrt(2 * (std::max(0.0f, high) + kClear) / kFall); }
inline float hop_speed(float high) { return std::min(kHopMost, kFall * hop_time(high)); }
inline What what(const Ahead& a, float v) {
    if (!a.met || !(v > 5.0f)) return kRunOn;
    const float t = a.far / v;
    if (a.high <= kOver) return a.high > kStep && t <= hop_time(a.high) + 0.03f ? kHop : kRunOn;
    return t <= kWallS || a.far < 0.7f ? kUp : kRunOn;
}
// His speed as he goes onto a wall: all of it, what went into the wall turned up it; along it at a slant.
constexpr float kUpMost = 24.0f;    // m/s straight up
inline bool onto(const Vec3& v, const Vec3& n, const Vec3& up, Vec3& out) {
    using namespace climb_detail;
    const Vec3 nn = unit(flat(n, up));
    if (!finite(v) || quest::length(nn) < 0.5f) return false;
    const float speed = quest::length(v), into = -dot(v, nn);
    if (speed < 5.0f || into < 0.12f * speed) return false;  // (past it, not at it)
    const Vec3 along = flat(flat(v, nn), up);
    out = along + up * into;
    const float l = quest::length(out);
    out = out * (speed / std::max(l, 1e-3f));
    const float r = dot(out, up);
    if (r > kUpMost) out = out - up * (r - kUpMost);
    return true;
}
// ... and over its edge, which is `below` m over his feet: up enough to clear it, on inward without a stop.
inline Vec3 over(const Vec3& v, const Vec3& n, const Vec3& up, float below) {
    using namespace climb_detail;
    const Vec3 nn = unit(flat(n, up)), level = flat(flat(v, nn), up);
    const float speed = quest::length(v);
    return level * 0.95f + up * std::clamp(std::sqrt(2 * kFall * (std::max(0.0f, below) + 0.45f)), 4.0f, 16.0f) - nn * std::clamp(0.6f * speed, 5.0f, 14.0f);
}

// Something over him as he runs up a wall (a cornice, a balcony, a sign): off the wall, round it and back at the wall over it. `under` and `over`
// m on from where he left the wall: its underside and where he is past it; `out` m from the wall there is air. Step by step, so that his head
// is out from under it before it is there, however low it is and however long the game keeps him at the wall.
constexpr float kTall = 1.9f;       // m: his head
constexpr float kRoundOut = 14.0f;  // m/s out
constexpr float kBack = 11.0f;      // m/s to the wall again, once his feet are over it
constexpr double kRoundLongest = 1.2;  // s
inline float round_look(float rise) { return kTall + 0.6f + 0.17f * rise; }
struct Round {
    bool on = false, late = false;
    Vec3 from, n, along;            // where he left the wall, out of it, his way along it
    float under = 0, out = 0, over = 0, rise = 0;
    double since = 0;
    void begin(const Vec3& at, const Vec3& wall_out, const Vec3& level, float under_, float out_, float over_, float rise_, double now) {
        on = true, late = false, from = at, n = wall_out, along = level, under = under_, out = out_, over = over_, rise = std::max(rise_, 14.0f), since = now;
    }
    // His speed for this step at `at`; false: he is over it (`late`: it took too long, he is not).
    bool step(const Vec3& at, const Vec3& up, double now, Vec3& v) {
        using namespace climb_detail;
        const Vec3 d = at - from;
        const float is_out = dot(d, n), is_up = dot(d, up);
        if (!on || is_up > over) return on = false;
        if (now - since > kRoundLongest) return late = true, on = false;
        const float to_go = out - is_out, room = under - 0.15f - kTall - is_up;
        const bool past = is_up + kTall > under;  // (his head is beside it by now)
        const float o = std::clamp(to_go * 20.0f, 0.0f, kRoundOut), t = std::max(0.0f, to_go - 0.1f) / kRoundOut;
        const float r = past || t <= 0.001f ? rise : std::min(rise, std::max(0.0f, room) / t);
        v = n * o + up * r + along;
        return true;
    }
};

constexpr float kLoose = 0.15f;     // s on a wall without the stick (climb_physics.h run_super): off it

// ---- people in his way: the angle (rad, to the left +) he goes past them by; he never runs into one, and never far off his way
constexpr float kPast = 0.95f;      // m from his middle to theirs
constexpr float kPastMost = 0.30f;  // rad
struct Someone {
    float ahead = 0, left = 0;      // m, from him, along the way he goes
};
inline float past(const Someone* who, int n, float speed) {
    float turn = 0, nearest = std::clamp(speed * 0.55f, 4.0f, 18.0f);
    for (int i = 0; i < n; i++) {
        const Someone& s = who[i];
        if (!(s.ahead > 0.3f && s.ahead < nearest) || std::fabs(s.left) > kPast) continue;
        nearest = s.ahead;
        const float room = kPast - std::fabs(s.left);  // (to the side he is nearer to already)
        turn = std::copysign(std::min(kPastMost, std::atan(room / std::max(1.0f, s.ahead)) * 1.3f), s.left > 0 ? -1.0f : 1.0f);
    }
    return turn;
}

}  // namespace tvr::speed
