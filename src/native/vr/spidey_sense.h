// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.4, session 23): the optional Spider-Sense (the owner: "an optional spidey-sense / slow-mo button
// with a cooldown, a proper spidey-sense sound when it's used, off by default, mapped so it conflicts with nothing").
//
// THE GESTURE (not a button: every button already has a job, and a stick click comes by accident when a stick is pushed
// hard in a fight): Peter's own pose. Two fingers to the temple: an OPEN hand (grip and trigger both let go) held at the
// side of the head, on its own side (the left hand at the left temple), its pointing ray up or in toward the head, still
// against the head, for 0.3 s. Why nothing else makes it: a punch is a fist (the grip held, always), a web shot or a
// swing holds the trigger, a palm counter is thrown out in front, a guard is in front of the face and points forward,
// the phone is behind the hip, the wrist map is in front of the eyes; and 0.3 s held still at the temple is no part of
// any swing or fight move. Both hands at the sides of the head set the headset right (0.6.5): neither makes it until it has
// left. One use a touch (the hand must leave the temple before it can make another).
//
// WHAT IT DOES: the game's OWN slow motion (SetSlowMotion 0x330f70, the function its own spider-sense "FindEnemyBlur",
// its combat moments and its scripts call: the game clock's scale and its timer, ended by the game's own update), and
// the game's OWN spider-sense sound "ev_sfx_mc_spider_sense" (0x4ddf00, as the player update plays it), both called
// from a hook at the entry of the game's slow-motion update (0x331168), on the game's thread inside its step, the way
// the port already calls the game's camera build and target setter. Never over the game's own slow motion (a boss's,
// a script's, a combat moment's): it is asked again later. A tingle in both hands, strong at the start. A cooldown
// from its start; the gesture during it gives a soft double tap in that hand ("not ready"), and a faint tick in both
// hands says it is back.
//
// The gesture and its cooldown below are plain math (tests/spidey_test.cpp runs them on a PC); the game's side is
// spidey_sense.cpp.
//
// 0.6.6 (the owner: "the new default is a button click, one that conflicts with nothing, proven", "slow motion lasts about
// 5 seconds by default", and right under the option "Slow motion lasts" and "Spider-Sense with"). Option spidey_sense_with:
//  - kSenseClick (the DEFAULT): a SHORT click of the move stick (the left; the right one for the left-handed, as the
//    motion swaps them). Every button and the other clicks already have a job (notes: session 37 spidey report): A jumps,
//    B webs, X attacks, Y dodges, Menu is the game's Start and held the VR options, both sticks together recentre, the
//    turn stick's click held is R1 (and a quick-time event's right circle, a car's dock point), the move stick's click
//    held 0.2 s is L2 (the serums, with X, A or B). A move-stick click let go within 0.2 s has never reached the game: it
//    is free. It counts only when nothing else could have made it: no face button and no turn-stick click during it
//    (a serum, a recentre), none of the turn stick's within 0.15 s either side of it (a recentre pressed a little apart),
//    the stick at rest during it and for 0.15 s before (a stick pushed hard while running or steering clicks by accident),
//    and not while a quick-time event is up, the phone is in hand, or a hand holds a wall or a web to climb it.
//  - kSenseTemple: the open hand at the temple (above; 0.6.4's and 0.6.5's way).
//  - kSenseRestStick: the thumb rest layer (RestStickLayer below): the thumb on the move stick's side's thumb rest (the
//    left), and the turn stick pushed up.
// Option spidey_sense_length: seconds (5 the default; 3 was 0.6.5's), or 0, "until you end it": the same binding again ends
// it (SenseRun keeps the game's timer topped up meanwhile). The rest between uses runs from its start as before, but never
// ends before the slow motion has. One longer than 0.6.5's 3 s does not run on into a cutscene (SenseHolder).
//
// 0.6.8 (move44, move46; the owner: "whenever I click the Spidey Sense button again, I want it to just turn it off ... you'll
// have the remaining seconds left ... a little bit more responsive"; logs_14 102.7 s: "the stick clicked 3 times ... refused by
// a guard 2" while he swung and steered): the binding used again while it runs ENDS it at once (it eases out, every length,
// as "until you end it" did), and a timed one keeps the seconds it did not use: a charge of the length's seconds that drains
// while it is on and refills over the rest (spidey_sense_cooldown) at the length / (rest - length) a second, so a full use is
// ready again as 0.6.7's, its rest after its start, and one ended early sooner; a use starts with what is left (at least
// kSenseChargeLeast). A click that ends it is not refused for the stick being pushed (he steers while he swings); only his own
// end keeps seconds (the game's own slow motion taking over, a cutscene, the option turned off end it as before).
#pragma once

#include <algorithm>
#include <cmath>

#include "hit_stop.h"
#include "pad.h"
#include "rig.h"

namespace tvr {

// ---------------------------------------------------------------------------------------------------------------
// The tuning (the slow motion's strength and length are the port's; the game's own spider-sense is 10% for 1.5 s:
// MCCombatSettings.xml FindEnemyBlur, with a full-screen radial blur and a camera move the port leaves out in VR)

inline constexpr int kSenseFactor = 25;          // the game's speed in the slow motion, percent (SetSlowMotion's r0)
inline constexpr int kSenseMs = 3000;            // 0.6.5's length in real time (the game's timer counts real ms); 0.6.6: the
                                                 // option's (sense_length_ms)
inline constexpr int kSenseRampFactor = 55;      // the last part eases back toward full speed ...
inline constexpr int kSenseRampMs = 450;         // ... over the last this many ms (then the game ends it: 100%)
inline constexpr float kSenseHoldSeconds = 0.30f;   // the hand held at the temple this long
inline constexpr float kSenseRearmSeconds = 0.15f;  // ... and away from it this long before another use

// The temple's zone, in the head's own axes (OpenXR view: +x right, +y up, -z ahead; metres from the eyes' centre): where
// the controller's grip is when two fingers touch the temple, with the headset on.
inline constexpr float kTempleSideMin = 0.05f, kTempleSideMax = 0.22f;  // out to the hand's own side
inline constexpr float kTempleDownMax = 0.10f, kTempleUpMax = 0.13f;    // below / above the eyes
inline constexpr float kTempleAheadMax = 0.07f, kTempleBehindMax = 0.15f;
inline constexpr float kTemplePointMin = 0.25f;    // the pointing ray up or in: dir.y + 0.7 * inward above this
inline constexpr float kTempleOpenMax = 0.35f;     // grip and trigger both under this (an open hand)
inline constexpr float kTempleStillMax = 0.60f;    // m/s against the head (a hand passing by is no touch)
inline constexpr float kTempleOther = 0.05f;       // the other hand at its own side of the head, the zone this much wider (open or
                                                   // not, pointing anywhere): he sets the headset right

// ---------------------------------------------------------------------------------------------------------------
// 0.6.6 the bindings (option spidey_sense_with's values: 0 was the only way until 0.6.5) and the length

enum SenseWith : int {
    kSenseTemple = 0,     // the open hand at the temple
    kSenseClick = 1,      // the move stick's short click (the default)
    kSenseRestStick = 2,  // the thumb rest layer: the thumb on its rest, the turn stick pushed up
};

inline constexpr int kSenseLengthMost = 60;      // seconds (option spidey_sense_length; 0 "until you end it")
inline constexpr int kSenseChunkMs = 3000;       // until you end it: the game's timer set this far ahead ...
inline constexpr int kSenseTopUpMs = 1500;       // ... and set again when less than this is left
inline constexpr double kSenseKeepLost = 0.25;   // ended once 3D play has been gone this long (SenseHolder)

// The option's seconds as the game's timer takes them: 0 for "until you end it".
inline int sense_length_ms(int seconds) {
    return seconds <= 0 ? 0 : std::min(seconds, kSenseLengthMost) * 1000;
}

// The click: the move stick's, short (held kSenseClickMost alone it is the game's L2: motion.cpp kClickHoldMove)
// 0.6.9 (fix15; the owner, logs_15/16: "the slow-mo button isn't working anymore ... I did left stick ... it didn't do
// anything"; logs_15 164-294 s: 30 clicks, NONE a use: 18 refused for the stick pushed (he clicked as he ran and steered),
// 10 held past 0.2 s (the serums' L2), 2 with a button): a click let go within 0.4 s counts (0.2 before: a deliberate click
// often lasts longer), and the stick pushed is no guard any more, held steady (running, steering, at its rim or not) or let
// go of; only a stick DRIVEN OUT with the click is: past kSenseClickStill and kSenseClickRise more than its least within
// kSenseClickCalm before the press, at any moment through its let go (a hard push that clicks the stick by accident: the
// click comes as the push rises).
inline constexpr double kSenseClickMost = 0.40;    // let go before this (0.6.6-0.6.8: 0.20)
inline constexpr double kSenseClickApart = 0.15;   // no click of the turn stick this soon before it or after it is let go
inline constexpr float kSenseClickStill = 0.50f;   // the move stick driven past this ...
inline constexpr float kSenseClickRise = 0.35f;    // ... 0.6.9: this much farther out than its least ...
inline constexpr double kSenseClickCalm = 0.10;    // ... within this long before the press, or during it (0.6.8: pushed 0.15)
inline constexpr double kSenseClickGap = 0.25;     // not looked at for longer than this meanwhile (the VR options came up): none
inline constexpr float kSenseChargeLeast = 1.0f;   // 0.6.8: seconds of charge a timed use needs to begin (it begins with them all)

// The thumb rest layer (RestStickLayer)
inline constexpr float kRestPushOn = 0.75f;     // the turn stick this far up or down ...
inline constexpr float kRestPushShare = 0.50f;  // ... its sideways part under this share of that
inline constexpr float kRestPushOff = 0.30f;    // back under this (any way) before the next push
inline constexpr double kRestFirst = 0.10;      // the thumb on its rest this long before the push
inline constexpr float kRestHoldTurn = 0.25f;   // a push mostly up or down past this turns nothing (RestTurnHold) ...
inline constexpr float kRestTurnOff = 0.15f;    // ... and one that went all the way, until the stick is back this near its centre

// What the buttons and sticks give the bindings this frame: the controls as the motion takes them (the phone's muted, the
// left-handed swapped: `click` is always the move stick's).
struct SenseButtons {
    int hand = 0;                   // the move stick's hand (0 left; 1 for the left-handed)
    bool click = false;             // the move stick's click
    bool other_click = false;       // the turn stick's click
    bool face = false;              // A, B, X or Y
    float move = 0;                 // how far the move stick is pushed (0..1)
    bool rest = false;              // the thumb rest on the move stick's side touched (the left; the right, left-handed)
    float turn_x = 0, turn_y = 0;   // the turn stick
    bool blocked = false;           // a quick-time event is up, the phone is in hand or being put away, a hand holds a wall
                                    // or a web to climb it: neither the click nor the layer counts
};

// The move stick's short click: true the frame it counts (let go, kSenseClickApart after).
struct SenseClickCount {
    long presses = 0, counted = 0;  // clicks seen while the binding is chosen; Spider-Sense uses made
    long held = 0;                  // held kSenseClickMost or more: the game's L2 (a serum), never a use
    long guarded = 0;               // refused by a guard: a face button, the turn stick's click, the stick pushed, blocked
    // 0.6.8: of those, the move stick pushed (during it or just before), a face button or the turn stick's click, blocked
    // (a quick-time event, the phone, a hand on a wall or round a web); the rest: play left, or not looked at meanwhile
    long by_stick = 0, by_button = 0, by_blocked = 0;
    long ends = 0;                  // 0.6.8: clicks that ended it (the stick's guards are not an end's)
    // 0.6.9 (fix15): uses (or ends) 0.6.8 refused: the click held 0.2 s or more (its serums' L2 then), the stick held out
    long slow_ok = 0, out_ok = 0;
};
// 0.6.8 what a click let go is: nothing, a use (begin, or end the one running), or one that may only end it (it was pushed
// as it was clicked: only an end overlooks that; if it is over by then, it is nothing).
enum SenseClickIs : int { kClickNone = 0, kClickUse = 1, kClickEndOnly = 2 };
class SenseClick {
public:
    // `ending`: one runs that this click would end (0.6.8: the stick pushed is no guard then).
    int update(double now, const SenseButtons& b, bool live, bool ending = false) {
        if (b.other_click) m_other_at = now;
        const bool spoil = !live || b.blocked || b.face || b.other_click;
        int fire = kClickNone;
        if (m_pending >= 0) {  // (let go: he may move or strike at once; a recentre still takes it back)
            if (!live || b.blocked || b.other_click || now - m_pending > kSenseClickApart + kSenseClickGap) {
                m_pending = -1;
                guarded(!live ? 0 : b.blocked ? 3 : b.other_click ? 2 : 0);
            } else if (now - m_pending >= kSenseClickApart) {
                m_pending = -1;
                fire = m_pushed ? kClickEndOnly : kClickUse;
                count.counted++;
                if (m_old_slow) count.slow_ok++;
                if (m_old_out) count.out_ok++;
            }
        }
        if (b.click && !m_was) {  // pressed
            m_at = now;
            m_long = false;
            m_spoiled = spoil || now - m_other_at < kSenseClickApart;
            m_low = least_since(now - kSenseClickCalm, b.move);
            m_pushed = driven_out(b.move);
            m_old_out = most_since(now - 0.15, b.move) > kSenseClickStill;  // (0.6.8's guard, for the log)
            m_why = !live ? 0 : b.blocked ? 3 : (b.face || b.other_click || now - m_other_at < kSenseClickApart) ? 2 : 0;
            if (live) count.presses++;
        } else if (b.click) {     // held: long, it is L2
            if (now - m_at >= kSenseClickMost) m_long = true;
            if ((spoil || m_long) && !m_spoiled) m_why = !live ? 0 : b.blocked ? 3 : m_long ? 0 : 2;
            if (spoil || m_long) m_spoiled = true;
            m_low = std::min(m_low, b.move);
            if (driven_out(b.move)) m_pushed = true;
            if (b.move > kSenseClickStill) m_old_out = true;
        } else if (m_was) {       // let go
            m_low = std::min(m_low, b.move);
            const bool pushed = m_pushed || driven_out(b.move);
            if (!m_spoiled && !spoil && now - m_at < kSenseClickMost + kSenseClickGap && (!pushed || ending)) {
                m_pending = now;
                m_pushed = pushed;
                m_old_slow = now - m_at >= 0.20;  // (0.6.8's kSenseClickMost, for the log)
                m_old_out = m_old_out || b.move > kSenseClickStill;
            } else if (live && m_long) {
                count.held++;
            } else if (live) {
                guarded(m_spoiled || spoil ? (spoil && m_why == 0 ? (b.blocked ? 3 : 2) : m_why) : pushed ? 1 : 0);
            }
        }
        m_was = b.click;
        m_ring[m_ring_next] = Sample{now, b.move};
        m_ring_next = (m_ring_next + 1) % kRing;
        return fire;
    }
    SenseClickCount count;

private:
    // 0.6.9 the move stick's push over the last frames: its least since a moment (this frame's push among them)
    struct Sample {
        double at = -10;
        float move = 0;
    };
    static constexpr int kRing = 48;  // frames (0.4 s at 120 Hz: kSenseClickCalm at any rate the Quest runs)
    float least_since(double from, float now_move) const {
        float least = now_move;
        for (const Sample& s : m_ring) {
            if (s.at >= from) least = std::min(least, s.move);
        }
        return least;
    }
    float most_since(double from, float now_move) const {
        float most = now_move;
        for (const Sample& s : m_ring) {
            if (s.at >= from) most = std::max(most, s.move);
        }
        return most;
    }
    bool driven_out(float move) const { return move > kSenseClickStill && move - m_low >= kSenseClickRise; }
    bool m_old_slow = false, m_old_out = false;  // this click: 0.6.8 would have refused it (held too long; the stick out)
    Sample m_ring[kRing];
    int m_ring_next = 0;
    float m_low = 0;  // the stick's least push from kSenseClickCalm before the press until now
    void guarded(int why) {
        count.guarded++;
        if (why == 1) count.by_stick++;
        else if (why == 2) count.by_button++;
        else if (why == 3) count.by_blocked++;
    }
    bool m_long = false;
    bool m_was = false;
    bool m_spoiled = true;
    bool m_pushed = false;  // 0.6.8: the move stick pushed during it or kSenseClickCalm before it (0.6.9: driven out)
    int m_why = 0;          // 0.6.8: what spoiled it (SenseClickCount's reasons: 1 stick, 2 a button, 3 blocked)
    double m_at = -10, m_other_at = -10;
    double m_pending = -1;  // let go then, waiting out kSenseClickApart
};

// The thumb rest layer (the owner: the thumb rest as a modifier for future bindings): while the thumb on the move stick's
// side rests on its thumb rest, a push of the turn stick mostly up or mostly down, made from the centre, is one press of
// the layer. Its sideways pushes stay the turn (RestTurnHold), so up and down are the layer's two places:
// kRestUp the Spider-Sense (binding kSenseRestStick), kRestDown free for a later binding.
enum RestPush : int { kRestNone = 0, kRestUp = 1, kRestDown = 2 };
class RestStickLayer {
public:
    RestPush update(double now, const SenseButtons& b, bool live) {
        const bool on = live && !b.blocked && b.rest;
        if (!on) m_rest_at = -1;
        else if (m_rest_at < 0) m_rest_at = now;
        const float ax = std::fabs(b.turn_x), ay = std::fabs(b.turn_y);
        if (std::max(ax, ay) < kRestPushOff) m_armed = true;
        RestPush out = kRestNone;
        if (m_armed && ay >= kRestPushOn && ax <= kRestPushShare * ay && on && now - m_rest_at >= kRestFirst) {
            out = b.turn_y > 0 ? kRestUp : kRestDown;
        }
        if (std::max(ax, ay) >= kRestPushOn) m_armed = false;  // one press a push, whatever it was
        return out;
    }

private:
    double m_rest_at = -1;  // the thumb on its rest since (-1 not)
    bool m_armed = false;   // the turn stick has been at its centre since the last push
};
// While the layer is in use (the thumb on its rest), a push of the turn stick mostly up or down: its sideways part turns
// nothing (tasm2vr.cpp holds it at 0 for the motion; `chosen`: the binding is, in 3D play). A push that went all the way
// holds it until the stick is back at its centre, so letting it go turns nothing either.
class RestTurnHold {
public:
    bool update(const SenseButtons& b, bool chosen) {
        const float ax = std::fabs(b.turn_x), ay = std::fabs(b.turn_y);
        const bool push = chosen && !b.blocked && b.rest && ay >= kRestHoldTurn && ax <= kRestPushShare * ay;
        if (!chosen || b.blocked || std::max(ax, ay) < kRestTurnOff) m_on = false;
        if (push && ay >= kRestPushOn) m_on = true;
        return push || m_on;
    }

private:
    bool m_on = false;
};

// The controls as the bindings take them (left_handed: the sticks and the thumb rests swapped, as motion.cpp does).
inline SenseButtons sense_buttons(const quest::Controls& c, bool left_handed, bool blocked) {
    SenseButtons b;
    b.hand = left_handed ? 1 : 0;
    b.click = left_handed ? c.right_click : c.left_click;
    b.other_click = left_handed ? c.left_click : c.right_click;
    b.face = c.a || c.b || c.x || c.y;
    const float mx = left_handed ? c.right_x : c.left_x, my = left_handed ? c.right_y : c.left_y;
    b.move = std::sqrt(mx * mx + my * my);
    b.rest = left_handed ? c.right_rest_touch : c.left_rest_touch;
    b.turn_x = left_handed ? c.left_x : c.right_x;
    b.turn_y = left_handed ? c.left_y : c.right_y;
    b.blocked = blocked;
    return b;
}

// One hand this frame, in tracking space (fi.hand_grip / fi.hand_aim, fi.controls).
struct SenseHand {
    bool valid = false;
    quest::Vec3 grip_pos;     // the controller's grip position
    quest::Quat aim_rot;      // the aim pose's turn (its -z is where the hand points)
    float grip = 0, trigger = 0;
};

struct SenseInput {
    double now = 0;
    bool enabled = false;       // the option (spidey_sense)
    float cooldown = 20.0f;     // seconds (spidey_sense_cooldown)
    bool play = false;          // 3D play in the headset: no menu, phone, VR options or cutscene
    bool head_valid = false;
    quest::Pose head;
    SenseHand hand[2];          // 0 left, 1 right
    int with = kSenseTemple;    // 0.6.6: the binding (spidey_sense_with)
    bool until = false;         // 0.6.6: it lasts until he ends it (spidey_sense_length 0): the binding then ends it
    SenseButtons buttons;       // 0.6.6: for the click and the thumb rest layer
    float length = 0;           // 0.6.8: a timed one's seconds (its charge); 0: 0.6.7's rest alone (until, or no length told)
};

// Where a hand is against the head (for the zone test and the log).
struct TempleRead {
    bool in_zone = false;   // place, pointing and an open hand
    float side = 0, up = 0, behind = 0, point = 0;
};

inline TempleRead temple_read(const quest::Pose& head, const SenseHand& h, int hand) {
    TempleRead r;
    if (!h.valid) return r;
    const quest::Quat inv = quest::conjugate(head.orientation);
    const quest::Vec3 p = quest::rotate(inv, h.grip_pos - head.position);
    const float own = hand == 0 ? -1.0f : 1.0f;  // the left hand on the left (-x)
    r.side = p.x * own;
    r.up = p.y;
    r.behind = p.z;
    const quest::Vec3 d = quest::rotate(inv, quest::rotate(h.aim_rot, quest::Vec3{0, 0, -1}));
    r.point = d.y + 0.7f * (-own * d.x);  // up, or in toward the head
    const bool place = r.side >= kTempleSideMin && r.side <= kTempleSideMax && r.up >= -kTempleDownMax &&
                       r.up <= kTempleUpMax && r.behind >= -kTempleAheadMax && r.behind <= kTempleBehindMax;
    const bool open = h.grip < kTempleOpenMax && h.trigger < kTempleOpenMax;
    r.in_zone = place && open && r.point > kTemplePointMin;
    return r;
}

// The other hand at its side of the head too (its read, whatever it holds or points at).
inline bool beside_head(const TempleRead& r) {
    return r.side >= kTempleSideMin - kTempleOther && r.side <= kTempleSideMax + kTempleOther &&
           r.up >= -kTempleDownMax - kTempleOther && r.up <= kTempleUpMax + kTempleOther &&
           r.behind >= -kTempleAheadMax - kTempleOther && r.behind <= kTempleBehindMax + kTempleOther;
}

// What the gesture asks this frame.
struct SenseAsk {
    bool fire = false;          // start the slow motion now
    int hand = -1;              // the hand that made the gesture (fire, not_ready, touched)
    bool not_ready = false;     // made during the cooldown (or while the game's own slow motion runs)
    bool touched = false;       // a hand just came to the temple in the pose (a light tick)
    bool back = false;          // the cooldown just ended (after a use)
    float left = 0;             // with not_ready: seconds of the cooldown left
    bool end = false;           // 0.6.6 until you end it: he made the binding while it runs: end it (0.6.8: any length)
    int ms = 0;                 // 0.6.8 with fire: the game's timer, ms (a timed one's charge left; 0 until he ends it)
};

// The gesture and the cooldown.
class SpideyGesture {
public:
    SenseAsk update(const SenseInput& in) {
        SenseAsk ask;
        const double dt = m_last >= 0 ? std::clamp(in.now - m_last, 0.0, 0.25) : 0.0;
        m_last = in.now;
        if (m_used && !m_back_told && !m_running && in.now >= m_ready_at) {
            m_back_told = true;
            ask.back = in.enabled && in.play;
        }
        // 0.6.6 the click and the thumb rest layer (read every frame, so each knows what came before it)
        const bool on = in.enabled && in.play;
        const int click = m_click.update(in.now, in.buttons, on && in.with == kSenseClick, m_on && !m_ending);
        const RestPush push = m_layer.update(in.now, in.buttons, on && in.with == kSenseRestStick);
        if (in.with == kSenseClick && click == kClickEndOnly && !(m_on && !m_ending)) {
            // (0.6.8: pushed as it was clicked, to end one that ended on its own meanwhile: nothing)
        } else if ((in.with == kSenseClick && click != kClickNone) || (in.with == kSenseRestStick && push == kRestUp)) {
            decide(ask, in, in.buttons.hand);
        }
        // the temple (its hands' state kept up while another binding is chosen: nothing is there for it then)
        const bool live = in.enabled && in.play && in.head_valid && in.with == kSenseTemple;
        const bool both = live && in.hand[0].valid && in.hand[1].valid && beside_head(temple_read(in.head, in.hand[0], 0)) &&
                          beside_head(temple_read(in.head, in.hand[1], 1));
        for (int h = 0; h < 2; h++) {
            HandState& s = m_hand[h];
            TempleRead r = live ? temple_read(in.head, in.hand[h], h) : TempleRead{};
            if (both) s.armed = false, s.away = 0;  // (until it has been away from there)
            // still against the head: the hand's place in the head's axes from the last frame
            const quest::Vec3 rel{r.side, r.up, r.behind};
            float speed = 0;
            if (s.was_valid && dt > 1e-4 && r.in_zone) speed = quest::length(rel - s.rel) / static_cast<float>(dt);
            s.speed = s.speed * 0.6f + speed * 0.4f;  // a little smoothing (tracking jitter near the head)
            s.rel = rel;
            s.was_valid = live && in.hand[h].valid;
            if (r.in_zone && s.speed > kTempleStillMax) r.in_zone = false;
            if (r.in_zone) {
                if (s.held < 0) {
                    s.held = 0;
                    if (s.armed && !ask.touched) ask.touched = true, ask.hand = h;
                } else {
                    s.held += static_cast<float>(dt);
                }
                s.away = 0;
                if (s.armed && s.held >= kSenseHoldSeconds) {
                    s.armed = false;  // one use a touch
                    decide(ask, in, h);
                    break;
                }
            } else {
                s.held = -1;
                s.away += static_cast<float>(dt);
                if (s.away >= kSenseRearmSeconds || !live) s.armed = true;
            }
        }
        if (ask.fire) m_busy = true;  // until started() or refused()
        return ask;
    }
    // The game started the slow motion (the hook): the cooldown runs from now. `outlasts`: it may last longer than the
    // cooldown (all but 0.6.5's 3 s): ended() says when it is over, and until then it is not ready again.
    // 0.6.8: `seconds` the use's (its charge as begun; 0 until he ends it), `length` the option's seconds (0 until he ends it):
    // given (seconds >= 0), any run is on until ended() and his use ends it; a timed one takes its charge. Not given (the
    // gesture alone, as 0.6.7 called it): 0.6.7's way.
    void started(double now, float cooldown, bool outlasts = false, float seconds = -1, float length = 0) {
        m_busy = false;
        m_used = true;
        m_back_told = false;
        m_running = outlasts;
        m_ending = false;
        m_ready_at = now + std::max(0.0f, cooldown);
        m_on = seconds >= 0;
        m_start = now;
        m_end_at = -1;
        m_len = m_on && length > 0 && seconds > 0 ? length : 0.0f;
        m_cool = cooldown;
        m_c0 = m_len > 0 ? std::min(seconds, m_len) : 0.0f;
        // a timed one: full again `rest - length` after its charge has run out (a full one: its rest after its start, 0.6.7's)
        if (m_len > 0 && m_c0 < m_len) m_ready_at = now + m_c0 + refill_seconds(m_len);
    }
    // The game did not (its own slow motion was on, or the call was not made): no cooldown taken.
    void refused() { m_busy = false; }
    // 0.6.6: the port's slow motion is over (its time, his binding, the game's own took over, play stopped).
    // 0.6.8: ended by his use (decide: m_end_at), a timed one keeps what it did not use: full again sooner.
    void ended(double now = -1) {
        (void)now;
        m_running = false;
        if (m_on && m_len > 0 && m_end_at >= 0) {
            const double used = std::clamp(m_end_at - m_start, 0.0, static_cast<double>(m_c0));
            const float left = m_c0 - static_cast<float>(used);
            m_kept = left;
            m_ready_at = m_end_at + refill_seconds(m_len - left);
        }
        m_on = false;
    }
    bool busy() const { return m_busy; }
    bool running() const { return m_running; }
    bool on() const { return m_on; }          // 0.6.8: a run of the port's (any length), started() .. ended()
    float kept() const { return m_kept; }     // 0.6.8: the seconds his last end kept
    // 0.6.8: a timed one's charge now (seconds; `length` the option's): full but for a use's refill (0.6.7's rest).
    float charge(double now, float length) const {
        if (length <= 0) return 0;
        if (m_on) return std::max(0.0f, std::min(length, m_c0 - static_cast<float>(now - m_start)));
        if (m_len <= 0 || now >= m_ready_at) return length;
        const float refill = refill_seconds(m_len);
        if (!(refill > 1e-4f)) return length;
        const float c = m_len - static_cast<float>(m_ready_at - now) * (m_len / refill);
        return std::clamp(c, 0.0f, length);
    }
    const SenseClickCount& clicks() const { return m_click.count; }
    double ready_at() const { return m_ready_at; }
    float held(int h) const { return m_hand[h].held; }

private:
    // Seconds an empty charge of `seconds` takes to refill (the rest less the length, for each of its seconds).
    float refill_seconds(float seconds) const {
        return m_len > 0 ? std::max(0.0f, seconds) * std::max(0.0f, m_cool - m_len) / m_len : 0.0f;
    }
    // A use of the binding by hand `h`: begin it, end it, or not ready (the rest, or one running).
    void decide(SenseAsk& ask, const SenseInput& in, int h) {
        ask.hand = h;
        ask.touched = false;
        const bool timed = !in.until && in.length > 0;
        const float least = std::min(kSenseChargeLeast, in.length);
        const float c = timed ? charge(in.now, in.length) : 0.0f;
        if ((in.until && m_running && !m_ending) || (m_on && !m_ending && (in.until || timed))) {
            ask.end = m_ending = true;  // (0.6.8: a timed one too, its seconds kept)
            m_end_at = in.now;
        } else if (!m_busy && !m_running && (timed && m_len > 0 ? !m_on && c >= least - 1e-4f : in.now >= m_ready_at)) {
            ask.fire = true;
            ask.ms = !timed ? 0 : c >= in.length - 1e-4f ? sense_length_ms(static_cast<int>(std::lround(in.length)))
                                                         : static_cast<int>(std::lround(c * 1000.0f));
        } else {
            ask.not_ready = true;
            const float refill = refill_seconds(m_len);
            ask.left = timed && m_len > 0 && !m_on && refill > 1e-4f
                           ? std::max(0.0f, (least - c) * refill / m_len)
                           : static_cast<float>(std::max(0.0, m_ready_at - in.now));
        }
    }
    struct HandState {
        float held = -1;      // seconds at the temple in the pose (-1 not there)
        float away = 1;       // seconds away from it
        bool armed = true;    // may fire (it left the temple since its last use)
        bool was_valid = false;
        quest::Vec3 rel;
        float speed = 0;
    };
    HandState m_hand[2];
    double m_last = -1;
    double m_ready_at = -1e9;
    bool m_busy = false;
    bool m_used = false;
    bool m_back_told = true;
    bool m_running = false;  // 0.6.6: the port's slow motion is on (started() .. ended()) ...
    bool m_ending = false;   // ... and he has ended it (it eases out)
    // 0.6.8: any run of the port's (m_running: one that outlasts 0.6.5's 3 s, 0.6.6's), its start, his end, the length, the
    // rest and the charge it began with (a timed one), and what his last end kept
    bool m_on = false;
    double m_start = 0, m_end_at = -1;
    float m_len = 0, m_cool = 0, m_c0 = 0, m_kept = 0;
    SenseClick m_click;      // 0.6.6
    RestStickLayer m_layer;  // 0.6.6
};

// ---------------------------------------------------------------------------------------------------------------
// The feel: what each hand feels `t` seconds after the event (0 when it is over).

// The slow motion's start: a jolt in both hands, then a tingle that crawls from one hand to the other and fades.
inline float sense_tingle(float t, int hand) {
    if (t < 0) return 0;
    if (t < 0.12f) return 1.0f;
    const float u = t - 0.12f;
    if (u > 1.6f) return 0;
    const float base = 0.60f * std::exp(-u / 0.7f);
    const int phase = static_cast<int>(u * 16.0f) + hand;  // 8 pulses a second, the hands half a pulse apart
    return base * (phase % 2 == 0 ? 1.0f : 0.35f);
}
// Not ready (or the game's own slow motion on): two soft taps in the hand that asked.
inline float sense_not_ready(float t) {
    if (t < 0) return 0;
    if (t < 0.04f || (t >= 0.10f && t < 0.14f)) return 0.22f;
    return 0;
}
// The hand came to the temple: a faint tick (it is being read).
inline float sense_touch(float t) { return t >= 0 && t < 0.03f ? 0.12f : 0.0f; }
// The cooldown is over: a faint tick in both hands.
inline float sense_back(float t) { return t >= 0 && t < 0.05f ? 0.15f : 0.0f; }
// 0.6.6 until you end it: he ended it: one soft pulse in both hands, as the world speeds up again.
inline float sense_end(float t) { return t >= 0 && t < 0.08f ? 0.30f * (1.0f - t / 0.08f) + 0.10f : 0.0f; }

// May it begin over the game's slow motion now? ms = what is left of it: 0 none (the game ends every one with 0), -1 "until
// ended" (the bosses': never over those: ours would end theirs with it); frames = the game's three-frame one; freeze = it is
// only a hit-stop's 60 ms.
inline bool spidey_may_start(int ms, int frames, bool freeze) { return (ms == 0 || freeze) && frames <= 0; }

// ---------------------------------------------------------------------------------------------------------------
// 0.6.6 how long it lasts: what the frame wants of the one running (SenseHolder), and the game's side (SenseRun)

enum SenseHold : int {
    kHoldLet = 0,   // the game's timer runs and the last part eases out (0.6.4's and 0.6.5's way)
    kHoldKeep = 1,  // until he ends it: the timer kept topped up
    kHoldEase = 2,  // he ended it: ease out now
    kHoldEnd = 3,   // end it at once
};

// The frame's side: from began() on, once a frame while it runs.
class SenseHolder {
public:
    // 0.6.8 `outlasts`: longer than 0.6.5's 3 s (0.6.6's rules); one of 0.6.5's length is ended only by his use (it eases).
    void began(bool until, bool outlasts = true) {
        m_until = until;
        m_outlasts = outlasts || until;
        m_do = kHoldLet;
        m_lost = 0;
    }
    struct Now {
        bool running = false;   // SpideyGesture::running()
        bool enabled = false;   // the option on
        bool until = false;     // its length still "until you end it"
        bool world = false;     // 3D play (no cutscene, game menu or big screen; the phone or the VR options may be up)
        bool scene = false;     // a cutscene
        bool end = false;       // he made the binding (SenseAsk.end)
    };
    SenseHold frame(const Now& n, double dt) {
        if (!n.running) return m_do = kHoldLet;
        if (!m_outlasts) return m_do = m_do == kHoldEase || n.end ? kHoldEase : kHoldLet;  // (0.6.8)
        // until he ends it: gone with 3D play; a timed one: only a cutscene ends it
        const bool lost = m_until ? !n.world : n.scene;
        m_lost = lost ? m_lost + std::clamp(dt, 0.0, 0.1) : 0.0;
        if (m_do == kHoldEnd || !n.enabled || m_lost >= kSenseKeepLost) return m_do = kHoldEnd;
        if (m_do == kHoldEase || n.end) return m_do = kHoldEase;
        return m_do = m_until && n.until ? kHoldKeep : kHoldLet;
    }

private:
    bool m_until = false;
    bool m_outlasts = true;
    SenseHold m_do = kHoldLet;
    double m_lost = 0;
};

enum class SenseDo {
    kNothing,
    kStart,   // SetSlowMotion(kSenseFactor, ms, 0), asked by him; then began()
    kAgain,   // the same: until he ends it, the game's own slow motion over it is done; then began()
    kLonger,  // the game's timer set to ms, nothing else (SetSlowMotion would begin the sound's 100 ms fade again)
    kEase,    // SetSlowMotion(kSenseRampFactor, ms, 0)
    kEnd,     // EndSlowMotion()
};
struct SenseStep {
    SenseDo what = SenseDo::kNothing;
    int ms = 0;
};

// The game's side: once a game step, at the entry of the game's slow-motion update, before it counts the step off.
class SenseRun {
public:
    // 1.0.1 (item 101): whose: the Spider-Sense's, or the Flash's (vr/flash_time.h) with speeds of its own, by which each knows its own.
    explicit SenseRun(int factor = kSenseFactor, int ramp = kSenseRampFactor) : m_factor(factor), m_ramp(ramp) {}
    void factor(int f) { m_factor = f; }  // (before it begins)
    int factor() const { return m_factor; }
    int ramp() const { return m_ramp; }
    // `ask`: begin one of `ask_ms` (0: until he ends it). `can_call()`: the calls may be made (asked only when one is wanted).
    template <class Can>
    SenseStep step(const SlowNow& s, bool freeze, bool ask, int ask_ms, SenseHold hold, Can&& can_call) {
        if (m_ours && (s.ms <= 0 || s.factor != m_factor)) m_ours = false;  // over, or the game's own now
        if (m_easing && (s.ms <= 0 || s.factor != m_ramp)) m_easing = false;
        if (ask) {
            if (!spidey_may_start(s.ms, s.frames, freeze) || !can_call()) return {};
            m_until = ask_ms <= 0;
            return {SenseDo::kStart, m_until ? kSenseChunkMs : ask_ms};
        }
        if (hold == kHoldEnd) {
            const bool mine = m_ours || m_easing;
            m_ours = m_easing = m_until = false;
            return {mine && can_call() ? SenseDo::kEnd : SenseDo::kNothing, 0};
        }
        if (m_until && hold == kHoldKeep) {
            if (m_ours) return {s.ms < kSenseTopUpMs ? SenseDo::kLonger : SenseDo::kNothing, kSenseChunkMs};
            const bool again = spidey_may_start(s.ms, s.frames, freeze) && can_call();
            return {again ? SenseDo::kAgain : SenseDo::kNothing, kSenseChunkMs};
        }
        m_until = false;
        if (m_ours && (s.ms <= kSenseRampMs || hold == kHoldEase)) {
            // the last part eases back toward full speed (then the game's own timer ends it)
            m_ours = false;
            m_easing = can_call();
            return {m_easing ? SenseDo::kEase : SenseDo::kNothing, std::min(s.ms, kSenseRampMs)};
        }
        return {};
    }
    // After kStart or kAgain: what the game has now. False: it did not take it.
    bool began(const SlowNow& s, SenseDo what) {
        m_ours = s.ms > 0 && s.factor == m_factor;
        m_easing = false;
        if (!m_ours && what == SenseDo::kStart) m_until = false;
        return m_ours;
    }
    // His slow motion is not over yet (the last part eases out; until he ends it: the game's own may be over it).
    bool on() const { return m_ours || m_easing || m_until; }

private:
    bool m_ours = false;    // the one running is the port's
    bool m_easing = false;  // its last part
    bool m_until = false;   // until he ends it
    int m_factor, m_ramp;
};

}  // namespace tvr

#ifdef __ANDROID__
#include "core/host.h"
#include "xr.h"
#include "vr/play_log.h"

namespace tvr {

// What the VR frame does with this frame of it.
struct SpideyFrame {
    float amp[2] = {0, 0};  // what each hand feels now (0 nothing)
    bool hint = false;      // time for its hint (the option on, some play seen)
    bool started = false;   // the slow motion just began ...
    bool silent = false;    // ... and the game's own sound did not play: the port's is wanted
};

// Once a frame, BEFORE the game's step (the game's thread): reads the gesture, asks the hook for the slow motion,
// takes what the hook did in the last step (the log, the cooldown, the feel). `play`: 3D play in the headset with
// nothing in front of it (menus, phone, VR options, cutscene).
struct SpideyHow {  // 0.6.6
    int with = kSenseClick;  // option spidey_sense_with
    int length = 5;          // option spidey_sense_length
    SenseButtons buttons;    // sense_buttons of the controls the motion got
    bool world = false;      // 3D play, whatever is in front of it
    bool scene = false;      // a cutscene
};
SpideyFrame spidey_sense_frame(const quest::FrameInfo& fi, bool enabled, float cooldown, const SpideyHow& how, bool play,
                               double now);

// The hook at the game's slow-motion update (0x331168; game_events.cpp's list).
bool spidey_slowmo_hook(Cpu& cpu);

// 0.6.5 the hit-stop (option hit_stop; hit_stop.h). Each frame before the game's step: whether it may be (the option on,
// 3D play). A hard punch that landed asks for one; the game's next step begins it, after the Spider-Sense's turn.
void hit_stop_allow(bool on);
void hit_stop_ask(int ms = kHitStopMs);  // 1.0.1: how long (combat_feel.h stop_ms; 1.0.0's 60 ms by default)
void hit_stop_step();  // (game_events.cpp step_hook, after spidey_slowmo_hook)
HitStopCount hit_stop_stats();  // since the last call
bool hit_stop_froze();         // the game has frozen for a hard punch in this run (its hint waits for that)

// One of the game's own sounds (its event's name, a literal), not placed, at the game's next step, as the game plays
// them: "ev_mc_web_shot" for a zip, 0.6.10 "ev_mc_web_fly" (web_sound.h) for a web the port shoots. Nothing while the game
// has no sound yet. 0.6.10: true when it was taken (false: four already wait for this step).
bool game_sound(const char* event);
// 1.0.2 (web_sound.h voice_of): the port's quick way for one of the game's sounds, asked first by game_sound: true = it plays now.
// nullptr asks whether it can play at all. Unset, or false: the game's own way, as before.
using SoundVoice = bool (*)(const char* event);
void game_sound_voice(SoundVoice play);
bool game_sound_quick(const char* event);  // only the quick way: false = it cannot play, nothing was asked of the game
float game_effects_volume();  // the game's own effects slider times its master one, 0 .. 1 (-1: not read yet)
playlog::Sounds& sounds_told();  // 1.0.1 (item 88, play_log.h): what became of each
// 0.6.10: the port's calls of the game's sounds can play now (the game's sound manager made, the calls not off after a crash,
// the game's steps taking the queue: within the last half second)
bool game_sounds_work();

// 1.0.1 (item 97): the listener of the game's 3D sound (0x4da898, its sound step: r0 = the sound manager). The game puts it at its own
// camera, every fifth step; in first person that is the camera behind him, so turning the head did not turn the sound.
struct Ears {
    bool on = false;                       // first person (or a cutscene round him): his real head
    float eye[3] = {}, fwd[3] = {}, up[3] = {};  // world; unit
};
void ears_say(const Ears& ears);
bool ear_hook(Cpu& cpu);
long ears_heard();                         // steps heard from his head, for the log
bool port_sound_playing();  // 1.0.1 (item 77): the game's sound call now running on this thread is the port's own
// 1.0.1 (web_sound.h Takers): the HUD's update (game_events.cpp hud_clips_hook, every step the HUD is up) takes the queue in a
// step whose gameplay the game skipped (it holds its play: the tutorial's cards after a load), so a web shot then sounds at once
void game_sounds_hud_step();

// 1.0.1 (item 101) THE FLASH'S: the same slow motion of the game's, with a speed of its own (vr/flash_time.h), without the Spider-Sense's
// sound. The frame says each time what it wants; the hook answers in the game's step. Nothing of it runs until one was asked for.
void world_slow_say(int factor, bool ask, SenseHold hold);
int world_slow_answer();  // since the last call: 1 it began, -1 the game has one of its own (or the calls are off)
bool world_slow_on();     // it is not over yet (its last part included)
long world_slow_again();  // since the last call: begun again after one of the game's own

// The game clock's speed now (1 normal; the slow motion's, whoever started it); 1 when unreadable.
float spidey_game_time_scale();

struct SpideyStats {
    long asked = 0, started = 0, refused = 0, not_ready = 0;  // uses asked, begun, refused (the game's own slow motion)
    long sounds = 0;      // the game's sounds played for the port
    long hook_runs = 0;
    long again = 0, ended = 0;  // 0.6.6 until he ends it: begun again after the game's own; ended by him or with 3D play
    long clicks = 0, click_held = 0, click_guarded = 0;  // 0.6.6 the stick's click: pressed, held (L2), refused by a guard
    long guard_stick = 0, guard_button = 0, guard_blocked = 0;  // 0.6.8 ... by the stick pushed, a button, blocked
    long click_slow_ok = 0, click_out_ok = 0;  // 0.6.9 (fix15): counted that 0.6.8 refused: held 0.2-0.4 s; the stick held out
    long ended_by_him = 0;  // 0.6.8 ended by his use (its seconds kept)
};
SpideyStats spidey_stats();  // since the last call (the 10 s log)

}  // namespace tvr
#endif
