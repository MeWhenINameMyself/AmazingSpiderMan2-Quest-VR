// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 89b; @jasariisari's "Power mix", made anew): EVERY POWER THERE IS, WHO HAS IT, AND WHAT A HAND DOES WITH ONE.
// Pure (tests/powers_mix_test.cpp). In the frame: vr/mix_play.inl.
//  - kMix: the one list of the powers. A character has the words of his row (characters.txt); the option power_<word> gives any of them to
//    him or takes it away (-1 his own, 0 Off, 1 On). chars::now() is him with his mix: nobody else asks for an option.
//  - The nine that a HAND sends out begin all alike, as the pistol and the glider's guns do: THE HAND CLOSED, THEN ITS TRIGGER. (An open
//    hand's trigger is his web, as ever; a fist's trigger did nothing before.) The hand opens as it fires.
//  - A hit is one of the game's own (enemy_hurt.h): a boss takes a punch's worth, never his end.
#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "vr/glider_arms.h"

namespace tvr::powers {

using glider_arms::Body;
using quest::Vec3;

struct MixRow {
    const char* word;    // as in characters.txt; the option is power_<word>
    const char* name;    // as the menus show it
    bool hand;           // a hand sends it out (options power_left, power_right)
};
constexpr MixRow kMix[] = {
    {"flight", "Flight", false},          {"speed", "Super speed", false},     {"heavy", "Super strength", false}, {"healing", "Healing", false},
    {"stretch", "Stretching arms", false}, {"shield", "Shield", false},         {"thunderclap", "Thunderclap", false},
    {"talons", "Claws", false},           {"camouflage", "Camouflage", false}, {"shock", "Venom shock", false},    {"dash", "Air dash", false},
    {"volley", "Web volley", false},      {"reel", "Reel them in", false},     {"tendrils", "Tendrils", false},    {"throw", "Pick up and throw", false},
    {"eat", "Bite", false},               {"cars", "Strike cars", false},      {"bombs", "Pumpkin bombs", false},
    {"repulsor", "Repulsor", true},       {"beam", "Energy beam", true},       {"rockets", "Rockets", true},       {"lightning", "Lightning", true},
    {"disc", "Throwing disc", true},      {"fire", "Fire", true},              {"freeze", "Ice", true},            {"ki", "Energy ball", true},
    {"magic", "Magic rings", true},
};
constexpr int kMixN = static_cast<int>(std::size(kMix));
constexpr int mix_index(std::string_view word) {
    for (int i = 0; i < kMixN; i++) if (word == kMix[i].word) return i;
    return -1;
}
// His own words with the player's: those of `own` that are not Off, then those that are On.
inline std::vector<std::string> mixed(const std::vector<std::string>& own, const int* choice) {
    std::vector<std::string> out;
    for (const std::string& w : own) {
        const int i = mix_index(w);
        if ((i < 0 || choice[i] != 0) && std::find(out.begin(), out.end(), w) == out.end()) out.push_back(w);
    }
    for (int i = 0; i < kMixN; i++) if (choice[i] == 1 && std::find(out.begin(), out.end(), kMix[i].word) == out.end()) out.emplace_back(kMix[i].word);
    return out;
}

// ================================================================================================ what a hand sends out
enum Attack : int { kNoAttack = -1, kRepulsor = 0, kBeam, kRockets, kLightning, kDisc, kFire, kIce, kKi, kMagic, kAttacks };
enum Way : int {
    kBolt,    // one for each pull, on and on while it is held
    kStream,  // as long as it is held, till it is hot
    kCharge,  // held it grows, let go it flies
    kThrow,   // held it is in the hand; the arm throws it, letting go lets it fly; it comes back
};
struct AttackRow {
    Attack is;
    const char* word;
    Way way;
    double rest;      // s from one to the next (a stream: from one bite to the next)
    float punches;    // each (a boss: one at most, enemy_hurt.h)
    float reach;      // m
    float speed;      // m/s; 0: it is there at once
    float round;      // m round where it bursts; 0: only whom it meets
    float turn;       // rad/s it bends toward the one it was sent at
    float help;       // rad: how far beside his line somebody may be and still be meant (option pistol_help)
    float buzz;       // of the hand
};
// A thug of the street has a little over eight punches of life: he falls by three to six of their blows (a stream's: each second or third
// bite is one), never sooner than by the pistol's four; no stream alone fells a group before it is hot (tests/mix_balance_cases.h).
constexpr AttackRow kAttack[kAttacks] = {
    {kRepulsor, "repulsor", kBolt, 0.42, 1.5f, 40, 48, 0, 0.8f, 0.07f, 0.75f},
    {kBeam, "beam", kStream, 0.20, 0.72f, 35, 0, 0, 0, 0.05f, 0.35f},
    {kRockets, "rockets", kBolt, 1.10, 1.6f, 60, 27, 2.4f, 2.6f, 0.16f, 0.95f},
    {kLightning, "lightning", kStream, 0.30, 0.85f, 14, 0, 0, 0, 0.30f, 0.40f},
    {kDisc, "disc", kThrow, 0.15, 1.6f, 34, 21, 0, 2.2f, 0.20f, 0.60f},
    {kFire, "fire", kStream, 0.25, 0.35f, 6.5f, 0, 0, 0, 0.35f, 0.25f},
    {kIce, "freeze", kStream, 0.25, 0.15f, 8.0f, 0, 0, 0, 0.28f, 0.22f},
    {kKi, "ki", kCharge, 0.35, 1.4f, 60, 30, 0.6f, 0.9f, 0.09f, 0.50f},
    {kMagic, "magic", kBolt, 0.65, 1.5f, 40, 24, 0, 1.8f, 0.14f, 0.55f},
};
constexpr bool attacks_in_order() {
    for (int i = 0; i < kAttacks; i++) if (kAttack[i].is != i || mix_index(kAttack[i].word) < 0 || !kMix[mix_index(kAttack[i].word)].hand) return false;
    return true;
}
static_assert(attacks_in_order());
constexpr double kChargeFor = 1.2, kChargeLeast = 0.10;      // s to a whole ball; s held at least, or it is only a small one
constexpr float kChargeMore = 2.6f;                          // punches more when it is whole
constexpr double kHotAfter = 3.0, kCoolsIn = 4.0;            // s of a stream; s till the hand is cool again
constexpr float kCoolEnough = 0.35f;                         // hot once: not before it is this cool again
constexpr float kFireWide = 0.42f, kIceWide = 0.34f;         // rad round his line
constexpr double kFrozenAfter = 0.9, kThaws = 1.6, kFrozenFor = 4.0;  // s of ice on one man; s he loses it in; s before he can be frozen again
constexpr double kBurnsFor = 2.4, kBurnEvery = 0.8;          // s after the last flame
constexpr float kBurnPunches = 0.25f, kFireOnOne = 0.72f;    // ... ; and the flame's bite on the one it points at best (the others: the row's)
constexpr float kArcHop = 4.0f, kArcLess = 0.6f;             // lightning: m from one to the next, and how much less he feels
constexpr int kArcMost = 3;
constexpr float kDiscArm = 1.5f;                             // m/s of the arm: less, and it flies where the hand points
constexpr int kDiscMost = 3;                                 // so many, then it comes back
constexpr double kDiscGone = 3.5;                            // s: back in the hand by then, whatever is in its way

// Which of his powers each hand sends out. `choice`: the option (-1 automatic, -2 none, or an Attack). Automatic: the first of his in the
// right hand (his better one: the left with Left-handed on), the second in the other; one alone: in both.
inline void hands_have(const std::vector<std::string>& powers, const int choice[2], bool left_handed, Attack out[2]) {
    Attack has[2] = {kNoAttack, kNoAttack};
    int n = 0;
    for (const AttackRow& a : kAttack) if (n < 2 && std::find(powers.begin(), powers.end(), a.word) != powers.end()) has[n++] = a.is;
    const int best = left_handed ? 0 : 1;
    out[best] = has[0], out[1 - best] = n > 1 ? has[1] : has[0];
    for (int h = 0; h < 2; h++) if (choice[h] != -1) out[h] = choice[h] >= 0 && choice[h] < kAttacks ? static_cast<Attack>(choice[h]) : kNoAttack;
}

// One hand's attack from its trigger. `can`: that hand is closed and its trigger is this move's (claims.h); `pull`: the trigger is past half.
struct HandSends {
    bool shoots = false;     // one goes out now (kBolt; kCharge: let go; kThrow: let go)
    float charge = 0;        // ... how whole it is, 0..1
    bool streams = false, bites = false;  // it goes on; ... and hurts whom it is on now
    bool begins = false;     // the pull that began it
    bool too_hot = false;    // a pull that did nothing: too hot yet (told once a pull)
    bool cool = false;       // it can again (told once)
    bool in_hand = false;    // the disc is in his hand, the ball grows there
};
class HandAttack {
public:
    float heat = 0;
    bool hot = false;
    double since = -1;       // of this pull; -1 none
    void drop() { since = -1, m_down = true; }  // (let go unseen: the next pull is the next)
    HandSends step(Attack a, bool can, bool pull, bool away, bool endless, double now, float dt) {
        HandSends o;
        const bool fresh = pull && !m_down;
        m_down = pull;
        if (a != m_is) m_is = a, since = -1, heat = 0, hot = false, m_next = now;
        if (endless) heat = 0, hot = false;
        if (a == kNoAttack) return since = -1, o;
        const AttackRow& r = kAttack[a];
        if (!can) {  // (the hand opened, a menu, the phone: nothing flies by that)
            since = -1;
        } else if (fresh && since < 0) {
            if (hot || (r.way == kThrow && away)) o.too_hot = hot;
            else since = now, o.begins = true;
        }
        const bool on = since >= 0;
        switch (r.way) {
        case kBolt:
            if (on && !pull) since = -1;
            else if (on && now >= m_next) o.shoots = true, m_next = now + r.rest;
            break;
        case kStream:
            if (on && !pull) since = -1;
            else if (on) {
                o.streams = true;
                if (now >= m_next) o.bites = true, m_next = now + r.rest;
                if (!endless) heat = std::min(1.0f, heat + dt / static_cast<float>(kHotAfter));
                if (heat >= 1) hot = true, since = -1, o.streams = false;
            }
            break;
        case kCharge:
        case kThrow:
            o.in_hand = on && pull;
            o.charge = on ? std::clamp(static_cast<float>((now - since - kChargeLeast) / kChargeFor), 0.0f, 1.0f) : 0.0f;
            if (on && !pull) {
                since = -1;
                if (now >= m_next) o.shoots = true, m_next = now + r.rest;
            }
            break;
        }
        if (!o.streams && heat > 0) heat = std::max(0.0f, heat - dt / static_cast<float>(kCoolsIn));
        if (hot && heat <= kCoolEnough) hot = false, o.cool = true;
        return o;
    }

private:
    Attack m_is = kNoAttack;
    bool m_down = true;      // (a trigger that was down before is no pull)
    double m_next = 0;
};

// ================================================================================================ what flies (the world in metres)
struct Flier {
    Attack is = kNoAttack;
    int hand = 0, target = 0;
    float charge = 0, went = 0;
    Vec3 at, v;
    double born = 0;
    int met[kDiscMost] = {}, met_n = 0;
    bool back = false;       // the disc on its way home
    bool on() const { return is != kNoAttack; }
};
inline Vec3 unit(const Vec3& v, const Vec3& other) { const float l = quest::length(v); return l > 1e-5f ? v * (1 / l) : other; }
// `way` turned toward `to` by `most` radians at most (both unit).
inline Vec3 bent(const Vec3& way, const Vec3& to, float most) {
    const float c = std::clamp(glide::dot3(way, to), -1.0f, 1.0f), a = std::acos(c);
    if (a <= most || a < 1e-4f) return to;
    Vec3 side = to - way * c;
    const float l = quest::length(side);
    if (l < 1e-4f) side = std::fabs(way.x) < 0.9f ? glide::cross3(way, Vec3{1, 0, 0}) : glide::cross3(way, Vec3{0, 1, 0});  // (right behind it)
    side = unit(side, Vec3{0, 0, 1});
    return unit(way * std::cos(most) + side * std::sin(most), way);
}
inline Flier launched(Attack a, int hand, float charge, const Vec3& from, const Vec3& way, const Vec3& arm, int target, double now) {
    Flier f;
    f.is = a, f.hand = hand, f.charge = charge, f.at = from, f.born = now, f.target = target;
    Vec3 w = unit(way, Vec3{1, 0, 0});
    float s = kAttack[a].speed;
    if (a == kDisc && quest::length(arm) >= kDiscArm) w = unit(arm, w), s = std::clamp(quest::length(arm) * 3.2f, 14.0f, 30.0f);
    f.v = w * s;
    return f;
}
// Where it wants to go now, then one step. `goal`: the chest of whom it was sent at (or the hand it goes home to), if it is known.
inline Vec3 next(Flier& f, bool has_goal, const Vec3& goal, float dt) {
    const float s = quest::length(f.v);
    if (has_goal && s > 0.1f) {
        const Vec3 to = goal - f.at, w = f.v * (1 / s);
        const float rate = f.back ? 40.0f : f.met_n > 0 ? 25.0f : kAttack[f.is].turn;
        if (quest::length(to) > 0.05f) f.v = bent(w, unit(to, w), rate * dt) * (f.back ? std::max(s, 16.0f) : s);
    }
    return f.at + f.v * dt;
}
// The nearest of them that its way from `a` to `b` touches, -1 nobody. `thick`: m of its own. Whom it struck already it passes.
inline int touches(const Flier& f, const Vec3& a, const Vec3& b, const Vec3& up, const Body* who, int n, float thick, float* along) {
    int best = -1;
    float least = 1e9f;
    const Vec3 d = b - a;
    const int parts = std::max(1, static_cast<int>(quest::length(d) / 0.15f));
    for (int i = 0; i < n; i++) {
        if (who[i].civilian) continue;
        bool had = false;
        for (int k = 0; k < f.met_n && k < kDiscMost; k++) had = had || f.met[k] == who[i].id;
        if (had) continue;
        for (int k = 0; k <= parts; k++) {
            const float t = static_cast<float>(k) / static_cast<float>(parts);
            if (t >= least) break;
            if (glider_arms::off_body(who[i], up, a + d * t) <= 0.30f + thick) {
                least = t, best = i;
                break;
            }
        }
    }
    if (along != nullptr) *along = least;
    return best;
}
inline float burst_round(const Flier& f) { return kAttack[f.is].round > 0 ? kAttack[f.is].round + (f.is == kKi ? 1.7f * f.charge : 0.0f) : 0.0f; }
inline float burst_punches(const Flier& f, float m) {  // m from its middle to his body
    const float whole = kAttack[f.is].punches + (f.is == kKi ? kChargeMore * f.charge : 0.0f), r = burst_round(f);
    if (r <= 0) return whole;
    return m >= r ? 0.0f : whole * (m <= 0.35f * r ? 1.0f : 1.0f - 0.7f * (m - 0.35f * r) / (0.65f * r));
}

// ================================================================================================ ice and fire on somebody
struct Weather {
    static constexpr int kMost = 24;
    struct One { int id = 0; float cold = 0; double cold_at = -10, frozen_at = -10, lit_at = -10, burnt_at = -10; } one[kMost];
    One& of(int id, double now) {
        int oldest = 0;
        for (int i = 0; i < kMost; i++) {
            if (one[i].id == id) return one[i];
            const double t = std::max(one[i].cold_at, one[i].lit_at), o = std::max(one[oldest].cold_at, one[oldest].lit_at);
            if (one[i].id == 0 ? one[oldest].id != 0 : one[oldest].id != 0 && t < o) oldest = i;
        }
        one[oldest] = One{}, one[oldest].id = id, one[oldest].cold_at = now;
        return one[oldest];
    }
    bool freeze(int id, double by, double now) {  // `by`: s of ice this bite; true: now he stands frozen
        One& o = of(id, now);
        o.cold = std::max(0.0f, o.cold - static_cast<float>((now - o.cold_at) * kFrozenAfter / kThaws * (now - o.cold_at > 0.5 ? 1 : 0))) + static_cast<float>(by);
        o.cold_at = now, o.lit_at = -10;
        if (o.cold < static_cast<float>(kFrozenAfter) || now - o.frozen_at < kFrozenFor) return false;
        return o.cold = 0, o.frozen_at = now, true;
    }
    void light(int id, double now) {
        One& o = of(id, now);
        if (now - o.lit_at > kBurnsFor) o.burnt_at = now;
        o.lit_at = now, o.cold = 0;
    }
    bool burns(One& o, double now) const {  // he feels it now
        if (o.id == 0 || now - o.lit_at > kBurnsFor || now - o.burnt_at < kBurnEvery) return false;
        return o.burnt_at = now, true;
    }
    void forget() { for (One& o : one) o = One{}; }
};

// ================================================================================================ both hands clapped: the thunderclap
constexpr float kClapRound = 7.0f, kClapWide = 1.05f, kClapPunches = 2.0f;  // m ahead; rad to each side
constexpr double kClapRest = 6.0;
inline float clap_punches(float m) { return m >= kClapRound ? 0.0f : kClapPunches * (1.0f - 0.6f * m / kClapRound); }

constexpr double kClapRing = 0.55;                                           // s the air is seen going out

// ================================================================================================ the arm that stretches
constexpr float kStretchNear = 1.3f, kStretchFar = 5.0f, kStretchWide = 0.75f, kStretchPunches = 1.0f;  // m from his fist: nearer the fist itself lands; m; m beside its line; as his own
constexpr double kStretchOut = 0.10, kStretchStays = 0.03, kStretchBack = 0.15, kStretchRest = 0.40;    // s

// ================================================================================================ the shield on his forearm
constexpr float kShieldHolds = 6.0f, kShieldBack = 1.8f;  // blows it holds one after the other; s for each to come back
// One forearm held across before him, its fist closed (the frame looks at the grip). A guard's fists point ahead or up: they are none.
struct ShieldArm {
    static constexpr float kAcross = 0.60f, kGoesOn = 0.40f;       // of the forearm's way toward his other side: to begin; to go on
    static constexpr float kNear = 0.12f, kFar = 0.60f;            // m before his neck
    static constexpr float kHigh = 0.18f, kLow = -0.42f, kSide = 0.32f;  // m over, under it; to each side
    static constexpr float kStill = 1.6f;                          // m/s
    static constexpr double kFor = 0.12, kGoes = 0.15;             // s till it is up; s broken before it is down
    double since = -1, broke = -1;
    bool up = false;
    // `side`, `high`, `ahead`: the hand from his neck; `across`: its way's part to his right (-1..1); `speed` m/s
    bool step(int h, bool can, float side, float high, float ahead, float across, float speed, double now) {
        const float in = h == 0 ? across : -across;
        const bool pose = can && in >= (up ? kGoesOn : kAcross) && ahead >= kNear && ahead <= kFar && high <= kHigh && high >= kLow && std::fabs(side) <= kSide && speed <= (up ? 3.0f : 1.0f) * kStill;
        if (pose) {
            broke = -1;
            if (since < 0) since = now;
            up = up || now - since >= kFor;
        } else if (!can) {
            up = false, since = broke = -1;
        } else {
            since = up ? since : -1;
            if (broke < 0) broke = now;
            if (now - broke >= kGoes) up = false, since = -1;
        }
        return up;
    }
};

// ================================================================================================ he heals
constexpr double kHealsAfter = 3.0;      // s without a blow
constexpr float kHealsIn = 14.0f;        // s from nothing to all of it
struct Healing {
    float was = -1;
    double hurt_at = -100;
    float step(float health, double now, float dt) {  // the share of his most to give him now (people_hold::heal: never over it, never the dead)
        if (!std::isfinite(health) || health <= 0) return was = -1, 0.0f;
        if (was >= 0 && health < was - 0.01f) hurt_at = now;
        was = health;
        return now - hurt_at < kHealsAfter ? 0.0f : std::clamp(dt, 0.0f, 0.1f) / kHealsIn;
    }
};

}  // namespace tvr::powers
