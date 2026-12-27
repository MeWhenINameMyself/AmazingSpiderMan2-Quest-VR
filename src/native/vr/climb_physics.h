// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.5 Climbing with the hands and wall runs (the owner: "be sure climbing works. When near a wall / gripping at a wall
// (make sure the hand detects when it's right on a wall before it allows you to grip it to climb) you can click grip and
// the hand properly latches on to the wall and you can climb, using both hands of course. You can launch yourself off a
// wall using one hand as needed, and when near a ledge you auto climb / clamber. Make sure wall running / traversal in
// general is as good as can be." and "if swinging, and you hit a wall, you wall run on it and keep momentum").
//   - A hand is ON a surface when its palm is within kClimbReach of a surface the hand touch found there (overlay.h: the
//     depth fitted with planes), facing it, near where it was seen (or held on it by the touch, the real hand a little
//     inside). Only then does a FRESH press of its grip latch it (latch_step: the one exception to "the grip alone is a
//     fist"); a grip closed in the air, or before the hand came to the wall, stays a fist, and in a fight the fist wins.
//   - A latched hand is fixed where it took hold; his body moves so that the hand stays there: the hand drawn down lifts
//     him as far as it moves (VR climbing's rule: The Climb, Half-Life: Alyx's ladders, Boneworks). Two hands: the middle
//     of what each asks, so either can climb on while the other holds; a hand stretched past kClimbSlip lets go.
//   - Let go of the last hold with the arm moving: a throw, the arm's speed the other way times kThrowGain, the classic
//     "launch off the wall". Slower: a plain let-go.
//   - The holds down at his chest and the wall open before his eyes (or a hold on the top itself): he clambers over, on
//     his own (the game's own climb to the roof where he is in the game's wall state).
//   - A swing or a flight that meets a wall turns into a wall run along it: the speed along the wall is kept (the part
//     into it taken out, some of it turned up the wall), slowing gradually; the stick steers it.
// 0.6.8 (move46; the owner: "grip alone = fist except a hand on or near a wall", "a push off the wall ... frees him and
// flies him off", "the game's own stick-to-wall catches him straight back"; logs_13/14: no hold taken in either run, no
// press within the 6 cm of right on, the touch fitting planes in far more frames than it said the hand touched):
//   - A grip NEAR a wall takes it too (climb_near: the palm within kClimbNear, facing it, over where it was seen, the
//     hand calm; climb_near_wall: a wall, not a floor, top or ceiling): the hold is where the hand is, and his drawn hand
//     goes onto the surface (climb_take). Far from any wall, on the floor he stands on and in a fight the grip stays a fist.
//   - Open hands thrust at the wall he is on, no hold (PushOff), once the thrust has ended with the hand still open
//     (PushHand: a reach whose grip closes at the wall is a hold): off it and flown, as a throw is (climb_throw).
//   - After a throw or a push the game's own wall may not take him back for kPushNoWall (a jump, a web: kNoWall).
// Pure functions (tests/climb_test.cpp, tools/test_climb.py): metres, metres a second, the game's world (`up` its up;
// the latch and the throw's meter in whatever space the caller has). vr/climb.cpp drives the game with them.
#pragma once
#include <algorithm>
#include <cmath>

#include "xr.h"

namespace tvr {

namespace climb_detail {
inline float dot(const quest::Vec3& a, const quest::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline quest::Vec3 cross(const quest::Vec3& a, const quest::Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline quest::Vec3 unit(const quest::Vec3& a) {
    const float l = quest::length(a);
    return l > 1e-5f ? a * (1.0f / l) : quest::Vec3{0, 0, 0};
}
inline bool finite(const quest::Vec3& a) { return std::isfinite(a.x + a.y + a.z); }
inline quest::Vec3 flat(const quest::Vec3& a, const quest::Vec3& n) { return a - n * dot(a, n); }  // along the plane of n
}  // namespace climb_detail

// ---------------------------------------------------------------------------------------------------------------
// The hand on a surface

constexpr float kClimbReach = 0.06f;      // m: the palm at most this far off the surface (the touch rests it 4 mm off)
constexpr float kClimbInside = 0.05f;     // m: ... or this far into it (a frame late, a fast hand)
constexpr float kClimbPressed = 0.22f;    // m: ... or this far, when the touch keeps the hand he sees on that surface
constexpr float kClimbSupport = 0.16f;    // m: and this near a point the touch saw on it (no far reach of a plane)
constexpr float kClimbFacing = 0.35f;     // the palm's way out against the surface's normal: at most this (facing it, or
                                          // on its side; never the back of the hand)
constexpr float kClimbFloor = 0.80f;      // a surface whose normal is this much up is a floor or a top
constexpr float kClimbWall = 0.50f;       // ... and one this little up or down is a wall

// How far the palm (at `palm`, its way out of the palm `palm_out`, unit) is off a surface the touch fitted (a point
// `at` on it, its normal `n` out of it, unit; `sup` the points it was seen at, `nsup` of them), in metres; negative:
// the hand is not on it (too far, behind it, facing away, or away from where it was seen). `pushed`: how far the touch
// keeps the hand out of the surfaces now (metres).
inline float climb_contact(const quest::Vec3& palm, const quest::Vec3& palm_out, const quest::Vec3& at,
                           const quest::Vec3& n, const quest::Vec3* sup, int nsup, float pushed = 0) {
    using namespace climb_detail;
    if (!finite(palm) || !finite(palm_out) || !finite(at) || !finite(n)) return -1;
    const float nl = quest::length(n);
    if (!(nl > 0.5f && nl < 1.5f)) return -1;
    const quest::Vec3 nn = n * (1.0f / nl);
    const float off = dot(palm - at, nn);
    if (off > kClimbReach) return -1;
    if (off < -kClimbInside && !(off >= -kClimbPressed && pushed >= -0.6f * off)) return -1;
    if (dot(palm_out, nn) > kClimbFacing) return -1;
    if (sup != nullptr && nsup > 0) {
        const quest::Vec3 on = palm - nn * off;
        float best = 1e9f;
        for (int i = 0; i < nsup; i++) {
            if (finite(sup[i])) best = std::min(best, quest::length(sup[i] - on));
        }
        if (!(best <= kClimbSupport)) return -1;
    }
    return std::max(off, 0.0f);
}

// Whether the grip may latch a surface of normal `n` (world, unit) at all: never the floor he stands on (that is a fist
// on the ground); anything else is a wall, a ledge's top, a ceiling.
inline bool climb_latchable(const quest::Vec3& n, const quest::Vec3& up, bool standing) {
    using namespace climb_detail;
    if (!finite(n) || !finite(up)) return false;
    return !(standing && dot(n, up) > kClimbFloor);
}

// 0.6.8 A surface NEAR the palm: the grip takes it too (the touch fits its planes to what it sees within 40 cm of the palm,
// overlay.cpp kNear: 30 cm leaves room for the probes round the palm to find it). How far the palm is off it (metres), or
// negative: farther than kClimbNear, inside it, the back of the hand to it, or away from where it was seen.
constexpr float kClimbNear = 0.30f;         // m
constexpr float kClimbNearSupport = 0.25f;  // m: the point under the palm this near a point the touch saw on it
constexpr float kLatchNearCalm = 2.0f;      // m/s of the hand against the body: faster, a fist thrown at it stays a fist
inline float climb_near(const quest::Vec3& palm, const quest::Vec3& palm_out, const quest::Vec3& at, const quest::Vec3& n,
                        const quest::Vec3* sup, int nsup) {
    using namespace climb_detail;
    if (!finite(palm) || !finite(palm_out) || !finite(at) || !finite(n)) return -1;
    const float nl = quest::length(n);
    if (!(nl > 0.5f && nl < 1.5f)) return -1;
    const quest::Vec3 nn = n * (1.0f / nl);
    const float off = dot(palm - at, nn);
    if (!(off <= kClimbNear) || off < -kClimbInside) return -1;
    if (dot(palm_out, nn) > kClimbFacing) return -1;
    if (sup != nullptr && nsup > 0) {
        const quest::Vec3 on = palm - nn * off;
        float best = 1e9f;
        for (int i = 0; i < nsup; i++) {
            if (finite(sup[i])) best = std::min(best, quest::length(sup[i] - on));
        }
        if (!(best <= kClimbNearSupport)) return -1;
    }
    return std::max(off, 0.0f);
}
// Whether a grip may take the surface: right on it (climb_contact and the touch's word), or near it (climb_near: `near`
// its distance, negative none) with the hand calm.
inline bool climb_grip_reaches(bool right_on, float near, float hand_speed) {
    return right_on || (near >= 0 && near <= kClimbNear && std::isfinite(hand_speed) && hand_speed <= kLatchNearCalm);
}
// 0.6.8 (move47) Near it, only a WALL is taken (or a slope as steep; the owner: "a grip near a wall"): a floor or a top 30 cm
// under the hand as he lands, or a ceiling, is no hold for a grip near it (right on it: as 0.6.7).
inline bool climb_near_wall(const quest::Vec3& n, const quest::Vec3& up) {
    using namespace climb_detail;
    if (!finite(n) || !finite(up) || !(quest::length(n) > 0.5f) || !(quest::length(up) > 0.5f)) return false;
    return std::fabs(dot(unit(n), unit(up))) <= kClimbFloor;
}

// ---- the latch: one hand's decision each frame
constexpr float kLatchOn = 0.5f;          // the grip closes past this (the fist's own: motion.h grip_closed) ...
constexpr float kLatchOff = 0.35f;        // ... and opens below this
constexpr double kLatchLate = 0.05;       // s: the touch sees a surface some 3 frames late (its depth is read back): a
                                          // press this little before it said so counts, when the hand was calm ...
constexpr float kLatchCalm = 1.0f;        // ... m/s (a fist thrown at a wall closes before it and stays a fist)
constexpr double kLatchKeep = 0.05;       // s: one answer of the touch missed does not lose the surface
constexpr double kReadyAgain = 0.35;      // s off the wall before the tick that says "you can grip" comes again

// 1.0.1 (move87): what counts as a fight for the hands on a wall. The game's own fight always (the fist wins). The 8 s after a
// blow or a spider-sense warning (`echo`) only on his feet: up to 1.0.0 one warning made hands that held him on a wall let
// go of it, and none could take one for those 8 s.
inline bool climb_fight(bool fighting, bool echo, bool on_feet) { return fighting || (echo && on_feet); }

struct LatchIn {
    bool may = false;      // climbing on, his own view in Physics, in play, the hand tracked, no phone in it or behind it
    bool fight = false;    // a fight: the fist always wins
    bool web = false;      // this hand has a web of its own, or the other's is there to take: the web wins
    bool on = false;       // right on a surface that may be held (climb_contact, climb_latchable)
    float grip = 0;
    float speed = 0;       // m/s of the hand against the body
    double now = 0;
};
enum class LatchEvent { kNone, kReady, kTaken, kLetGo, kLost };  // kReady: the tick; kLost: let go, but not by him
struct LatchState {
    bool closed = false;   // the grip is closed
    bool latched = false;
    bool ready = false;    // a press now would latch
    bool fresh = false;    // the press has latched nothing yet, and may still (kLatchLate)
    double pressed_at = -10, on_at = -10, ready_at = -10;
    void drop() { latched = fresh = false; }  // (the port lets it go: the grip must open first)
};
inline LatchEvent latch_step(LatchState& s, const LatchIn& in) {
    const bool was = s.closed;
    s.closed = in.grip > (was ? kLatchOff : kLatchOn);
    const bool pressed = s.closed && !was;
    if (in.on) s.on_at = in.now;
    const bool can = in.may && !in.fight && !in.web && in.now - s.on_at <= kLatchKeep;
    if (s.latched) {
        s.ready = false;
        s.ready_at = in.now;
        if (!in.may || in.fight) {
            s.drop();
            return LatchEvent::kLost;
        }
        if (!s.closed) {
            s.drop();
            return LatchEvent::kLetGo;
        }
        return LatchEvent::kNone;
    }
    if (pressed) {
        s.fresh = in.may && !in.fight && !in.web;
        s.pressed_at = in.now;
    }
    if (!s.closed || !in.may || in.fight || in.web) s.fresh = false;
    if (can && s.fresh && (pressed || (in.now - s.pressed_at <= kLatchLate && in.speed <= kLatchCalm))) {
        s.latched = true;
        s.ready = s.fresh = false;
        s.ready_at = in.now;
        return LatchEvent::kTaken;
    }
    const bool ready = can && !s.closed;
    LatchEvent ev = LatchEvent::kNone;
    if (ready && !s.ready && in.now - s.ready_at > kReadyAgain) ev = LatchEvent::kReady;
    if (ready) s.ready_at = in.now;
    s.ready = ready;
    return ev;
}

// 0.6.8 (move47) What the latch is told of one hand each frame (LatchIn.on; called just before latch_step): right on a
// surface (the touch's word, as 0.6.7), or NEAR a wall (`near` the palm's distance off one it may hold, climb_near /
// climb_near_wall / climb_latchable; negative: none) with the hand calm (`speed` now, climb_grip_reaches). A grip closed
// while the hand was thrown (`peak`, its most in the last tenth of a second, ThrowMeter.take, faster than kLatchNearCalm:
// a punch, closed on the way or as it stops) takes nothing near a wall until it opens again, however soon the hand comes
// to rest there, nor by the latch's word kept from a moment ago (kLatchKeep) unless that was right on it (there 0.6.7's
// kLatchLate stands).
struct NearGrip {
    bool thrown = false;       // its grip closed as it was thrown
    double right_on_at = -10;  // right on a surface last
};
inline bool near_grip_step(NearGrip& g, LatchState& s, bool right_on, float near, float speed, float peak, float grip,
                           double now) {
    const bool closed = grip > (s.closed ? kLatchOff : kLatchOn);
    const float most = std::isfinite(peak) ? std::max(speed, peak) : peak;
    if (!closed) g.thrown = false;
    else if (!s.closed && !(std::isfinite(most) && most <= kLatchNearCalm)) g.thrown = true;
    if (right_on) {
        g.right_on_at = now;
        return true;
    }
    if (g.thrown && now - g.right_on_at > kLatchKeep) s.on_at = -10;
    return !g.thrown && climb_grip_reaches(false, near, speed);
}

// What keeps a hand from holding beyond the surface: the phone in that hand (it holds the phone, and lets go of a hold);
// or, the phone's menus on, a grip at the hip, where the phone is drawn from: a NEW grip there is the phone's. A hand
// that holds already keeps its hold as it passes the hip (a climber pulls his hold down to his waist).
inline bool climb_phone_bars(bool phone_in_hand, bool phone_menus, bool at_hip, bool held) {
    return phone_in_hand || (phone_menus && at_hip && !held);
}

// A new hold looked up in the world (the game's own ray, from kHoldRayOut out of the surface to kHoldRayIn into it):
// `met` its answer (1 it met something, 0 nothing, -1 it could not be cast). Nothing there (a person, a car, an effect
// the hand touch saw as a surface): no hold. Not cast: the touch's word stands.
constexpr float kHoldRayOut = 0.5f, kHoldRayIn = 0.8f;  // m
inline bool hold_in_world(int met) { return met != 0; }

// How far the drawn hand turns on the wall, about its normal `n`, as his own hand has turned since it took hold:
// `was`, `is` the fingers' way then and now (the same space). Radians about n (right-handed), at most `most`.
inline float hold_turn(const quest::Vec3& was, const quest::Vec3& is, const quest::Vec3& n, float most = 0.9f) {
    using namespace climb_detail;
    const quest::Vec3 a = flat(was, n), b = flat(is, n);
    if (quest::length(a) < 0.35f || quest::length(b) < 0.35f || !finite(a) || !finite(b)) return 0;
    const quest::Vec3 ua = unit(a), ub = unit(b);
    const float ang = std::atan2(dot(cross(ua, ub), n), dot(ua, ub));
    return std::clamp(ang, -most, most);
}

// ---------------------------------------------------------------------------------------------------------------
// Climbing

constexpr float kClimbFastest = 7.0f;     // m/s the body follows the hands at most
constexpr float kClimbFollow = 0.0152f;   // s: he closes on where his hands hold him with this (three fifths of it a step
constexpr float kClimbFollowMost = 0.65f; // ... of 1/72 s, never more than this: his eyes are read a step late at times, and
                                          // all of it at once would then ring)
constexpr float kClimbSlip = 0.45f;       // m: a hand held this far from its hold (the body could not follow) lets go
// 1.0.1 (move87): a snap turn swings the hand round his head in one step (0.6 m at 90 degrees): that is no slip, his body follows
constexpr float kClimbSlipTurn = 1.6f;   // m, for kClimbTurned
constexpr double kClimbTurned = 0.30;      // s after it
constexpr float kThrowLeast = 1.3f;       // m/s of the arm at the let-go: less is a plain let-go
constexpr float kThrowGain = 2.1f;        // a throw: the arm's speed at the let-go times this ...
constexpr float kThrowMost = 15.0f;       // ... at most (m/s; times the option climb_launch)
constexpr float kThrowUp = 1.5f;          // ... and a throw up or out gets this much more up (m/s): over the edge
constexpr float kThrowOff = 1.6f;         // ... and leaves the wall at least at this
constexpr double kThrowRecent = 0.10;     // s: the arm's best speed of this long before the let-go is the throw's

// One hand's hold on the world this step.
struct ClimbHold {
    bool on = false;
    int id = 0;               // another hold: another number
    quest::Vec3 anchor;       // where the hand holds (the world)
    quest::Vec3 n{0, 0, 1};   // the surface's normal there (out of it, unit)
    quest::Vec3 hand;         // the hand, from the point of him the game moves
};

struct ClimbIn {
    ClimbHold hold[2];
    quest::Vec3 up{0, 0, 1};
    bool turned = false;      // 1.0.1 (move87) a snap turn a moment ago (kClimbSlipTurn)
};

struct ClimbState {
    quest::Vec3 move;         // what to move him at this step (m/s)
    quest::Vec3 off;          // how far he is from where his hands hold him (m)
    float stretch[2] = {0, 0};  // how far each hand was from its hold at the step's start (metres, along the surface)
    bool slip[2] = {false, false};  // ... too far: that hand lets go
    int holds = 0;            // hands that hold
};

inline bool climb_wall_hold(const ClimbHold& c, const quest::Vec3& up) {
    return c.on && std::fabs(climb_detail::dot(climb_detail::unit(c.n), up)) < kClimbWall;
}

// How far he is from where a hand holds him (`at` the point of him the game moves): the hold less the hand. On a wall
// only along it: what keeps him at the wall is the wall (a hand drawn to the chest presses him to it, it does not stretch
// the arm, and one pushed at it does not push him off).
inline quest::Vec3 hold_error(const ClimbHold& c, const quest::Vec3& at, const quest::Vec3& up) {
    using namespace climb_detail;
    const quest::Vec3 e = c.anchor - c.hand - at;
    return climb_wall_hold(c, up) ? flat(e, unit(c.n)) : e;
}

// One step of the game (`dt` seconds): his speed on his hands, the middle of what each hand that holds asks.
inline void climb_step(ClimbState& s, const quest::Vec3& at, const ClimbIn& in, float dt) {
    using namespace climb_detail;
    s.move = s.off = {0, 0, 0};
    s.holds = 0;
    quest::Vec3 sum{0, 0, 0};
    // 1.0.1 (rev_move): a snap turn with his hands far apart on the wall (0.9 m and more at 90 degrees): his body can follow only
    // one of them, so the farther lets go at once and the other keeps him (else both slipped as kClimbTurned ended: he fell)
    int far = -1;
    if (in.turned && in.hold[0].on && in.hold[1].on) {
        const quest::Vec3 a = hold_error(in.hold[0], at, in.up), b = hold_error(in.hold[1], at, in.up);
        if (quest::length(a - b) > 1.9f * kClimbSlip) far = quest::length(a) > quest::length(b) ? 0 : 1;
    }
    for (int h = 0; h < 2; h++) {
        const ClimbHold& c = in.hold[h];
        s.slip[h] = false;
        s.stretch[h] = 0;
        if (!c.on || !finite(c.anchor) || !finite(c.hand) || !finite(at)) continue;
        const quest::Vec3 e = hold_error(c, at, in.up);
        s.stretch[h] = quest::length(e);
        if (h == far || !(s.stretch[h] <= (in.turned ? kClimbSlipTurn : kClimbSlip))) {
            s.slip[h] = true;
            continue;
        }
        sum = sum + e;
        s.holds++;
    }
    if (s.holds == 0) return;
    s.off = sum * (1.0f / static_cast<float>(s.holds));
    if (!(dt > 1e-4f)) return;
    const float share = std::min(1.0f - std::exp(-dt / kClimbFollow), kClimbFollowMost);
    quest::Vec3 m = s.off * (share / std::min(dt, 0.1f));
    const float l = quest::length(m);
    if (!finite(m)) m = {0, 0, 0};
    else if (l > kClimbFastest) m = m * (kClimbFastest / l);
    s.move = m;
}

// The arm's speed as it would move him (the hand's own against his body, the other way): its best of the last moment.
struct ThrowMeter {
    quest::Vec3 v, best;
    double best_at = -10;
    bool known = false;
    quest::Vec3 last;         // the hand against the body, last frame
    void clear() { *this = ThrowMeter{}; }
    // `hand` from the body (the head), metres, any fixed axes; `dt` the real time since the last
    void step(const quest::Vec3& hand, double now, float dt) {
        using namespace climb_detail;
        if (!finite(hand)) return;
        if (known && dt > 1e-3f) {
            const quest::Vec3 p = (last - hand) * (1.0f / dt);
            if (quest::length(p) < 12.0f) v = v + (p - v) * std::min(1.0f, dt / 0.035f);
            if (quest::length(v) >= quest::length(best) || now - best_at > kThrowRecent) best = v, best_at = now;
        }
        last = hand;
        known = true;
    }
    quest::Vec3 take(double now) const { return now - best_at <= kThrowRecent ? best : v; }
};

// The throw as the last hold lets go: `arm` its speed then (ThrowMeter, mapped to the world), `wall_out` the surface he
// held (unit; zero: none), `up`, `strength` the option climb_launch. Zero: no throw, a plain let-go (he falls, or the
// game keeps him on the wall).
inline quest::Vec3 climb_throw(const quest::Vec3& arm, const quest::Vec3& wall_out, const quest::Vec3& up, float strength) {
    using namespace climb_detail;
    if (!finite(arm) || !finite(wall_out)) return {0, 0, 0};
    const float speed = quest::length(arm);
    if (!(speed >= kThrowLeast)) return {0, 0, 0};
    const float k = std::isfinite(strength) ? std::clamp(strength, 0.5f, 2.0f) : 1.0f;
    quest::Vec3 v = arm * (kThrowGain * k);
    // a throw up, or out from the wall, lifts a little more (a leap off it clears the edge, a push off it flies)
    const quest::Vec3 n = unit(wall_out);
    if (dot(unit(arm), up) > 0.2f || dot(unit(arm), n) > 0.3f) v = v + up * kThrowUp;
    const float most = kThrowMost * std::max(1.0f, std::sqrt(k));
    const float l = quest::length(v);
    if (l > most) v = v * (most / l);
    if (quest::length(n) > 0.5f) {  // never into the wall, always clear of it
        const float off = dot(v, n);
        const float least = dot(n, up) > kClimbFloor ? 0.0f : kThrowOff;
        if (off < least) v = v + n * (least - off);
    }
    return v;
}

// 0.6.8 A push off the wall he is on: open hands (no hold) thrust at it, their arms' speed as it would move him (ThrowMeter,
// the world) out of it at kPushLeast (one hand) or kPushBoth (each, both at once), within some 45 degrees of straight out:
// the arm's speed of the push, flown as a throw (climb_throw). One push, then the hands must slow before the next.
constexpr float kPushLeast = 1.6f;          // m/s out of the wall, one hand
constexpr float kPushBoth = 1.1f;           // m/s out of it, each of both at once
constexpr float kPushAlong = 0.7f;          // its way at least this much straight out (cos)
constexpr float kPushBothGain = 1.3f;       // both hands: their middle times this
constexpr double kPushRest = 0.5;           // s after a push before another
struct PushOff {
    double at = -10;
    bool armed[2] = {true, true};
    // `open` each hand open, free and at the wall a moment ago; `arm` its arm's speed (world, m/s); `out` the wall's normal
    // (out of it); `may`: he is on it (the game's wall, or touching it in the air), no hold, no web, no clamber.
    quest::Vec3 step(const bool open[2], const quest::Vec3 arm[2], const quest::Vec3& out, bool may, double now) {
        using namespace climb_detail;
        const quest::Vec3 n = finite(out) ? unit(out) : quest::Vec3{0, 0, 0};
        float s[2] = {0, 0};
        bool ok[2] = {false, false};
        for (int h = 0; h < 2; h++) {
            if (!open[h] || !finite(arm[h])) {
                armed[h] = true;
                continue;
            }
            s[h] = dot(arm[h], n);
            ok[h] = s[h] > 0 && dot(unit(arm[h]), n) >= kPushAlong;
            if (s[h] < 0.5f * kPushBoth) armed[h] = true;
        }
        if (!may || !(quest::length(n) > 0.5f) || now - at < kPushRest) return {0, 0, 0};
        const bool one[2] = {armed[0] && ok[0] && s[0] >= kPushLeast, armed[1] && ok[1] && s[1] >= kPushLeast};
        const bool both = armed[0] && armed[1] && ok[0] && ok[1] && s[0] >= kPushBoth && s[1] >= kPushBoth;
        quest::Vec3 v{0, 0, 0};
        if (both) v = (arm[0] + arm[1]) * (0.5f * kPushBothGain);
        else if (one[0] || one[1]) v = one[0] && (!one[1] || s[0] >= s[1]) ? arm[0] : arm[1];
        else return {0, 0, 0};
        at = now;
        armed[0] = armed[1] = false;
        return v;
    }
};

// 0.6.8 (move47) One open hand's thrust as the lead sees it each frame (tasm2vr.cpp climb_hands), offered to PushOff only
// once it has ENDED with the hand still open: its speed down to kPushStop of its best, then kPushSettle more with the grip
// and the trigger let go. A reach for the wall whose grip closes as it gets there is a hold (or a fist), never a push; a
// fist is never one; an arm swung away from any wall neither (`at_wall` as it ends).
constexpr float kPushStop = 0.4f;     // its speed down to this part of its best: the thrust has ended
constexpr double kPushSettle = 0.12;  // s the hand stays open after that (a grip closing then: a hold, no push)
constexpr double kPushStale = 0.6;    // s: a best this old that has not ended is no thrust
constexpr double kPushOffer = 0.15;   // s a finished push is offered (climb.cpp's steps come at the game's rate)
struct PushHand {
    quest::Vec3 best{0, 0, 0};        // the thrust's best arm speed (the lead's own space, m/s)
    double best_at = -10, stop_at = -10, offer_until = -10;
    quest::Vec3 offer{0, 0, 0};
    void clear() { *this = PushHand{}; }
    // `open`: the hand open and free now (no grip, trigger, hold, web, phone, fight or swing); `at_wall`: on or near a wall a
    // moment ago; `v` its arm's speed now (ThrowMeter.v: the way it would move him). True while a finished thrust is
    // offered, `out` its best arm speed.
    bool step(bool open, bool at_wall, const quest::Vec3& v, double now, quest::Vec3& out) {
        using namespace climb_detail;
        if (!open || !finite(v)) {
            clear();
            return false;
        }
        if (now < offer_until) {
            out = offer;
            return true;
        }
        const float s = quest::length(v);
        if (best_at >= 0 && s > quest::length(best)) {
            best = v, best_at = now, stop_at = -10;  // (faster again: the thrust goes on)
        } else if (best_at < 0 && s >= kPushBoth) {
            best = v, best_at = now, stop_at = -10;  // a thrust begins
        } else if (best_at >= 0 && stop_at < 0 && s <= kPushStop * quest::length(best)) {
            stop_at = now;  // it has ended
        }
        if (best_at >= 0 && stop_at < 0 && now - best_at > kPushStale) best = {0, 0, 0}, best_at = -10;
        if (stop_at >= 0 && now - stop_at >= kPushSettle) {
            const quest::Vec3 b = best;
            clear();
            if (!at_wall) return false;
            offer = b;
            offer_until = now + kPushOffer;
            out = b;
            return true;
        }
        return false;
    }
};

// `from` turned toward `to` in the plane of `n`, by at most `most` radians: his facing on the wall (its sharp turns would
// be his body's). Straight against each other, or no way of its own: `to`.
inline quest::Vec3 turn_on_wall(const quest::Vec3& from, const quest::Vec3& to, const quest::Vec3& n, float most) {
    using namespace climb_detail;
    const quest::Vec3 t = unit(flat(to, n)), f = unit(flat(from, n));
    if (!finite(f) || quest::length(f) < 0.5f) return t;
    if (!finite(t) || quest::length(t) < 0.5f) return f;
    const float ang = std::atan2(dot(cross(f, t), n), dot(f, t));
    if (std::fabs(ang) <= most) return t;
    const float a = std::copysign(most, ang);
    return unit(f * std::cos(a) + cross(n, f) * std::sin(a));
}

// ---------------------------------------------------------------------------------------------------------------
// The ledge: clamber over

constexpr float kLedgeLow = 0.28f;        // m: a hold at least this far under his eyes is at his chest or lower ...
constexpr float kLedgeLowest = 1.50f;     // ... (no further)
constexpr float kClamberUp = 3.4f;        // m/s up past the edge ...
constexpr float kClamberOver = 3.0f;      // ... then onto the top
constexpr float kClamberClear = 0.10f;    // m: his feet this far over the edge
constexpr float kClamberIn = 0.60f;       // m: this far onto the top
constexpr double kClamberLongest = 1.6;   // s at most

// Whether the holds have brought him up to a ledge: a hand holds at his chest or lower (`eye` his eyes), a wall or a top.
// `in` the level way from him onto it (into the wall; from him to a top's hold), `hold` the holds' middle.
inline bool ledge_near(const quest::Vec3& eye, const ClimbIn& c, quest::Vec3& hold, quest::Vec3& in) {
    using namespace climb_detail;
    quest::Vec3 sum{0, 0, 0}, way{0, 0, 0};
    int n = 0;
    for (int h = 0; h < 2; h++) {
        const ClimbHold& k = c.hold[h];
        if (!k.on || !finite(k.anchor) || !finite(k.n)) continue;
        const float low = dot(eye - k.anchor, c.up);
        if (low < kLedgeLow || low > kLedgeLowest) continue;
        const quest::Vec3 nn = unit(k.n);
        const float u = dot(nn, c.up);
        if (std::fabs(u) < kClimbWall) way = way - unit(flat(nn, c.up));
        else if (u > kClimbFloor) way = way + unit(flat(k.anchor - eye, c.up));
        else continue;
        sum = sum + k.anchor;
        n++;
    }
    way = unit(way);
    if (n == 0 || quest::length(way) < 0.5f) return false;
    hold = sum * (1.0f / static_cast<float>(n));
    in = way;
    return true;
}

struct Clamber {
    bool on = false;
    quest::Vec3 top;          // a point of the top, over the holds
    quest::Vec3 in;           // the level way onto it
    float t = 0;
    bool done = false;        // over (or given up)
    void begin(const quest::Vec3& top_at, const quest::Vec3& way) {
        on = true;
        done = false;
        t = 0;
        top = top_at;
        in = way;
    }
    // His speed this step (m/s; `at` the point of him the game moves, his feet): up until his feet clear the edge, then
    // over onto the top, easing in. done: there, or given up.
    quest::Vec3 step(const quest::Vec3& at, const quest::Vec3& up, float dt) {
        using namespace climb_detail;
        if (!on) return {0, 0, 0};
        dt = std::clamp(dt, 0.0f, 0.1f);
        t += dt;
        const float below = dot(top - at, up) + kClamberClear;  // how far his feet are under the edge, cleared
        const quest::Vec3 left_v = flat(top + in * kClamberIn - at, up);
        const float left = std::max(0.0f, dot(left_v, in));
        if (t > kClamberLongest || !finite(at) || (below <= 0.02f && left < 0.06f)) {
            on = false;
            done = true;
            return {0, 0, 0};
        }
        const float ramp = std::min(1.0f, 0.35f + t * 4.0f);  // (no kick at the start)
        if (below > 0.02f) {  // still under the edge: up, and a little toward it once his hips are near it
            const float v = std::min(kClamberUp * ramp, below / std::max(dt, 1e-3f));
            return up * v + in * (below < 0.45f ? std::min(1.2f, left) : 0.0f);
        }
        const float v = std::min(std::min(kClamberOver, 0.8f + left * 5.0f), left / std::max(dt, 1e-3f));
        return in * v;
    }
};

// ---------------------------------------------------------------------------------------------------------------
// The wall run

constexpr float kRunWall = 0.30f;         // |normal . up| at most: a wall (the game's own rule, 0x28e090)
constexpr float kRunLeast = 4.0f;         // m/s on the wall to start a run (slower: the game's own way onto it)
constexpr float kRunLevel = 3.0f;         // ... and this much of his speed level along it, or into it (not a plain fall)
constexpr float kRunMost = 32.0f;         // m/s at most
constexpr float kRunLift = 0.35f;         // of the speed into the wall, this much turned up it on a glancing hit ...
constexpr float kRunLiftHead = 0.60f;     // ... and this much on a head-on one ...
constexpr float kRunLiftMost = 7.0f;      // ... m/s at most
constexpr float kRunDrag = 1.4f;          // m/s2 along the wall: he slows, gradually ...
constexpr float kRunTire = 2.5f;          // s: ... and from here on more and more ...
constexpr float kRunTireDrag = 3.0f;      // ... by this each second (no end all at once)
constexpr float kRunRiseDrag = 9.0f;      // m/s2 off a run up the wall (gravity, a little less than the air's) ...
constexpr float kRunRiseHeld = 3.5f;      // ... with the stick up it
constexpr float kRunSlide = 22.0f;        // m/s2: a fall along the wall slows this much (hands and feet on it)
constexpr float kRunSink = 2.0f;          // m/s2 a level run sinks ...
constexpr float kRunSinkMost = 0.8f;      // ... m/s at most, less the faster he runs, none as it ends
constexpr float kRunTurn = 2.4f;          // rad/s the stick turns his way on the wall
constexpr float kRunPush = 6.0f;          // m/s2 the stick along his way, while slower than ...
constexpr float kRunCruise = 7.0f;        // ... this
constexpr float kRunBrake = 12.0f;        // m/s2 the stick against his way
constexpr float kRunEnd = 1.2f;           // m/s: slower, the run is over (he clings there, the game's own)
constexpr float kRunOff = 5.0f;           // a jump off the run: m/s off the wall ...
constexpr float kRunOffUp = 3.5f;         // ... and up, his speed along it kept
constexpr float kRunStride = 1.15f;       // m a footstep

// His speed as a wall run begins, from his speed `v` as he meets the wall (its normal `n` out of it): the speed along the
// wall whole, what went into it taken out and some of that turned up the wall. False: no run (no wall, on his way off it,
// too slow, or only falling past it).
inline bool wall_run_speed(const quest::Vec3& v, const quest::Vec3& n, const quest::Vec3& up, quest::Vec3& out) {
    using namespace climb_detail;
    if (!finite(v) || !finite(n)) return false;
    const quest::Vec3 nn = unit(n);
    if (quest::length(nn) < 0.5f || !(std::fabs(dot(nn, up)) < kRunWall)) return false;
    const float into = -dot(v, nn), speed = quest::length(v);
    if (into < -0.5f || speed < 1e-3f) return false;
    const quest::Vec3 along = flat(v, nn);
    const quest::Vec3 wall_up = unit(flat(up, nn));
    const float rise = dot(along, wall_up);
    const float level = quest::length(along - wall_up * rise);
    if (std::max(level, into) < kRunLevel) return false;
    const float head_on = std::clamp(into / speed, 0.0f, 1.0f);
    const float lift = std::min(std::max(0.0f, into) * (kRunLift + (kRunLiftHead - kRunLift) * head_on), kRunLiftMost);
    out = along + wall_up * lift;
    const float l = quest::length(out);
    if (l < kRunLeast) return false;
    if (l > kRunMost) out = out * (kRunMost / l);
    return true;
}

// Whether a swing or a flight that has just met a wall becomes a wall run, and its speed (`out`): `v` his speed the step
// before he touched, `n` the wall's normal (out of it), `kind` the game's surface kind there (mover+0x98: 2 a wall he can
// be on, as the game's own 0x28e090 has it), `stick_into` the stick pushed into the wall (0..1). Too shallow (less than
// kRunInto m/s into it, and no stick into it), not a wall of kind 2, or no run by wall_run_speed: none.
constexpr float kRunInto = 0.8f;
inline bool wall_run_start(const quest::Vec3& v, const quest::Vec3& n, const quest::Vec3& up, unsigned kind,
                           float stick_into, quest::Vec3& out) {
    using namespace climb_detail;
    if (kind != 2 || !finite(v) || !finite(n)) return false;
    const float into = -dot(v, unit(n));
    if (!(into >= kRunInto || stick_into > 0.3f)) return false;
    return wall_run_speed(v, n, up, out);
}

// The game asks whether he may go onto the wall he touches (0x28e090, from every jump, fall and swing-out). kNo: he is
// on his way off one (for kNoWall after a throw, a jump or a web pulled off it; a clamber; the way off itself); kAsk: a
// hand holds that wall or a run goes onto it (the game's own test, his way made into the wall); else the game's own.
constexpr double kNoWall = 0.35;  // s
constexpr double kPushNoWall = 0.8;  // s, 0.6.8: after a throw or a push off it (it caught him straight back)
enum class OntoWall { kGame, kNo, kAsk };
inline OntoWall onto_wall(double now, double no_wall_until, bool away, bool want_wall) {
    if (now < no_wall_until || away) return OntoWall::kNo;
    return want_wall ? OntoWall::kAsk : OntoWall::kGame;
}

// A web pulled while the wall or a hand has him lets him go of it (ClimbAsk.web): until he has been off the wall for
// kNoWall, so that the next wall he meets, over the street, is a wall run again; or until a hand takes hold of one.
constexpr double kWebOffLongest = 1.0;  // s at most
struct WebOff {
    double until = -10, wall_at = -10;
    void pulled(double now) { until = now + kWebOffLongest, wall_at = now; }
    void taken() { until = -10; }
    // Each frame (`on_wall` the game's wall states, 26..31): whether it still lets him go of it.
    bool step(double now, bool on_wall) {
        if (on_wall) wall_at = now;
        if (now - wall_at > kNoWall) until = -10;
        return now < until;
    }
};

// 1.0.1 (item 101, speed.h) the Flash on a wall: `a` along it, `r` up it, m/s. The stick says where (into the wall is up); he neither tires
// nor sinks, and goes to `super` m/s. `loose`: s without the stick.
constexpr float kSuperTurn = 4.0f, kSuperPicksUp = 28.0f, kSuperRise = 24.0f;
inline void run_super(float& a, float& r, float& loose, float qs, float qu, float super, float dt) {
    if (std::sqrt(qs * qs + qu * qu) < 0.25f) {
        loose += dt;
        return;
    }
    loose = 0;
    const float speed = std::sqrt(a * a + r * r), is = std::atan2(r, a);
    const float way = is + std::clamp(quest::wrap_angle(std::atan2(qu, qs) - is), -kSuperTurn * dt, kSuperTurn * dt);
    const float v = speed + std::clamp(super - speed, -kSuperPicksUp * dt, kSuperPicksUp * dt);
    a = v * std::cos(way), r = std::min(kSuperRise, v * std::sin(way));
}

struct WallRun {
    bool on = false;
    float super = 0, loose = 0;  // (item 101) the Flash's: run_super; 0: everybody else's
    quest::Vec3 v;            // his speed on the wall (along it)
    quest::Vec3 n;            // the wall's normal (out of it)
    float t = 0;
    float metres = 0;
    float stride = 0;         // metres since the last footstep
    bool begin(const quest::Vec3& speed, const quest::Vec3& wall_out, const quest::Vec3& up) {
        quest::Vec3 s;
        if (!wall_run_speed(speed, wall_out, up, s)) return false;
        begin_at(s, wall_out);
        return true;
    }
    // ... at the speed `s` wall_run_start gave
    void begin_at(const quest::Vec3& s, const quest::Vec3& wall_out) {
        n = climb_detail::unit(wall_out);
        v = s;
        on = true;
        t = metres = stride = 0;
        super = loose = 0;
    }
    // The wall turned (the game's wall normal now): the speed laid along the new wall, kept.
    void follow(const quest::Vec3& wall_out) {
        using namespace climb_detail;
        const quest::Vec3 nn = unit(wall_out);
        if (quest::length(nn) < 0.5f || !finite(nn)) return;
        const float l = quest::length(v);
        const quest::Vec3 a = flat(v, nn);
        const float al = quest::length(a);
        if (al > 1e-3f) v = a * (l / al);
        n = nn;
    }
    // A step: slowing along it, up runs slowing faster (gravity), level runs sinking a little; `steer` the stick as a
    // level way in the world (0..1): along the wall it steers, into the wall it runs up, off it runs down. False: the
    // run is over.
    bool step(const quest::Vec3& steer, const quest::Vec3& up, float dt) {
        using namespace climb_detail;
        if (!on) return false;
        dt = std::clamp(dt, 0.0f, 0.1f);
        t += dt;
        const quest::Vec3 wall_up = unit(flat(up, n));
        const quest::Vec3 side = cross(wall_up, n);  // level, along the wall
        float a = dot(v, side), r = dot(v, wall_up);
        // the stick on the wall
        float qs = 0, qu = 0;
        if (finite(steer)) qs = dot(steer, side), qu = -dot(steer, n);
        if (super > 0) {
            run_super(a, r, loose, qs, qu, super, dt);
            v = side * a + wall_up * r;
            const float l = quest::length(v) * dt;
            metres += l, stride += l;
            return true;
        }
        const float q = std::min(1.0f, std::sqrt(qs * qs + qu * qu));
        const float speed0 = std::sqrt(a * a + r * r);
        const float ahead = q > 0.2f && speed0 > 1e-3f ? (a * qs + r * qu) / (speed0 * q) : 0.0f;  // 1 with it, -1 against
        if (q > 0.2f && speed0 > 1e-3f) {
            if (ahead > -0.5f) {  // turned toward the stick, the speed kept
                const float now = std::atan2(r, a), want = std::atan2(qu, qs);
                const float d = quest::wrap_angle(want - now);
                const float turn = std::clamp(d, -kRunTurn * q * dt, kRunTurn * q * dt);
                a = speed0 * std::cos(now + turn);
                r = speed0 * std::sin(now + turn);
                if (speed0 < kRunCruise && ahead > 0.5f) {
                    const float more = std::min(kRunPush * q * dt, kRunCruise - speed0) / speed0;
                    a += a * more;
                    r += r * more;
                }
            } else {  // against it: he brakes
                const float k = std::max(0.0f, speed0 - kRunBrake * q * dt) / speed0;
                a *= k;
                r *= k;
            }
        }
        // along: friction, growing as he tires
        {
            const float d = (kRunDrag + kRunTireDrag * std::max(0.0f, t - kRunTire)) *
                            (ahead > 0.5f && speed0 < kRunCruise + 0.5f && t < kRunTire ? 0.0f : 1.0f);
            const float l = std::fabs(a);
            a = l > 1e-4f ? a * (std::max(0.0f, l - d * dt) / l) : 0.0f;
        }
        // up and down
        if (r > 0) {
            r = std::max(0.0f, r - (qu > 0.5f ? kRunRiseHeld : kRunRiseDrag) * dt);
        } else if (!(q > 0.2f && qu < -0.5f)) {
            const float l = std::fabs(a);
            const float most = -kRunSinkMost * std::min(1.0f, l / 5.0f) * (1.15f - std::min(1.0f, l / 20.0f));
            if (r < most) r = std::min(most, r + kRunSlide * dt);  // (a fall along it, slowing)
            else r = std::max(most, r - kRunSink * dt);
        }
        v = side * a + wall_up * r;  // (never into the wall, never off it)
        const float l = quest::length(v);
        metres += l * dt;
        stride += l * dt;
        if (!(l >= kRunEnd)) {
            on = false;
            return false;
        }
        return true;
    }
    // A footstep of the run since the last call.
    bool footstep() {
        if (!on || stride < kRunStride) return false;
        stride = std::fmod(stride, kRunStride);
        return true;
    }
};

// A jump off a wall (A on a run, on a hold or at rest): the run's speed kept, off the wall and up.
inline quest::Vec3 wall_jump(const quest::Vec3& v, const quest::Vec3& n, const quest::Vec3& up) {
    using namespace climb_detail;
    const quest::Vec3 nn = unit(n);
    quest::Vec3 a = finite(v) ? flat(v, nn) : quest::Vec3{0, 0, 0};
    const float r = dot(a, up);
    if (r < 0) a = a - up * r;  // (a run that sank jumps up all the same)
    quest::Vec3 out = a * 0.95f + nn * kRunOff + up * kRunOffUp;
    const float l = quest::length(out);
    if (l > kRunMost) out = out * (kRunMost / l);
    return out;
}

// Over the top at the end of a run up the wall: what he had along it, a hop up and onto the roof.
inline quest::Vec3 wall_run_over(const quest::Vec3& v, const quest::Vec3& n, const quest::Vec3& up) {
    using namespace climb_detail;
    const quest::Vec3 nn = unit(n);
    const float rise = std::max(0.0f, dot(v, up));
    const quest::Vec3 level = flat(flat(v, nn), up);
    const quest::Vec3 in = unit(flat(nn, up)) * -1.0f;
    return level * 0.95f + up * std::clamp(rise * 0.5f, 2.0f, 5.0f) + in * std::clamp(rise * 0.7f, 4.0f, 9.0f);
}

// How hard the wall feels as he meets it at `into` m/s (0..1): a tap at 2 m/s, all of it from 16 on.
inline float wall_hit_feel(float into) {
    return std::isfinite(into) ? std::clamp(0.25f + (into - 2.0f) / 14.0f * 0.75f, 0.2f, 1.0f) : 0.5f;
}

// ---------------------------------------------------------------------------------------------------------------
// The view as his body changes on a wall: the game puts him onto the wall (and off it) in one step, its animation moves
// his head joint by half a metre in another. The eyes hang from that joint: such a jump is taken out of the view and
// given back over about 0.2 s. Steps once a frame however often it is asked (the camera is built several times a frame,
// before and after his update): each call works from the state the last frame ended with.
struct ViewEase {
    static constexpr float kJoint = 0.07f;   // m a frame: the head joint against his body, no animation is as quick
    static constexpr float kBody = 0.13f;    // m: his place, past what he moved last frame
    static constexpr float kMost = 1.2f;     // m: more is a cut: taken as it is
    static constexpr float kTau = 0.09f;     // s
    long frame = -1;
    bool have = false, pending = false;
    quest::Vec3 rel0, at0, step0, ease0, raw0;  // as the last frame ended (raw: what his place really moved)
    quest::Vec3 rel1, at1, step1, ease1, raw1;  // this frame's latest
    bool cut0 = false, cut1 = false;            // ... his place's move was taken out as a jump
    // `head` the joint, `body` his place (game units), `scale` units a metre; `on`: jumps are eased (else only what is
    // left of one runs out). What to add to the eyes' place.
    quest::Vec3 step(long f, bool on, const quest::Vec3& head, const quest::Vec3& body, float scale, float dt) {
        using namespace climb_detail;
        if (!finite(head) || !finite(body) || !(scale > 1e-3f)) return {0, 0, 0};
        if (f != frame) {
            have = pending && f - frame <= 3 && f > frame;
            if (have) rel0 = rel1, at0 = at1, step0 = step1, ease0 = ease1, raw0 = raw1, cut0 = cut1;
            frame = f;
            pending = false;
        }
        const quest::Vec3 rel = head - body;
        quest::Vec3 ease{0, 0, 0}, moved{0, 0, 0}, raw{0, 0, 0};
        bool cut_place = false;
        if (have) {
            ease = ease0 * std::exp(-std::clamp(dt, 0.0f, 0.1f) / kTau);
            raw = moved = body - at0;
            const quest::Vec3 turn = rel - rel0, extra = moved - step0;
            quest::Vec3 cut{0, 0, 0};
            if (quest::length(turn) > kJoint * scale) cut = cut + turn;
            // (a jump of his place is one step's: a step as big again just after it is a speed he has now, a launch,
            // and goes on as his own move; only that first step is eased)
            const bool goes_on = cut0 && quest::length(raw - raw0) < 0.5f * kBody * scale;
            if (quest::length(extra) > std::max(kBody * scale, 0.6f * quest::length(step0)) && !goes_on) {
                cut = cut + extra;
                moved = step0;
                cut_place = true;
            }
            if (on) ease = ease - cut;
            if (!on && quest::length(ease) < 0.002f * scale) ease = {0, 0, 0};
            if (quest::length(ease) > kMost * scale) ease = {0, 0, 0};
        }
        rel1 = rel, at1 = body, step1 = moved, ease1 = ease, raw1 = raw, cut1 = cut_place;
        pending = true;
        return ease;
    }
};

// ---------------------------------------------------------------------------------------------------------------
// 1.0.1 (item 55 a; the owner: "it seems like the game has a native animation for getting onto a wall that triggers ... it
// interrupts the flow of climbing naturally"): each time he goes onto a wall, which way he came and through which of the
// game's own transitions, for the headset's log (tasm2vr.cpp climb_after_step: "1.0.1 climb: onto the wall ..."). The clip
// is the game's GRAPH's, not its state's (Ghidra, session 85: AirToWall, type 31 = MCAirToWallState: vtable 0x12f7968, its
// enter 0x2663dc a bare return, its update 0x26604c nothing, its 20-byte object from 0x44be08 {vtable, owner, 0, -1, -1}
// holds no clip; the graph's nodes 38 AirToWall and 99 DoSwingToWall carry SA_Script 194 / 195 and end "IsAnimEnd or
// WaitMilliseconds > 100"; the animations air_to_wall, adjust_to_wall_normal and on_the_wall are looked up by name at
// 0x40a158 (their names at 0x11aaeac, 0x11aae78, 0x11aaeb8); from his feet the game's own 111-114 GroundToWall, StandToWall,
// NearWall 'idle_to_wall_idle', ClimbToWall SA_Script 192, no AirToWall). Told, not cut: cut, IsAnimEnd could end AirToWall
// at once (the praised catch's 100 ms, item 55 c) and his turn to the wall (adjust_to_wall_normal) could be lost.
enum class OntoBy { kHand, kRun, kFeet, kGame, kFeetDirect };
constexpr const char* onto_by_name(OntoBy b) {
    return b == OntoBy::kHand ? "a hand's hold" : b == OntoBy::kRun ? "a wall run" : b == OntoBy::kFeet ?
           "a hand from his feet (the game's jump)" : b == OntoBy::kFeetDirect ?
           "a hand from his feet: straight on (no jump)" : "the game's own (no hold of his)";
}

// 1.0.1 (item 55 a, the owner's moment: his video 15-20 s, his hands on a wall from a roof): from his feet a hold drawn
// down kJumpAsk asked the game's JUMP (the lead pressed R2: Idle [43] -> 33 -> 34 -> 35 JumpFromIdleStart
// 'jump_from_idle_start', which asks for the wall only after "WaitMilliseconds > 500"), then AirToWall, then OnWall: half
// a second of the game's jump before his hands had him on the wall. Option climb_from_feet_direct: a hold on a WALL drawn
// down lifts him straight off his feet by his hands, as a hold in the air does (no weight, the hands' speed, drawn to the
// wall, the game told he is far from the ground): the game's own way off his feet (MC.gr.txt: Idle [43] -> 108 "WaitMilli-
// seconds > 50 and FallingTimer > 50 and DistanceToGround > 300", Run [45] -> 108 "Falling" = mover+0xd8 > 100 ms, the port's
// off_feet), whose FIRST question is the wall's (108 -> 36 FallToWall "CanMCFallToWall", no wait: the port's own ask, as in
// the air) -> AirToWall (its 100 ms, as the praised catch) -> OnWall. No R2, no jump, no 500 ms. Should the game keep him
// on his feet all the same for kFeetLiftWait, the jump as before (until he is off his feet or lets go). A hold on no wall
// (a top, a rail), any state on his feet but the game's Idle (Run [45] asks its auto edge jump, 106 "WaitMilliseconds > 100
// and CanMCDoAutoEdgeJump", before "Falling") and the option Off: the jump exactly as before.
enum class FeetHold { kNone, kLift, kJump };
constexpr double kFeetLiftWait = 0.15;  // s on his feet with the lift asked, then the game's jump as before
struct FeetLift {
    double since = -1;          // the lift asked since (-1: not now)
    bool failed = false;        // the game kept him on his feet: the jump for these holds
    long lifts = 0, jumps = 0;  // lifts begun; ... that ended in the jump as before (counts for the log)
    void off() { since = -1, failed = false; }
    // Each step that a hand holds him on his feet (any other step: off()): `direct` the option, `drawn` the holds drawn
    // down past kJumpAsk, `wall` one of them on a wall as he stands in the game's Idle. kJump: the lead presses R2 (as 1.0.0
    // did whenever `drawn`).
    FeetHold step(bool direct, bool drawn, bool wall, double now) {
        if (!direct) {
            off();
            return drawn ? FeetHold::kJump : FeetHold::kNone;
        }
        if (failed) return drawn ? FeetHold::kJump : FeetHold::kNone;
        if (since < 0) {
            if (!(drawn && wall)) return drawn ? FeetHold::kJump : FeetHold::kNone;
            since = now;
            lifts++;
        }
        if (now - since <= kFeetLiftWait) return FeetHold::kLift;
        since = -1;
        failed = true;
        jumps++;
        return drawn ? FeetHold::kJump : FeetHold::kNone;
    }
};
struct OntoWallEvent {
    bool on = false;            // he came onto the wall at this step (OnWall, type 26, began)
    OntoBy by = OntoBy::kGame;
    int from = -1;              // the game's last state before the wall's (its type)
    bool air_to_wall = false;   // through the game's AirToWall (31): its get-onto-the-wall clip
    double at = 0;              // s (when the wall's states began)
    float took = 0;             // s in AirToWall
};
constexpr bool wall_type(int t) { return t >= 26 && t <= 31; }
struct OntoWallWatch {
    static constexpr double kFeetFor = 2.0;  // s: a hold drawn down from his feet (the jump asked) counts for this long
    int last = -1;              // the type at the last step
    int before = -1;            // the last type outside the wall's
    double began = -1;          // the wall's states began (AirToWall, or OnWall at once); -1: not under way
    bool through = false;       // ... through AirToWall
    double feet_at = -100;      // the last jump a hold asked from his feet
    double lift_at = -100;      // 1.0.1 the last step a hold lifted him straight off his feet (FeetLift kLift)
    bool hand = false, run = false;  // a hold or a run had him as the wall's states began (or since)
    // Once a frame: the game's state type now (-1 unknown: nothing told), whether a hand holds him, a wall run has him, and
    // a jump is asked of the game from his feet by a hold drawn down (ClimbDriveState.want_jump on the ground), or a hold
    // lifts him straight off his feet (ClimbDriveState.feet_lift).
    OntoWallEvent step(int type, double now, bool holds, bool running, bool feet_jump, bool feet_lift = false) {
        OntoWallEvent e;
        if (feet_jump) feet_at = now;
        if (feet_lift) lift_at = now;
        if (type < 0) {
            last = type;
            began = -1;
            return e;
        }
        if (wall_type(type) && !wall_type(last) && last >= 0) {
            began = now, through = type == 31, hand = holds, run = running;
        } else if (began >= 0) {
            hand = hand || holds, run = run || running;
            through = through || type == 31;
        }
        if (!wall_type(type)) before = type, began = -1;
        if (type == 26 && last != 26 && began >= 0 && (last == 31 || !wall_type(last))) {
            e.on = true;
            e.from = before;
            e.air_to_wall = through;
            e.at = began;
            e.took = through ? static_cast<float>(now - began) : 0.0f;
            // (from his feet: the newer of the jump and the lift, within kFeetFor)
            const double feet = std::max(feet_at, lift_at);
            e.by = hand ? (now - feet <= kFeetFor ? (lift_at > feet_at ? OntoBy::kFeetDirect : OntoBy::kFeet) : OntoBy::kHand) :
                   run ? OntoBy::kRun : OntoBy::kGame;
            began = -1;
        }
        last = type;
        return e;
    }
};

}  // namespace tvr
