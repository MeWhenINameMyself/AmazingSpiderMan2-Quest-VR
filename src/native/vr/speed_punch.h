// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (items 101, 103): THE FLASH'S BLOWS CARRY LIGHTNING. As his blow lands: arcs and short bolts out of the place struck, one
// from his wrist into it, a small crackle in that hand after the thump of the blow. Each blow once, whether his fist was seen touching or only the
// game says it landed; stronger while his super speed is on; gone within a quarter of a second. To be seen, heard and felt only: no blow is
// another for it, no web is in it. Pure: metres; tests/speed_punch_test.cpp. Drawn by speed_punch_play.inl.
#include <algorithm>
#include <cmath>

#include "vr/speed_fx.h"

namespace tvr::speed_punch {
using quest::Vec3;
using speed_fx::Seen;

inline constexpr float kLives = 0.24f;               // s
inline constexpr double kAgain = 0.12, kSame = 0.25; // s: the same hand's next blow at the soonest; the game's word for a blow already seen touching
inline constexpr float kReach = 0.38f;               // m a bolt goes over him who is struck
inline constexpr int kBolts = 3;
inline constexpr double kTicks[2] = {0.07, 0.13};    // s after the blow: the crackle in his hand

struct Blow {
    Vec3 at, out;            // the world's metres: the place struck, the unit way out of it (toward him)
    double born = -10;
    float strong = 0, turn = 0;
    int hand = -1, shape = 0, ticks = 0;
};
constexpr int bolts(int mode, bool fast) { return mode <= 0 ? 0 : (mode == 1 ? 1 : 2) + (fast ? 1 : 0); }

class Blows {
public:
    static constexpr int kMost = 4;
    // His blow landed. `touched`: his fist was seen at the place (first person); else it is the game's word. False: none, or known already.
    bool landed(int hand, const Vec3& at, const Vec3& out, bool touched, bool fast, double now) {
        const float l = quest::length(out);
        if (hand < 0 || hand > 1 || !std::isfinite(at.x + at.y + at.z) || !(l > 1e-3f) || !std::isfinite(l)) return false;
        if (touched ? now - m_last[hand] < kAgain : now - std::max(m_last[0], m_last[1]) < kSame) return false;
        m_last[hand] = now;
        m_blow[m_next] = {at, out * (1 / l), now, fast ? 1.0f : 0.6f, 6.2831853f * m_dice.roll(), hand, static_cast<int>(speed_fx::kShapes * m_dice.roll()), 0};
        m_next = (m_next + 1) % kMost;
        return true;
    }
    const Blow& blow(int i) const { return m_blow[i]; }
    static float light(int mode, const Blow& b, double now) { return speed_fx::much(mode).alpha * 1.15f * b.strong * speed_fx::flash(static_cast<float>(now - b.born), 0.02f, kLives); }
    // The k-th bolt of a blow: from the place struck out over him, each another way, never back into him.
    static Seen bolt(const Blow& b, int k, float alpha) {
        const Vec3 side = std::fabs(b.out.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        Vec3 x = speed_fx::cross(side, b.out);
        x = x * (1 / std::max(1e-3f, quest::length(x)));
        const Vec3 y = speed_fx::cross(b.out, x);
        const float a = b.turn + 2.0943951f * static_cast<float>(k) + 0.6f * std::sin(5.0f * b.turn + static_cast<float>(k));
        const Vec3 way = (x * std::cos(a) + y * std::sin(a)) * 0.92f + b.out * 0.39f;
        return {b.at, b.at + way * (kReach * (0.7f + 0.3f * std::sin(3.0f * b.turn + 2.0f * static_cast<float>(k)))), alpha, b.turn + static_cast<float>(k), (b.shape + k) % speed_fx::kShapes};
    }
    // The crackle in a hand that is due: how strong; 0: none.
    float tick(int hand, double now) {
        float out = 0;
        for (Blow& b : m_blow) {
            if (b.hand != hand || b.ticks >= 2 || now - b.born < kTicks[b.ticks]) continue;
            if (now - b.born < kLives) out = std::max(out, (b.ticks == 0 ? 0.42f : 0.28f) * b.strong);
            b.ticks++;
        }
        return out;
    }
    void clear() {
        for (Blow& b : m_blow) b = Blow{};
        m_last[0] = m_last[1] = -10;
    }

private:
    Blow m_blow[kMost];
    double m_last[2] = {-10, -10};
    int m_next = 0;
    speed_fx::Dice m_dice;
};

}  // namespace tvr::speed_punch
