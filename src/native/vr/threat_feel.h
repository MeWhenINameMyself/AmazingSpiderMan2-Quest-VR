// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.5): the Spider-Sense warning and the blows he takes, felt in the hand on the side they come from
// (option haptic_direction, on by default; first person). Plain math, no game and no headset in it
// (tests/threat_feel_test.cpp runs it on a PC): game_events.cpp tells where the threat is from him (the world's axes,
// game units: 100 = 1 m), tasm2vr.cpp plays what comes out.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tvr {

inline constexpr float kThreatFar = 5000.0f;     // game units (50 m): farther is no threat's direction
inline constexpr float kThreatNear = 1.0f;       // closer than this: no direction (on top of him)
inline constexpr float kThreatLevel = 0.20f;     // less of the way than this is level (straight above or below): none
inline constexpr float kBehindAhead = -0.5f;     // the level way's share ahead of the head below this: behind (over 120 deg)
inline constexpr float kBehindShare = 0.8f;      // behind: each hand's share of today's strength
inline constexpr float kFarHandLeast = 0.15f;    // the far hand's share at a full side
inline constexpr double kWarnedFor = 2.0;        // a blow this soon (s) after an enemy's warning may be that enemy's
// Behind him: two quick pulses in both hands, with a gap a hand can feel between them (the first is over at 0.07 s, its
// last frame's buzz at 0.10 at the latest; the second begins at 0.14)
inline constexpr float kBehindHold = 0.05f, kBehindFade = 0.02f;
inline constexpr double kBehindSecond = 0.14;
inline constexpr float kBehindHold2 = 0.06f, kBehindFade2 = 0.10f;

// The room's map to the world (tasm2vr.cpp world_map): the room's forward, right and up in the world's axes, each of
// length 1 and square to the others (a mirrored world's too).
struct ThreatAxes {
    float f[3], r[3], u[3];
};

struct ThreatFeel {
    bool valid = false;        // a direction to feel; else both hands as without the option
    bool behind = false;       // two pulses, both hands
    float amp[2] = {0, 0};     // left, right
    float side = 0, ahead = 1; // the level way against the head: right (+), ahead (+)
};

inline bool threat_finite(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

// From him to the threat: false when either place is no place, or they are on top of each other or too far apart.
inline bool threat_between(const float him[3], const float threat[3], float w[3]) {
    if (!threat_finite(him) || !threat_finite(threat)) return false;
    for (int i = 0; i < 3; i++) w[i] = threat[i] - him[i];
    const float l = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    return std::isfinite(l) && l >= kThreatNear && l <= kThreatFar;
}

// The blow's own way (the game's hurt info: from the attacker to him, of any length) turned round, as if its attacker
// stood 1 m off. False when it has none.
inline bool threat_from_way(const float way[3], float w[3]) {
    if (!threat_finite(way)) return false;
    const float l = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (!std::isfinite(l) || l < 1e-3f) return false;
    for (int i = 0; i < 3; i++) w[i] = -way[i] / l * 100.0f;
    return true;
}

// One of the game's guarded numbers (0x1b888c reads one: three words, +4, +8 and +0xc): its value, or false when the
// words do not agree (the game takes 0 then).
inline bool guarded_int(std::uint32_t w4, std::uint32_t w8, std::uint32_t wc, std::int32_t& value) {
    const std::uint32_t turned = w8 >> 24 | (w8 >> 8 & 0xff00u) | (w8 << 8 & 0xff0000u) | w8 << 24;
    const std::uint32_t v = w4 ^ w8;
    if (v != (turned ^ wc)) return false;
    value = static_cast<std::int32_t>(v);
    return true;
}

// Whose direction a blow he took is felt from: its attacker (the blow names him), else the blow's own way (what the game
// turns him by then), else the enemy that warned a moment ago, else nobody's.
enum BlowFrom { kBlowNobody = 0, kBlowAttacker = 1, kBlowWay = 2, kBlowWarned = 3 };
inline BlowFrom blow_from(bool attacker, bool way, bool warned) {
    return attacker ? kBlowAttacker : way ? kBlowWay : warned ? kBlowWarned : kBlowNobody;
}
inline bool warned_lately(double now, double warned_at) {
    const double t = now - warned_at;
    return t >= 0 && t <= kWarnedFor;
}

// Two directions less than 45 degrees apart (the log: does the blow's own way agree with where its attacker stands).
inline bool threat_agree(const float a[3], const float b[3]) {
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const float l = std::sqrt((a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) * (b[0] * b[0] + b[1] * b[1] + b[2] * b[2]));
    return l > 0 && d > 0.7071f * l;
}

// A world vector in the room (x right, y up, z back): the map the other way round. False when it is no direction.
inline bool threat_room(const ThreatAxes& m, const float w[3], float out[3]) {
    if (!threat_finite(w)) return false;
    const float l = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    if (!std::isfinite(l) || l < kThreatNear || l > kThreatFar) return false;
    out[0] = w[0] * m.r[0] + w[1] * m.r[1] + w[2] * m.r[2];
    out[1] = w[0] * m.u[0] + w[1] * m.u[1] + w[2] * m.u[2];
    out[2] = -(w[0] * m.f[0] + w[1] * m.f[1] + w[2] * m.f[2]);
    return threat_finite(out);
}

// What each hand feels of a threat at `w` (the world, from him), the head facing (fx, fz) in the room (its forward's level
// part; any length), `base` the strength without the option. Ahead: both hands, as without it. To a side: that hand
// whole, the other the less the further round it is. Behind: both, in two pulses.
inline ThreatFeel threat_feel(const ThreatAxes& m, const float w[3], float fx, float fz, float base) {
    ThreatFeel out;
    float d[3];
    const float fl = std::sqrt(fx * fx + fz * fz);
    if (!std::isfinite(fl) || fl < 0.02f || !std::isfinite(base) || !threat_room(m, w, d)) return out;
    const float whole = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float level = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    if (!(level > 0) || level < kThreatLevel * whole) return out;
    fx /= fl, fz /= fl;
    const float dx = d[0] / level, dz = d[2] / level;
    out.side = std::clamp(dx * -fz + dz * fx, -1.0f, 1.0f);  // (right of a forward (fx, 0, fz) is (-fz, 0, fx))
    out.ahead = std::clamp(dx * fx + dz * fz, -1.0f, 1.0f);
    out.valid = true;
    if (out.ahead < kBehindAhead) {
        out.behind = true;
        out.amp[0] = out.amp[1] = kBehindShare * base;
        return out;
    }
    const int near_hand = out.side > 0 ? 1 : 0;
    out.amp[near_hand] = base;
    out.amp[1 - near_hand] = base * std::clamp(1.0f - 1.5f * std::fabs(out.side), kFarHandLeast, 1.0f);
    return out;
}

// The second pulse of a threat behind him, kept until its moment (both hands, one at most: a newer threat takes its place).
class SecondPulse {
public:
    void set(bool behind, double now, float amp) {
        m_at = behind ? now + kBehindSecond : -1;
        m_amp = amp;
    }
    // Its strength, once, when it is due (0: nothing now). `on`: the option and first person still are.
    float take(double now, bool on) {
        if (m_at < 0) return 0;
        if (!on) {
            m_at = -1;
            return 0;
        }
        if (now < m_at) return 0;
        const bool late = now - m_at > 0.15;  // (the game stood still meanwhile: no pulse out of nowhere)
        m_at = -1;
        return late ? 0 : m_amp;
    }

private:
    double m_at = -1;
    float m_amp = 0;
};

}  // namespace tvr
