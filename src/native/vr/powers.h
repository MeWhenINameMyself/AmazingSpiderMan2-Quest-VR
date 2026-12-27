// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 79; COVERAGE G2 to G8, C4): THE POWERS AND THE NEW MOVES, as numbers and rules. Pure (tests/powers_test.cpp);
// in the frame: vr/powers_play.inl; how each begins: claims.h (SplatStart, TieStart, ZipStrike, SuperJump, ShockCharge, Cloak); every
// blow is one of the game's own by enemy_hurt.h. Who has what: the words of assets/roster/characters.txt, never a name here.
//  - everybody in a suit: THE WEB TIE (one hand's web held on an enemy, then the other's on the same one: he is tied up and out of it),
//    THE WEB SPLAT (both wrists together, both triggers at once: everybody round the one he points at is webbed over and staggers),
//    THE ZIP STRIKE (a punch as he arrives off a zip), THE SUPER JUMP (knees bent, hands low, both thrown up).
//  - each comes again after a while (Cool): a tick in both hands says it is back. A boss takes a punch's worth, never his end.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "vr/claims.h"

namespace tvr::powers {

using quest::Vec3;

// A power's rest: from `at` for `rest` seconds; told once when it is over (the tick in his hands).
// 1.0.1 (item 89h, cheat_infinite): the long rests are over at once (the short ones keep a move's own beat); the camouflage stays till he
// crosses his wrists again or strikes.
inline bool g_no_rest = false;
constexpr double kLongRest = 1.5, kNoRest = 0.3;  // s
struct Cool {
    double at = -1000;
    double rest = 0;
    bool waits = false;
    void begin(double now, double seconds) { at = now, rest = g_no_rest && seconds > kLongRest ? kNoRest : seconds, waits = true; }
    void forget() { at = -1000, waits = false; }  // (it was not taken after all: no rest for it)
    double left(double now) const { return std::max(0.0, at + rest - now); }
    bool ready(double now) const { return left(now) <= 0; }
    bool back(double now) {  // true once, as it is over
        if (!waits || !ready(now)) return false;
        return waits = false, true;
    }
};

constexpr float kWebFar = 22.0f;        // m: whom a web reaches (people_play.h's own)
constexpr float kWebFast = 62.0f;       // m/s of its tip
constexpr float kWide = 0.55f;          // m beside a hand's line

// ---- the web splat
constexpr float kSplatWide = 0.90f;     // m beside the line between his two hands
constexpr float kSplatRound = 3.25f;    // m round the one it lands on
constexpr int kSplatMost = 8;
constexpr float kSplatPunches = 0.5f;   // a punch's half each: it staggers, it does not beat them
constexpr double kSplatRest = 4.0;      // s
// ---- the web tie
constexpr double kTieRest = 8.0;        // s
constexpr double kAimKept = 0.8;        // s a held web stays on the one it was on while the hand moves off him

// How far off a splat's two pulls were from being one (rule 88): "" it was one, or nothing like one (two taps far apart in time or place).
// `apart_s`: s between the two pulls.
inline const char* splat_near_miss(const claims::BodyNow& b, double apart_s, char* text, int size) {
    using S = claims::SplatStart;
    if (apart_s > 0.25 || !b.hand[0].valid || !b.hand[1].valid) return "";
    const claims::HandNow &l = b.hand[0], &r = b.hand[1];
    const float gap = claims::apart(l.at, r.at), ahead = std::min(l.at.ahead, r.at.ahead);
    if (gap > 0.40f) return "";  // (two hands that tap apart)
    if (gap > S::kTogether) std::snprintf(text, static_cast<std::size_t>(size), "his hands were %.0f cm apart (%.0f at most)", 100.0 * static_cast<double>(gap), 100.0 * static_cast<double>(S::kTogether));
    else if (ahead < S::kAhead) std::snprintf(text, static_cast<std::size_t>(size), "his hands were %.0f cm ahead of him (%.0f at least)", 100.0 * static_cast<double>(ahead), 100.0 * static_cast<double>(S::kAhead));
    else if (apart_s > S::kWait) std::snprintf(text, static_cast<std::size_t>(size), "the second trigger came %.0f ms after the first (%.0f at most)", 1000 * apart_s, 1000 * S::kWait);
    else if (l.grip > claims::kGripOpen || r.grip > claims::kGripOpen) std::snprintf(text, static_cast<std::size_t>(size), "a grip was closed");
    else if (!l.free || !r.free) std::snprintf(text, static_cast<std::size_t>(size), "a hand had something in it");
    else return "";
    return text;
}

// A trigger the frame is to show the motion instead of the real one: held back while a splat waits for its second pull, and all through
// the pulls that made one; given late, long enough to be a tap, if it was one after all.
struct Held {
    static constexpr double kTap = 0.05;    // s a tap lasts at least as the motion sees it
    bool hush = false;
    double give_until = -10;
    void take() { hush = true, give_until = -10; }
    void give(double now) { hush = false, give_until = now + kTap; }
    // The value to show, -1: his own. `real`: his own finger's.
    float step(float real, double now) {
        if (hush) {
            if (real < claims::kTrigEasy) hush = false;  // (let go: the next pull is his again)
            return 0;
        }
        return now < give_until ? 1.0f : -1.0f;
    }
};

// ---- whom each hand's web is on, held (for the tie): by the hand's own line, kept a moment
struct OnHim {
    int id = 0;
    double seen = -10;
    void step(bool held, int aimed, double now) {
        if (!held) id = 0;
        else if (aimed != 0) id = aimed, seen = now;
        else if (now - seen > kAimKept) id = 0;
    }
};
// Two held webs that made no tie (rule 88).
inline const char* tie_near_miss(const std::uintptr_t who[2], const double since[2], char* text, int size) {
    if (who[0] == 0 || who[1] == 0) return "";
    if (who[0] != who[1]) std::snprintf(text, static_cast<std::size_t>(size), "the left web was on %d, the right one on %d", static_cast<int>(who[0]), static_cast<int>(who[1]));
    else if (std::fabs(since[0] - since[1]) > claims::TieStart::kBetween) std::snprintf(text, static_cast<std::size_t>(size), "the second web came %.1f s after the first (%.1f at most)", std::fabs(since[0] - since[1]), claims::TieStart::kBetween);
    else return "";
    return text;
}

// ---- the zip strike
constexpr float kStrikePunches = 4.0f;
constexpr double kStrikeKept = 0.40;    // s a stroke thrown as he flies in is kept: it lands as he is in reach
constexpr float kStrikeSees = 12.0f;    // m: an enemy this near at least, or it is no strike
// ---- the super jump
constexpr float kJumpUp = 21.0f, kJumpOn = 5.0f;   // m/s up, and on the way he looks
constexpr double kJumpRest = 1.0;                  // s after he is down again
constexpr double kJumpPress = 0.12;                // s the jump button is shown as pressed
// How a throw of both arms that made no super jump fell short (rule 88): told once, as its half second is over.
struct JumpMiss {
    double low_at = -10, low_since = -1, fast_at[2] = {-10, -10};
    float low[2] = {0, 0}, peak[2] = {0, 0}, rose[2] = {0, 0}, wide = 0, bent = 0;
    double low_for = 0;
    const char* step(const claims::BodyNow& b, bool made, char* text, int size) {
        using S = claims::SuperJump;
        const claims::HandNow &l = b.hand[0], &r = b.hand[1];
        if (made || !b.feet || b.fight || b.sign || !l.valid || !r.valid) return low_at = -10, low_since = -1, "";
        if (l.at.up <= S::kLow && r.at.up <= S::kLow) {
            if (low_since < 0) low_since = b.now, bent = 0;
            low_for = b.now - low_since, low_at = b.now, bent = std::max(bent, b.bent);
            for (int h = 0; h < 2; h++) low[h] = b.hand[h].at.up, peak[h] = rose[h] = 0;
            wide = 0;
            return "";
        }
        low_since = -1;
        if (low_at < 0) return "";
        for (int h = 0; h < 2; h++) {
            const claims::HandNow& k = b.hand[h];
            if (k.way.up > peak[h]) peak[h] = k.way.up, fast_at[h] = b.now;
            rose[h] = std::max(rose[h], k.at.up - low[h]);
            if (k.at.up - low[h] < S::kRise + 0.1f) wide = std::max(wide, std::fabs(k.at.side));
        }
        if (b.now - low_at <= S::kWithin) return "";
        low_at = -10;
        if (std::min(peak[0], peak[1]) < 0.7f * S::kUp || std::min(rose[0], rose[1]) < 0.8f * S::kRise) return "";  // (nothing like one)
        const float need = b.seated ? S::kUpSeated : S::kUp;
        const std::size_t n = static_cast<std::size_t>(size);
        if (!b.seated && bent < S::kBent) std::snprintf(text, n, "his knees were bent %.0f cm (%.0f at least)", 100.0 * static_cast<double>(bent), 100.0 * static_cast<double>(S::kBent));
        else if (low_for < S::kLowFor) std::snprintf(text, n, "his hands were low for %.0f ms (%.0f at least)", 1000 * low_for, 1000 * S::kLowFor);
        else if (std::min(peak[0], peak[1]) < need) std::snprintf(text, n, "the slower hand went up at %.1f m/s (%.1f at least)", static_cast<double>(std::min(peak[0], peak[1])), static_cast<double>(need));
        else if (std::fabs(fast_at[0] - fast_at[1]) > S::kTogether) std::snprintf(text, n, "one hand went up %.0f ms after the other (%.0f at most)", 1000 * std::fabs(fast_at[0] - fast_at[1]), 1000 * S::kTogether);
        else if (wide > S::kNotWide) std::snprintf(text, n, "a hand went %.0f cm out to the side (%.0f at most)", 100.0 * static_cast<double>(wide), 100.0 * static_cast<double>(S::kNotWide));
        else std::snprintf(text, n, "a grip or a trigger was pressed, or a hand moved while low");
        return text;
    }
};
// ... the ring it leaves on the ground: 0..1 of its half second -> m across, how clear
constexpr double kRingFor = 0.55;
inline float ring_size(double age) { const float k = std::clamp(static_cast<float>(age / kRingFor), 0.0f, 1.0f); return 0.8f + 6.2f * k * (2 - k); }
inline float ring_alpha(double age) { return std::clamp(1.0f - static_cast<float>(age / kRingFor), 0.0f, 1.0f); }

// ---- the shock (word `shock`): the blow of a fist held back till it is charged, then from him to three more
constexpr double kShockRest = 5.0;      // s
constexpr double kShockLands = 0.10;    // s from the throw to the blow
constexpr double kShockHop = 0.09;      // s from one to the next
constexpr float kShockReach = 4.5f, kShockJump = 3.95f;  // m to the first; from one to the next
constexpr int kShockMost = 4;
constexpr float kShockPunches[kShockMost] = {0.95f, 0.70f, 0.60f, 0.50f};
constexpr double kBoltFor = 0.26;       // s a stroke is seen
// The buzz of a charging fist: how hard, and s to the next one.
inline float charge_buzz(float c) { return c <= 0.08f ? 0.0f : 0.10f + 0.45f * c * c; }
inline double charge_every(float c) { return 0.16 - 0.10 * static_cast<double>(std::clamp(c, 0.0f, 1.0f)); }

// ---- a car struck (word `cars`): a fist's stroke that meets a car
constexpr float kCarFast = 1.6f;        // m/s of the fist
constexpr float kCarAhead = 0.32f;      // m past the fist the metal may be
constexpr float kCarMiddle = 3.4f;      // m from its middle at most, or it was a wall
constexpr float kCarRound = 3.6f;       // m round its middle: who stands there is thrown over
constexpr float kCarPunches = 1.5f;
constexpr double kCarRest = 0.35;       // s, each hand
constexpr double kDentFor = 7.0, kDentGoes = 1.0;
// ---- tendrils for his webs (word `tendrils`): the strand's points in so many pieces, shorter near the hand
constexpr int kVineParts = 6;
inline float vine_at(int i) { const float t = static_cast<float>(i) / kVineParts; return t * t; }        // 0..1 of the way
inline float vine_thick(int i) { return 1.0f - 0.55f * static_cast<float>(i) / (kVineParts - 1); }       // 1 at the hand

// A stroke's fastest moment, told once as it is over (0: not yet).
struct Peak {
    float most = 0;
    float step(float v) {
        if (!std::isfinite(v)) return most = 0;
        most = std::fmax(most, v);
        if (most < 0.6f || v > 0.4f * most) return 0;
        const float was = most;
        return most = 0, was;
    }
};

// ---- the small touches
constexpr int kDashes = 2;                 // in one flight
constexpr float kDashFist = 2.0f;          // m/s of the fist, outward
constexpr float kDashSpeed = 14.0f;        // m/s it adds
constexpr float kDashMost = 26.0f;         // ... and no further than this by it
constexpr double kDashRest = 0.40, kDashFor = 0.9;  // s to the next; s in which she kicks whom she meets
constexpr float kKickReach = 1.7f, kKickPunches = 2.0f;
// The speed after a dash along `way` (unit): half of what was across it goes, a fall ends, and she never leaves slower than before.
inline void dash_speed(const float v[3], const float way[3], int up, float up_sign, float out[3]) {
    float along = 0, before = 0, after = 0;
    for (int i = 0; i < 3; i++) along += v[i] * way[i], before += v[i] * v[i];
    before = std::sqrt(before);
    const float on = std::fmax(along, 0.0f) + kDashSpeed, goes = on < kDashMost ? on : std::fmax(kDashMost, along);
    for (int i = 0; i < 3; i++) out[i] = way[i] * goes + 0.5f * (v[i] - way[i] * along);
    if (way[up] * up_sign > -0.35f && out[up] * up_sign < 3.0f) out[up] = 3.0f * up_sign;  // (not aimed down: she does not fall out of it)
    for (int i = 0; i < 3; i++) after += out[i] * out[i];
    after = std::sqrt(after);
    if (after > 0.1f && after < before && before < 60) for (int i = 0; i < 3; i++) out[i] *= before / after;
}
constexpr float kRakeFast = 2.4f, kRakeLong = 0.26f, kRakeReach = 1.2f, kRakePunches = 1.2f;  // m/s, m across, m from the hand to his middle
constexpr float kRakeMost = 14.0f;         // m/s: faster is a hand that the tracking found somewhere else
constexpr double kRakeRest = 0.7, kSlashFor = 0.28;
constexpr float kHeavyFast = 2.8f, kHeavyPunches = 0.8f;  // m/s of the fist (combat_feel.h: a hard one from 3.2)
constexpr double kHeavyRest = 0.8;
constexpr int kVolleyMore = 2;
constexpr float kVolleyFar = 9.0f, kVolleyPunches = 0.3f;
constexpr double kVolleyRest = 1.5, kVolleyStays = 1.4, kShotFor = 0.26;

// ---- the comic effects
constexpr double kBurstFor = 0.20, kStreakBack = 0.085;  // s a burst is there; s back along the hand's way its streaks begin
inline float burst_size(float speed) { return std::isfinite(speed) ? 0.15f + 0.035f * std::fmin(5.0f, std::fmax(0.0f, speed)) : 0.15f; }  // m across
inline float burst_grown(double age) { return age < 0.05 ? 0.45f + 11.0f * static_cast<float>(age < 0 ? 0 : age) : 1.0f - 0.8f * static_cast<float>(age - 0.05); }
inline float streak_alpha(float fast) { return std::isfinite(fast) ? std::fmin(0.85f, std::fmax(0.0f, (fast - 2.6f) / 1.6f)) : 0.0f; }  // of the hand's m/s

// ---- the camouflage (word `camouflage`)
constexpr double kCloakFor = 6.0, kCloakRest = 15.0;  // s; the rest counts from its start
constexpr float kCloakReach = 25.0f;                  // m: who loses sight of him
constexpr double kCloakIn = 0.35;                     // s it takes to come and to go
constexpr float kCloakVeil = 0.62f;                   // how much of him is gone
enum CloakEnd : int { kCloakTime = 0, kCloakAttack, kCloakAgain, kCloakScene, kCloakEnds };
constexpr const char* kCloakEndNames[kCloakEnds] = {"its time was over", "he struck", "he crossed his wrists again", "a scene, a menu or another character"};
struct CloakRun {
    bool on = false;
    double at = -100, ended = -100;
    int ticks = 0;
    void begin(double now) { on = true, at = now, ended = -100, ticks = 0; }
    void end(double now) { on = false, ended = now; }
    bool over(double now) const { return on && !g_no_rest && now - at >= kCloakFor; }
    float veil(double now) const {  // 0 .. kCloakVeil
        const double k = on ? (now - at) / kCloakIn : 1.0 - (now - ended) / kCloakIn;
        return kCloakVeil * std::clamp(static_cast<float>(k), 0.0f, 1.0f);
    }
    bool tick(double now) {  // its last second: three ticks
        if (!on || g_no_rest || now - at < kCloakFor - 1.0 + 0.3 * ticks || ticks >= 3) return false;
        return ticks++, true;
    }
};
// Wrists that were nearly crossed for it (rule 88); "" they were, or nothing like it.
inline const char* cloak_near_miss(const claims::BodyNow& b, char* text, int size) {
    using C = claims::Cloak;
    const claims::HandNow &l = b.hand[0], &r = b.hand[1];
    const std::size_t n = static_cast<std::size_t>(size);
    if (!l.valid || !r.valid || l.at.side - r.at.side < 0.02f || claims::apart(l.at, r.at) > 0.45f || std::max(l.speed, r.speed) > C::kStill) return "";
    const float low = std::min(l.at.up, r.at.up), high = std::max(l.at.up, r.at.up), far = std::max(l.at.ahead, r.at.ahead);
    if (low < C::kLow - 0.12f || high > 0.0f || far > C::kFar + 0.15f) return "";
    if (l.at.side - r.at.side < C::kCrossed) std::snprintf(text, n, "his wrists were crossed by %.0f cm (%.0f at least)", 100.0 * static_cast<double>(l.at.side - r.at.side), 100.0 * static_cast<double>(C::kCrossed));
    else if (low < C::kLow || high > C::kHigh) std::snprintf(text, n, "a wrist was %.0f cm under his neck (%.0f to %.0f)", -100.0 * static_cast<double>(high > C::kHigh ? high : low), -100.0 * static_cast<double>(C::kHigh), -100.0 * static_cast<double>(C::kLow));
    else if (far > C::kFar) std::snprintf(text, n, "a wrist was %.0f cm ahead of him (%.0f at most)", 100.0 * static_cast<double>(far), 100.0 * static_cast<double>(C::kFar));
    else if (!l.easy() || !r.easy()) std::snprintf(text, n, "a grip or a trigger was pressed, or a hand held something");
    else return "";
    return text;
}

// ---- a net of web on somebody: opens in 0.10 s, stays, sags away
constexpr double kNetOpens = 0.10, kNetGoes = 0.6;
inline float net_size(double age) {
    const float k = std::clamp(static_cast<float>(age / kNetOpens), 0.0f, 1.0f);
    return 0.25f + 0.75f * k * (2 - k);
}
inline float net_alpha(double age, double stays) { return std::clamp(static_cast<float>((stays + kNetGoes - age) / kNetGoes), 0.0f, 1.0f); }

}  // namespace tvr::powers
