// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 78; the owner: a cop "will have a pistol on his thigh ... you'll have a pistol to shoot"): the officers'
// pistol as it behaves. Reach to the thigh, close the grip: it is in that hand; the grip held holds it. The trigger fires one shot a
// pull, straight along the barrel, from where the hand really points (the kick he sees and feels moves the picture of it, never the
// next shot). Fifteen shots; then the slide stays back and it clicks: a flick of the wrist, or a second and a half, and it is loaded
// again (there is always another magazine). Let go at the thigh: holstered; anywhere else: it swings home by itself.
// Pure (tests/pistol_test.cpp); in the frame: vr/pistol_play.inl; its shape: vr/pistol_model.h.
#include <algorithm>
#include <cmath>

#include "xr/rig.h"

namespace tvr::pistol {

using quest::Pose;
using quest::Vec3;

inline constexpr int kShots = 15;
inline constexpr float kPull = 0.60f, kReset = 0.40f;      // the trigger: fires past the one, may fire again under the other
inline constexpr double kBetween = 0.11;                   // s between shots at least
inline constexpr float kGripOff = 0.35f;                   // the grip under this lets go
inline constexpr double kLoadWait = 1.5, kLoadFor = 0.42;  // s empty till it loads by itself; s it takes
inline constexpr float kFlick = 7.5f;                      // rad/s of the wrist: loads at once
inline constexpr double kHomeFor = 0.34;                   // s of the way home
inline constexpr float kHomeNear = 0.24f;                  // m from its holster: let go here, it is holstered at once
inline constexpr float kSteady = 0.13f;                    // m from the other hand to it: two hands on it, half the kick
inline constexpr float kConeMost = 2.2f;                   // degrees: the aim's help (option pistol_help), never more
inline constexpr float kReach = 120.0f;                    // m

enum Where { kNone, kHolstered, kHeld, kGoingHome };

struct HandIn {
    bool valid = false;
    bool draws = false;       // its grip just closed at the holster and is the pistol's (claims.h kGripHolster)
    bool busy = false;        // taken from it (a cutscene, a menu, the hand not the port's any more)
    Pose grip, aim;
    float squeeze = 0, trigger = 0;
};
struct In {
    double now = 0;
    float dt = 0;
    bool carries = false;     // whose model is drawn has one (assets/roster/characters.txt: weapon = pistol)
    bool may = false;         // he plays, nothing up: it may be drawn and fired
    HandIn hand[2];
    Pose holster;             // where it is on the thigh, in the room (its palm place, the barrel down)
    bool holster_known = false;
};
struct Out {
    bool drawn = false, holstered = false, let_go = false, home = false, fired = false, click = false, empty = false, loading = false, loaded = false;
    int hand = -1;            // whose
};

// The pistol in a hand: its place the palm's, its way the way he points (the controllers' own grip is turned from it, by the model)
inline Pose in_hand(const Pose& grip, const Pose& aim) {
    Pose p;
    p.orientation = aim.orientation, p.position = grip.position;
    return p;
}

struct Shot {                 // the last one, for its picture
    double at = -10;
    Vec3 from, way{0, 0, -1};
    float kick = 1;
};

class Pistol {
public:
    Where where = kNone;
    int hand = -1;            // held: which; going home: which let go of it
    int shots = kShots;       // left in it
    long fired_n = 0;
    Shot shot;

    Out step(const In& in) {
        Out o;
        if (!in.carries) {
            if (where != kNone) *this = Pistol{};
            return o;
        }
        if (where == kNone) where = kHolstered, hand = -1, shots = kShots;
        load(in, o);
        if (where == kGoingHome && in.now - m_since >= kHomeFor) where = kHolstered, o.home = true, o.hand = hand, hand = -1;
        if (where == kHolstered || where == kGoingHome) {
            for (int h = 0; h < 2; h++) {
                if (!in.may || !in.hand[h].valid || !in.hand[h].draws) continue;
                where = kHeld, hand = h, o.drawn = true, o.hand = h, m_since = in.now;
                m_pulled = true;  // (a trigger down as it is drawn fires nothing: let go first)
                m_was = in_hand(in.hand[h].grip, in.hand[h].aim), m_was_known = true;
                m_lost = 0;
                break;
            }
            return o;
        }
        if (where != kHeld) return o;
        const HandIn& me = in.hand[hand];
        o.hand = hand;
        m_lost = me.valid ? 0.0f : m_lost + in.dt;  // (a hand out of sight a moment keeps it)
        const bool open = me.squeeze < kGripOff;
        if (me.busy || !in.may || m_lost > 1.0f || (me.valid && open)) {
            const Pose at = me.valid ? in_hand(me.grip, me.aim) : m_was;
            const bool near_it = in.holster_known && quest::length(at.position - in.holster.position) <= kHomeNear;
            m_from = at, m_since = in.now;
            where = near_it ? kHolstered : kGoingHome;
            (near_it ? o.holstered : o.let_go) = true;
            if (near_it) hand = -1;
            return o;
        }
        if (!me.valid) return o;
        const Pose at = in_hand(me.grip, me.aim);
        // the wrist's flick: how fast it turns
        if (m_was_known && in.dt > 1e-4f) {
            const float turn = 2.0f * std::acos(std::clamp(std::fabs(dot4(m_was, at)), 0.0f, 1.0f)) / in.dt;
            m_turn += (std::min(turn, 60.0f) - m_turn) * std::min(1.0f, in.dt / 0.03f);
        }
        m_was = at, m_was_known = true;
        if (shots == 0 && m_load_at < 0 && (m_turn > kFlick ? in.now - m_empty_at > 0.15 : in.now - m_empty_at > kLoadWait)) {
            m_load_at = in.now, o.loading = true;
        }
        if (me.trigger < kReset) m_pulled = false;
        if (me.trigger >= kPull && !m_pulled) {
            m_pulled = true;
            if (shots <= 0 || m_load_at >= 0) {
                o.click = true;
            } else if (in.now - shot.at >= kBetween) {
                shots--, fired_n++;
                const HandIn& other = in.hand[1 - hand];
                const bool two = other.valid && other.squeeze > 0.4f && quest::length(other.grip.position - at.position) < kSteady;
                shot.at = in.now, shot.kick = two ? 0.5f : 1.0f;
                shot.way = quest::rotate(at.orientation, Vec3{0, 0, -1});
                shot.from = at.position + quest::rotate(at.orientation, Vec3{0, 0.054f, -0.136f});  // (pistol_model.h: the muzzle)
                o.fired = true;
                if (shots == 0) m_empty_at = in.now, o.empty = true;
            }
        }
        return o;
    }

    bool loading() const { return m_load_at >= 0; }
    bool held_by(int h) const { return where == kHeld && hand == h; }

    // ---- its picture
    // how far the slide is back, 0..1: back in 20 ms, home by 90; empty: it stays back; loading: home at the end
    float slide(double now) const {
        const double t = now - shot.at;
        if (shots == 0 && t > 0.020) return m_load_at < 0 ? 1.0f : std::clamp(static_cast<float>((kLoadFor - (now - m_load_at)) / 0.05), 0.0f, 1.0f);
        if (t < 0 || t > 0.090) return 0;
        return t < 0.020 ? static_cast<float>(t / 0.020) : 1.0f - static_cast<float>((t - 0.020) / 0.070);
    }
    // the muzzle up (radians) and the whole back (m): sharp, then eased home within a fifth of a second
    void kick(double now, float& up, float& back) const {
        const auto t = static_cast<float>(now - shot.at);
        up = back = 0;
        if (t < 0 || t > 0.24f) return;
        const float rise = std::min(1.0f, t / 0.022f), fall = t < 0.022f ? 1.0f : std::exp(-(t - 0.022f) / 0.050f) * std::clamp((0.24f - t) / 0.05f, 0.0f, 1.0f);
        up = 0.125f * rise * fall * shot.kick, back = 0.011f * rise * fall * shot.kick;
    }
    float flash(double now) const {  // 0..1
        const double t = now - shot.at;
        return t < 0 || t > 0.045 ? 0.0f : 1.0f - static_cast<float>(t / 0.045);
    }
    // where it is drawn in the room. `held`: in_hand of the hand that has it, now
    Pose drawn(const In& in) const {
        if (where == kHeld && in.hand[hand].valid) {
            Pose p = in_hand(in.hand[hand].grip, in.hand[hand].aim);
            float up = 0, back = 0;
            kick(in.now, up, back);
            const float s = std::sin(up / 2);
            p.orientation = p.orientation * quest::Quat{s, 0, 0, std::cos(up / 2)};
            p.position = p.position + quest::rotate(p.orientation, Vec3{0, 0, back});
            return p;
        }
        if (where == kHeld) return m_was;
        if (where == kGoingHome) {  // a quick swing home, a little out and round, easing in
            const float k = std::clamp(static_cast<float>((in.now - m_since) / kHomeFor), 0.0f, 1.0f), e = k * k * (3 - 2 * k);
            Pose p;
            p.position = m_from.position + (in.holster.position - m_from.position) * e;
            p.position.y += 0.05f * std::sin(3.14159f * k);
            p.orientation = blend(m_from.orientation, in.holster.orientation, e);
            return p;
        }
        return in.holster;
    }

private:
    double m_since = -10, m_empty_at = -10, m_load_at = -1;
    bool m_pulled = true, m_was_known = false;
    float m_turn = 0, m_lost = 0;
    Pose m_was, m_from;

    void load(const In& in, Out& o) {
        if (shots == 0 && m_load_at < 0 && where != kHeld) m_load_at = in.now;  // (in its holster, or on its way: loaded by itself)
        if (m_load_at >= 0 && in.now - m_load_at >= kLoadFor) shots = kShots, m_load_at = -1, o.loaded = true;
    }
    static float dot4(const Pose& a, const Pose& b) {
        return a.orientation.x * b.orientation.x + a.orientation.y * b.orientation.y + a.orientation.z * b.orientation.z + a.orientation.w * b.orientation.w;
    }
    static quest::Quat blend(const quest::Quat& a, quest::Quat b, float k) {
        if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w};
        quest::Quat q{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w + (b.w - a.w) * k};
        const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        return l > 1e-6f ? quest::Quat{q.x / l, q.y / l, q.z / l, q.w / l} : a;
    }
};

// ---- what a shot meets
struct Target {               // somebody: an upright shape from his feet to the top of his head, in the room
    int id = 0;
    Vec3 foot, head;
    float radius = 0.27f;
    bool civilian = false;
};
struct Hit {
    int target = -1;          // its place in the list, -1: nobody
    float at = 0;             // m along the shot
    Vec3 point;
    float up = 0;             // 0 feet .. 1 the top of his head
    bool helped = false;      // the line passed beside him, within the help
};
// How near the line from `o` along `d` (unit) comes to the target's middle line: m, where along the shot and up the body.
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float near_line(const Vec3& o, const Vec3& d, const Target& t, float& along, float& up) {
    const Vec3 b = t.head - t.foot, w = o - t.foot;
    const float bb = std::max(1e-6f, dot(b, b)), db = dot(d, b), dw = dot(d, w), bw = dot(b, w);
    const float den = bb - db * db;
    up = den > 1e-6f ? std::clamp((bw - db * dw) / den, 0.0f, 1.0f) : 0.0f;
    along = std::max(0.0f, up * db - dw);
    up = std::clamp((bw + along * db) / bb, 0.0f, 1.0f);
    along = std::max(0.0f, up * db - dw);
    return quest::length(o + d * along - (t.foot + b * up));
}
// `help` degrees (0: none); `wall`: m to the first thing of the world's on the line (kReach: nothing).
inline Hit hit(const Vec3& o, const Vec3& d, const Target* who, int n, float help, float wall) {
    Hit best;
    float best_at = 1e9f, best_off = 1e9f;
    const float cone = std::tan(std::clamp(help, 0.0f, kConeMost) * 0.0174533f);
    for (int i = 0; i < n; i++) {
        float along = 0, up = 0;
        const float off = near_line(o, d, who[i], along, up), r = who[i].radius;
        if (along <= 0.05f || along - r > std::min(wall + 0.25f, kReach)) continue;
        const bool straight = off <= r;
        // (no help toward somebody who is no enemy)
        if (!straight && (who[i].civilian || off - r > along * cone)) continue;
        // a straight one before a helped one; then the nearer, or the less beside
        const bool better = best.target < 0 || (straight && best.helped) || (straight == !best.helped && (straight ? along < best_at : off - r < best_off));
        if (!better || (!straight && best.target >= 0 && !best.helped)) continue;
        best.target = i, best.helped = !straight, best.up = up, best_off = off - r, best_at = along;
        best.at = std::max(0.0f, along - (straight ? std::sqrt(std::max(0.0f, r * r - off * off)) : 0.0f));
        best.point = straight ? o + d * best.at : who[i].foot + (who[i].head - who[i].foot) * up;
    }
    return best;
}
// Punches' worth of a shot: the head more, the legs less. A thug takes two or three; the story's fights stay fights.
inline float worth(float up) { return up > 0.86f ? 5.0f : up > 0.45f ? 2.6f : 1.6f; }

}  // namespace tvr::pistol
