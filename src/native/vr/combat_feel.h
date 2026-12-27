// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51 d, e, h; the FEEDBACK side, "cfx"): how a blow of his feels and looks where his fist meets an
// enemy. The owner: "proper directional reactions and combat vfx ... tasm 2 aesthetic ... match the games existing combat vfx to
// direction of punches/hits ... fists actually make impact with body when punching ... proper enemy collision, impact, feel".
// What the game itself does (read in its code, session 83, cfx report):
//  - his blow lands in 0x2be7fc (r0 him, r1 the attack, r2 the enemy): it picks one of the attack's hit EFFECTS (an event string
//    "E_f-dummy_hurtpoint_<belly|leftchest|rightchest>-spark-<particles>", at random among the attack's) and gives it to the
//    enemy's vtable +0xa8 = 0x2f4a08, the game's effect-event player ("<flags>-<joint>-<spark|bdae>-<name>": the game's own
//    particles or a .bdae effect on that joint of him);
//  - the enemy's hurt (0x314b40 for the common enemies) picks his hurt CLIP from the game's hurt table by the attack (not by
//    any direction), turns him to face his attacker (vtable +0xe0 = 0x2883d0, called at 0x316354 with the level way to the
//    attacker) and plays it: the knock-back goes away from his attacker, whatever way the fist came.
// So, the port (each part its own option, on by default; off: 1.0.0's exactly):
//  - combat_reactions: that turn is made toward the blow (his knock-back goes along the fist's way: a hook from the right throws
//    him to the left), at most 60 degrees off the game's; a blow mostly up or down (an uppercut, a hammer blow) keeps the game's;
//  - combat_vfx: the game's own hit spark goes to the hurt point on the side his fist met (not a random one); a hard blow adds
//    the game's own impact flash (its shield-hit burst) there; a strike circle met or an arrow answered right, the game's own
//    prompt-success flash; an arrow answered the wrong way, its prompt-fail flash (all TASM2's own effects, none drawn by the port);
//  - combat_impact: the hit-stop by the blow's weight (none for a light one, 40 / 60 / 100 ms), the haptic by its weight with a
//    knock as the fist meets the body, a heavy blow faintly in the other hand too, the cues' ticks; a flurry merged (item 53);
//  - fist_stop: the drawn fist stays on the body where it met it (the real hand goes on through), kicks back a centimetre or two
//    and eases back to the real hand (Alyx-style): it never passes through him.
// Everything pure here (tests/combat_feel_test.cpp, tools/test_combat_feel.py); the game's side in game_events.cpp, the frame's in
// tasm2vr.cpp (combat_feel_frame).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "vr/combat_contact.h"
#include "vr/combat_cue.h"

namespace tvr::combat_feel {

// ---- When any of it may play (item 51 h, item 53: never in a cutscene, a QTE, a menu, the game's own camera shot, with the
// phone in his hand; first person 3D play only)
struct Gate {
    bool play_3d = false, first_person = false, menus = false, cutscene = false, game_cam = false, qte = false, phone = false;
};
inline bool allowed(const Gate& g) {
    return g.play_3d && g.first_person && !g.menus && !g.cutscene && !g.game_cam && !g.qte && !g.phone;
}

// ---- 1. The blow's weight
enum Tier : int { kLight = 0, kMedium = 1, kHard = 2, kHeavy = 3 };  // kHeavy: a strike circle, a counter's blow, a slam
inline constexpr float kMediumSpeed = 2.2f;  // m/s
inline constexpr float kHardSpeed = 3.2f;    // m/s (hit_stop.h kHitStopPeak: the haptics' hard blow since 0.6.5)
inline int tier_of(float speed, bool heavy) {
    if (heavy) return kHeavy;
    if (!(speed >= kMediumSpeed)) return kLight;
    return speed >= kHardSpeed ? kHard : kMedium;
}

// ---- 2. The hit-stop matched to it: real ms of the game's own slow motion at hit_stop.h's speed (0: none). The hard one is
// 1.0.0's own 60 ms.
inline int stop_ms(int tier) {
    switch (tier) {
        case kMedium: return 40;
        case kHard: return 60;
        case kHeavy: return 100;
        default: return 0;
    }
}

// ---- 3. Haptics
struct Buzz {
    float amp = 0, hold = 0, fade = 0;
};
// the blow landing, in the hand that struck (the light and medium ones are 1.0.0's own soft, the hard one its hard: only the
// heavy one is new, nothing he felt in 1.0.0 is changed)
inline Buzz landing_buzz(int tier) {
    switch (tier) {
        case kLight:
        case kMedium: return {0.85f, 0.09f, 0.10f};
        case kHard: return {1.00f, 0.14f, 0.22f};
        case kHeavy: return {1.00f, 0.18f, 0.26f};
        default: return {};
    }
}
// Session 87: how a landing is felt by its stroke's peak: 2 the hard clip (3.2 m/s and more, 0.6.5's), 1 the firm one (every other
// punch until 1.0.0's), 0 a touch slower than any punch (under 2 m/s: a fist laid on him or a short dab at him counts as a blow
// since item 51; as strong as a real punch, light and firm felt the same). `least`: the speed a punch needs (option punch_speed; 0:
// combat_impact off, or no punch: never the light one).
inline int felt_as(float peak, float least) { return peak >= kHardSpeed ? 2 : peak < least ? 0 : 1; }
inline Buzz felt_buzz(int as) { return as >= 2 ? landing_buzz(kHard) : as == 1 ? landing_buzz(kLight) : Buzz{0.60f, 0.06f, 0.08f}; }
// the fist meeting the body (the touch itself): a short knock, firmer the faster it came
inline Buzz contact_buzz(float speed) {
    if (!std::isfinite(speed) || speed <= 0) return {};
    return {std::clamp(0.30f + 0.14f * speed, 0.30f, 0.80f), 0.015f, 0.035f};
}
// a heavy blow felt faintly in the other hand too (his body takes it)
inline Buzz echo_buzz(int tier) { return tier == kHeavy ? Buzz{0.35f, 0.03f, 0.08f} : Buzz{}; }
// a prompt answered (combat_cue.h): right: a crisp tick, then a firmer one kCueGap later; wrong: one dull tap
inline constexpr double kCueGap = 0.06;
inline Buzz cue_buzz(bool ok, bool second) {
    if (!ok) return second ? Buzz{} : Buzz{0.30f, 0.04f, 0.06f};
    return second ? Buzz{0.95f, 0.03f, 0.06f} : Buzz{0.70f, 0.02f, 0.03f};
}

// Session 87: a small thing to say while something big is felt in that hand. A hand plays one clip, the stronger one wins
// (tasm2vr.cpp clip): an answered arrow's double tick (0.70) and the Spider-Sense's side (0.55) came with a landing's clip (0.85 to
// 1.0) and were never felt. Here they wait until that clip has fallen to half of theirs, then play as their own beat; past their
// time they are dropped (a tick long after its blow says nothing).
inline constexpr double kAccentFor = 0.40;   // s an answer's tick may wait (the hard landing falls to 0.35 after 0.28 s)
inline constexpr double kSenseFor = 0.30;    // s ... the Spider-Sense's (it warns: late it is of no use)
class Accents {
public:
    // `after`: s it comes at least after the one before it in that hand (a double tick's gap)
    void add(int hand, const Buzz& b, double now, double keep, double after = 0) {
        if (hand < 0 || hand > 1 || b.amp <= 0) return;
        One& o = m_q[hand][m_n[hand] < kMost ? m_n[hand]++ : kMost - 1];
        o = One{b, now, now + keep, after};
    }
    // Each frame a hand: `playing` the strength felt in it now. True: `out` starts now.
    bool take(int hand, double now, float playing, Buzz& out) {
        if (hand < 0 || hand > 1) return false;
        while (m_n[hand] > 0) {
            const One o = m_q[hand][0];
            const bool late = now > o.until;
            if (!late && (now < m_last[hand] + o.after || playing > 0.5f * o.b.amp)) return false;
            for (int i = 1; i < m_n[hand]; i++) m_q[hand][i - 1] = m_q[hand][i];
            m_n[hand]--;
            if (late) {
                m_dropped++;
                continue;
            }
            m_last[hand] = now;
            m_played++;
            out = o.b;
            return true;
        }
        return false;
    }
    void clear() { m_n[0] = m_n[1] = 0; }
    long played() const { return m_played; }
    long dropped() const { return m_dropped; }

private:
    static constexpr int kMost = 4;
    struct One {
        Buzz b;
        double at = 0, until = 0, after = 0;
    };
    One m_q[2][kMost];
    int m_n[2] = {0, 0};
    double m_last[2] = {-10, -10};
    long m_played = 0, m_dropped = 0;
};

// item 53: a flurry of blows never becomes a buzzing mess: per hand at most kKnocksMost knocks in any second (more are left to
// the one playing, which the stronger one replaces anyway: tasm2vr.cpp clip)
inline constexpr int kKnocksMost = 5;
class Flurry {
public:
    bool take(int hand, double now) {
        if (hand < 0 || hand > 1) return false;
        double* t = m_at[hand];
        int n = 0;
        for (int i = 0; i < kKnocksMost; i++) n += now - t[i] < 1.0 ? 1 : 0;
        if (n >= kKnocksMost) {
            m_merged++;
            return false;
        }
        int oldest = 0;
        for (int i = 1; i < kKnocksMost; i++) oldest = t[i] < t[oldest] ? i : oldest;
        t[oldest] = now;
        return true;
    }
    long merged() const { return m_merged; }

private:
    double m_at[2][kKnocksMost] = {{-10, -10, -10, -10, -10}, {-10, -10, -10, -10, -10}};
    long m_merged = 0;
};

// ---- 4. The reaction along the blow (the game's world: x, y level, z up). `face`: the level way the game turns the hurt enemy
// to (to his attacker); `blow`: the fist's way. Out: the way that makes his knock-back (away from where he faces) go along the
// blow, at most kTurnMost off the game's. False (the game's own): no level way, or a blow mostly up or down.
inline constexpr float kTurnMost = 1.0472f;   // rad, 60 degrees
inline constexpr float kLevelLeast = 0.35f;   // the blow's level part at least this share of it
inline bool reaction_face(const float face[2], const float blow[3], float out[2]) {
    const float n = std::hypot(face[0], face[1]);  // (its length kept: a unit way, or the game's distance to him)
    if (!(n > 1e-4f) || !std::isfinite(n)) return false;
    const float fx = face[0] / n, fy = face[1] / n;
    const float lv = std::hypot(blow[0], blow[1]);
    const float all = std::sqrt(lv * lv + blow[2] * blow[2]);
    if (!(all > 1e-4f) || !(lv >= kLevelLeast * all)) return false;
    const float wx = -blow[0] / lv, wy = -blow[1] / lv;  // he faces against the blow: it throws him back along it
    if (!(fx * wx + fy * wy > 0.0f)) return false;      // a blow that does not go toward him (a sweep past him): the game's
    float a = std::atan2(fx * wy - fy * wx, fx * wx + fy * wy);
    a = std::clamp(a, -kTurnMost, kTurnMost);
    const float c = std::cos(a), s = std::sin(a);
    out[0] = (fx * c - fy * s) * n;
    out[1] = (fx * s + fy * c) * n;
    return std::isfinite(out[0]) && std::isfinite(out[1]);
}
// The same in the game's own axes (its up axis `up` 0..2, as the port learned it: tasm2vr.cpp g_up_axis): `way` the game's
// way (3 floats), `blow` the fist's way in the world; out: the way to give the game instead (its up part kept).
inline bool reaction_way(const float way[3], const float blow[3], int up, float out[3]) {
    if (up < 0 || up > 2) return false;
    const int e1 = (up + 1) % 3, e2 = (up + 2) % 3;
    const float face[2] = {way[e1], way[e2]};
    const float b[3] = {blow[e1], blow[e2], blow[up]};
    float o[2];
    if (!reaction_face(face, b, o)) return false;
    out[e1] = o[0];
    out[e2] = o[1];
    out[up] = way[up];
    return true;
}
// Whether a level way the game gives is the one from the enemy to the player (the hurt's turn to its attacker: him).
inline bool toward(const float dir[2], const float to_player[2]) {
    const float a = std::hypot(dir[0], dir[1]), b = std::hypot(to_player[0], to_player[1]);
    if (!(a > 1e-4f) || !(b > 1e-4f)) return false;
    return (dir[0] * to_player[0] + dir[1] * to_player[1]) / (a * b) > 0.9f;
}

// ---- 5. Where the game's own hit spark goes: the hurt point on the side his fist met.
enum Dummy : int { kDummyNone = -1, kDummyBelly = 0, kDummyLeft = 1, kDummyRight = 2 };  // the enemy's own left / right chest
inline const char* dummy_name(int d) {
    switch (d) {
        case kDummyBelly: return "dummy_hurtpoint_belly";
        case kDummyLeft: return "dummy_hurtpoint_leftchest";
        case kDummyRight: return "dummy_hurtpoint_rightchest";
        default: return nullptr;
    }
}
// `side`: how far the contact is to the PLAYER's right of the enemy's middle (m); he faces the player in a fight, so the player's
// right is his left. The head and the arms take the chest of their side, the stomach and the legs the belly.
inline constexpr float kSideLeast = 0.04f;  // m: nearer the middle than this, the side the hand came from
inline int dummy_for(int part, float side, int hand) {
    if (part == kPartStomach || part == kPartLegLeft || part == kPartLegRight) return kDummyBelly;
    if (part == kPartArmLeft) return kDummyLeft;
    if (part == kPartArmRight) return kDummyRight;
    if (part != kPartHead && part != kPartChest) return kDummyNone;
    if (std::isfinite(side) && std::fabs(side) >= kSideLeast) return side > 0 ? kDummyLeft : kDummyRight;
    return hand == 1 ? kDummyLeft : hand == 0 ? kDummyRight : kDummyNone;
}
// Without a contact (the game's lunge carried the blow): his right hand's blow lands on the enemy's left side, his left hand's on
// his right; a low blow (the fist's way well down) on the belly.
inline int dummy_by_hand(int hand, float down_share) {
    if (down_share > 0.6f) return kDummyBelly;
    return hand == 1 ? kDummyLeft : hand == 0 ? kDummyRight : kDummyNone;
}

// The game's hit event with its hurt point changed: "[E_]<flags>-dummy_hurtpoint_<x>-<spark|bdae>-<name...>" -> the same with
// dummy_name(dummy). False (left as the game made it): no such event, no such point, or no room.
inline bool redirect(const char* ev, int dummy, char* out, std::size_t n) {
    const char* name = dummy_name(dummy);
    if (ev == nullptr || name == nullptr || out == nullptr || n == 0) return false;
    const char* a = std::strchr(ev, '-');
    if (a == nullptr) return false;
    a++;
    static const char kPoint[] = "dummy_hurtpoint_";
    if (std::strncmp(a, kPoint, sizeof kPoint - 1) != 0) return false;
    const char* b = std::strchr(a, '-');
    if (b == nullptr || (std::strncmp(b, "-spark-", 7) != 0 && std::strncmp(b, "-bdae-", 6) != 0)) return false;
    const std::size_t head = static_cast<std::size_t>(a - ev), len = std::strlen(name), tail = std::strlen(b);
    if (head + len + tail + 1 > n) return false;
    std::memcpy(out, ev, head);
    std::memcpy(out + head, name, len);
    std::memcpy(out + head + len, b, tail + 1);
    return true;
}

// The heavier flash on that hurt point, the game's own .bdae effects: a hard blow's impact (its shield-hit burst), a prompt
// answered right (its counter prompt's success flash), the wrong way (its fail flash).
enum Burst : int { kBurstNone = 0, kBurstHit = 1, kBurstGood = 2, kBurstBad = 3 };
inline const char* burst_file(int b) {
    switch (b) {
        case kBurstHit: return "vfx_ground_fight_ha01_shield_enemy_hit";
        case kBurstGood: return "vfx_combat_enemy_attack_prompt_success";
        case kBurstBad: return "vfx_combat_enemy_attack_prompt_fail";
        default: return nullptr;
    }
}
// (as the effect player takes it: 0x2be7fc hands it the event past its "E_", 0x2bebdc add r1, r1, #2; "f": on that joint,
// following it; "bdae": a .bdae effect, the player adds ".bdae")
inline bool burst_event(int burst, int dummy, char* out, std::size_t n) {
    const char* file = burst_file(burst);
    const char* point = dummy_name(dummy == kDummyNone ? kDummyBelly : dummy);
    if (file == nullptr || out == nullptr || n == 0) return false;
    const int w = std::snprintf(out, n, "f-%s-bdae-%s", point, file);
    return w > 0 && static_cast<std::size_t>(w) < n;
}
// Which flash a landed blow gets: a prompt's answer first, then a circle, then a hard or heavy blow.
inline int burst_for(int tier, bool circle, bool cue_on, bool cue_ok) {
    if (cue_on) return cue_ok ? kBurstGood : kBurstBad;
    if (circle) return kBurstGood;
    return tier >= kHard ? kBurstHit : kBurstNone;
}

// ---- 7. Each hand's stroke: the way it went at its fastest (the blow's direction), room space. A short history a hand (the
// last kWaySamples frames), asked for the fastest step within a window before a moment (the punch's, the contact's).
inline constexpr int kWaySamples = 48;      // 0.4 s at 120 Hz
inline constexpr float kWayLeast = 0.8f;    // m/s: slower than this is no stroke
class StrokeWay {
public:
    void frame(int h, const quest::Vec3& p, bool valid, double now) {
        if (h < 0 || h > 1) return;
        Hand& a = m_hand[h];
        if (!valid || !contact::finite(p)) {
            a.has = false;
            return;
        }
        if (a.has && now > a.t && now - a.t < 0.2) {
            const quest::Vec3 v = (p - a.p) * static_cast<float>(1.0 / (now - a.t));
            a.at[a.next] = now;
            a.v[a.next] = v;
            a.next = (a.next + 1) % kWaySamples;
            a.count = std::min(a.count + 1, kWaySamples);
        }
        a.p = p;
        a.t = now;
        a.has = true;
    }
    // The way (unit) of the fastest step in [until - window, until]; false: none as fast as kWayLeast.
    bool way(int h, double until, double window, quest::Vec3& out, float* speed = nullptr) const {
        if (h < 0 || h > 1) return false;
        const Hand& a = m_hand[h];
        float best = kWayLeast;
        bool got = false;
        for (int i = 0; i < a.count; i++) {
            if (a.at[i] > until + 1e-6 || a.at[i] < until - window) continue;
            const float l = quest::length(a.v[i]);
            if (l >= best) {
                best = l;
                out = a.v[i] * (1.0f / l);
                got = true;
            }
        }
        if (got && speed != nullptr) *speed = best;
        return got;
    }

private:
    struct Hand {
        bool has = false;
        quest::Vec3 p;
        double t = -100;
        double at[kWaySamples] = {};
        quest::Vec3 v[kWaySamples];
        int next = 0, count = 0;
    };
    Hand m_hand[2];
};

// ---- 8. The blow on its way, for the game's side (game_events.cpp: its hit effect and the hurt's turn, during the game's
// step) and the frame's (the hit-stop, the haptics). Each frame before the step.
inline constexpr double kThrownFor = 0.8;     // s: a blow that lands this soon after the throw is that punch's (hit_stop.h)
inline constexpr double kContactFor = 0.30;   // s: a touch this recent is the blow's place and way
inline constexpr double kCueFor = 0.50;       // s: a prompt answered this recently gives its flash to the blow
inline constexpr float kSideScale = 0.17f;    // m: the touch's way out of him across his middle, as a distance (combat_contact.h kTorso)
struct BlowIn {
    bool allowed = false;          // the gate (allowed()) and any of the four options
    int hand = -1;                 // the hand that last struck (tasm2vr.cpp g_strike_hand), -1 none
    double thrown = -100;          // when
    float peak = 0;                // its stroke's peak so far, m/s
    bool way_known = false;
    quest::Vec3 way;               // its stroke's way at its fastest (StrokeWay), room
    CombatContact touch;           // the hand's last contact (cin: combat_contact.h), `on` false none
    double touch_at = -100;
    CombatCue cue;                 // the last prompt answered (cin: combat_cue.h), `on` false none
    double cue_at = -100;
    quest::Vec3 right{1, 0, 0};    // the player's right (room, level, unit)
    double now = 0;
    // Session 87 (combat_blow.h): the throw is the very one whose attack runs (`touch` then only its own stroke's, whenever it was),
    // and it is a counter or a finisher: a heavy blow
    bool mine = false;
    bool heavy = false;
};
struct Blow {
    bool on = false;
    int hand = -1;
    double thrown = -100;
    quest::Vec3 way;               // room, unit
    bool way_known = false;
    float speed = 0;
    int tier = kLight;
    bool heavy = false, circle = false, touched = false;
    int dummy = kDummyNone, burst = kBurstNone;
    int enemy = -1, stroke = 0;
};
inline Blow arm_blow(const BlowIn& in) {
    Blow b;
    if (!in.allowed) return b;
    const bool touch = in.touch.on && in.touch.hand >= 0 && in.touch.hand <= 1 && in.now - in.touch_at >= 0 &&
                       (in.mine ? in.touch.hand == in.hand : in.now - in.touch_at <= kContactFor);
    const bool thrown = in.hand >= 0 && in.hand <= 1 && in.now - in.thrown >= 0 && (in.mine || in.now - in.thrown < kThrownFor);
    if (!touch && !thrown) return b;
    b.on = true;
    b.hand = touch ? in.touch.hand : in.hand;
    b.thrown = thrown ? in.thrown : in.touch_at;
    const bool cue = in.cue.on && in.now - in.cue_at >= 0 && in.now - in.cue_at <= kCueFor;
    b.touched = touch && in.touch.by == kByTouch;
    b.circle = touch && in.touch.is_circle;
    b.heavy = b.circle || (in.mine && in.heavy) || (cue && in.cue.ok && (in.cue.kind == kCueCounter || in.cue.kind == kCueCircle));
    b.speed = std::max(thrown && b.hand == in.hand ? in.peak : 0.0f, touch ? in.touch.speed : 0.0f);
    if (!std::isfinite(b.speed)) b.speed = 0;
    b.tier = tier_of(b.speed, b.heavy);
    if (touch && contact::finite(in.touch.dir) && quest::length(in.touch.dir) > 0.5f) {
        b.way = in.touch.dir * (1.0f / quest::length(in.touch.dir));
        b.way_known = true;
    } else if (in.way_known && contact::finite(in.way) && quest::length(in.way) > 0.5f) {
        b.way = in.way * (1.0f / quest::length(in.way));
        b.way_known = true;
    }
    if (touch && in.touch.part != kPartNone) {
        const float side = contact::dot(in.touch.normal, in.right) * kSideScale;
        b.dummy = dummy_for(in.touch.part, side, b.hand);
    } else {
        b.dummy = dummy_by_hand(b.hand, b.way_known ? -b.way.y : 0.0f);
    }
    b.burst = burst_for(b.tier, b.circle, cue, in.cue.ok);
    b.enemy = touch ? in.touch.enemy : -1;
    b.stroke = touch ? in.touch.stroke : 0;
    return b;
}

// ---- 6. The drawn fist stops on the body (fist_stop). Tracking space, metres. begin(): the contact (the surface point, the way
// out of the body there, the fist's speed). offset(): what to add to the real hand's place this frame so the drawn hand stays
// on the surface (the part of the real hand past it taken back), plus a small kick back out, for kStopHold, then eased back to
// nothing over kStopEase; never more than kStopMost (a hand far through: the drawn one leaves the body as it eases).
inline constexpr double kStopHold = 0.07;   // s: about five frames at 72 Hz
inline constexpr double kStopEase = 0.15;   // s
inline constexpr float kStopMost = 0.20f;   // m
inline constexpr float kKickLeast = 0.008f, kKickPerSpeed = 0.004f, kKickMost = 0.025f;  // m, m per m/s
class FistStop {
public:
    // (`fist`: the fist's size round the grip, combat_contact.h kFist: the real grip comes no nearer the surface than that)
    void begin(const quest::Vec3& point, const quest::Vec3& normal, float speed, double now, float fist = contact::kFist) {
        const float l = quest::length(normal);
        if (!(l > 0.5f && l < 2.0f) || !contact::finite(point)) return;
        m_p = point;
        m_n = normal * (1.0f / l);
        m_kick = std::clamp(kKickLeast + kKickPerSpeed * (std::isfinite(speed) ? speed : 0.0f), kKickLeast, kKickMost);
        m_fist = std::isfinite(fist) ? std::clamp(fist, 0.0f, 0.10f) : 0.0f;
        m_at = now;
        m_on = true;
        m_count++;
    }
    bool active(double now) const { return m_on && now - m_at >= 0 && now - m_at < kStopHold + kStopEase; }
    float weight(double now) const {
        if (!active(now)) return 0;
        const double t = now - m_at;
        if (t <= kStopHold) return 1;
        const float u = static_cast<float>((t - kStopHold) / kStopEase);
        return 1.0f - u * u * (3.0f - 2.0f * u);
    }
    quest::Vec3 offset(const quest::Vec3& real, double now) {
        if (!active(now)) {
            m_on = false;
            return {0, 0, 0};
        }
        const float w = weight(now);
        const float past = contact::dot(m_p - real, m_n) + m_fist;  // > 0: the real fist is inside him
        const float t = static_cast<float>((now - m_at) / (kStopHold + kStopEase));
        const float push = std::max(0.0f, past) + m_kick * (1.0f - t);
        quest::Vec3 off = m_n * (push * w);
        const float l = quest::length(off);
        if (l > kStopMost) off = off * (kStopMost / l);
        return off;
    }
    void clear() { m_on = false; }
    long count() const { return m_count; }

private:
    bool m_on = false;
    quest::Vec3 m_p, m_n;
    float m_kick = 0, m_fist = 0;
    double m_at = -10;
    long m_count = 0;
};

}  // namespace tvr::combat_feel
