// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101; the owner: "a cool after image/speed effect ... so it isnt too overbearing"): WHAT THE FLASH'S SPEED LOOKS
// LIKE to him: lightning on his forearms, a light trail behind each hand, thin lines that stand in the street and go by, a crackle where a foot
// comes down, and seen from outside the lightning he leaves behind him (option flash_fx: 0 Off, 1 Light, 2 Full). The middle of the view stays
// clear whatever he looks at, every stroke fades in and out, nothing covers the picture.
// Pure: metres; tests/speed_fx_test.cpp. Its shapes: speed_fx_model.h. Drawn by speed_fx_play.inl.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "xr/rig.h"

namespace tvr::speed_fx {
using quest::Vec3;

struct Much {               // of a strength
    int lines, strokes;     // in the street; on each arm at a time
    float alpha;
    int chains;             // of lightning behind him, seen from outside
};
constexpr Much much(int mode) { return mode <= 0 ? Much{0, 0, 0, 0} : mode == 1 ? Much{10, 1, 0.50f, 2} : Much{16, 2, 0.80f, 3}; }

inline constexpr float kFrom = 10, kWhole = 20;           // m/s: nothing of the street's lines under it, all of them from here
inline constexpr float kClear = 26, kSide = 42;           // degrees from where he looks: nothing, whole
inline constexpr float kNear = 1.2f, kNearWhole = 1.5f;   // m from his eye: nothing, whole
inline constexpr float kRise = 12;                        // alpha a second, at most, as it comes up; and as it goes out (seen coming that long before)
inline constexpr float kSees = 0.072f;                    // s
inline constexpr float kAhead = 8, kBehind = 2;           // m of the street that has lines, before him as he looks ahead, behind him; the other way round as he looks back
inline constexpr float kEnds = 1.5f;                      // m at either end of that: they come and go there
inline constexpr float kThin = 1.5f, kWide = 3.5f;        // m from his way
inline constexpr float kStroke = 0.28f;                   // s a stroke of lightning lives
inline constexpr float kRound = 1.2f;                     // rad from the side of his arm he sees, at most, as it begins
inline constexpr float kShape = 0.09f;                    // s until it finds another way (its light goes on as it was)
inline constexpr int kShapes = 4;                         // of each kind there are
inline constexpr float kCrackle = 0.30f;                  // s the arcs under a foot stay
inline constexpr float kWakeEach = 0.070f, kWake = 0.36f; // s from piece to piece of the lightning behind him, and how long each stays
inline constexpr float kTrail = 0.12f, kTrailMost = 0.5f; // s and m behind a hand

inline float ramp(float v, float a, float b) {
    const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f);
    return std::isfinite(t) ? t * t * (3 - 2 * t) : 0.0f;
}
inline float strength(float mps) { return ramp(mps, kFrom, kWhole); }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
// How much of a thing from a to b may be seen: none in the middle of his view, none close to his eye (its nearest part counts for both).
inline float may_show(const Vec3& eye, const Vec3& look, const Vec3& a, const Vec3& b) {
    float out = 1;
    constexpr int kParts = 8;
    for (int i = 0; i <= kParts; i++) {
        const Vec3 d = a + (b - a) * (static_cast<float>(i) / kParts) - eye;
        const float l = quest::length(d);
        if (!(l > 1e-3f)) return 0;
        const float angle = std::acos(std::clamp(dot(d, look) / l, -1.0f, 1.0f)) * 57.29578f;
        out = std::min(out, ramp(angle, kClear, kSide));
    }
    return out;
}
inline float not_near(const Vec3& eye, const Vec3& a, const Vec3& b) {
    const Vec3 way = b - a;
    const float l2 = dot(way, way), t = l2 > 1e-6f ? std::clamp(dot(eye - a, way) / l2, 0.0f, 1.0f) : 0.0f;
    return ramp(quest::length(a + way * t - eye), kNear, kNearWhole);
}

struct Dice {
    std::uint32_t s = 0x2f6e2b1u;
    float roll() {
        s ^= s << 13, s ^= s >> 17, s ^= s << 5;
        return static_cast<float>(s >> 8) / 16777216.0f;
    }
};

struct Seen { Vec3 from, to; float alpha = 0, turn = 0; int shape = 0; };
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
// Up quickly, away slowly: 0 at both ends of `life`, whole after `up` s.
inline float flash(float age, float up, float life) {
    if (!(age > 0) || age >= life) return 0;
    const float gone = std::clamp((age - up) / (life - up), 0.0f, 1.0f);
    return ramp(age, 0, up) * (1 - gone) * (1 - gone);
}

// The lines in the street: they stand, he passes them. All of it in the WORLD's metres (his turns by the stick turn the room, not the street);
// `v`: his way over the ground, m/s.
class Street {
public:
    static constexpr int kMost = 16;
    int step(int mode, const Vec3& eye, const Vec3& look, const Vec3& v, float dt, Seen out[kMost]) {
        const Much m = much(mode);
        const float fast = quest::length(v), s = strength(fast);
        dt = std::clamp(dt, 0.0f, 0.05f);
        int n = 0;
        if (m.lines == 0 || !std::isfinite(fast) || fast < 1) return clear(), 0;
        const Vec3 way = v * (1 / fast);
        const float forward = 0.5f + 0.5f * std::clamp(dot(way, look), -1.0f, 1.0f), ahead = kBehind + (kAhead - kBehind) * forward, behind = kAhead + kBehind - ahead;
        for (int i = 0; i < kMost; i++) {
            Line& l = m_line[i];
            if (l.on) {
                const float along = dot(l.at - eye, way);
                if (along < -behind || along > ahead + 3 || quest::length(l.at - eye - way * along) > kWide + 1.5f) l.on = false;
            }
            if (!l.on) {
                if (i >= m.lines || s <= 0) continue;
                put(l, eye, way, m_begun ? ahead * (0.75f + 0.25f * m_dice.roll()) : -behind + (ahead + behind) * m_dice.roll());
            }
            const Vec3 to = l.at + l.way * l.len;
            float want = i < m.lines ? l.alpha + kRise * dt : 0.0f;
            constexpr int kSteps = 6;
            for (int k = 0; k <= kSteps && want > 0; k++) {  // (where his eye will be: a line on its way into the middle has faded before it is there)
                const float t = kSees * static_cast<float>(k) / kSteps;
                const Vec3 e = eye + v * t;
                want = std::min(want, m.alpha * s * may_show(e, look, l.at, to) * not_near(e, l.at, to) * ramp(dot(l.at - e, way) + behind, 0, kEnds) + kRise * t);
            }
            l.alpha = want;
            if (l.alpha > 0.01f) out[n++] = {l.at, to, l.alpha, l.turn};
        }
        m_begun = s > 0;
        return n;
    }
    void clear() {
        for (Line& l : m_line) l.on = false;
        m_begun = false;
    }

private:
    struct Line { Vec3 at, way; float len = 1, alpha = 0, turn = 0; bool on = false; };
    void put(Line& l, const Vec3& eye, const Vec3& way, float along) {
        const Vec3 side = std::fabs(way.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        Vec3 x{side.y * way.z - side.z * way.y, side.z * way.x - side.x * way.z, side.x * way.y - side.y * way.x};
        x = x * (1 / quest::length(x));
        const Vec3 y{way.y * x.z - way.z * x.y, way.z * x.x - way.x * x.z, way.x * x.y - way.y * x.x};
        const float a = 6.2831853f * m_dice.roll(), r = kThin + (kWide - kThin) * m_dice.roll();
        l.at = eye + way * along + x * (r * std::cos(a)) + y * (r * std::sin(a)), l.way = way;
        l.len = 0.7f + 0.9f * m_dice.roll(), l.alpha = 0, l.turn = a, l.on = true;
    }
    Line m_line[kMost];
    Dice m_dice;
    bool m_begun = false;
};

// The turn (powers_own.inl powers_stroke's) that brings a stroke's side from a to b round toward `eye`.
inline float toward(const Vec3& a, const Vec3& b, const Vec3& eye) {
    const Vec3 z = b - a, u = z * (1 / std::max(1e-6f, quest::length(z))), side = std::fabs(u.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 x = cross(side, u);
    x = x * (1 / std::max(1e-3f, quest::length(x)));
    const Vec3 y = cross(u, x), e = eye - (a + b) * 0.5f;
    return std::atan2(dot(e, y), dot(e, x));
}
// The lightning on a forearm: from and to are on its bone, the shape winds round it (speed_fx_model.h arm_bolt), mostly on the side he sees.
class Arm {
public:
    static constexpr int kMost = 2;
    int step(int mode, const Vec3& wrist, const Vec3& elbow, const Vec3& eye, float strong, double now, Seen out[kMost]) {
        const Much m = much(mode);
        int n = 0;
        const Vec3 along = elbow - wrist;
        const float len = quest::length(along);
        if (!(len > 0.05f) || len > 0.6f) return 0;
        for (int i = 0; i < m.strokes; i++) {
            Stroke& s = m_stroke[i];
            if (now >= s.next || s.next - now > 3) {
                s.born = now, s.angle = toward(wrist, elbow, eye) + kRound * (2 * m_dice.roll() - 1), s.a = 0.25f * m_dice.roll(), s.b = 0.75f + 0.25f * m_dice.roll(), s.shape = static_cast<int>(kShapes * m_dice.roll());
                s.next = now + kStroke + (0.08 + 0.5 * m_dice.roll()) * (1.6 - 1.2 * std::clamp(strong, 0.0f, 1.0f));
            }
            const float t = static_cast<float>(now - s.born) / kStroke;
            if (t < 0 || t >= 1) continue;
            const int step = static_cast<int>((now - s.born) / kShape);
            const float alpha = m.alpha * (0.45f + 0.55f * std::clamp(strong, 0.0f, 1.0f)) * std::sin(3.1415927f * t);
            if (alpha > 0.01f) out[n++] = {wrist + along * s.a, wrist + along * s.b, alpha, s.angle + 0.35f * static_cast<float>(step), (s.shape + step) % kShapes};
        }
        return n;
    }

private:
    struct Stroke { double born = -10, next = -10; float angle = 0, a = 0, b = 1; int shape = 0; };
    Stroke m_stroke[kMost];
    Dice m_dice;
};

// The light behind a hand: where it was, in his own room (the street's speed is not in it).
class Hand {
public:
    bool step(int mode, const Vec3& hand, const Vec3& eye, const Vec3& look, float strong, double now, Seen& out) {
        if (m_n > 0 && (now - m_at[0] > 0.1 || now < m_at[0])) m_n = 0;
        for (int i = std::min(m_n, kKept - 1); i > 0; i--) m_was[i] = m_was[i - 1], m_at[i] = m_at[i - 1];
        m_was[0] = hand, m_at[0] = now, m_n = std::min(m_n + 1, kKept);
        int k = 0;
        while (k + 1 < m_n && now - m_at[k] < kTrail) k++;
        const float dt = static_cast<float>(now - m_at[k]);
        if (mode <= 0 || dt < 0.03f) return false;
        Vec3 back = m_was[k] - hand;
        const float l = quest::length(back), fast = l / dt;
        if (!(l > 0.03f)) return false;
        back = back * (std::min(l, kTrailMost) / l);
        out = {hand + back * 0.15f, hand + back, much(mode).alpha * std::clamp(strong, 0.0f, 1.0f) * ramp(fast, 0.8f, 2.6f) * may_show(eye, look, hand + back * 0.15f, hand + back), 0};
        return out.alpha > 0.01f;
    }

private:
    static constexpr int kKept = 20;
    Vec3 m_was[kKept];
    double m_at[kKept] = {};
    int m_n = 0;
};

// Where a foot came down: arcs over the ground there. They stand (the WORLD's metres), he is gone. from: on the ground, to: a metre out of it.
class Ground {
public:
    static constexpr int kMost = 6;
    void down(const Vec3& foot, const Vec3& out, float strong, double now) {
        const float l = quest::length(out);
        if (!(l > 0.5f) || !std::isfinite(foot.x + foot.y + foot.z) || !(strong > 0)) return;
        m_mark[m_next] = {foot, out * (1 / l), now, std::min(1.0f, strong), 6.2831853f * m_dice.roll(), static_cast<int>(kShapes * m_dice.roll())};
        m_next = (m_next + 1) % kMost;
    }
    int step(int mode, double now, Seen out[kMost]) const {
        int n = 0;
        if (mode <= 0) return 0;
        for (const Mark& k : m_mark) {
            const float a = much(mode).alpha * k.strong * flash(static_cast<float>(now - k.at), 0.05f, kCrackle);
            if (a > 0.01f) out[n++] = {k.foot, k.foot + k.out, a, k.turn, k.shape};
        }
        return n;
    }
    void clear() { for (Mark& k : m_mark) k.at = -10; }

private:
    struct Mark { Vec3 foot, out; double at = -10; float strong = 0, turn = 0; int shape = 0; };
    Mark m_mark[kMost];
    int m_next = 0;
    Dice m_dice;
};

// The lightning he leaves behind him, for who sees him from outside: a chain of strokes along the way a part of him went; the newest one's end
// is at him, the others stand in the street and go out.
class Wake {
public:
    static constexpr int kKept = 6;
    // `at`: that part of him now, the world's metres
    int step(bool on, const Vec3& at, float alpha, double now, Seen out[kKept]) {
        if (m_now >= 0) {
            Piece& p = m_piece[m_now];
            if (!on) m_now = -1;
            else if (now < p.at || now - p.at > 0.25 || !(quest::length(at - p.from) < 12)) p.at = -10, m_now = -1;  // (he was put elsewhere)
            else p.to = at;
        }
        if (on && (m_now < 0 || now - m_piece[m_now].at >= kWakeEach)) {
            m_now = m_next, m_next = (m_next + 1) % kKept;
            m_piece[m_now] = {at, at, now, 6.2831853f * m_dice.roll(), static_cast<int>(kShapes * m_dice.roll())};
        }
        int n = 0;
        for (const Piece& p : m_piece) {
            const float a = alpha * flash(static_cast<float>(now - p.at), 0.05f, kWake);
            if (a > 0.01f && quest::length(p.to - p.from) > 0.15f) out[n++] = {p.from, p.to, a, p.turn, p.shape};
        }
        return n;
    }
    void clear() {
        for (Piece& p : m_piece) p.at = -10;
        m_now = -1;
    }

private:
    struct Piece { Vec3 from, to; double at = -10; float turn = 0; int shape = 0; };
    Piece m_piece[kKept];
    int m_next = 0, m_now = -1;
    Dice m_dice;
};

}  // namespace tvr::speed_fx
