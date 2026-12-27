// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.6): the game's swipe quick-time events, answered by the right stick, a hand or the body.
//
// The game puts a big arrow up (lightning to get out of the way of, a thing thrown, a boss's blow that comes from one side:
// the dodge with a side to it) and waits for a swipe that way: on a touchscreen a finger's, on a pad the RIGHT STICK's
// (0x3b298c, 0x3b2804: more than 0.7 to the arrow's side from a stick that was at rest; ten in a row in one fight). First
// person has that stick turn his view and the game's camera follow his eyes, so until 0.6.5 none of them could be answered.
// While such an arrow is up, and at no other moment (QteSeen, read from the game: game_events.h hud_qte), this gives the
// game that stick alone:
//  - the right stick pushed to a side: that side, whole and clean (the game takes the side of a push from its first few
//    pixels), let go again in between as the game wants it;
//  - a hand, open or a fist, swept the way the arrow points (as he sees it): the same;
//  - his body thrown that way (a quick lean to a side, a duck for an arrow down): the same.
// A hand or a lean the other way is nothing (the stick's other sides go to the game as they are: no harm there, 0x3b2804).
// Plain math on the frame's poses, no game and no headset in it (tests/motion_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "xr.h"

namespace tvr {

// The sides, by the game's own numbers (its arrow's: widget +0x4c).
enum QteSide : int { kQteNone = -1, kQteDown = 0, kQteUp = 1, kQteRight = 2, kQteLeft = 3 };

// Which swipe is up (the game's controller +0x234).
constexpr int kQteSwipe = 0x0e;   // one swipe
constexpr int kQteSwipes = 0x12;  // ten, right and left in turn

// What the game shows this frame (game_events.h hud_qte).
struct QteSeen {
    int swipe = 0;        // 0 none, kQteSwipe, kQteSwipes
    int side = kQteNone;  // the arrow's
    bool over = false;    // 1.0.1 (item 60): answered or failed (+0x2e, +0x2f, +0x30), still shown
    bool alone = true;    // ... the right stick is its alone (QteAlone); not: it is still answered, and the stick is his as well
    std::uint32_t clock = 0;  // its own time so far (+0x40): the game adds each step's, slowed (0x5514f4, 0x555208): it moves while it lives
};
// 1.0.1 (item 60): what is read of an arrow in one word (QteAlone). Its 10 s are the game's slowed ones: Rhino's, at 20 %, 50 s of his.
inline std::uint32_t arrow_seen(const QteSeen& s) { return (s.clock * 16777619u) ^ static_cast<std::uint32_t>(s.side + 1); }

// 1.0.1 (item 60; a player at the first boss: "it doesn't wanna register the buttons or joysticks and at one point the webs
// stopped working"): while a quick-time event is up his hands, triggers and sticks are its alone. The game leaves one shown (+0x2c)
// after it is answered or failed until its last clip has played (0x553090), and for good where nothing steps the HUD on (a
// fight lost and begun again, a scene cut in). So it has them alone only while it lives: `seen`, what is read of it (which
// circle, its frame, its bars), changes; `limit` seconds without a change, or kQteOverKeeps after it is over, and his hands, webs,
// blows and sticks are his again. It is still answered then (his trigger does both), and one that moves on has them again.
constexpr double kQteOverKeeps = 0.8;
constexpr double kQteStillTaps = 4.0;    // the circles (each 2.1 s, its clip's frames read), the tap-fast gauges
constexpr double kQteStillBars = 12.0;   // the pull bars (5 s of the game's own clock), the shoot bar (its marker 2 s a way)
constexpr double kQteStillArrow = 20.0;  // a swipe arrow whose clock stands (an enemy's blow's has none: up as long as the warning)
class QteAlone {
public:
    bool step(int kind, std::uint32_t seen, bool over, double limit, double clock) {
        // (its own seconds, of the frames that came: the Quest menu open for a minute or a long hitch is no widget standing still)
        const double now = m_now += m_clock < 0 ? 0.0 : std::clamp(clock - m_clock, 0.0, 0.1);
        m_clock = clock;
        if (kind != m_kind || seen != m_seen) {
            m_moved = now;
            if (kind != m_kind || !over) m_over = -1;
        }
        m_kind = kind;
        m_seen = seen;
        if (over && m_over < 0) m_over = now;
        if (!over) m_over = -1;
        m_let = kind != 0 && ((over && now - m_over > kQteOverKeeps) || now - m_moved > limit);
        return !m_let;
    }
    bool let_go() const { return m_let; }  // (up, and his hands are his own beside it)
    bool over() const { return m_over >= 0; }

private:
    int m_kind = 0;
    std::uint32_t m_seen = 0;
    double m_moved = 0, m_over = -1, m_now = 0, m_clock = -1;
    bool m_let = false;
};

constexpr float kSwipeStickOn = 0.60f;   // the stick past its dead zone: this far over is a push ...
constexpr float kSwipeStickOff = 0.35f;  // ... until it is back under this
constexpr float kSwipeSpeed = 1.2f;      // m/s of a hand towards the arrow's side ...
constexpr float kSwipeTravel = 0.15f;    // ... over this many metres
constexpr float kSwipeShare = 0.70f;     // ... with this much of its speed that way
constexpr double kSwipeHold = 0.30;      // a swept push stays this long (the fight asks for it a few steps after the arrow) ...
constexpr double kSwipeHoldTen = 0.12;   // ... where ten are asked: short
constexpr double kSwipeRest = 0.07;      // the stick at rest between two pushes, and as the arrow comes up: two steps of the game
constexpr double kSwipeWaits = 0.40;     // a sweep made while another push is still out is given after it, or after this not at all
constexpr double kSwipeCounts = 0.50;    // the arrow gone (or turned) this soon after a push: it counted
constexpr double kSwipeLongest = 90.0;   // an arrow no game leaves up this long (its longest is 15 s of the game's own clock, which
                                         // runs slow at times): the stick is his again

struct SwipeHand {
    bool valid = false;
    quest::Vec3 vel;  // m/s, tracking
};

struct SwipeIn {
    QteSeen seen;         // (swipe 0 in a menu)
    bool by_hand = false;  // the hands count (option gestures)
    bool by_body = false;  // the body does (option head_dodge)
    float stick_x = 0, stick_y = 0;  // the right stick past its dead zone, y up
    SwipeHand hand[2];
    quest::Vec3 body;     // the neck's speed, m/s
    float lean_side = 1.1f, lean_down = 1.05f;  // how fast a lean, a duck (the dodge's: motion.cpp)
    quest::Vec3 right{1, 0, 0};  // his right as he faces, level, unit
    double now = 0;
    float dt = 1.0f / 72.0f;
};

struct SwipeOut {
    bool up = false;      // the arrow is up: the right stick is the game's alone, the view does not turn by it
    bool came = false;    // ... and has just come up
    int push = kQteNone;  // the side the game's stick is pushed to now
    bool swept[2] = {false, false};  // a swipe of this hand counted as one, this frame
    bool leaned = false;  // ... the body's did
    bool along[2] = {false, false};  // the hand is moving the arrow's way: no punch and no palm push of it
    bool pushed = false;  // a push began
    bool counted = false;  // the game took it (the arrow gone or turned the other way soon after a push)
};

// The game's stick for a push to that side (codes 5 and 6: x right, y DOWN).
inline void qte_stick(int side, double& x, double& y) {
    x = side == kQteRight ? 1.0 : side == kQteLeft ? -1.0 : 0.0;
    y = side == kQteDown ? 1.0 : side == kQteUp ? -1.0 : 0.0;
}

class SwipeQte {
public:
    SwipeOut frame(const SwipeIn& in) {
        SwipeOut out;
        int kind = in.seen.swipe == kQteSwipe || in.seen.swipe == kQteSwipes ? in.seen.swipe : 0;
        if (kind == 0) m_since = -1;
        else if (m_since < 0 || (in.seen.alone && m_let)) m_since = in.now;  // (1.0.1: one let go that lives again is a new one)
        m_let = kind != 0 && !in.seen.alone;
        if (kind != 0 && in.now - m_since > kSwipeLongest) kind = 0;
        const double since = m_since;
        const bool let = m_let;
        const int arrow = in.seen.side >= kQteDown && in.seen.side <= kQteLeft ? in.seen.side : kQteNone;
        out.counted = m_kind != 0 && (kind == 0 || (arrow != m_arrow && kind == kQteSwipes)) && in.now - m_pushed_at < kSwipeCounts;
        if (kind == 0) {
            const bool counted = out.counted;
            *this = SwipeQte{};
            m_since = since, m_let = let;
            out.counted = counted;
            return out;
        }
        out.up = true;
        const float deflect = std::max(std::fabs(in.stick_x), std::fabs(in.stick_y));
        if (kind != m_kind) {  // it comes up: the game's stick at rest first, whatever was pushed until now
            *this = SwipeQte{};
            m_since = since, m_let = let;
            m_kind = kind;
            out.came = true;
            m_rest_until = in.now + kSwipeRest;
            m_stale = deflect >= kSwipeStickOff;
        }
        if (arrow != m_arrow) {
            m_arrow = arrow;
            m_travel[0] = m_travel[1] = 0;
            m_wait[0] = m_wait[1] = m_wait_body = false;
            m_swept = kQteNone;
        }
        // the stick: its larger way, once over kSwipeStickOn, until it is back. One already pushed as the arrow came up (he
        // was turning) counts only if it is the arrow's side: otherwise it has to come back first
        if (deflect < kSwipeStickOff) m_stale = false;
        if (m_stick != kQteNone && toward(m_stick, in.stick_x, in.stick_y) < kSwipeStickOff) m_stick = kQteNone;
        if (m_stick == kQteNone && deflect >= kSwipeStickOn) {
            m_stick = std::fabs(in.stick_x) >= std::fabs(in.stick_y) ? (in.stick_x > 0 ? kQteRight : kQteLeft)
                                                                     : (in.stick_y > 0 ? kQteUp : kQteDown);
        }
        int want = m_stale && m_stick != arrow ? kQteNone : m_stick;
        // the hands and the body: the arrow's side only
        if (arrow != kQteNone) {
            for (int h = 0; h < 2; h++) {
                const SwipeHand& t = in.hand[h];
                if (!in.by_hand || !t.valid) {
                    m_travel[h] = 0;
                    continue;
                }
                const float speed = quest::length(t.vel);
                const float along = toward(arrow, t.vel.x * in.right.x + t.vel.z * in.right.z, t.vel.y);
                const bool sweeping = along >= kSwipeShare * speed && along >= 0.6f;
                out.along[h] = sweeping;
                if (along < 0.3f) m_wait[h] = false;
                if (!sweeping || m_wait[h]) {
                    m_travel[h] = 0;
                    continue;
                }
                m_travel[h] += along * in.dt;
                if (m_travel[h] >= kSwipeTravel && along >= kSwipeSpeed) {
                    m_travel[h] = 0;
                    m_wait[h] = true;  // (this hand's next one begins afresh)
                    m_swept = arrow;
                    m_swept_at = in.now;
                    out.swept[h] = true;
                }
            }
            const float lean = arrow == kQteUp ? 0.0f : toward(arrow, in.body.x * in.right.x + in.body.z * in.right.z, in.body.y);
            if (lean < 0.3f) m_wait_body = false;
            if (in.by_body && !m_wait_body && lean > (arrow == kQteDown ? in.lean_down : in.lean_side)) {
                m_wait_body = true;
                m_swept = arrow;
                m_swept_at = in.now;
                out.leaned = true;
            }
        }
        // out: one side at a time, the stick at rest before each
        if (in.now - m_swept_at > kSwipeWaits) m_swept = kQteNone;
        if (m_push != kQteNone && m_by_sweep) {
            if (in.now < m_hold_until) want = m_push;
            else if (want == kQteNone || want == m_push) want = kQteNone;
        } else if (want == kQteNone) {
            want = m_swept;
        }
        if (want != m_push && m_push != kQteNone) {
            m_push = kQteNone;
            m_by_sweep = false;
            m_rest_until = in.now + kSwipeRest;
        } else if (m_push == kQteNone && want != kQteNone && in.now >= m_rest_until) {
            m_push = want;
            m_by_sweep = want == m_swept && want != m_stick;
            m_hold_until = in.now + (kind == kQteSwipes ? kSwipeHoldTen : kSwipeHold);
            m_swept = kQteNone;
            m_pushed_at = in.now;
            out.pushed = true;
        }
        out.push = m_push;
        return out;
    }

private:
    // How far (x right, y up) goes to that side.
    static float toward(int side, float x, float y) {
        return side == kQteRight ? x : side == kQteLeft ? -x : side == kQteUp ? y : side == kQteDown ? -y : 0.0f;
    }
    int m_kind = 0, m_arrow = kQteNone;
    double m_since = -1;          // when the arrow came up (-1: none is)
    bool m_let = false;           // ... let go last frame (QteAlone)
    int m_stick = kQteNone;       // the side the stick is pushed to
    bool m_stale = false;         // ... since before the arrow came up
    float m_travel[2] = {0, 0};   // each hand's sweep so far, metres
    bool m_wait[2] = {false, false}, m_wait_body = false;  // it has counted: until it slows
    int m_swept = kQteNone;       // a sweep waiting to be given to the game, since
    double m_swept_at = -10;
    int m_push = kQteNone;        // what the game's stick is pushed to
    bool m_by_sweep = false;      // ... for a sweep, until
    double m_hold_until = 0, m_rest_until = 0;
    double m_pushed_at = -10;
};

// ---------------------------------------------------------------------------------------------------------------------
// 0.6.6 the game's TAP CIRCLES, PULL BARS and SHOOT BAR (session 36, proven in the game's code; file addresses):
//  - widget 30 (QTE_16): circles one at a time, left, right, left... (+0xd4 odd: the left one), as many as the script asks
//    (Electro, MainMission002: six); widget 31 (QTE_17): both circles at once, the second within 500 ms of real time;
//    widget 15 (the tap group, ShowQuestQTE: MainMission001, the car chases, ...): 1 to 4 circles, one more a second, at
//    random places of six; widget 25 (QTE_13, ShowPullQTE: pulling a car, a light): two bars, ten presses a side fill one;
//    widget 24 (QTE_11, ShowShootQTE: the bombs): a marker runs along a bar, press as it is in the blue.
//  - On a pad only L1 (code 11, the LEFT circle or bar) and R1 (code 12, the RIGHT one) answer the circles and bars
//    (0x3d328c: a made-up touch at that circle); A answers the shoot bar (0x3b32e8). Until 0.6.5 the port sent L1 never.
//  - A circle's clock is its animation (30 frames a second): a press in its first frames (level1 .. level2, 0.03-0.37 s)
//    is a FAIL, from level2 to level4 (0.37-1.87 s) good, at level4 it fails by itself.
// While one of them is up, and at no other moment (TapSeen, read from the game: game_events.h hud_taps):
//  - a quick jab of a hand toward it (open or a fist), or the trigger of that hand: the circle on THAT hand's side
//    (a circle of the tap group in the middle: either hand); a jab before the circle's good window is held and given
//    the moment the window opens, never before it; a hand that has no circle on its side gives nothing;
//  - the bars: that hand pulled back toward the body (or its trigger): one press of that side each;
//  - the shoot bar: a trigger of either hand (and A, as the game's A then);
//  - the right stick's click held (the game's R1 as before) is the right hand's request, never a second press.
// Plain math, no game and no headset in it (tests/motion_test.cpp plays the game's own reading of every one of them).

enum TapKind : int { kTapNone = 0, kTapGroup = 15, kTapShoot = 24, kTapPull = 25, kTapTurns = 30, kTapBoth = 31 };

// What a press of one side's button (L1 left, R1 right) would land on now, as the game routes it.
struct TapTarget {
    bool due = false;        // something the game waits for (a circle shown and not answered, a bar not full)
    bool busy = false;       // the press would land on a circle already answered and still shown: not now
    std::uint32_t id = 0;    // which circle (another one: another id)
    int frame = -1;          // its animation's frame now (-1: not readable)
    int open = 11, close = 56;  // its level2 (the good window opens) and level4 (the window ends: a fail from there)
    float x = -1;            // where it is on the interface's stage (0..1136; -1 not known): which hand may answer it
    int bar = 0;             // (the pull bars: how full, 0..100)
};

struct TapSeen {
    int kind = kTapNone;
    TapTarget side[2];       // 0: L1 (the left), 1: R1 (the right)
    bool done = false;       // the game says it is answered (all of it)
    bool failed = false;     // ... or failed
    bool shoot_in = false;   // the shoot bar: its marker in the blue now
    bool alone = true;       // 1.0.1 (item 60): his hands and triggers are its alone (QteAlone); not: his own as well
};

// 1.0.1 (item 60): all that is read of it in one word (QteAlone: whether it still moves), and how long it may stand still.
inline std::uint32_t taps_seen(const TapSeen& s) {
    std::uint32_t v = 2166136261u;
    const auto add = [&](std::uint32_t x) { v = (v ^ x) * 16777619u; };
    add((s.done ? 1u : 0u) | (s.failed ? 2u : 0u) | (s.shoot_in ? 4u : 0u));
    for (const TapTarget& t : s.side) {
        add((t.due ? 1u : 0u) | (t.busy ? 2u : 0u));
        add(t.id);
        add(static_cast<std::uint32_t>(t.frame));
        add(static_cast<std::uint32_t>(t.bar));
    }
    return v;
}
inline double taps_still(int kind) { return kind == kTapPull || kind == kTapShoot ? kQteStillBars : kQteStillTaps; }

constexpr float kTapStageMiddle = 568.0f;  // the interface's stage is 1136 wide
constexpr float kTapMiddleBand = 100.0f;   // a circle this near the middle: either hand
constexpr float kTapJabSpeed = 1.0f;       // m/s of a hand toward where he looks ...
constexpr float kTapJabTravel = 0.08f;     // ... over this many metres
constexpr float kTapShare = 0.6f;          // ... with this much of its speed that way (a pull: the other way)
constexpr float kTapPullSpeed = 0.9f;
constexpr float kTapPullTravel = 0.08f;
constexpr float kTapTrigOn = 0.55f, kTapTrigOff = 0.30f;
constexpr double kTapPress = 0.09;         // a press is held this long, and let go this long before the next one
constexpr double kTapRest = 0.09;
constexpr int kTapCloseMargin = 3;         // no press in a circle's last frames before level4 (it may land after it)
constexpr int kTapPairFrames = 6;          // both circles (widget 31): one hand's tap waits for the other's until this near its end
constexpr double kTapOpenTime = 0.60;      // a circle whose frame cannot be read: its window by the port's own clock
constexpr double kTapCloseTime = 1.60;
constexpr double kTapWantLife = 2.0;       // a jab before its circle's window waits for it this long at most
constexpr double kTapAhead = 0.35;         // a jab for a side with no circle yet: for the next one that comes this soon
constexpr double kTapTook = 0.8;           // the game took a press: its circle gone or answered this soon after it
constexpr int kTapQueue = 3;               // pulls waiting to be pressed, a side
constexpr double kTapLongest = 120.0;      // no widget stays up this long: the buttons are his again

struct TapHand {
    bool valid = false;
    quest::Vec3 pos, vel;  // tracking, m and m/s
    float trigger = 0;
};

struct TapIn {
    TapSeen seen;           // (kind 0 in a menu)
    bool by_hand = true;    // the jabs and pulls count (option gestures; the triggers always do)
    TapHand hand[2];
    quest::Vec3 fwd{0, 0, -1};  // where he looks, level, unit
    bool stick_click = false;   // the right stick's click as the game's (held 0.2 s alone): the right hand's request
    double now = 0;
    float dt = 1.0f / 72.0f;
};

struct TapOut {
    bool up = false;          // one is up: L1 and R1 are its alone; the hands' gestures and triggers are its alone
    bool came = false;        // ... and has just come up (the hint)
    int kind = kTapNone;
    bool press[2] = {false, false};  // L1, R1 down for the game now
    bool a = false;           // A down for the game now (the shoot bar)
    bool asked[2] = {false, false};  // this hand's jab / pull / trigger counted as a request this frame
    bool pressed[2] = {false, false};  // a press of that side began this frame
    bool opened[2] = {false, false};   // a circle of that side has just opened its good window: a tick in that hand
    bool took[2] = {false, false};     // the game took that side's press: a thump in that hand
    bool shoot_in = false;    // the shoot bar's marker has just come into the blue: a tick in both hands
};

class TapQte {
public:
    TapOut frame(const TapIn& in) {
        TapOut out;
        int kind = in.seen.kind;
        if (kind != kTapGroup && kind != kTapShoot && kind != kTapPull && kind != kTapTurns && kind != kTapBoth) kind = kTapNone;
        if (kind != m_kind) {
            const double since = kind != kTapNone ? in.now : -1;
            *this = TapQte{};
            m_kind = kind;
            m_since = since;
            out.came = kind != kTapNone;
            for (int h = 0; h < 2; h++) m_trig_was[h] = in.hand[h].trigger > kTapTrigOff;  // (one held already: not a request)
            m_click_was = in.stick_click;
        }
        if (in.seen.alone && m_let) m_since = in.now;  // (1.0.1: one let go that lives again is a new one)
        m_let = kind != kTapNone && !in.seen.alone;
        if (kind == kTapNone || in.now - m_since > kTapLongest) {
            m_click_was = in.stick_click;
            return out;
        }
        out.up = true;
        out.kind = kind;
        const TapSeen& s = in.seen;
        // each hand: a jab toward where he looks, a pull back, a trigger (fresh)
        for (int h = 0; h < 2; h++) {
            const TapHand& t = in.hand[h];
            bool jab = false, pull = false;
            if (in.by_hand && t.valid) {
                const float speed = quest::length(t.vel);
                const float ahead = t.vel.x * in.fwd.x + t.vel.y * in.fwd.y + t.vel.z * in.fwd.z;
                if (ahead < 0.4f) m_jab_wait[h] = false;
                if (-ahead < 0.4f) m_pull_wait[h] = false;
                m_jab[h] = ahead >= kTapShare * speed && ahead >= 0.5f && !m_jab_wait[h] ? m_jab[h] + ahead * in.dt : 0.0f;
                m_pull[h] = -ahead >= kTapShare * speed && -ahead >= 0.5f && !m_pull_wait[h] ? m_pull[h] - ahead * in.dt : 0.0f;
                if (m_jab[h] >= kTapJabTravel && ahead >= kTapJabSpeed) {
                    jab = true;
                    m_jab[h] = 0;
                    m_jab_wait[h] = true;
                }
                if (m_pull[h] >= kTapPullTravel && -ahead >= kTapPullSpeed) {
                    pull = true;
                    m_pull[h] = 0;
                    m_pull_wait[h] = true;
                }
            } else {
                m_jab[h] = m_pull[h] = 0;
            }
            const bool trig_on = m_trig_was[h] ? t.trigger > kTapTrigOff : t.trigger > kTapTrigOn;
            const bool trig = trig_on && !m_trig_was[h];
            m_trig_was[h] = trig_on;
            const bool ask = kind == kTapPull ? pull || trig : kind == kTapShoot ? trig : jab || trig;
            if (!ask) continue;
            out.asked[h] = true;
            if (kind == kTapShoot) {
                m_shoot_want = true;
            } else if (kind == kTapPull) {
                m_queue[h] = std::min(m_queue[h] + 1, kTapQueue);
            } else {
                want(pick(h, s), s, in.now);
            }
        }
        // the right stick's click (the game's R1 until 0.6.5): the right side's request, once a click
        if (in.stick_click && !m_click_was && kind != kTapShoot) {
            if (kind == kTapPull) m_queue[1] = std::min(m_queue[1] + 1, kTapQueue);
            else want(1, s, in.now);
        }
        m_click_was = in.stick_click;
        // the buttons: each press held kTapPress, let go kTapRest
        bool ready[2] = {false, false}, late[2] = {false, false};
        for (int side = 0; side < 2; side++) {
            const TapTarget& g = s.side[side];
            if (m_on[side] && in.now >= m_on_until[side]) {
                m_on[side] = false;
                m_rest_until[side] = in.now + kTapRest;
            }
            if (kind == kTapPull || kind == kTapShoot) {
                if (kind == kTapPull && !m_on[side] && in.now >= m_rest_until[side] && m_queue[side] > 0 && g.due) {
                    m_queue[side]--;
                    start(side, in.now, out);
                }
                if (kind == kTapPull && !g.due) m_queue[side] = 0;
                continue;
            }
            // a circle: its window by its frame (or, unreadable, by the port's clock since it came)
            if (g.due && g.id != m_seen_id[side]) {
                m_seen_id[side] = g.id;
                m_seen_at[side] = in.now;
                if (m_want_id[side] == 0 && m_want_at[side] > -1 && in.now - m_want_at[side] <= kTapAhead) m_want_id[side] = g.id;
            }
            const double age = in.now - m_seen_at[side];
            const bool open_now = g.due && window(g, age) > 0;
            if (open_now && m_open_id[side] != g.id) {
                m_open_id[side] = g.id;
                out.opened[side] = true;
            }
            if (m_want_at[side] > -1 && (in.now - m_want_at[side] > kTapWantLife || (m_want_id[side] != 0 && g.id != m_want_id[side]) ||
                                         (m_want_id[side] != 0 && g.due && window(g, age) < 0) ||
                                         (m_want_id[side] == 0 && in.now - m_want_at[side] > kTapAhead))) {
                m_want_at[side] = -10;
                m_want_id[side] = 0;
            }
            ready[side] = !m_on[side] && in.now >= m_rest_until[side] && m_want_id[side] != 0 && g.id == m_want_id[side] && open_now &&
                          !g.busy && g.id != m_pressed_id[side];
            late[side] = g.due && late_in(g, age);
        }
        for (int side = 0; side < 2 && kind != kTapPull && kind != kTapShoot; side++) {
            const TapTarget& g = s.side[side];
            // both circles at once (widget 31: the second within 500 ms of the first, real time): one hand's tap waits for the
            // other's, and the two go to the game in the same frame; alone only as its window is about to end
            const TapTarget& o = s.side[1 - side];
            const bool other_open = o.due && o.id != m_pressed_id[1 - side];
            if (ready[side] && kind == kTapBoth && other_open && !ready[1 - side] && !late[side]) ready[side] = false;
            if (ready[side]) {
                m_want_at[side] = -10;
                m_want_id[side] = 0;
                m_pressed_id[side] = g.id;
                m_pressed_at[side] = in.now;
                start(side, in.now, out);
            }
            // taken: its circle answered (gone, or the next one up) soon after the press, and not failed
            if (m_pressed_id[side] != 0 && m_pressed_at[side] > -1 && (!g.due || g.id != m_pressed_id[side])) {
                if (in.now - m_pressed_at[side] <= kTapTook && !s.failed) out.took[side] = true;
                m_pressed_at[side] = -10;
            }
        }
        // the bars: the game took a press when the bar moved (the port sees it full at the end: both thump then)
        if (kind == kTapPull && s.done && !m_done) out.took[0] = out.took[1] = true;
        // the shoot bar: A for a trigger, once; a tick as the marker comes into the blue
        if (kind == kTapShoot) {
            if (s.shoot_in && !m_shoot_in) out.shoot_in = true;
            m_shoot_in = s.shoot_in;
            if (m_a_on && in.now >= m_a_until) {
                m_a_on = false;
                m_a_rest = in.now + kTapRest;
            }
            if (m_shoot_want && !m_a_on && in.now >= m_a_rest && s.side[0].due) {
                m_shoot_want = false;
                m_a_on = true;
                m_a_until = in.now + kTapPress;
                m_a_at = in.now;
            }
            if (!s.side[0].due) m_shoot_want = false;
            if (s.done && !m_done && in.now - m_a_at <= kTapTook) out.took[0] = out.took[1] = true;
            out.a = m_a_on;
        }
        m_done = s.done;
        out.press[0] = m_on[0];
        out.press[1] = m_on[1];
        return out;
    }

    // Which side a hand's request goes to: its own, or (the tap group) the other side's circle when that one is in the middle
    // and its own side has none; -1: none (a hand that has no circle on its side gives nothing).
    static int pick(int hand, const TapSeen& s) {
        const auto reach = [&](int side) {
            const TapTarget& g = s.side[side];
            if (!g.due && !g.busy) return false;
            if (s.kind != kTapGroup || g.x < 0) return side == hand;
            return hand == 0 ? g.x < kTapStageMiddle + kTapMiddleBand : g.x > kTapStageMiddle - kTapMiddleBand;
        };
        const bool own = reach(hand), other = reach(1 - hand);
        if (own && other && s.kind == kTapGroup) {  // both in reach: the one more to this hand's side
            const float a = s.side[hand].x, b = s.side[1 - hand].x;
            if (a >= 0 && b >= 0 && (hand == 0 ? b < a : b > a)) return 1 - hand;
            return hand;
        }
        if (own) return hand;
        if (other) return 1 - hand;
        // nothing on this side yet: its next circle, if one comes soon (widgets 30 and 31: never the other side's)
        return s.kind == kTapGroup ? -1 : hand;
    }

private:
    // >0 within the good window, 0 before it, <0 past it (its last frames included)
    static int window(const TapTarget& g, double age) {
        if (g.frame >= 0) {
            if (g.frame < g.open) return 0;
            return g.frame <= g.close - kTapCloseMargin ? 1 : -1;
        }
        if (age < kTapOpenTime) return 0;
        return age <= kTapCloseTime ? 1 : -1;
    }
    // its window ends within kTapPairFrames (a tap waiting for the other hand's goes alone then)
    static bool late_in(const TapTarget& g, double age) {
        if (g.frame >= 0) return g.frame >= g.close - kTapCloseMargin - kTapPairFrames;
        return age >= kTapCloseTime - kTapPairFrames / 30.0;
    }
    // a request for that side: for its circle now (one not pressed yet), or else the next one of that side
    void want(int side, const TapSeen& s, double now) {
        if (side < 0) return;
        const TapTarget& g = s.side[side];
        m_want_at[side] = now;
        m_want_id[side] = g.due && g.id != 0 && g.id != m_pressed_id[side] ? g.id : 0;
    }
    void start(int side, double now, TapOut& out) {
        m_on[side] = true;
        m_on_until[side] = now + kTapPress;
        out.pressed[side] = true;
    }
    int m_kind = kTapNone;
    double m_since = -1;
    bool m_let = false;  // (let go last frame: QteAlone)
    float m_jab[2] = {0, 0}, m_pull[2] = {0, 0};
    bool m_jab_wait[2] = {false, false}, m_pull_wait[2] = {false, false};
    bool m_trig_was[2] = {false, false};
    bool m_click_was = false;
    bool m_on[2] = {false, false};
    double m_on_until[2] = {0, 0}, m_rest_until[2] = {0, 0};
    int m_queue[2] = {0, 0};
    std::uint32_t m_seen_id[2] = {0, 0};   // the circle of that side, since when (the port's clock)
    double m_seen_at[2] = {0, 0};
    std::uint32_t m_open_id[2] = {0, 0};   // ... its window opened (told once)
    std::uint32_t m_want_id[2] = {0, 0};   // a request waiting for this circle (0: the next one of that side)
    double m_want_at[2] = {-10, -10};
    std::uint32_t m_pressed_id[2] = {0, 0};  // pressed for this circle (never twice), when
    double m_pressed_at[2] = {-10, -10};
    bool m_done = false;
    bool m_shoot_want = false, m_shoot_in = false;
    bool m_a_on = false;
    double m_a_until = 0, m_a_rest = 0, m_a_at = -10;
};

// 1.0.1 (item 39): the game's tap-fast mash up now (a takedown's: the X_icon_TapFast clip it shows): one of its FINISHMOVETAP
// widgets 12, 13, 14 of the HUD manager [0x134fa98] (made at 0x1ee5cc, 0x1ee59c, 0x1ee56c) shown (+0x2c). The very test the
// game's X makes before it gives them its press (0x3b2fac: 12, else 13, else 14; their buttons +0x1b8, +0x194, +0x16c); each
// press the widget sees adds 30 to its gauge +0x38 (0x55af68), 100 = done (0x55b388): 4 presses. `word` and `byte` read the
// game's memory (0 where nothing is), `bias` the game's load bias for the manager's address. 0: none up, else its number
// (`gauge`: how full it is).
template <class Word, class Byte>
inline int tap_fast_widget(Word&& word, Byte&& byte, std::uint32_t bias, int* gauge = nullptr) {
    const std::uint32_t mgr = word(0x134fa98u + bias);
    const std::uint32_t list = mgr != 0 ? word(mgr) : 0;
    if (list == 0) return 0;
    for (int i = 12; i <= 14; i++) {
        const std::uint32_t w = word(list + 4u * static_cast<std::uint32_t>(i));
        if (w == 0 || byte(w + 0x2cu) == 0) continue;
        if (gauge != nullptr) *gauge = static_cast<int>(word(w + 0x38u));
        return i;
    }
    return 0;
}

}  // namespace tvr
