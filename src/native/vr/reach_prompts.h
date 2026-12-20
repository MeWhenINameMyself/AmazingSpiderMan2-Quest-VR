// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.5): two gestures that stand for the game's A button where the game itself shows it, and nowhere else
// (the pad's A goes on working as ever):
//  - the reach (option reach_prompts): Interact or Survey shown (talk, help, look): one open hand reached out ahead and held
//    there a moment; Manual shown (lift, pull, carry, disarm): both open hands out together;
//  - the slingshot (option slingshot): Action shown (only the Web Catapult's launch points show it): both fists out ahead,
//    together, pulled back to the chest quickly and opened.
// Which button A presses is the game's own choice (0x3b32e8: the first one shown, in a_target's order): a gesture answers
// that one or nothing. Both options are on by default, so the rules are strict (tests/motion_test.cpp plays the wrong ones):
// a reach is an OPEN hand that came from near the body since the button came up (or at most 0.5 s before), goes ahead where
// he faces, at the height of the chest, points ahead, and keeps still there for a whole wait while that same button shows
// (another one in its place starts the wait again); it presses once, then the hand must come back. Whatever breaks the
// calm (a fight, the air, a web, a wall, a menu: Calm below, the caller's word) sends both hands back to the start.
// Plain math on the frame's poses, no game and no headset in it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "xr.h"

namespace tvr {

// The HUD buttons the pad's A presses (the game's BtnType), by their bits in hud_a_buttons' mask.
enum PromptButton : int {
    kPromptInteract = 0,
    kPromptSurvey = 2,
    kPromptManual = 3,
    kPromptAction = 6,
    kPromptFinisher = 18,
};

// Which of the shown buttons A presses: the first in the game's own order (0x3b32e8), -1 none.
inline int a_target(std::uint32_t mask) {
    for (const int i : {2, 3, 18, 0, 1, 4, 6, 9, 14, 17}) {
        if ((mask >> i) & 1u) return i;
    }
    return -1;
}

// Metres are from the neck the head turns about (quest::neck_of), along the head's level forward and up.
constexpr float kReachAhead = 0.45f;   // the hand this far ahead: an arm held out (elbows bent in the lap or at the sides end
                                       // at about 0.40, and lower)
constexpr float kReachAbove = -0.05f;  // no higher than this (a hand raised to greet or to aim a web is higher) ...
constexpr float kReachBelow = -0.35f;  // ... and no lower (a hand in the lap or hanging is)
constexpr float kReachAside = 0.35f;   // and this near the middle, where he faces
constexpr float kReachSlack = 0.03f;   // once there it may waver this much
constexpr float kReachRearm = 0.08f;   // a hand this far short of the place (behind it, below it, or the two added) is back; not one
                                       // held out to the side (session 35: his head turned to an arm on the sofa's back pressed A)
constexpr float kReachOut = 0.05f;     // the hand itself has gone this far out from there (session 35: not he, ducking or leaning
                                       // back while it lay on a table) ...
constexpr double kReachWay = 3.0;      // ... and was this long on its way at most (an arm out for longer is resting there)
constexpr float kReachStill = 0.35f;   // m/s against the neck
constexpr float kReachPointUp = 0.50f;     // its aim no steeper up than 30 degrees (a web aimed at a roof, a palm held up) ...
constexpr float kReachPointAhead = 0.40f;  // ... and ahead (not a wrist turned to look at it)
constexpr double kReachHold = 0.35;    // seconds there
constexpr double kReachEarly = 0.50;   // the hand may have left the body this long before the button came up
constexpr double kReachRest = 0.60;    // from one press to the next
constexpr float kReachSpreadLeast = 0.15f, kReachSpreadMost = 0.80f;  // two hands: this far apart ...
constexpr float kReachLevel = 0.25f;   // ... and this level
constexpr float kReachStick = 0.50f;   // the moving stick pushed further: he runs past, the wait does not count

constexpr float kSlingTogether = 0.35f;  // the fists this near each other, out ahead ...
constexpr float kSlingAhead = 0.30f;
constexpr float kSlingLevel = 0.20f;
constexpr double kSlingAim = 0.10;       // ... for this long: the sling is taken hold of
constexpr float kSlingApart = 0.60f;     // drawn, they may come this far apart
constexpr float kSlingUneven = 0.20f;    // ... and one be this much further back than the other
constexpr float kSlingSlack = 0.04f;     // the draw has begun past this
constexpr float kSlingDraw = 0.25f;      // ... and is made at this, both hands
constexpr double kSlingTime = 0.38;      // from the one to the other (an even pull of 0.35 m in 0.8 s or less)
constexpr float kSlingDown = 0.08f;      // a pull comes back to the chest: lower than it was held by this and half the pull, at most
                                         // (session 35: both fists let down to his sides and opened are no shot)
constexpr float kSlingKept = 0.10f;      // the hands must still be back this far as they open
constexpr double kSlingWait = 0.60;      // the first hand opens within this of the end of the pull ...
constexpr double kSlingOpen = 0.30;      // ... and the other within this of the first
constexpr float kSlingFull = 0.40f;      // the pull that is felt at its strongest

// A prompt that flickers: gone for less than kPromptGap it is the same one; told again (the faint tick) only after kPromptTold.
constexpr double kPromptGap = 0.10;
constexpr double kPromptTold = 2.0;
constexpr double kReachLost = 0.25;      // no frame for this long (the VR menu, a hitch): from the start

struct ReachHand {
    bool valid = false;
    bool open = false;        // neither grip nor trigger
    bool fist = false;        // the grip (motion.h)
    quest::Vec3 pos;          // tracking
    quest::Vec3 point;        // the hand's aim, unit
};

struct ReachIn {
    bool reach = false;       // the options
    bool sling = false;
    bool calm = false;        // in play, no menu, no fight, on his feet, no web, no wall, the pad's A up
    std::uint32_t buttons = 0;  // the A buttons the game shows (0 with the phone out, the game's play held, ...)
    float stick = 0;          // the moving stick's push
    double now = 0;
    float dt = 1.0f / 72.0f;  // between the poses
    quest::Vec3 neck;
    quest::Vec3 fwd;          // the head's level forward, unit
    ReachHand hand[2];
};

enum ReachWhy : std::uint8_t {  // (for the log)
    kWhyHeight = 1, kWhyAside = 2, kWhyAim = 4, kWhyMoving = 8,
    kWhyBack = 16,   // it did not come from near the body since the button came up
    kWhyOther = 32,  // the other hand: out as well where one is asked, not out where two are
};

struct ReachOut {
    bool reached[2] = {false, false};  // a reach pressed A: by these hands
    bool slung = false;                // the slingshot did
    int shown = -1;                    // the button a gesture answers now (PromptButton; -1 none, or no calm)
    int told = -1;                     // ... and it has just come up (once each time)
    bool sling_aimed = false;          // the sling taken hold of, this frame
    bool sling_drawn = false;          // its pull made, this frame
    float sling_pull = 0;              // how far it is drawn now, 0..1
    std::uint8_t why[2] = {0, 0};      // an open hand out ahead at a reach's button that does not count yet: ReachWhy bits
    bool press() const { return reached[0] || reached[1] || slung; }
};

class ReachPrompts {
public:
    ReachOut frame(const ReachIn& in) {
        ReachOut out;
        const double gap = in.now - m_now;
        const bool frame_ok = std::isfinite(in.now) && finite(in.neck) && finite(in.fwd) && in.dt > 0;
        if (!frame_ok || !(gap >= 0 && gap < kReachLost)) forget();
        if (!frame_ok) return out;
        m_now = in.now;
        const double step = std::clamp(gap, 0.0, 0.05);  // (a slow frame is no proof of a hand held still)
        // the button a gesture answers now
        const int target = in.calm ? a_target(in.buttons) : -1;
        const bool reach1 = in.reach && (target == kPromptInteract || target == kPromptSurvey);
        const bool reach2 = in.reach && target == kPromptManual;
        const bool sling = in.sling && target == kPromptAction;
        out.shown = reach1 || reach2 || sling ? target : -1;
        prompt(out.shown, in.now, out);
        if (!in.calm || !in.reach) {
            for (Hand& h : m_hand) h.back_at = kNever;
        }
        const quest::Vec3 right{-in.fwd.z, 0, in.fwd.x};
        bool there[2], block[2], leapt = false;
        float ahead[2], up[2];
        for (int h = 0; h < 2; h++) {
            Hand& t = m_hand[h];
            const ReachHand& hand = in.hand[h];
            const bool seen = hand.valid && finite(hand.pos);
            const quest::Vec3 rel = seen ? hand.pos - in.neck : quest::Vec3{};
            const float moved = quest::length(rel - t.rel);
            const bool jumped = t.seen && moved > 0.15f && moved > 12.0f * in.dt;  // (lost and found again)
            if (!seen || jumped) t = Hand{};
            leapt = leapt || jumped;
            const bool fresh = !t.seen;
            if (seen) {
                const quest::Vec3 v = t.seen ? (rel - t.rel) * (1.0f / in.dt) : quest::Vec3{};
                t.vel = t.vel + (v - t.vel) * std::clamp(in.dt / 0.04f, 0.0f, 1.0f);
                t.rel = rel;
                t.seen = true;
            }
            ahead[h] = dot(rel, in.fwd);
            up[h] = rel.y;
            const float aside = std::fabs(dot(rel, right));
            const float out_from = std::sqrt(rel.x * rel.x + rel.z * rel.z);  // (whichever way he faces)
            const float low = std::max(0.0f, kReachBelow - up[h]);
            if (seen && (fresh || std::max(0.0f, kReachAhead - out_from) + low >= kReachOut)) t.from = hand.pos;
            if (!seen || !hand.open) {
                t.back_at = kNever;  // a fist or a trigger on the way: from the start
            } else if (std::max(0.0f, kReachAhead - ahead[h]) + low >= kReachRearm && (out_from < kReachAhead || low >= kReachRearm) &&
                       in.calm && in.reach) {
                t.back_at = in.now;
            }
            const bool was_there = t.there;
            const float m = t.there ? kReachSlack : 0.0f;
            t.there = seen && hand.open && ahead[h] >= kReachAhead - m && up[h] <= kReachAbove + m && up[h] >= kReachBelow - m &&
                      aside <= kReachAside + m && quest::length(t.vel) < kReachStill && finite(hand.point) &&
                      hand.point.y <= kReachPointUp && dot(hand.point, in.fwd) >= kReachPointAhead;
            if (t.there && !was_there && in.now - t.back_at > kReachWay) t.back_at = kNever;
            there[h] = t.there && t.back_at >= m_since - kReachEarly && quest::length(hand.pos - t.from) >= kReachOut;
            // (held out as well, open or not: then neither hand is the one that reaches)
            block[h] = seen && ahead[h] >= kReachAhead - kReachSlack && up[h] >= kReachBelow - kReachSlack && up[h] <= 0.10f;
        }
        for (int h = 0; h < 2; h++) {
            const ReachHand& hand = in.hand[h];
            if (!(reach1 || reach2) || !m_hand[h].seen || !hand.open || !(ahead[h] >= kReachAhead - kReachSlack)) continue;
            if (!(up[h] <= kReachAbove + kReachSlack && up[h] >= kReachBelow - kReachSlack)) out.why[h] |= kWhyHeight;
            if (!(std::fabs(dot(m_hand[h].rel, right)) <= kReachAside + kReachSlack)) out.why[h] |= kWhyAside;
            if (!(hand.point.y <= kReachPointUp && dot(hand.point, in.fwd) >= kReachPointAhead)) out.why[h] |= kWhyAim;
            if (!(quest::length(m_hand[h].vel) < kReachStill)) out.why[h] |= kWhyMoving;
            if (m_hand[h].there && !there[h]) out.why[h] |= kWhyBack;
            if (there[h] && (reach1 ? block[1 - h] : !there[1 - h])) out.why[h] |= kWhyOther;
        }
        const bool wait = in.stick < kReachStick && in.now - m_pressed >= kReachRest;
        for (int h = 0; h < 2; h++) {
            if (held(m_hand[h].hold, reach1 && wait && there[h] && !block[1 - h], step)) out.reached[h] = true;
        }
        const quest::Vec3 between = m_hand[0].rel - m_hand[1].rel;
        const float apart = quest::length(between);
        if (held(m_both, reach2 && wait && there[0] && there[1] && apart >= kReachSpreadLeast && apart <= kReachSpreadMost &&
                             std::fabs(between.y) <= kReachLevel, step)) {
            out.reached[0] = out.reached[1] = true;
        }
        if (out.reached[0] || out.reached[1]) {
            m_pressed = in.now;
            for (Hand& t : m_hand) t.back_at = kNever, t.hold = -1;
            m_both = -1;
        }
        slingshot(in, sling && !leapt, ahead, up, apart, step, out);
        return out;
    }

    // The options off: nothing of this is remembered.
    void forget() { *this = ReachPrompts{}; }

    // The slingshot is in his hands: a fist that comes back toward him then is its pull, not a blow (motion.cpp).
    bool sling_held() const { return m_sling != kSlingIdle; }

private:
    static constexpr double kNever = -1e9;
    struct Hand {
        bool seen = false, there = false;
        quest::Vec3 rel, vel;     // from the neck; against it
        double back_at = kNever;  // the last moment it was near the body, open, and has been open since
        quest::Vec3 from;         // where it last was near the body (tracking)
        double hold = -1;
    };
    enum Sling { kSlingIdle, kSlingAimed, kSlingDrawn };

    static float dot(quest::Vec3 a, quest::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static bool finite(quest::Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

    // One wait: true on the frame it is done.
    static bool held(double& since, bool on, double step) {
        if (!on) {
            since = -1;
            return false;
        }
        since = since < 0 ? 0 : since + step;
        return since >= kReachHold;
    }

    void prompt(int target, double now, ReachOut& out) {
        if (target < 0) {
            if (m_target >= 0) m_gone = m_target, m_gone_at = now;
            m_target = -1;
            return;
        }
        if (target != m_target) {
            // another button (Look became Talk): a hand held for the one has not waited for this one (session 34: the hold
            // went on across the change and pressed Talk 0.06 s after it came up, tests/motion_test.cpp "Look, then Talk")
            for (Hand& h : m_hand) h.hold = -1;
            m_both = -1;
            if (!(m_target < 0 && target == m_gone && now - m_gone_at < kPromptGap)) m_since = now;
            m_target = target;
        }
        if (target != m_told || now - m_told_at > kPromptTold) out.told = target;
        m_told = target;
        m_told_at = now;
    }

    void slingshot(const ReachIn& in, bool on, const float ahead[2], const float up[2], float apart, double step,
                   ReachOut& out) {
        const ReachHand* hand = in.hand;
        const bool seen = m_hand[0].seen && m_hand[1].seen;
        const bool fists = hand[0].fist && hand[1].fist;
        const auto idle = [&] { m_sling = kSlingIdle, m_aim = -1, m_open_at = kNever; };
        if (!on || !seen) return idle();
        if (m_sling == kSlingIdle) {
            const bool aimed = fists && apart <= kSlingTogether && std::fabs(up[0] - up[1]) <= kSlingLevel &&
                               ahead[0] >= kSlingAhead && ahead[1] >= kSlingAhead && std::min(up[0], up[1]) >= -0.50f &&
                               std::max(up[0], up[1]) <= 0.15f;
            m_aim = !aimed ? -1 : m_aim < 0 ? 0 : m_aim + step;
            if (m_aim < kSlingAim) return;
            m_sling = kSlingAimed;
            m_way = in.fwd;  // the pull is measured the way he faced (a glance aside is none)
            out.sling_aimed = in.now - m_aimed_at > kPromptTold;  // (felt once, not at each new start)
            m_aimed_at = in.now;
            for (int h = 0; h < 2; h++) m_front[h] = ahead[h], m_high[h] = up[h];
            m_draw_at = in.now;
            return;
        }
        float back[2];
        for (int h = 0; h < 2; h++) {
            const float a = dot(m_hand[h].rel, m_way);
            if (m_sling == kSlingAimed) m_front[h] = std::max(m_front[h], a);
            back[h] = m_front[h] - a;
        }
        const float pull = std::min(back[0], back[1]);
        if (apart > kSlingApart || std::fabs(back[0] - back[1]) > kSlingUneven) return idle();
        if (m_sling == kSlingDrawn || pull >= kSlingDraw) {
            for (int h = 0; h < 2; h++) {
                if (m_high[h] - up[h] > kSlingDown + 0.5f * std::max(0.0f, back[h])) return idle();  // let down, not drawn back
            }
        }
        if (m_sling == kSlingAimed) {
            if (!fists) return idle();
            if (pull <= kSlingSlack) m_draw_at = in.now, m_high[0] = up[0], m_high[1] = up[1];
            else out.sling_pull = std::clamp(pull / kSlingFull, 0.0f, 1.0f);
            if (in.now - m_draw_at > kSlingTime) return idle();  // too slow: held out again, it begins again
            if (pull < kSlingDraw) return;
            m_sling = kSlingDrawn;
            m_most = pull;
            m_end_at = in.now;
            out.sling_drawn = true;
        }
        if (pull > m_most + 0.01f) m_most = pull, m_end_at = in.now;  // still drawing
        out.sling_pull = std::clamp(pull / kSlingFull, 0.0f, 1.0f);
        if (pull < kSlingKept) return idle();  // let forward again: no shot
        if (!hand[0].fist || !hand[1].fist) {
            if (m_open_at == kNever) m_open_at = in.now;
        }
        if (m_open_at == kNever ? in.now - m_end_at > kSlingWait
                                : m_open_at - m_end_at > kSlingWait || in.now - m_open_at > kSlingOpen) {
            return idle();
        }
        if (hand[0].open && hand[1].open) {
            out.slung = true;
            out.sling_pull = 0;
            idle();
        }
    }

    double m_now = kNever;
    Hand m_hand[2];
    double m_both = -1;
    double m_pressed = kNever;
    int m_target = -1, m_gone = -1, m_told = -1;
    double m_since = 0, m_gone_at = kNever, m_told_at = kNever;
    Sling m_sling = kSlingIdle;
    double m_aimed_at = kNever;
    double m_aim = -1, m_draw_at = kNever, m_end_at = kNever, m_open_at = kNever;
    quest::Vec3 m_way;
    float m_front[2] = {}, m_high[2] = {}, m_most = 0;  // how far ahead and how high each fist held it, the pull's most
};

}  // namespace tvr
