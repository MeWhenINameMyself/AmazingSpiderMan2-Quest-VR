// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/motion.h"

#include <algorithm>
#include <cmath>

#include "core/log.h"

namespace tvr {
namespace {

using quest::Vec3;

constexpr double kPress = 0.09;  // a tapped button stays down this long (the game reads its events once a frame)

// The blows, as the Arkham Shadow-style motion combat of the owner's Arkham Knight VR tunes them
// (refs/Batman-Arkham-Knight-VR: docs/MOTION_COMBAT.md, install/files/akvr_combat_tuning.json):
//  - a stroke's travel builds only while the hand moves at 0.8 m/s or more and not back towards the body; a punch needs
//    0.15 m of it and the punch speed (2.0 m/s by default) at its peak: a jab, a hook or an uppercut, never the arm
//    pulled back, a hand shaken or a fist raised to guard;
//  - the blow lands (the game's attack pressed, the throw felt) when the fist stops: its speed falls to 55 % of the
//    stroke's peak, or 0.12 s after it counted, so the game's punch starts as the player's ends;
//  - one hand at most every 0.25 s, any two 0.12 s apart (two hands alternating mash the game's QTEs);
//  - 0.6.3: up or down, a blow ends out in front of him (a fist raised to guard or an arm dropped to the side is none),
//    and the hand's way back from a blow is none either.
constexpr float kStrokeSpeed = 0.8f;
constexpr float kPunchTravel = 0.15f;
constexpr float kContactRatio = 0.55f;
constexpr double kContactMax = 0.12;
// 0.6.5 (punch_early) a punch goes to the game as it counts, 40-120 ms before its fist stops, when it is plainly a level
// blow: its direction then, and its stroke from where it began, no more up or down than this share, the fist not
// hanging low at the hip (an arm raised from there starts forwards) and already out in front (kUpDownAhead, as an up or
// down blow must end). Any other waits for the stop and its up/down rule.
constexpr float kEarlyUpDown = 0.60f;
constexpr float kEarlyBelow = 0.50f;  // m below the neck
constexpr double kHandCooldown = 0.25;
constexpr double kPunchSpacing = 0.12;
// 0.6.10 (the owner: "I do one throw of a fist, it does two punches"): a throw moves the whole body, the other fist with it.
// Until 0.6.9 that fist's stroke, held back for kPunchSpacing, counted as a second throw right after it if it still moved. Now a
// stroke long and fast enough within kSameThrow of the other fist's throw is that throw; and for kCarried after it the fist
// must move by itself: as fast as a blow against the neck (a lunge carries both fists) and kOutward farther from the neck
// than its stroke began (a guard turned with the shoulders stays as far). A jab and a cross 0.12 s apart are two, as ever.
constexpr double kSameThrow = 0.09;
constexpr double kCarried = 0.30;
constexpr float kOutward = 0.05f;
constexpr float kInwardShare = 0.65f;   // more of the speed than this towards the body: a pull back, not a blow
constexpr float kPushSpeed = 1.8f;      // the palm push (a counter, in a fight)
constexpr float kPushTravel = 0.22f;
constexpr float kUpDownShare = 0.80f;   // a stroke this much up or down ...
constexpr float kUpDownAhead = 0.24f;   // ... lands only this far ahead of the neck
constexpr double kReturnTime = 0.45;    // the way back from a blow
constexpr double kOpenedAfter = 0.35;   // a fist just opened pushes nothing
constexpr double kQuietAfter = 0.35;    // after a swing, a wall, the air
constexpr double kClickHold = 0.20;     // a stick's click, held alone (the turn stick's: R1)
// 0.6.9 (fix15): the move stick's click is the game's L2 (the serums, the camera) once held alone this long (0.20 until 0.6.8:
// a short click, the Spider-Sense, is spidey_sense.h kSenseClickMost: the two the same, so a click is one or the other), or at
// once as a face button is pressed while it is held (a serum, the camera: no wait for them), that button held back from the
// game kL2Lead so the game has its L2 first (its pad reads the buttons' presses in their order: X, A, B and Y before L2)
constexpr double kClickHoldMove = 0.40;
constexpr double kL2Lead = 0.03;
// A hand that moves more than this in one frame, faster than any arm, was lost and found again by the tracking: it starts
// afresh there, never a blow. (Until 0.6.3 the distance alone: at 36 frames a second a blow of 5.4 m/s was thrown away.)
constexpr float kJumpMetres = 0.15f;
constexpr float kJumpSpeed = 12.0f;
// The line for the game's target (MotionEvents.aim): a fist whose stroke has gone 6 cm at 1.4 m/s or more, going out
// from the neck, is on its way out (the punch itself counts at 15 cm and 2.0 m/s); the line is kept 0.3 s after the
// stroke, so the game's attack, which begins a step or two after X, still finds it.
constexpr float kAimTravel = 0.06f;
constexpr float kAimSpeed = 1.4f;
constexpr double kAimHold = 0.30;
// The web shot's hand aims while it points no steeper down than 37 degrees.
constexpr float kWebMinUp = -0.6f;
// The web shot ends its line on the game's target when its animation event comes ("combatshootl/r", a few steps after
// B: report_combat.md session 13 part 2), so a web hand's line is kept this long after its thwip, and after the B
// button (the line of the hand that holds it: the right, the left for the left-handed).
constexpr double kWebShotHold = 0.40;
// 0.6.9 (inputs O) a fight that ends while he taps: this long after the last tap, on his feet, a pull shoots no swing web.
constexpr double kTapsOver = 0.50;
// Dodges by the NECK's speed (quest::neck_of: it stays put when the head turns or nods; the eyes, 19 cm from it, move
// at 1.1 m/s in a quick 6 rad/s glance, which the eyes' speed took for a lean): sideways 1.10 m/s, down 1.05 m/s (the
// neck moves 0.85 of the eyes' speed in a lean from the hips; 0.5.x had 1.25 and 1.15 on the eyes). Not within 0.3 s
// of a blow or a combo, whose body movement is not a dodge (Y in the middle of a combo breaks it).
constexpr float kDodgeSide = 1.10f;
constexpr float kDodgeDown = 1.05f;
constexpr double kDodgeAfterBlow = 0.30;
// 0.6.5 the pad's A this soon after a reach or the slingshot has pressed A is the same press (he did both at once): a second A
// would skip what it began, or jump if the game's button went with the first.
constexpr double kSamePress = 0.40;
// 0.6.6 a pull at a web point that is not there yet (the next car a moment out of reach) is kept this long.
constexpr double kPointKept = 0.40;
// 0.6.5 the slingshot's two fists, this near each other as they move out together.
constexpr float kFistsTogether = 0.45f;
// 0.6.9 (inputs B; GPT Astra's review, taken): a hand or the head the tracking lost and found again (or that jumped) settles
// this long before a blow, a palm push, a web's yank or a dodge can be read from it (no "recovery punches").
constexpr double kSettle = 0.15;

float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 norm3(Vec3 a) {
    const float l = quest::length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec3{0, 0, 0};
}

float dead(float v, float dz) {
    const float a = std::fabs(v);
    if (a < dz) return 0;
    return std::copysign(std::min(1.0f, (a - dz) / (1.0f - dz)), v);
}

// Velocity smoothing: about three frames.
Vec3 smooth(Vec3 old, Vec3 now, float dt) {
    const float k = std::clamp(dt / 0.04f, 0.0f, 1.0f);
    return old + (now - old) * k;
}

}  // namespace

MotionEvents Motion::update(const MotionInput& in, PadOut& out) {
    MotionEvents ev;
    const quest::FrameInfo& fi = *in.fi;
    const double now = in.now;
    const float dt = std::max(in.dt, 1.0f / 240.0f);
    const float hdt = in.pose_dt > 0 ? std::clamp(in.pose_dt, 1.0f / 240.0f, 0.25f) : dt;  // the hands' and the head's
    // the controls, swapped for the left-handed (the right hand's work on the left)
    quest::Controls c = fi.controls;
    if (m_s.left_handed) {
        std::swap(c.left_x, c.right_x);
        std::swap(c.left_y, c.right_y);
        std::swap(c.left_click, c.right_click);
        const bool a = c.a, b = c.b;
        c.a = c.x;
        c.b = c.y;
        c.x = a;
        c.y = b;
    }

    // ---- the body: hands and head, tracking space
    for (int h = 0; h < 2; h++) {
        HandTrack& t = m_hand[h];
        const bool valid = fi.hand_valid[h];
        if (valid) {
            const Vec3 p = fi.hand_grip[h].position;
            const float moved = quest::length(p - t.pos);
            const bool jumped = t.valid && moved > kJumpMetres && moved > kJumpSpeed * hdt;
            const bool fresh = !t.valid || jumped;
            if (fresh) t.found_at = now;  // 0.6.9: settles kSettle before a blow, a push or a yank
            const Vec3 v = fresh ? Vec3{0, 0, 0} : (p - t.pos) * (1.0f / hdt);
            t.vel = fresh ? Vec3{0, 0, 0} : smooth(t.vel, v, hdt);
            t.pos = p;
            if (jumped) {
                t.pending = false;
                t.travel = t.peak = t.push_travel = 0;
            }
        } else {
            t.vel = Vec3{0, 0, 0};
        }
        t.valid = valid;
        const float grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
        const float trig = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        // the grip alone is the fist: the finger on the trigger is never asked
        // (0.6.5: but for a hand that holds a wall, climb_physics.h latch_step: the grip is its hold there)
        t.fist = !in.climb_hand[h] && grip_closed(t.fist, grip);
        if (t.fist || in.climb_hand[h]) t.fist_until = now;
        t.open = !t.fist && !in.climb_hand[h] && trig < 0.3f;
    }
    if (fi.views_valid) {
        const Vec3 p = quest::neck_of(fi.head);
        if (!m_head_valid) m_head_found = now;  // 0.6.9: settles kSettle before a dodge
        const Vec3 v = m_head_valid ? (p - m_head_pos) * (1.0f / hdt) : Vec3{0, 0, 0};
        m_head_vel = m_head_valid ? smooth(m_head_vel, v, hdt) : Vec3{0, 0, 0};
        m_head_pos = p;
        m_head_valid = true;
    } else if (m_s.settle) {
        m_head_valid = false;  // 0.6.9: lost: its speed starts afresh when it is found (no leap across the gap: no dodge)
        m_head_vel = Vec3{0, 0, 0};
    }
    const double settle = m_s.settle ? kSettle : 0.0;  // 0.6.9
    // 0.6.9 (inputs O, web_taps.h): each trigger's taps. A fight's web tap let back half way is let go: the next is fresh
    bool tapped[2];
    for (int h = 0; h < 2; h++) {
        tapped[h] = m_tap[h].step(h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger);
        if (m_tap_web[h] && !m_tap[h].down && in.fighting && in.play && !in.menus) m_trig_spent[h] = false;
    }
    // 0.6.9 (inputs B): a change of what the game shows spends every trigger and A held across it, until let go
    if (in.scene_changed) {
        for (int h = 0; h < 2; h++) {
            const float pull = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
            if (pull < 0.3f) continue;
            m_trig_spent[h] = true;
            m_tap_armed[h] = m_shot_armed[h] = m_tut_armed[h] = false;
            if (m_s.swing_style != 0) m_trig_down[h] = false;
        }
        if (c.a) m_a_scene = true;
    }
    if (!c.a) m_a_scene = false;
    if (m_a_scene) c.a = false;  // (nothing of it: no jump, no flip, not the game's)
    const Vec3 neck = fi.views_valid ? quest::neck_of(fi.head) : Vec3{0, 0, 0};
    const float head_yaw = quest::tracking_yaw(fi.head.orientation);
    const Vec3 head_fwd{-std::sin(head_yaw), 0, -std::cos(head_yaw)};
    const Vec3 head_right{std::cos(head_yaw), 0, -std::sin(head_yaw)};

    const bool body = in.play && m_s.gestures && fi.views_valid;
    // 0.6.7 (pad_asks.h TutorialWants) a tutorial step that holds the game's play and waits for a blow, the web (B) or a dodge
    // (Tutorial_Move, Tutorial_Sky_Fight) is a fight for the hands: an open hand's trigger is B, never a web or a jump; a
    // punch is X, a lean or a palm push Y, in the air too. None of this when no such step is up.
    const int tut = in.play && !in.menus ? in.asks.tutorial : kTutNone;
    const bool tut_fight = tut == kTutWeb || tut == kTutBlow || tut == kTutDodge;
    const bool fighting = in.fighting || tut_fight;
    const bool fight = in.combat || fighting;
    // 0.6.9 (inputs O): the game's own fight, where each tap is a web shot (a tutorial step that waits for B has B itself)
    const bool web_fight = m_s.web_taps && body && in.fighting && !tut_fight && !in.menus;
    // no gesture while he holds onto a web or a wall, or flies outside a fight: the arms are for the swing then
    if (in.swinging || in.on_wall || m_trig_down[0] || m_trig_down[1] || m_web_out[0] || m_web_out[1] || in.web_grip_hand >= 0 || m_a_jump ||
        (in.in_air && !fight)) {
        m_quiet_until = now + kQuietAfter;
    }
    // 0.6.6 the game's swipe arrow (qte.h): the right stick is the game's alone while it is up, and a hand swept or the body
    // thrown its way pushes it; such a hand throws no punch and pushes no palm, such a lean is no other dodge
    SwipeOut swipe;
    {
        SwipeIn g;
        if (!in.menus) g.seen = in.qte;
        g.by_hand = m_s.gestures && fi.views_valid;
        g.by_body = m_s.gestures && m_s.head_dodge && m_head_valid;
        g.stick_x = dead(c.right_x, m_s.deadzone);
        g.stick_y = dead(c.right_y, m_s.deadzone);
        for (int h = 0; h < 2; h++) g.hand[h] = SwipeHand{m_hand[h].valid, m_hand[h].vel};
        g.body = m_head_vel;
        g.lean_side = kDodgeSide;
        g.lean_down = kDodgeDown;
        g.right = head_right;
        g.now = now;
        g.dt = hdt;
        swipe = m_swipe.frame(g);
        ev.swipe = swipe;
        for (int h = 0; h < 2; h++) {
            if (swipe.swept[h]) m_hand[h].armed = m_hand[h].push_armed = false;  // (the rest of that sweep is no blow either)
        }
    }
    // 0.6.6 the game's tap circles, pull bars, shoot bar (qte.h TapQte): while one is up the hands are its alone (no punch,
    // no palm, no web shot, no dodge) and their triggers neither shoot a web nor jump; nothing of this when none is up
    const bool tap_up = !in.menus && in.taps.kind != kTapNone;
    if (tap_up) m_quiet_until = std::max(m_quiet_until, now + kQuietAfter);
    // 0.6.6 what else the game waits for (pad_asks.h). The photo mode: either trigger is the shutter, the hands do nothing
    // else. The chase from car to car (no jump, no web in it) and a boss's target: an open hand's trigger, a web shot at
    // it, goes for it (L1 or R1, below); so does one aimed at a car outside the chase. Someone who falls, their button shown:
    // a web shot is A. Nothing of this with none of them up.
    const bool asked = in.play && !in.menus;
    const bool photo = asked && in.asks.photo;
    const bool chase = asked && in.asks.chase;
    const bool boss_up = m_boss.step(asked && in.asks.boss_target);
    if (photo) m_quiet_until = std::max(m_quiet_until, now + kQuietAfter);
    const bool falling = asked && in.asks.falling && in.a_prompt && !in.finisher_prompt && !in.fighting;
    const bool car = asked && in.asks.point == kPointCar && !in.fighting;
    // (phot43) the shutter's pull is judged on its first frame past 0.3, before anything spends it, and takes the picture at
    // 0.55; every pull past 0.3 in the photo mode is its own (no web, no swing from it, after it either). Up to 0.6.6 the
    // shutter wanted the trigger unspent at 0.55, and a fist's is spent at 0.3 (below), so a fist's pull with a frame between
    // the two on its way down (most real ones) took no picture. One held as the photo mode came (or on a wall, at the
    // pointer, with a tap widget up) is not the shutter's: let go and pull again.
    for (int h = 0; h < 2; h++) {
        const float pull = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        if (pull < 0.3f) m_shot_armed[h] = true, m_shot_pull[h] = false;
        else if (!photo || tap_up || in.pointer_trigger || in.climb_hand[h]) m_shot_armed[h] = m_shot_pull[h] = false;
        if (!photo || !(pull > 0.3f)) continue;
        if (!m_trig_spent[h]) m_shot_pull[h] = m_shot_armed[h];
        m_trig_spent[h] = true;
    }
    if ((photo || chase || boss_up || falling || car) && !tap_up && !in.pointer_trigger) {
        for (int h = 0; h < 2; h++) {
            const float pull = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
            if (!(pull > 0.55f) || (photo ? !m_shot_pull[h] : m_trig_spent[h]) || m_trig_down[h] || m_web_out[h] ||
                m_hand[h].b_held || in.climb_hand[h]) {
                continue;
            }
            if (!photo && m_s.gestures && m_hand[h].fist) continue;  // (a fist's trigger is nothing, as ever)
            if (!photo && !chase && !boss_up && !falling &&
                !aims_at(quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}), in.point_way[h])) {
                continue;  // (a web of his own, past the car)
            }
            m_trig_spent[h] = true;
            m_shot_pull[h] = false;  // (one picture a pull)
            if (photo || falling) {
                m_shutter.until = now + kPress;
                (photo ? ev.shutter : ev.point_taken)[h] = true;
            } else {
                m_point_ask = now + kPointKept;
                m_point_hand = h;
                if (boss_up) m_boss.presses++;
            }
        }
    }
    // 0.6.6 (qte.h): the game's shoot bar up (HUD widget 24, a bomb): A is the game's then (0x3b32e8 presses its button)
    // ... and where something else waits for it: a card, the photo mode (the shutter), a quick item (pad_asks.h)
    // (0.6.7: worked out here, before the hands, for the tutorial's cards below; A's section uses them as before)
    const bool card = m_card.step(asked && in.asks.card, in.asks.card_id);
    const bool a_prompt = in.a_prompt || (tap_up && in.taps.kind == kTapShoot) || card || photo || (asked && in.asks.items);
    // (0.6.8 move44: never in a fight either: A there is no way into the game's skills page by accident)
    const bool skill = m_skill.step(asked && in.asks.skill) && !a_prompt && !in.in_air && !in.climbing && !in.fighting;
    // 0.6.7 (session 42, pad_asks.h kTutCard / kTutMap) a tutorial card that stops the game's time and waits for a tap: of
    // the card itself or of the skill button (the boss coming 0x1f, Tutorial_4's aim 0x3d, the skill's 0x2b: A's press,
    // which goes where A's does, below), or of the minimap (Tutorial_Map 0x12, 0x33, the shop's 0x23: a tap of Menu, which
    // presses it). A fresh pull of either trigger, open hand or fist, aimed anywhere, is that tap, and a trigger pulled while
    // it is up is nothing else (no web, no swing, no jump, no B; the HUD pointer is off for them: tasm2vr.cpp). On 0x3d the
    // right stick pushed too: its card says to aim with it, and the game ends it on A or the left stick alone. A trigger (the
    // stick) held as the card comes is not its tap; four taps it does not take (AskTrust) and they are his again until the
    // step is another or gone.
    {
        const bool map = m_tut_trust.step(tut == kTutMap && !tap_up && !photo,
                                          static_cast<std::uint32_t>(in.asks.tutorial_step));
        const bool tap = map || (tut == kTutCard && !tap_up && !photo && (card || skill));
        const bool aim = tap && tut == kTutCard && in.asks.tutorial_step == 0x3d;
        int by = -1;
        for (int h = 0; h < 2; h++) {
            const float pull = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
            if (pull < 0.3f) m_tap_armed[h] = true, m_tap_pull[h] = false;
            else if (!tap) m_tap_armed[h] = false;  // (held as the card came: not its tap)
            if (!tap || !(pull > 0.3f)) continue;
            // (revt43) a pull is judged on its first frame past 0.3, before anything spends it, and is the tap at 0.55: up
            // to tuto42 it was judged at 0.55 against m_trig_spent, which this very line had set at 0.3, so a pull with a
            // frame between the two on its way down (most real ones) was never a tap
            if (!m_trig_spent[h]) m_tap_pull[h] = m_tap_armed[h];
            m_trig_spent[h] = true;
            if (!m_tap_pull[h] || !(pull > 0.55f)) continue;
            m_tap_pull[h] = m_tap_armed[h] = false;
            if (in.climb_hand[h] || in.pointer_trigger || by >= 0) continue;
            by = h;
        }
        const float stick = std::max(std::fabs(dead(c.right_x, m_s.deadzone)), std::fabs(dead(c.right_y, m_s.deadzone)));
        if (stick < 0.3f) m_stick_armed = true;
        else if (!aim) m_stick_armed = false;
        if (aim && by < 0 && m_stick_armed && stick > 0.6f) {
            m_stick_armed = false;
            by = 2;
        }
        if (by >= 0) {
            ev.tutorial_tap_by = by;
            if (map) {
                m_tut_menu.until = now + kPress;
                m_tut_trust.presses++;
            } else {
                m_tut_a.until = now + kPress;
            }
        }
    }
    // 0.6.5 the slingshot, its button shown: both fists moving together (out to take hold of it, or back) throw no blow
    bool fists_together = false;
    if (m_sling_on && m_hand[0].valid && m_hand[1].valid && m_hand[0].fist && m_hand[1].fist) {
        const Vec3 a = m_hand[0].vel, b = m_hand[1].vel;
        const float la = quest::length(a), lb = quest::length(b);
        fists_together = quest::length(m_hand[0].pos - m_hand[1].pos) <= kFistsTogether && la >= kStrokeSpeed &&
                         lb >= kStrokeSpeed && dot3(a, b) >= 0.6f * la * lb;
    }
    if (body && now < m_quiet_until) {
        for (auto& t : m_hand) {
            t.armed = t.push_armed = false;
            t.pending = t.b_held = false;
            t.travel = t.peak = t.push_travel = 0;
            t.aim_until = -10;
        }
        m_x_queue = 0;
        m_last_stroke = now;  // (no dodge from the landing either)
    } else if (body) {
        for (int h = 0; h < 2; h++) {
            HandTrack& t = m_hand[h];
            if (!t.valid) {
                t.pending = t.b_held = false;
                t.travel = t.peak = t.push_travel = 0;
                t.aim_until = -10;
                continue;
            }
            const Vec3 out_dir = norm3(t.pos - neck);
            const float speed = quest::length(t.vel);
            const float radial = dot3(t.vel, out_dir);
            const float ahead = dot3(t.pos - neck, head_fwd);
            // towards the body: the hand's level speed towards the line down through the neck
            Vec3 side{t.pos.x - neck.x, 0, t.pos.z - neck.z};
            side = quest::length(side) > 0.08f ? norm3(side) : head_fwd;
            const float inward = -(t.vel.x * side.x + t.vel.z * side.z);
            // the way back from this hand's last blow
            const bool back = now - t.last_punch < kReturnTime && dot3(t.vel, t.punch_dir) < -0.3f * speed;
            const bool drawing = fists_together || (m_sling_on && m_prompts.sling_held() && dot3(t.vel, head_fwd) < 0);
            const bool blowing = speed >= kStrokeSpeed && inward < kInwardShare * speed && !back && !drawing && !swipe.along[h];
            if (!t.pending && (speed < 0.9f || (back && speed > 0.5f))) t.armed = true;
            // the stroke: its travel and peak while it goes on
            if (t.fist && blowing) {
                if (t.travel <= 0) {
                    t.stroke_from = t.pos;
                    t.stroke_out = quest::length(t.pos - neck);
                }
                t.travel += speed * hdt;
                t.peak = std::max(t.peak, speed);
            } else if (!t.pending) {
                t.travel = 0;
                t.peak = 0;
            }
            // a blow counts: the fist armed, the stroke long and fast enough
            bool counts = !t.pending && t.fist && t.armed && t.travel >= kPunchTravel && speed >= m_s.punch_speed &&
                          now - t.last_punch > kHandCooldown && now - t.found_at >= settle;
            // (0.6.10: one throw is one punch: the other fist only carried along by it is none)
            const double other = now - m_hand[1 - h].last_punch;
            if (counts && m_s.one_throw && other <= kSameThrow) {
                t.armed = false;
                counts = false;
                ev.carried[h] = true;
            } else if (counts && m_s.one_throw && other <= kCarried) {
                counts = quest::length(t.vel - m_head_vel) >= m_s.punch_speed &&
                         quest::length(t.pos - neck) - t.stroke_out >= kOutward;
            }
            if (counts && now - m_last_punch > kPunchSpacing) {
                t.armed = false;
                t.pending = true;
                t.pending_since = now;
                t.last_punch = now;
                t.punch_dir = norm3(t.vel);
                m_last_punch = now;
                // 0.6.5 a plainly level blow goes to the game now (punch_early)
                const Vec3 stroke = norm3(t.pos - t.stroke_from);
                t.sent = m_s.punch_early && std::fabs(t.punch_dir.y) <= kEarlyUpDown &&
                         std::fabs(stroke.y) <= kEarlyUpDown && t.pos.y > neck.y - kEarlyBelow &&
                         ahead + dot3(t.vel, head_fwd) * 0.05f >= kUpDownAhead;
                if (t.sent) {
                    m_x_queue = std::min(m_x_queue + 1, 2);
                    ev.punched[h] = true;
                    ev.punch_peak[h] = t.peak;
                }
            }
            // ... and lands when the fist stops
            if (t.pending) {
                if (speed > t.peak) t.punch_dir = norm3(t.vel);
                t.peak = std::max(t.peak, speed);
                if (t.sent) ev.stroke_peak[h] = t.peak;
                if (speed <= kContactRatio * t.peak || now - t.pending_since >= kContactMax || !t.fist) {
                    t.pending = false;
                    const bool up_down = std::fabs(t.punch_dir.y) > kUpDownShare;
                    if (t.sent) {
                        ev.stroke_done[h] = true;
                    } else if (!up_down || ahead + dot3(t.vel, head_fwd) * 0.05f >= kUpDownAhead) {
                        m_x_queue = std::min(m_x_queue + 1, 2);
                        ev.punched[h] = true;
                        ev.punch_peak[h] = t.peak;
                        ev.stroke_peak[h] = t.peak;
                        ev.stroke_done[h] = true;
                    }
                    t.sent = false;
                    t.travel = 0;
                    t.peak = 0;
                }
            }
            if ((t.fist && blowing && t.travel > 0.05f) || t.pending) m_last_stroke = now;
            // the line for the game's target. A fist on its way out (its stroke 6 cm long at 1.4 m/s, going out from the
            // neck; or a punch counted and not landed yet): from the neck through where the fist is going (where it
            // will be in 60 ms, and half again its direction of travel, so a hook aims across, the way it swings).
            if (t.fist) {
                const bool going_out = blowing && radial >= 0.3f * speed && speed >= kAimSpeed &&
                                       (t.travel >= kAimTravel || t.pending);
                if (going_out) {
                    const Vec3 d = norm3(norm3(t.pos + t.vel * 0.06f - neck) + norm3(t.vel) * 0.5f);
                    if (quest::length(d) > 0.5f) {
                        t.aim = AimLine{kAimPunch, neck, d};
                        t.aim_until = now + kAimHold;
                    }
                } else if (t.pending && t.aim.kind == kAimPunch) {
                    t.aim_until = now + kAimHold;  // slowing to its stop: the line as it was
                }
            }
            // the web shot: in a fight, where the triggers neither jump nor swing, the trigger of an open hand: B for as
            // long as it is held (the seal), along that hand. A fist's trigger is nothing.
            const float trig = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
            // (0.6.9: but in the game's own fight with web_taps: every tap of its own, below)
            if (!web_fight && !t.b_held && fighting && !in.pointer_trigger && !t.fist && trig > 0.55f && !m_trig_spent[h]) {
                t.b_held = true;
                t.b_since = now;
                ev.thwipped[h] = true;
            }
            if (t.b_held) {
                const quest::Pose& a = fi.hand_aim[h];
                const Vec3 fwd = norm3(quest::rotate(a.orientation, Vec3{0, 0, -1}));
                if (fwd.y >= kWebMinUp && quest::length(fwd) > 0.5f) {
                    t.aim = AimLine{kAimWeb, a.position, fwd};
                    t.aim_until = now + kWebShotHold;
                }
                if (trig < 0.3f || t.fist || !fighting) {
                    t.b_held = false;
                    if (now - t.b_since < kPress) m_b_tap.until = t.b_since + kPress;
                }
            }
            // a palm push (an open hand, open for a moment already, shoved out ahead in a fight): Y, the counter
            const bool pushing = t.open && !t.fist && now - t.fist_until > kOpenedAfter && speed >= kStrokeSpeed &&
                                 radial > 0.6f * speed && dot3(t.vel, head_fwd) > 0.5f * speed && !swipe.along[h];
            t.push_travel = pushing ? t.push_travel + radial * hdt : 0.0f;
            if (speed < 0.7f) t.push_armed = true;
            if (m_s.palm_counter && fight && pushing && t.push_armed && speed >= kPushSpeed &&
                t.push_travel >= kPushTravel && now - m_last_dodge > 0.45 && now - t.found_at >= settle) {
                t.push_armed = false;
                t.push_travel = 0;
                m_last_dodge = now;
                m_y.until = now + kPress;
                ev.countered[h] = true;
            }
            ev.aim[h] = now < t.aim_until ? t.aim : AimLine{};
        }
        // the body: a quick lean or duck dodges (and counters), in a fight only; the neck's speed, so a glance or a nod
        // is none, and not the body's own movement in a blow
        if (swipe.leaned) m_last_dodge = now;  // (the lean the game's arrow asked for)
        if (m_s.head_dodge && fight && m_head_valid && now - m_last_dodge > 0.45 &&
            now - m_last_stroke > kDodgeAfterBlow && now - m_head_found >= settle) {
            const float side = std::fabs(dot3(m_head_vel, head_right));
            const float down = -m_head_vel.y;
            if (side > kDodgeSide || down > kDodgeDown) {
                m_last_dodge = now;
                m_y.until = now + kPress;
                ev.dodged = true;
            }
        }
    } else {
        for (auto& t : m_hand) {
            t.b_held = false;
            t.pending = false;
            t.travel = t.peak = t.push_travel = 0;
            t.aim_until = -10;
        }
        m_x_queue = 0;
    }
    // The B button (the web shot) aims too, with or without the gestures: the line of the hand that holds it, while it
    // is held and kWebShotHold after, when that hand points level or up and ahead (a hand at the hip pointing at the
    // floor leaves the game its own pick). A punch line of that hand stands (the blow is happening now).
    {
        const int bh = m_s.left_handed ? 0 : 1;
        HandTrack& t = m_hand[bh];
        if (in.play && fi.views_valid && c.b && t.valid) {
            const quest::Pose& a = fi.hand_aim[bh];
            const Vec3 fwd = norm3(quest::rotate(a.orientation, Vec3{0, 0, -1}));
            const float flat_ahead = fwd.x * head_fwd.x + fwd.z * head_fwd.z;
            if (fwd.y >= kWebMinUp && flat_ahead > 0.2f && quest::length(fwd) > 0.5f &&
                !(t.aim.kind == kAimPunch && now < t.aim_until)) {
                t.aim = AimLine{kAimWeb, a.position, fwd};
                t.aim_until = now + kWebShotHold;
            }
        }
        if (!in.play || !t.valid) t.aim_until = -10;
        ev.aim[bh] = now < t.aim_until ? t.aim : AimLine{};
    }

    // 0.6.9 (inputs O, web_taps.h; the owner: "quickly tapping / rapidly tapping the web trigger will shoot webs at the
    // enemies") in a fight every fresh pull of an open hand is a web shot of that hand, as fast as he taps, both hands, the
    // moment he lands too (a pull is meant: the quiet after a swing is for the arms' own movement). B goes down with it
    // and stays while it is held (the seal), as before; a pull that goes on is told as a hold. Never a swing, a rope, a zip.
    for (int h = 0; h < 2; h++) {
        HandTrack& t = m_hand[h];
        if (!web_fight || !t.valid) {
            m_tap_web[h] = false;
            continue;
        }
        const bool theirs = in.pointer_trigger || tap_up || photo || chase || boss_up || falling || car;
        if (tapped[h] && !m_tap_web[h]) {
            if (theirs) {
                ev.web_no[h] = web_taps::kScreen;
            } else if (t.fist) {
                ev.web_no[h] = web_taps::kFist;
            } else if (!m_trig_spent[h] && !in.climb_hand[h] && !m_web_out[h] && !m_trig_down[h]) {
                m_tap_web[h] = true;
                m_trig_spent[h] = true;
                m_tap_since[h] = m_last_web_tap = now;
                m_tap_told[h] = false;
                ev.web_tap[h] = ev.thwipped[h] = true;
            }
        }
        if (m_tap_web[h]) {
            if (!m_tap_told[h] && now - m_tap_since[h] > web_taps::kHold) {
                m_tap_told[h] = true;
                ev.tap_held[h] = true;
            }
            if (!m_tap[h].down || t.fist || theirs) {
                m_tap_web[h] = false;
                if (now - m_tap_since[h] < kPress) m_b_tap.until = m_tap_since[h] + kPress;
            }
        }
        // that hand's line, while its pull is down or its tap waits for the game (a blow of that hand's stands)
        const bool blow = t.aim.kind == kAimPunch && now < t.aim_until;
        if ((m_tap_web[h] || ev.web_tap[h] || in.web_wait[h]) && !blow && t.valid) {
            const quest::Pose& a = fi.hand_aim[h];
            const Vec3 fwd = norm3(quest::rotate(a.orientation, Vec3{0, 0, -1}));
            if (fwd.y >= kWebMinUp && quest::length(fwd) > 0.5f) {
                t.aim = AimLine{kAimWeb, a.position, fwd};
                t.aim_until = now + kWebShotHold;
            }
        }
        ev.aim[h] = now < t.aim_until ? t.aim : AimLine{};
    }

    // ---- the sticks
    float lx = dead(c.left_x, m_s.deadzone), ly = dead(c.left_y, m_s.deadzone);
    float rx = dead(c.right_x, m_s.deadzone), ry = dead(c.right_y, m_s.deadzone);
    // swinging: the game's own (swing_style 1, 0.6.3): either trigger is R2; Physics (0, the default): a trigger shoots
    // that hand's web, and R2 comes only with the pull on a web that holds. The hand that holds the swing steers where
    // the stick is left alone.
    const float trig[2] = {fi.controls.left_trigger, fi.controls.right_trigger};
    const bool physics = m_s.swing_style == 0;
    if (m_swing_style != m_s.swing_style) {  // the style changed (the VR menu): every web let go, every trigger spent
        for (int h = 0; h < 2; h++) {
            if (m_web_out[h]) ev.web_let_go[h] = true;
            m_web_out[h] = m_web_swing[h] = false;
            if (m_swing_style >= 0 && trig[h] > 0.3f) m_trig_spent[h] = true;
            m_trig_down[h] = false;
        }
        m_swing_style = m_s.swing_style;
    }
    // 0.6.9 (inputs O): the last enemy fell while he tapped: the taps still coming are no swing web and no jump
    if (m_s.web_taps && !fighting && !in.in_air && now - m_last_web_tap < kTapsOver) {
        for (int h = 0; h < 2; h++) {
            if (trig[h] > 0.3f) m_trig_spent[h] = true;
            if (tapped[h]) m_last_web_tap = now;
        }
    }
    if (tap_up) {  // 0.6.6 (qte.h): a trigger pulled is the tap circles' then, never a web or a jump until it is let go
        for (int h = 0; h < 2; h++) {
            if (trig[h] > 0.3f) m_trig_spent[h] = true;
        }
    }
    for (int h = 0; h < 2; h++) {
        const bool was = m_trig_down[h];
        // with the gestures, a trigger pulled in a closed hand or in a fight is never a swing, not even when the hand
        // opens or the fight ends with it still held: a swing begins with a fresh pull of an open hand (and goes on if
        // the hand closes on the web)
        // (in a fight only past the web shot's own 0.55: up to 0.6.3 one frame between the two on the way down spent it,
        // and any but the quickest pull shot nothing; one resting between them as the fight ends is spent then)
        if (trig[h] < 0.3f) m_trig_spent[h] = false;
        else if (in.climb_hand[h] && !m_web_out[h]) m_trig_spent[h] = true;  // 0.6.5 (a hand on a wall shoots nothing)
        else if (!was && !m_web_out[h] && ((body && m_hand[h].fist) || (fighting && trig[h] > 0.55f) ||
                                           (m_was_fighting && !in.fighting))) m_trig_spent[h] = true;
        if (!physics) {
            m_trig_down[h] = was ? trig[h] > 0.3f && !in.fighting : trig[h] > 0.55f && !m_trig_spent[h];
        } else {
            HandTrack& t = m_hand[h];
            if (!m_web_out[h]) {
                // the shot: a fresh pull of an open hand, in play, outside the game's combat states (there it is B)
                if (trig[h] > 0.55f && !m_trig_spent[h] && !in.pointer_trigger && !fighting && in.play && !in.menus) {
                    const quest::Pose& a = fi.hand_aim[h];
                    const Vec3 fwd = norm3(quest::rotate(a.orientation, Vec3{0, 0, -1}));
                    m_web_out[h] = true;
                    m_web_swing[h] = false;
                    m_pull_travel[h] = 0;
                    m_trig_spent[h] = true;  // (this pull is the shot's: a web let go needs the trigger let go first)
                    ev.web_shot[h] = true;
                    ev.shot_line[h] = AimLine{kAimWeb, a.position, quest::length(fwd) > 0.5f ? fwd : Vec3{0, 0, -1}};
                }
            } else if (trig[h] < 0.3f || in.fighting || !in.play || in.menus || in.web_cut[h]) {
                m_web_out[h] = m_web_swing[h] = false;  // let go (a fight or a menu lets it go too)
                ev.web_let_go[h] = true;
            } else if (m_web_swing[h] && in.web_down[h]) {
                m_web_swing[h] = false;  // on his feet, the web still in his hand
                m_pull_travel[h] = 0;
                m_down_until = now + 0.4;
            } else if (!m_web_swing[h] && in.web_held[h] && in.in_air && now >= m_down_until) {
                m_web_swing[h] = true;  // in the air it bears him as it holds: his fall is the swing's
                ev.web_pulled[h] = true;
                m_pull_travel[h] = 0;
            } else if (!m_web_swing[h] && in.web_held[h] && t.valid) {
                // the pull: the hand drawn back along the web (toward the body), fast enough and far enough
                const Vec3 d = in.web_dir[h];
                const float along = quest::length(d) > 0.5f ? -dot3(t.vel, norm3(d))
                                                            : dot3(t.vel, norm3(neck - t.pos));
                if (along >= kWebPullSpeed && now - t.found_at >= settle) m_pull_travel[h] += along * hdt;
                else if (along < 0.5f) m_pull_travel[h] = 0;
                if (m_pull_travel[h] >= kWebPullTravel) {
                    m_web_swing[h] = true;
                    ev.web_pulled[h] = true;
                    ev.pull_speed[h] = along;
                    m_pull_travel[h] = 0;
                }
            }
            m_trig_down[h] = m_web_swing[h];
        }
        if (m_trig_down[h] && !was && !in.pointer_trigger) m_swing_hand = h;
    }
    m_was_fighting = in.fighting;
    // 0.6.7 a tutorial step that waits for the jump or the swing (pad_asks.h kTutJump: Tutorial_Fly's "Jump" on the roof and
    // "Web-swing" in the fall, steps 8 and 10, IsBtnActive(11): the Jump button R2 presses). The game holds its play then, so
    // the port's world rays wait (its step hook is skipped) and a Physics web cannot catch, and nothing of his was R2 (session
    // 41: he was stuck in the fall). Now either trigger pulled while the step is up (revt43: not one held as it came), an
    // open hand or a fist, aimed anywhere, is R2 for as long as it is held, in both styles (Physics shoots its web with it
    // too). The step done, the swing goes on as the style does: the game's style keeps R2 while the trigger is held;
    // Physics while that hand's web is still out and not taken yet (1 s at most): one that holds in the air is the swing's
    // own R2 from then, one that missed lets it go.
    const bool tut_jump = tut == kTutJump && !tap_up && !photo;
    if (tut_jump) m_tut_seen = now;
    // (revt43: a trigger already held as such a step comes, his web, is not its answer: let go and pulled again it is, as the
    // Controls line says; the one a step took stays R2 into the next, 8 -> 10, below)
    for (int h = 0; h < 2; h++) {
        if (trig[h] < 0.3f) m_tut_spent[h] = false, m_tut_armed[h] = true;
        else if (!tut_jump) m_tut_armed[h] = false;
    }
    if (tut_jump && m_tut_hand < 0) {
        for (int h = 0; h < 2; h++) {
            if (trig[h] > 0.55f && !m_tut_spent[h] && m_tut_armed[h] && !in.climb_hand[h]) {
                m_tut_hand = h;
                m_tut_spent[h] = true;
                ev.tutorial_r2_by = h;
                break;
            }
        }
    }
    if (m_tut_hand >= 0) {
        const int h = m_tut_hand;
        const bool after = !physics || (m_web_out[h] && !in.web_held[h] && now - m_tut_seen < 1.0);
        if (!(trig[h] >= 0.3f && in.play && !in.menus && (tut_jump || after))) m_tut_hand = -1;
    }
    const bool tut_r2 = m_tut_hand >= 0;
    // 0.6.1 A (the owner's list): on the ground, where the game shows none of its A buttons, A is the jump (R2, held as
    // long as A: held on, the swing, as with a trigger); a fresh press in the air held 0.2 s is a flip (the port's,
    // option air_flip), never the game's A; where the game shows an A button (a finisher, a quick-time event, interact)
    // A is the game's.
    // (0.6.7: a tutorial card's tap by a trigger, above, is A's press too: it goes where A's goes, the card or the skill)
    const bool a_now = c.a || m_tut_a.on(now);
    if (a_now && !m_a_was) {
        m_a_since = in.now;
        m_a_flipped = false;
        m_flip_chain = false;
        m_a_same = now - m_reach_at < kSamePress && (!in.in_air || a_prompt);  // (launched already: his flip)
        if (card && !in.a_prompt) m_card.presses++;
        // 0.6.6 the quest's skill button (the D-pad's left, below), and in the chase the next car: no jump, nothing else
        // until A is let go
        m_a_skill = skill && !m_a_same;
        if (m_a_skill) m_skill.presses++;
        ev.skill_pressed = m_a_skill;
        if (chase && !a_prompt && !tap_up && !m_a_same && !m_a_skill) {
            m_a_same = true;
            m_point_ask = now + kPointKept;
            m_point_hand = -1;
        }
        m_a_climb = in.climbing && in.play && !in.menus && !a_prompt && !m_a_same;  // 0.6.5: off the wall (climb.h)
        ev.climb_jump = m_a_climb;
        m_a_jump = in.play && !in.menus && !in.in_air && !a_prompt && !m_a_climb && !m_a_same && !m_a_skill;
        // 0.6.7 a tutorial step that waits for the jump: A is R2 too, in the air as well (no flip then)
        m_a_tut = tut_jump && !a_prompt && !m_a_jump && !m_a_climb && !m_a_same && !m_a_skill;
        if (m_a_tut) ev.tutorial_r2_by = 2;
    }
    if (!a_now) m_a_jump = m_a_climb = m_a_same = m_a_skill = m_a_tut = false;
    m_a_was = a_now;
    bool a_game = a_now && !m_a_jump && !m_a_climb && !m_a_same && !m_a_skill && !m_a_tut;
    if (in.play && !in.menus && in.in_air && a_now && !m_a_jump && !m_a_climb && !m_a_same && !m_a_skill && !m_a_tut &&
        !a_prompt) {
        a_game = false;
        m_a_air = true;  // 0.6.9 (fix15): this press is the air's (a flip, or nothing): never the game's until let go, below
        // 0.6.4 (the owner: hold A, then a stick movement flips that way; he wants side flips and a twirl too): after
        // 0.15 s of A, a flick of the stick picks it: forward a front flip, back a back flip, left or right a side flip
        // (a cartwheel), a diagonal a twirl (a spin round to that side); no flick by 0.45 s: a front flip. With A
        // still held, the stick back at the centre and the last flip done (0.8 s), another flick flips again.
        const float defl = std::sqrt(lx * lx + ly * ly);
        if (m_a_flipped && defl < 0.3f && in.now - m_flip_at > 0.8) {
            m_a_flipped = false;
            m_flip_chain = true;
        }
        if (m_s.air_flip && !m_a_flipped && in.now - m_a_since >= 0.15) {
            int kind = 0;
            if (defl > 0.6f) {
                if (std::fabs(lx) > 0.45f && std::fabs(ly) > 0.45f) kind = lx < 0 ? 5 : 6;
                else if (std::fabs(ly) >= std::fabs(lx)) kind = ly > 0 ? 1 : 2;
                else kind = lx < 0 ? 3 : 4;
            } else if (!m_flip_chain && in.now - m_a_since >= 0.45) {
                kind = 1;
            }
            if (kind != 0) {
                m_a_flipped = true;
                m_flip_at = in.now;
                ev.flip = kind;
            }
        }
    }
    // 0.6.9 (fix15; logs_15 118.400 and 212.687 "the game's pause menu opened: by the game itself", logs_14 71.657): in play the
    // game's A is pressed only while something of its HUD takes A (a_prompt: its A buttons, a card or a line, the photo, a
    // quick item, the shoot bar). With none up its A handler (0x3b32e8, the clip X_icon_TapFast hidden) makes a made-up tap
    // at (400, 200) of the screen, which on the Quest's 2560 x 1440 lies on the HUD's minimap (hud_on_minimap): the game's
    // pause, the map growing out of the minimap. A press begun in the air (a flip, or a jump pressed a moment before he
    // touched down) and still held as he landed on his feet or a wall turned into such a press. Kept off, it stays off until
    // A is let go (a press of the air's never presses the game later, as a prompt comes); a press the game already has stays
    // the game's.
    if (!a_now) m_a_off = m_a_game = m_a_air = false;
    if (a_game && asked && (!a_prompt || m_a_air) && !m_a_game && !m_a_off) {
        m_a_off = true;
        ev.a_kept_off = true;
    }
    if (m_a_off) a_game = false;
    m_a_game = a_game;
    ev.a_jumped = m_a_jump;
    // (Physics: A is the jump alone, a press of R2 as long as A up to 0.3 s: a swing comes only from a web)
    const bool a_r2 = m_a_jump && (!physics || in.now - m_a_since < 0.30);
    // (0.6.7: the tutorial's A as long as the step waits, or as A's jump would be)
    const bool a_tut_r2 = m_a_tut && (tut_jump || !physics || in.now - m_a_since < 0.30);
    const bool grip_web = physics && in.play && !in.menus && in.web_grip_hand >= 0;
    const bool r2 =
        (!in.pointer_trigger && !in.fighting && (m_trig_down[0] || m_trig_down[1] || grip_web)) || a_r2 ||
        (in.climb_r2 && in.play && !in.menus) ||  // 0.6.5: to a hold off his feet, off the wall (climb.h want_jump)
        tut_r2 || a_tut_r2;                       // 0.6.7: what a tutorial step that waits for the jump took (above)
    if (tut_r2 && !m_trig_down[0] && !m_trig_down[1]) m_swing_hand = m_tut_hand;
    else if (!m_trig_down[0] && !m_trig_down[1]) m_swing_hand = grip_web ? in.web_grip_hand : -1;
    else if (m_swing_hand < 0 || !m_trig_down[m_swing_hand]) m_swing_hand = m_trig_down[1] ? 1 : 0;
    if (r2 && !m_r2) ev.swing_started = true;
    if (!r2 && m_r2) ev.swing_ended = true;
    m_r2 = r2;
    ev.swing_hand = r2 ? m_swing_hand : -1;
    bool steered = false;  // the stick is the web hand's (already against the view's forward, not the head's)
    if (in.play && r2 && m_s.swing_steer && lx == 0 && ly == 0 && m_swing_hand >= 0 && fi.hand_valid[m_swing_hand]) {
        const Vec3 aim = quest::rotate(fi.hand_aim[m_swing_hand].orientation, Vec3{0, 0, -1});
        const Vec3 rel = quest::rotate(quest::conjugate(quest::yaw_quat(in.anchor_yaw)), aim);
        const float flat = std::sqrt(rel.x * rel.x + rel.z * rel.z);
        if (flat > 0.25f && aim.y > -0.2f) {  // pointed out and not down at the street
            lx = std::clamp(rel.x / flat, -1.0f, 1.0f);
            ly = std::clamp(-rel.z / flat, -1.0f, 1.0f);
            if (ly < 0) ly = 0;  // a swing does not go backwards: turn instead
            const float len = std::sqrt(lx * lx + ly * ly);
            if (len > 1e-4f) {
                lx /= len;
                ly /= len;
                steered = true;
            }
        }
    }
    // moving where the head looks (first person): the stick turned by the head against the view's forward, and by the
    // view against the game's camera
    if (in.play && (in.move_by_head || in.own_turn) && (lx != 0 || ly != 0)) {
        float a = in.own_turn ? in.own_minus_camera : 0.0f;
        if (in.move_by_head && !steered) a += quest::wrap_angle(head_yaw - in.anchor_yaw);
        // stick (x right, y forward) turned counter-clockwise by a
        const float cs = std::cos(a), sn = std::sin(a);
        const float x2 = lx * cs - ly * sn;
        const float y2 = lx * sn + ly * cs;
        lx = std::clamp(x2, -1.0f, 1.0f);
        ly = std::clamp(y2, -1.0f, 1.0f);
    }
    // turning: smooth (the right stick to the game's camera, or the view's own yaw) or snap (closed on the camera's
    // yaw, so each flick turns the same angle whatever the game's turning speed)
    float cam_rx = 0;
    // 0.6.6 the game's swipe arrow up: the stick answers it and turns nothing, the game's camera follows nothing; a stick
    // still pushed as the arrow goes turns nothing either until it has been let go
    if (swipe.up) m_turn_rest = true;
    else if (std::fabs(rx) < kSwipeStickOff) m_turn_rest = false;
    if (m_turn_rest) {
        m_snap_left = 0;
        m_flick = true;
    } else if (in.play) {
        const float snap = m_s.snap_degrees * quest::kPi / 180.0f;
        if (m_s.turn == 1) {
            const bool flick = std::fabs(rx) > 0.7f;
            if (flick && !m_flick && m_snap_left <= 0) {
                m_snap_dir = rx > 0 ? 1.0f : -1.0f;
                if (in.own_turn) {
                    m_own_yaw = quest::wrap_angle(m_own_yaw - m_snap_dir * snap);
                    ev.snap_turn = true;
                } else if (in.camera_yaw_known) {
                    m_snap_left = snap;
                    m_snap_until = now + 1.2;
                    m_last_cam_yaw = in.camera_yaw;
                    ev.snap_turn = true;
                }
            }
            m_flick = flick ? true : std::fabs(rx) > 0.35f && m_flick;
            if (m_snap_left > 0) {
                if (in.camera_yaw_known) {
                    m_snap_left -= std::fabs(quest::wrap_angle(in.camera_yaw - m_last_cam_yaw));
                    m_last_cam_yaw = in.camera_yaw;
                }
                if (m_snap_left <= 0 || now > m_snap_until) m_snap_left = 0;
                else cam_rx = m_snap_dir;
            }
        } else {
            m_snap_left = 0;
            if (in.own_turn) m_own_yaw = quest::wrap_angle(m_own_yaw - rx * 2.4f * m_s.turn_speed * dt);
            else cam_rx = std::clamp(rx * m_s.turn_speed, -1.0f, 1.0f);
        }
    } else {
        m_snap_left = 0;
        cam_rx = rx;
    }
    if (in.own_turn) {
        // first person: the game's camera is not the view, but the game draws only what its camera sees (it culls the
        // rest), so it is turned, gently, after where the eyes look (the view's own yaw and the head's): the city is
        // there wherever one looks or turns. The view itself is the eyes' (tasm2vr.cpp first_person_x), whatever the
        // camera does.
        cam_rx = 0;
        if (in.play && in.camera_yaw_known && !swipe.up) {
            // which way the camera turns for a push, from the camera itself: its yaw moving with each push adds up
            // (> 0: a push to the right turns its yaw down), slowly forgotten. Decided at 0.6 rad of turning; turned
            // round only if it keeps going the other way (1.2 rad), so the camera can never be chased round and round.
            if (m_follow_last_valid && std::fabs(m_follow_last_push) > 0.3f) {
                const float moved = quest::wrap_angle(in.camera_yaw - m_follow_last_yaw);
                if (std::fabs(moved) < 0.5f) {
                    m_follow_score = m_follow_score * 0.995f - moved * (m_follow_last_push > 0 ? 1.0f : -1.0f);
                }
                const float said = m_follow_score > 0 ? 1.0f : -1.0f;
                if ((!m_follow_known && std::fabs(m_follow_score) > 0.6f) ||
                    (m_follow_known && said != m_follow_sign && std::fabs(m_follow_score) > 1.2f)) {
                    m_follow_known = true;
                    m_follow_sign = said;
                    m_follow_score = 0;
                    LOGI("motion: the game's camera turns %s for the stick to the right (first person keeps it after the "
                         "eyes)", m_follow_sign > 0 ? "right" : "left (the other way)");
                }
            }
            const float look = quest::wrap_angle(in.own_minus_camera + quest::wrap_angle(head_yaw - in.anchor_yaw));
            const float dead = 0.10f;
            if (std::fabs(look) > dead) {
                const float past = look - std::copysign(dead, look);
                cam_rx = std::clamp(-past * 1.3f * m_follow_sign, -1.0f, 1.0f);
            }
            m_follow_last_yaw = in.camera_yaw;
            m_follow_last_valid = true;
        } else {
            m_follow_last_valid = false;
        }
        m_follow_last_push = cam_rx;
    } else {
        m_follow_last_valid = false;
        m_follow_last_push = 0;
    }

    // ---- 0.6.5 the reach for the game's A buttons, and the slingshot (reach_prompts.h): on his feet, in play, nothing in
    // his hands, no fight, the pad's A up
    if (m_s.reach_prompts || m_s.slingshot) {
        ReachIn g;
        g.reach = m_s.reach_prompts;
        g.sling = m_s.slingshot;
        g.calm = in.play && !in.menus && fi.views_valid && !fight && !in.in_air && !in.swinging && !in.on_wall && !in.climbing &&
                 !in.pointer_trigger && !in.chord && !a_now && !r2 && in.web_grip_hand < 0;
        for (int h = 0; h < 2; h++) {
            g.calm = g.calm && !in.climb_hand[h] && !in.web_held[h] && !m_web_out[h] && !m_trig_down[h];
            g.hand[h] = ReachHand{m_hand[h].valid, m_hand[h].open, m_hand[h].fist, m_hand[h].pos,
                                  quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1})};
        }
        g.buttons = in.a_buttons;
        g.stick = std::sqrt(c.left_x * c.left_x + c.left_y * c.left_y);
        g.now = now;
        g.dt = hdt;
        g.neck = neck;
        g.fwd = head_fwd;
        ev.reach = m_prompts.frame(g);
        if (ev.reach.press()) m_reach.until = now + kPress, m_reach_at = now;
        m_sling_on = g.sling && g.calm && a_target(g.buttons) == kPromptAction;
    } else {
        m_prompts.forget();
        m_sling_on = false;
    }

    // ---- out to the game
    for (double& v : out.value) v = 0;
    out.value[3] = lx;
    out.value[4] = -ly;
    out.value[5] = cam_rx;
    out.value[6] = in.play ? 0.0 : -ry;  // the view's pitch is the head's: the stick's only in menus
    if (swipe.up) qte_stick(swipe.push, out.value[5], out.value[6]);  // 0.6.6: ... and the game's swipe arrow's
    out.value[2] = r2 ? 1.0 : 0.0;
    // 0.6.6 the photo mode seen through the game's own camera (third person; in first person he frames it with his head): the
    // right stick turns that camera freely, both ways; the left stick (he cannot walk then) zooms, up in (R2), down out (L2)
    const bool photo_zoom = photo && !in.own_turn;
    if (photo) out.value[2] = out.value[3] = out.value[4] = 0;
    if (photo_zoom) {
        out.value[5] = rx;
        out.value[6] = -ry;
        out.value[2] = dead(c.left_y, m_s.deadzone) > 0.5f ? 1.0 : 0.0;
    }
    // a stick's click: the game's once it has been held alone for a moment, for as long as it stays down
    bool click[2];
    const bool face = c.a || c.b || c.x || c.y;
    for (int i = 0; i < 2; i++) {
        const bool raw = i == 0 ? c.left_click : c.right_click;
        if (!raw) {
            m_click_at[i] = -1;
            m_click_spent[i] = false;
            if (i == 0) m_click_face = false;
        } else if (m_click_at[i] < 0) {
            m_click_at[i] = now;
        }
        if (in.chord) m_click_spent[i] = true;
        // 0.6.9 (fix15) the move stick's: L2 at kClickHoldMove, or at once as a face button goes down while it is held
        if (i == 0 && raw && !m_click_spent[0] && face && !m_face_was && !m_click_face && now - m_click_at[0] < kClickHoldMove) {
            m_click_face = true;
            m_face_wait = now + kL2Lead;
        }
        click[i] = raw && !m_click_spent[i] &&
                   (now - m_click_at[i] >= (i == 0 ? kClickHoldMove : kClickHold) || (i == 0 && m_click_face));
    }
    m_face_was = face;
    // 0.6.6 the game's tap circles, pull bars and shoot bar (qte.h TapQte): L1 and R1 are theirs alone while one is up, a
    // press by the hand on that side (the right stick's click is the right hand's then, one press)
    TapOut taps;
    {
        TapIn g;
        if (!in.menus) g.seen = in.taps;
        g.by_hand = m_s.gestures && fi.views_valid;
        for (int h = 0; h < 2; h++) g.hand[h] = TapHand{m_hand[h].valid, m_hand[h].pos, m_hand[h].vel, trig[h]};
        g.fwd = head_fwd;
        g.stick_click = click[1];
        g.now = now;
        g.dt = hdt;
        taps = m_taps.frame(g);
        ev.taps = taps;
    }
    out.value[1] = click[0] ? 1.0 : 0.0;                                 // L2: the game's quick items
    if (photo_zoom && dead(c.left_y, m_s.deadzone) < -0.5f) out.value[1] = 1.0;
    // 0.6.6 a web point on a car, a boss's target (pad_asks.h): taken as it is there, by the hand that asked for it. The right
    // stick's click does it too, as ever; on the left half of the game's screen only L1 takes a car, so that press, his or
    // the stick's, is L1 then (which of the two is settled as it begins: never both, never one that turns into the other)
    if (now < m_point_ask && !tap_up && (boss_up || (asked && in.asks.point == kPointCar))) {
        m_point.until = now + kPress;
        for (int h = 0; h < 2; h++) ev.point_taken[h] = ev.point_taken[h] || m_point_hand < 0 || m_point_hand == h;
        m_point_ask = -10;
    }
    const bool point = click[1] || m_point.on(now);
    if (point && !m_point_was) m_point_code = asked && !tap_up && in.asks.point_left ? 11 : 12;
    m_point_was = point;
    // the mail: a flick of the right stick is its previous (L1) or next (R1)
    const bool flicked = in.menus && in.mail && std::fabs(rx) > 0.7f;
    if (flicked && !m_mail_flick) {
        m_mail_code = rx < 0 ? 11 : 12;
        m_mail.until = now + kPress;
    }
    m_mail_flick = flicked || (m_mail_flick && std::fabs(rx) > 0.35f);
    const bool mail = in.menus && m_mail.on(now);
    // L1: the left circle or bar (0.6.6), else the point or the mail above
    out.value[11] = taps.up ? (taps.press[0] ? 1.0 : 0.0)
                            : (point && m_point_code == 11) || (mail && m_mail_code == 11) ? 1.0 : 0.0;
    // R1: the right circle or bar; else (the shoot bar too: A answers it) the Special Action
    const bool r1_taps = taps.up && taps.kind != kTapShoot;
    out.value[12] = r1_taps ? (taps.press[1] ? 1.0 : 0.0)
                            : (point && m_point_code == 12) || (mail && m_mail_code == 12) ? 1.0 : 0.0;
    out.value[9] = m_a_skill && asked ? 1.0 : 0.0;  // 0.6.6 the D-pad's left: the quest's skill button, A's press
    out.value[17] = c.menu || m_tut_menu.on(now) ? 1.0 : 0.0;  // (0.6.7: a minimap card's tap by a trigger, above)
    // each blow is a press of its own: one that lands while X is still down waits until the game has seen it let go
    if (m_x.on(now) && m_x_queue > 0 && now - m_x_since > 0.04) m_x.until = now;
    if (!m_x.on(now) && m_x_queue > 0 && !m_x_out) {
        m_x_queue--;
        m_x_since = now;
        m_x.until = now + kPress;
    }
    bool b_hold = false;
    for (int h = 0; h < 2; h++) b_hold = b_hold || m_hand[h].b_held || m_tap_web[h];
    // 0.6.1: the finisher prompt (HUD button 18) takes only the pad's A (0x3b32e8): a punch then presses A, not X
    const bool finisher = in.finisher_prompt && m_x.on(now) && !c.x;
    ev.finisher_by_punch = finisher;
    out.value[15] = (c.x || m_x.on(now)) && !finisher ? 1.0 : 0.0;  // X: attack
    ev.x_by_gesture = m_x.on(now) && !c.x && !finisher;
    out.value[13] = c.y || m_y.on(now) ? 1.0 : 0.0;     // Y: dodge
    out.value[16] = !in.menus && (c.b || b_hold || m_b_tap.on(now)) ? 1.0 : 0.0;  // B: web
    ev.b_by_gesture = !c.b && out.value[16] != 0.0;  // 0.6.9
    // A (the game's; 0.6.6 the shoot bar's trigger, the photo's shutter; a card no longer believed, AskTrust: A with the jump)
    out.value[14] = a_game || finisher || m_reach.on(now) || taps.a || m_shutter.on(now) ||
                            (asked && in.asks.card && !card && a_now && !m_a_same && !m_a_skill)
                        ? 1.0 : 0.0;
    // 0.6.9 (fix15): a face button pressed with the move stick's click held waits kL2Lead behind the game's L2 (above)
    if (now < m_face_wait) out.value[13] = out.value[14] = out.value[15] = out.value[16] = 0.0;
    // 0.6.10 (combat_speed.h): the X button is a throw as it goes down, one press one attack (with L2 it is a serum's)
    ev.x_down = out.value[15] != 0.0;
    ev.x_button = c.x && !m_x_was && !in.menus && out.value[1] == 0.0 && now >= m_face_wait;
    ev.b_button = c.b && out.value[16] != 0.0;
    m_x_was = c.x;
    m_x_out = m_x.on(now);
    return ev;
}

int pick_along_line(const float origin[3], const float dir[3], const float (*points)[3], int count, float cone,
                    float max_dist, float radius) {
    // up and down count half: the line and each point's offset with z halved
    float d[3] = {dir[0], dir[1], dir[2] * 0.5f};
    const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(dl > 1e-4f) || !std::isfinite(dl) || points == nullptr) return -1;
    for (float& v : d) v /= dl;
    int best = -1;
    float best_score = 0;
    for (int i = 0; i < count; i++) {
        const float v[3] = {points[i][0] - origin[0], points[i][1] - origin[1], points[i][2] - origin[2]};
        const float dist = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!std::isfinite(dist) || dist > max_dist) continue;
        const float s[3] = {v[0], v[1], v[2] * 0.5f};
        const float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        float off = 0;
        if (sl > 1e-3f) {
            const float c = (s[0] * d[0] + s[1] * d[1] + s[2] * d[2]) / sl;
            if (!(c > 0)) continue;  // beside or behind
            off = std::max(0.0f, std::acos(std::min(c, 1.0f)) - std::atan2(radius, sl));
        }
        if (off > cone) continue;
        const float score = off + 0.0002f * dist;
        if (best < 0 || score < best_score) {
            best = i;
            best_score = score;
        }
    }
    return best;
}

}  // namespace tvr
