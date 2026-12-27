// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51, session 87): WHOSE blow lands. His throws, one after another, and the game's attacks they become.
// The game lands a blow 60 to 450 ms after the throw (the owner's log 24: a throw waits up to 264 ms for the attack before it, the
// attack's clip then lands it): in a flurry the other fist has thrown by then. Until session 87 a landing was the NEWEST throw's:
// the wrong hand's haptic, the spark on the wrong side, the enemy thrown the wrong way, the wrong weight, the arrow judged by a
// blow still on its way. Here: each throw is kept (hand, kind, peak, the arrow that stood, the touch of ITS stroke, how far the
// fist got), the game's attacks are noted as they begin with the throw that began them (game_events.h take_combat_begins), and a
// landing is the running attack's. Nothing known of the attack (the game's own pace, combat_speed 0): the newest throw, as before.
// Pure (tests/combat87_test.cpp); fed and asked by tasm2vr.cpp (combat_blows_frame, combat_feel_arm, combat51_after_step).
#include <algorithm>
#include <cmath>

#include "vr/combat_contact.h"

namespace tvr::blows {

enum Kind : int {
    kPunch = 0,     // a fist's blow: X
    kWeb = 1,       // a web shot of that hand (its hit is the game's own: only the hand is known)
    kCounter = 2,   // a counter (Y): a blow, a palm or a block toward the attacker (its hand), the guard or a dodge (-1: both)
    kFinisher = 3,  // what pressed A for the finisher prompt: a blow (its hand), the slam (-1: both)
};

// The game's skills (MCAttackType, session13/civilians/constants.txt).
inline bool counter_skill(int s) { return s == 37 || (s >= 52 && s <= 60); }
inline bool finisher_skill(int s) { return s >= 11 && s <= 13; }
inline bool web_skill(int s) {  // (71 to 73 and 77 of the web mixes are the attack button's: combat_speed.h by_attack_button)
    return s == 21 || s == 28 || s == 36 || (s >= 68 && s <= 70) || (s >= 74 && s <= 76) || s == 78;
}
inline bool air_leap(int s) { return s == 27; }                // the leap up to a flier: its blow is the next state's
inline bool air_blow(int s) { return s >= 29 && s <= 35; }

inline constexpr double kLandsFor = 0.8;    // s: with nothing known of the attack, a landing this soon after the throw is that throw's
                                            // (hit_stop.h kHitStopThrown, the haptics' since 0.6.5)
inline constexpr double kBegunFor = 1.1;    // s: an attack's blow lands this soon after it began (the slowest punch: 533 ms, C7)
inline constexpr double kSlowLeast = 0.15;  // s: a counter's or a finisher's clip has not hit anything before this
inline constexpr double kSlowFor = 1.7;     // s: ... and has by this (counters 300 to 930 ms, the finisher 667 to 1200 ms)
inline constexpr double kMatch = 0.12;      // s: an attack's throw is the one of that hand made this near the time the game says
inline constexpr double kStrokeFor = 0.35;  // s: the stroke goes on this long after the punch counted, at most
inline constexpr double kTouchBefore = 0.15;  // s: a touch this long before the throw counted is that stroke's

struct Throw {
    int hand = -1;            // 0 his left, 1 his right, -1 both
    int kind = kPunch;
    double at = -100;
    int stroke = 0;           // combat_moves.h Stroke, bettered while the stroke goes on
    float peak = 0;           // m/s, its stroke's peak so far
    int arrow = 0;            // combat_moves.h Arrow that stood on the target as he threw
    bool begun = false;       // the game's attack of it began
    double begun_at = -100;
    double landed_at = -100;  // its (first) landing
    CombatContact touch;      // his fist met a body in this stroke
    double touch_at = -100;
    bool way_known = false;   // the stroke's way at its fastest (unit, room)
    quest::Vec3 way;
    bool placed = false;      // where the fist got to: its farthest from his neck during the stroke (room)
    quest::Vec3 fist;
    float out = 0;            // m, that far
};

class Ledger {
public:
    Throw* thrown(int hand, int kind, double now, int stroke = 0, float peak = 0, int arrow = 0) {
        // (taps of one trigger, nine a second: the last of them, or they would push the punch before them out)
        const Throw* last = newest();
        if (!(kind == kWeb && last != nullptr && last->kind == kWeb && last->hand == hand && !last->begun)) m_next = (m_next + 1) % kMost;
        Throw& t = m_t[m_next];
        t = Throw{};
        t.hand = hand;
        t.kind = kind;
        t.at = now;
        t.stroke = stroke;
        t.peak = std::isfinite(peak) ? peak : 0.0f;
        t.arrow = arrow;
        if (hand >= 0 && hand <= 1 && m_loose[hand].on && now - m_loose_at[hand] <= kTouchBefore) {
            t.touch = m_loose[hand];  // (the fist met him just before the punch counted)
            t.touch_at = m_loose_at[hand];
            m_loose[hand].on = false;
        }
        return &t;
    }
    // The hand's stroke that is still going on: its throw, or none.
    Throw* stroke_of(int hand, double now) {
        Throw* t = newest_of(hand);
        return t != nullptr && t->kind != kWeb && now - t->at >= 0 && now - t->at <= kStrokeFor ? t : nullptr;
    }
    void touched(int hand, const CombatContact& c, double now) {
        if (hand < 0 || hand > 1 || !c.on) return;
        if (Throw* t = stroke_of(hand, now)) {
            if (!t->touch.on || c.is_circle) {  // (the first body his stroke met; a circle met over it)
                t->touch = c;
                t->touch_at = now;
            }
            return;
        }
        m_loose[hand] = c;
        m_loose_at[hand] = now;
    }
    // The game's attack `skill` begins at `at`, by the throw of `hand` made `waited` s before (below 0: none known). `own_pace`:
    // the port does not hand the game its throws (combat_speed 0): the newest one not begun yet.
    void begun(int skill, int hand, double waited, double at, bool own_pace) {
        const Run was = m_run;
        m_run = Run{};
        m_run.skill = skill;
        m_run.at = at;
        Throw* t = nullptr;
        if (counter_skill(skill) || finisher_skill(skill)) {
            t = newest_kind(counter_skill(skill) ? kCounter : kFinisher, at);
            if (t != nullptr && at - t->at > kSlowFor) t = nullptr;
        } else if (web_skill(skill)) {
            t = newest_kind(kWeb, at);
            if (t != nullptr && at - t->at > kLandsFor) t = nullptr;
            m_run.known = true;
        } else if (waited >= 0) {
            m_run.known = true;
            for (Throw& c : m_t) {
                if (c.kind != kPunch || c.hand != hand || c.begun) continue;
                const double off = std::fabs(c.at - (at - waited));
                if (off <= kMatch && (t == nullptr || off < std::fabs(t->at - (at - waited)))) t = &c;
            }
        } else if (air_blow(skill) && air_leap(was.skill) && was.index >= 0 && m_t[was.index].at == was.thrown &&
                   m_t[was.index].landed_at < 0) {
            t = &m_t[was.index];  // (the throw that sent him up lands with the blow the game follows it with)
        } else if (own_pace) {
            t = newest_kind(kPunch, at);
            if (t != nullptr && (t->begun || at - t->at > kLandsFor)) t = nullptr;
        }
        if (t != nullptr) {
            t->begun = true;
            t->begun_at = at;
            m_run.known = true;
            m_run.index = static_cast<int>(t - m_t);
            m_run.thrown = t->at;
        }
    }
    // Whose blow a landing now is; none: no throw of his hands (a button's, the game's own).
    Throw* landing(double now) {
        Throw* run = m_run.index >= 0 && m_t[m_run.index].at == m_run.thrown ? &m_t[m_run.index] : nullptr;
        const bool runs = m_run.skill > 0 && now - m_run.at >= 0 && now - m_run.at <= kBegunFor + (slow(run) ? kSlowFor - kBegunFor : 0);
        // a counter or a finisher he made after the attack that runs began, whose own start the game's enter did not tell
        Throw* s = nullptr;
        for (Throw& c : m_t) {
            if (slow(&c) && c.hand >= 0 && now - c.at >= kSlowLeast && now - c.at <= kSlowFor && (s == nullptr || c.at > s->at)) s = &c;
        }
        if (s != nullptr && s != run) {
            const bool before = runs && m_run.at > s->at;                            // (another attack began since)
            // (that blow is still to land: a punch's within 0.45 s, another counter's within its own time)
            const bool still = runs && run != nullptr && run->landed_at < 0 && (slow(run) || now - m_run.at < 0.45);
            if (!before && !still && !thrown_since(*s, now)) return s;
        }
        if (runs && m_run.known) return run;
        Throw* n = newest();
        return n != nullptr && !slow(n) && now - n->at >= 0 && now - n->at < kLandsFor ? n : nullptr;
    }
    void landed(Throw* t, double now) {
        if (t == nullptr) return;
        if (t->landed_at < 0) t->landed_at = now;
        m_last = static_cast<int>(t - m_t);
        m_last_thrown = t->at;
    }
    // The throw that landed last, while it may still prove harder (its fist speeds up as the blow lands: hit_stop.h kHitStopLate).
    Throw* landed_just(double now, double within) {
        if (m_last < 0 || m_t[m_last].at != m_last_thrown) return nullptr;
        Throw& t = m_t[m_last];
        return now - t.landed_at >= 0 && now - t.landed_at <= within ? &t : nullptr;
    }
    Throw* newest() { return m_t[m_next].at > -50 ? &m_t[m_next] : nullptr; }
    void clear() { *this = Ledger{}; }

private:
    static constexpr int kMost = 16;
    struct Run {
        int skill = -1;
        double at = -100;
        bool known = false;     // what began it is known (a throw, a web, a button)
        int index = -1;         // its throw
        double thrown = -100;
    };
    static bool slow(const Throw* t) { return t != nullptr && (t->kind == kCounter || t->kind == kFinisher); }
    Throw* newest_of(int hand) {
        for (int k = 0; k < kMost; k++) {
            Throw& t = m_t[(m_next - k + kMost) % kMost];
            if (t.at < -50) return nullptr;
            if (t.hand == hand) return &t;
        }
        return nullptr;
    }
    Throw* newest_kind(int kind, double by) {  // (made by then)
        for (int k = 0; k < kMost; k++) {
            Throw& t = m_t[(m_next - k + kMost) % kMost];
            if (t.at < -50) return nullptr;
            if (t.kind == kind && t.at <= by + 1e-3) return &t;
        }
        return nullptr;
    }
    // A punch since `s`, long enough ago to have landed by itself with no attack told (the game's own pace).
    bool thrown_since(const Throw& s, double now) const {
        for (const Throw& t : m_t) {
            if (t.kind == kPunch && t.at > s.at && now - t.at > kSlowLeast && t.begun) return true;
        }
        return false;
    }
    Throw m_t[kMost];
    int m_next = kMost - 1;
    Run m_run;
    CombatContact m_loose[2];
    double m_loose_at[2] = {-100, -100};
    int m_last = -1;
    double m_last_thrown = -100;
};

// Which hand's line picks the enemy first (`has`: that hand has one, `at` when it last drew it): the throw's that waits for the game
// to take it (`waiting` its hand, -1 none), else the later one's. (A line is held 0.3 s: until session 87 the left hand's old one
// always came before the right hand's blow, and with several enemies near it took the blow's target.)
inline int first_line(const bool has[2], const double at[2], int waiting) {
    if ((waiting == 0 || waiting == 1) && has[waiting]) return waiting;
    return has[1] && (!has[0] || at[1] > at[0]) ? 1 : 0;
}

}  // namespace tvr::blows
