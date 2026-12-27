// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 51, the input side): VR-first combat on the PC. The pure rules (vr/combat_moves.h: strokes, the
// next-blow arrows, strike circles and their more damage, the spider-sense warnings and the counter by a blow toward him, the
// guard, the slam, the finisher by motion, the prompts' gate), the in-world marks (vr/combat_marks.h: none while the gate is shut,
// each gone the moment it no longer applies: item 53), the fist against the enemy's body (vr/combat_contact.h), and the real
// vr/motion.cpp driven by made-up hands: a short jab meeting a body counts; a blow toward the warned attacker is the counter (Y),
// not an attack (X); both forearms up while warned blocks; the finisher by a slam / a hard blow / an uppercut, a light jab only
// after 1 s; each option Off = 1.0.0's exactly.
// Build and run: python -I tools/test_combat51.py. Exit 0 when every case holds.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>

#include "vr/combat_contact.h"
#include "vr/combat_cue.h"
#include "vr/combat_marks.h"
#include "vr/combat_moves.h"
#include "vr/motion.h"

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* fmt, ...) {
    g_checks++;
    if (!ok) g_failed++;
    va_list ap;
    va_start(ap, fmt);
    std::printf(ok ? "ok   " : "FAIL ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}

const Vec3 kFwd{0, 0, -1}, kRight{1, 0, 0};

// ---- the pure rules
void strokes() {
    using namespace moves;
    check(classify(Vec3{0, 0, -1}, kFwd, kRight) == kStrokeStraight, "a blow out ahead: straight");
    check(classify(Vec3{0.9f, 0.1f, -0.3f}, kFwd, kRight) == kStrokeHookLeft, "swung across to the right: a hook from the left");
    check(classify(Vec3{-0.9f, 0.1f, -0.3f}, kFwd, kRight) == kStrokeHookRight, "swung across to the left: a hook from the right");
    check(classify(Vec3{0, 0.8f, -0.5f}, kFwd, kRight) == kStrokeUpper, "up: an uppercut");
    check(classify(Vec3{0, -0.8f, -0.5f}, kFwd, kRight) == kStrokeHammer, "down: a hammer blow");
    check(classify(Vec3{0, 0, 0}, kFwd, kRight) == kStrokeNone, "no way: none");
}

void arrows() {
    using namespace moves;
    FlowPlan f;
    FlowIn in;
    in.shown = true;
    in.target = 7;
    f.look(in, 10.0);
    check(f.want(in, 10.0) == kArrowRight, "a new target: the first arrow at once (a left hook)");
    check(f.want(in, 10.0 + FlowPlan::kShow + 0.01) == kArrowNone, "... gone after %.1f s (it never stays up)", FlowPlan::kShow);
    FlowIn shut = in;
    shut.shown = false;
    check(f.want(shut, 10.0) == kArrowNone, "... none while the prompts may not show");
    bool c1 = f.landed(kStrokeHookLeft, in, 10.2);
    check(c1 && f.want(in, 10.2) == kArrowLeft, "a blow its way is clean, the next arrow comes (a right hook)");
    bool c2 = f.landed(kStrokeHookRight, in, 10.6);
    bool c3 = f.landed(kStrokeStraight, in, 11.0);
    check(c2 && c3 && f.run_done(), "three clean in a row: a strike circle (the run starts over)");
    check(!f.run_done(), "... once");
    bool c4 = f.landed(kStrokeHammer, in, 11.3);
    check(!c4 && f.clean == 0, "a blow another way: an ordinary blow, the run starts over");
    FlowIn down = in;
    down.target_down = true;
    check(f.want(down, 11.3) == kArrowDown, "a downed man: the arrow down");
    FlowIn fin = in;
    fin.finisher = true;
    check(f.want(fin, 50.0) == kArrowSlam, "the finisher prompt: the slam, as long as it is up");
    check(!arrow_takes(kArrowSlam, kStrokeHammer) && !arrow_takes(kArrowMash, kStrokeStraight), "the slam and the mash judge no blow");
}

void circles() {
    using namespace moves;
    Circles c;
    c.open(7, 5.0, 1);
    check(c.c.on && c.c.part == kPartHead, "a circle opens on him (the head first)");
    c.open(7, 5.1, 1);
    check(c.opened == 1, "... one at a time on him");
    check(!c.meet(8, Vec3{0, 1.6f, -1}, Vec3{0, 1.6f, -1}), "a contact on another man: not it");
    check(!c.meet(7, Vec3{0.2f, 1.6f, -1}, Vec3{0, 1.6f, -1}), "a contact 20 cm off its middle: not it");
    check(c.meet(7, Vec3{0.05f, 1.6f, -1}, Vec3{0, 1.6f, -1}) && !c.c.on, "a contact 5 cm off: met, and it is spent (gone)");
    c.open(7, 6.0, 2);
    c.step(6.0 + kCircleLife + 0.01, true);
    check(!c.c.on && c.missed == 1, "unmet: gone after %.1f s", kCircleLife);
    c.open(7, 9.0, 1);
    c.step(9.1, false);
    check(!c.c.on, "the gate shut (a cutscene, a QTE...): gone at once");
    check(std::fabs(circle_bonus(100, 80, 0.6f) - 68) < 1e-4f, "more damage: 100 -> 80 by the game's blow, 68 with the circle's");
    check(circle_bonus(100, 5, 0.6f) >= 4.0f - 1e-4f, "never his last bit: 100 -> 5 stays at least 4 (%.1f)", circle_bonus(100, 5, 0.6f));
    check(circle_bonus(30, 1, 0.6f) == 1, "already at his last bit: as the game left it");
    check(circle_bonus(100, 100, 0.6f) == 100 && circle_bonus(100, 120, 0.6f) == 120, "no blow taken: nothing more");
}

void warnings() {
    using namespace moves;
    check(warn_side_of("Ev_VoidHint_L") == kSideLeft && warn_side_of("x_R") == kSideRight && warn_side_of("hint_D") == kSideDown &&
              warn_side_of("a_U") == kSideUp && warn_side_of("b_A") == kSideAir && warn_side_of("none") == kSideUnknown &&
              warn_side_of(nullptr) == kSideUnknown,
          "the VoidHint name's side (_L _R _D _U _A, the game's order)");
    Warnings ws;
    Warn a;
    a.enemy = 3;
    a.way = Vec3{1, 0, 0};
    a.dist = 1.6f;
    a.at = 20.0;
    ws.add(a);
    check(counter_target(Vec3{1, 0.1f, -0.2f}, ws, 20.2) == 0, "a blow toward the warned attacker: his warning");
    check(counter_target(Vec3{-1, 0, 0}, ws, 20.2) == -1, "a blow the other way: none (a blow stays a blow)");
    check(counter_target(Vec3{1, 0, 0}, ws, 20.0 + kWarnLive + 0.05) == -1, "past its window: none");
    ws.w[0].answered = true;
    check(counter_target(Vec3{1, 0, 0}, ws, 20.2) == -1 && !ws.live(20.2), "answered: none, no longer live");
    Warn again = a;
    again.at = 20.3;
    ws.add(again);
    check(ws.n == 1 && ws.w[0].answered, "the game saying the same warning again: still answered (no cue back, no 2nd counter)");
    ws.expire(20.0 + kWarnLive + 0.01);
    check(ws.n == 0, "... gone after its window");
    Warn later = a;
    later.at = 22.0;
    ws.add(later);
    check(ws.n == 1 && !ws.w[0].answered && ws.live(22.1), "his next attack later: a new warning");
    Warn blind = a;
    blind.enemy = 4;
    blind.way = Vec3{0, 0, 0};
    blind.at = 22.0;
    ws.add(blind);
    check(counter_target(Vec3{0, 0, -1}, ws, 22.1) == -1, "a warning not placed answers no blow");
}

void guard_and_slam() {
    using namespace moves;
    const Vec3 neck{0, 1.48f, 0.15f};
    Guard g;
    Vec3 pos[2] = {Vec3{-0.12f, 1.52f, -0.12f}, Vec3{0.12f, 1.52f, -0.12f}}, vel[2] = {};
    bool pressed = false;
    int presses = 0;
    for (int f = 0; f < 40; f++) {
        pressed = g.step(pos, vel, true, neck, kFwd, true, 30.0 + f / 72.0);
        presses += pressed ? 1 : 0;
    }
    check(presses == 1, "both forearms up before the face while warned: the block, once a guard (%d)", presses);
    Guard g2;
    presses = 0;
    for (int f = 0; f < 40; f++) presses += g2.step(pos, vel, true, neck, kFwd, false, 30.0 + f / 72.0) ? 1 : 0;
    check(presses == 0, "... not warned: nothing (hands up is no button)");
    Slam s;
    const bool fist[2] = {true, true}, valid[2] = {true, true};
    int slams = 0;
    for (int f = 0; f < 72; f++) {
        const double t = f / 72.0;
        const float y = t < 0.4 ? 1.62f : std::max(1.0f, 1.62f - static_cast<float>(t - 0.4) * 3.0f);
        const float vy = t < 0.4 ? 0.0f : (y > 1.0f ? -3.0f : 0.0f);
        Vec3 p[2] = {Vec3{-0.15f, y, -0.3f}, Vec3{0.15f, y, -0.3f}}, v[2] = {Vec3{0, vy, 0}, Vec3{0, vy, 0}};
        slams += s.step(p, v, fist, valid, neck, 40.0 + t) ? 1 : 0;
    }
    check(slams == 1, "both fists raised, then down together: the slam, once (%d)", slams);
    Slam one;
    slams = 0;
    for (int f = 0; f < 72; f++) {
        const double t = f / 72.0;
        const float y = t < 0.4 ? 1.62f : std::max(1.0f, 1.62f - static_cast<float>(t - 0.4) * 3.0f);
        const float vy = t < 0.4 ? 0.0f : (y > 1.0f ? -3.0f : 0.0f);
        Vec3 p[2] = {Vec3{-0.15f, 1.1f, -0.3f}, Vec3{0.15f, y, -0.3f}}, v[2] = {Vec3{0, 0, 0}, Vec3{0, vy, 0}};
        slams += one.step(p, v, fist, valid, neck, 40.0 + t) ? 1 : 0;
    }
    check(slams == 0, "one fist alone: no slam");
}

void finisher_rule() {
    using namespace moves;
    check(finisher_motion(false, true, kStrokeStraight, 2.1f, false, 0.1) == kFinPunch, "Off: any punch, at once (1.0.0's)");
    check(finisher_motion(true, true, kStrokeStraight, 2.1f, false, 0.3) == kFinNone, "On: a light jab not yet");
    check(finisher_motion(true, true, kStrokeStraight, 2.1f, false, kFinisherLate) == kFinLate, "... any punch once up 1 s");
    check(finisher_motion(true, true, kStrokeStraight, 3.2f, false, 0.1) == kFinHeavy, "... a hard blow at once");
    check(finisher_motion(true, true, kStrokeUpper, 2.1f, false, 0.1) == kFinUpper, "... an uppercut at once");
    check(finisher_motion(true, true, kStrokeHammer, 2.1f, false, 0.1) == kFinHammer, "... a hammer blow at once");
    check(finisher_motion(true, false, 0, 0, true, 0.1) == kFinSlam, "... the slam at once");
    check(finisher_motion(true, false, 0, 0, false, 5.0) == kFinNone, "no blow: nothing");
}

void gate() {
    using namespace moves;
    GateIn g;
    g.first_person = g.play = g.fight = true;
    check(prompt_gate(g), "a fight in first person: the prompts may show");
    GateIn e = g;
    e.fight = false;
    e.engage = true;
    check(prompt_gate(e), "the game's engage prompt: too");
    GateIn none = g;
    none.fight = false;
    check(!prompt_gate(none), "no fight: none (nothing pops up outside fights)");
    bool GateIn::*shut[] = {&GateIn::menus, &GateIn::cutscene, &GateIn::game_cam, &GateIn::phone, &GateIn::tutorial, &GateIn::card,
                            &GateIn::qte, &GateIn::photo, &GateIn::chase, &GateIn::swinging, &GateIn::climbing, &GateIn::boss_target};
    int closed = 0;
    for (auto m : shut) {
        GateIn x = g;
        x.*m = true;
        closed += prompt_gate(x) ? 0 : 1;
    }
    check(closed == 12, "every one of the game's own moments shuts them: menus, cutscenes, its camera, the phone, a tutorial, a "
                        "card, a QTE, photo, chase, a swing, a climb, a boss target (%d of 12)", closed);
    GateIn third = g;
    third.first_person = false;
    check(!prompt_gate(third), "third person: none");
}

// ---- the marks (item 53: each gone the moment it no longer applies)
EnemyBody standing(int id, Vec3 feet, bool target) {
    EnemyBody b;
    contact::body_from_place(feet, false, b);
    b.id = id;
    b.target = target;
    return b;
}
int count_kind(const CombatMark* m, int n, int kind) {
    int k = 0;
    for (int i = 0; i < n; i++) k += m[i].kind == kind ? 1 : 0;
    return k;
}

void marks_plan() {
    using namespace moves;
    EnemyBody bodies[2] = {standing(7, Vec3{0, 0, -1.2f}, true), standing(9, Vec3{2.5f, 0, 0.5f}, false)};
    Warnings ws;
    Warn w;
    w.enemy = 9;
    w.way = flat_unit(Vec3{2.5f, 0, 0.35f});
    w.dist = 2.5f;
    w.at = 60.0;
    ws.add(w);
    Circle c;
    c.on = true;
    c.enemy = 7;
    c.part = kPartChest;
    c.since = 59.9;
    c.until = 59.9 + kCircleLife;
    marks::MarkIn in;
    in.gate = true;
    in.eye = Vec3{0, 1.6f, 0};
    in.neck = Vec3{0, 1.48f, 0.15f};
    in.fwd = kFwd;
    in.right = kRight;
    in.bodies = bodies;
    in.body_count = 2;
    in.arrow = kArrowRight;
    in.arrow_for = 0.3;
    in.arrow_left = 0.8;
    in.circle = &c;
    in.warns = &ws;
    in.now = 60.2;
    CombatMark m[kCombatMarksMax];
    int n = marks::plan(in, m, kCombatMarksMax);
    check(count_kind(m, n, kMarkArrow) >= 2 && count_kind(m, n, kMarkCircle) == 1 && count_kind(m, n, kMarkCue) == 1,
          "a fight: the arrow on the target, the circle, the counter cue (the attacker off to the side: at the edge, with its arrow)");
    bool colours = true;
    for (int i = 0; i < n; i++) {
        colours = colours && (m[i].kind == kMarkCircle ? m[i].rgb == kMarkRed
                              : m[i].kind == kMarkCue  ? m[i].rgb == kMarkSense
                                                       : (m[i].rgb == kMarkCyan || m[i].rgb == kMarkSense));
    }
    check(colours, "TASM2's colours: the game's cyan target ring for arrows, the suit's red circle, the spider-sense's red-orange cue");
    marks::MarkIn shut = in;
    shut.gate = false;
    check(marks::plan(shut, m, kCombatMarksMax) == 0, "the gate shut: nothing at all");
    ws.w[0].answered = true;
    n = marks::plan(in, m, kCombatMarksMax);
    check(count_kind(m, n, kMarkCue) == 0, "the warning answered (countered, blocked, dodged): its cue gone at once");
    ws.w[0].answered = false;
    marks::MarkIn late = in;
    late.now = 60.0 + kWarnLive + 0.01;
    late.arrow = kArrowNone;
    n = marks::plan(late, m, kCombatMarksMax);
    check(count_kind(m, n, kMarkCue) == 0 && count_kind(m, n, kMarkArrow) == 0, "past its window: the cue gone; no arrow wanted: none");
    c.on = false;
    n = marks::plan(in, m, kCombatMarksMax);
    check(count_kind(m, n, kMarkCircle) == 0, "the circle met or gone: not drawn");
    marks::MarkIn off = in;
    off.arrows = off.circles = off.cues = false;
    check(marks::plan(off, m, kCombatMarksMax) == 0, "their options off: none");
    bodies[0].down = true;
    c.on = true;
    n = marks::plan(in, m, kCombatMarksMax);
    check(count_kind(m, n, kMarkCircle) == 0, "a downed man: no circle on him");
    // drawing: quads facing the eye, nothing behind it
    quest::Pose eye{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};
    const float fov[4] = {-0.9f, 0.9f, 0.9f, -0.9f};
    marks::MarkVertex v[marks::kMarkVertices];
    CombatMark ahead;
    ahead.kind = kMarkCircle;
    ahead.at = Vec3{0, 1.3f, -1.0f};
    CombatMark behind = ahead;
    behind.at = Vec3{0, 1.3f, 1.0f};
    CombatMark two[2] = {ahead, behind};
    check(marks::build(two, 2, eye, fov, v) == 6, "drawn: 6 vertices a mark, none behind the eye");
}

void contact_math() {
    const EnemyBody b = standing(7, Vec3{0, 0, -0.6f}, true);
    const contact::Hit h = contact::touch_body(Vec3{0.1f, 1.3f, -0.30f}, Vec3{0.1f, 1.3f, -0.50f}, contact::kFist, b);
    check(h.on && h.part == kPartChest && h.point.z > -0.45f && h.point.z < -0.35f && h.normal.z > 0.5f,
          "a fist into his chest: touched on its surface (z %.2f), the way out toward me", h.point.z);
    const contact::Hit miss = contact::touch_body(Vec3{0.6f, 1.3f, -0.30f}, Vec3{0.6f, 1.3f, -0.50f}, contact::kFist, b);
    check(!miss.on, "a fist 60 cm to his side: no touch (no pass-through blow counted in the air)");
    const contact::Hit head = contact::touch_body(Vec3{0, 1.62f, -0.2f}, Vec3{0, 1.62f, -0.45f}, contact::kFist, b);
    check(head.on && head.part == kPartHead, "a fist at his head: the head");
    const contact::Hit near = contact::nearest_on_body(Vec3{0.1f, 1.3f, -0.1f}, b);
    check(near.on && near.part == kPartChest && near.point.z > -0.45f, "the game's blow with no touch: the body's point nearest the fist");
    quest::Vec3 j[kJoints];
    bool ok[kJoints] = {};
    const Vec3 feet{0, 0, -1};
    j[kJHead] = Vec3{0, 1.65f, -1}, ok[kJHead] = true;
    j[kJPelvis] = Vec3{0, 1.0f, -1}, ok[kJPelvis] = true;
    j[kJNeck] = Vec3{0, 1.52f, -1}, ok[kJNeck] = true;
    EnemyBody s;
    check(contact::body_from_joints(j, ok, feet, s) && s.joints && s.count >= 3 && !s.down, "a body from his joints");
    j[kJHead] = Vec3{0, 0.4f, -1};
    j[kJPelvis] = Vec3{0.6f, 0.2f, -1};
    j[kJNeck] = Vec3{0.1f, 0.35f, -1};
    EnemyBody lying;
    check(contact::body_from_joints(j, ok, feet, lying) && lying.down, "his head low over his feet: he lies (a ground blow's)");
    j[kJHead] = Vec3{0, 9.0f, -1};
    EnemyBody wrong;
    check(!contact::body_from_joints(j, ok, feet, wrong), "a joint read wrong (9 m away): no body from those joints");
}

// ---- the real motion.cpp
struct Hand {
    Vec3 pos;
    float grip = 1.0f;
};
struct Out {
    int x_presses = 0, y_presses = 0, a_presses = 0, punches = 0, contacts = 0, contact_punches = 0, counter_strikes = 0, blocks = 0,
        guards = 0, slams = 0, waits = 0, missed = 0, engaged = 0, grounds = 0, dives = 0;
    double x_at = -1;
    int finisher_by = 0;
    float peak = 0;  // the blows' peak speed (m/s)
    bool x_was = false, y_was = false, a_was = false;
    double a_first = -1;
};
struct Setup {
    bool contact = true, counter = true, finisher = true;
    bool touch_only = false, fighting = true, engage = false;  // 1.0.1 (item 79, option punch_touch)
    bool downed = false;           // (item 99) one lies before him, looked at
    bool dives = false;            // ... he falls, one before him: a blow is the air attack
    bool prompt = false;           // the finisher prompt (HUD 18) up from the start
    const EnemyBody* bodies = nullptr;
    int body_count = 0;
    moves::Warnings warns;         // its `at`s relative to the run's start
};
Out drive(const Setup& s, double seconds, const std::function<void(double, Hand*)>& hands) {
    Motion m;
    MotionSettings st;
    st.fist_contact = s.contact;
    st.touch_only = s.touch_only;
    st.counter_strike = s.counter;
    st.finisher_motion = s.finisher;
    m.configure(st);
    Out o;
    const double t0 = 300.0;
    const float dt = 1.0f / 72.0f;
    for (int f = 0; f * dt < seconds; f++) {
        const double t = f * dt, now = t0 + t;
        Hand hd[2] = {Hand{Vec3{-0.22f, 1.0f, 0.0f}, 1.0f}, Hand{Vec3{0.22f, 1.0f, 0.0f}, 1.0f}};
        hands(t, hd);
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true;
            fi.hand_grip[h] = fi.hand_aim[h] = quest::Pose{hd[h].pos, quest::Quat{0, 0, 0, 1}};
        }
        fi.controls.left_grip = hd[0].grip;
        fi.controls.right_grip = hd[1].grip;
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = dt;
        in.pose_dt = dt;
        in.play = true;
        in.combat = true, in.fighting = s.fighting;
        in.engage = in.engage_at[0] = in.engage_at[1] = s.engage;
        in.finisher_prompt = s.prompt;
        in.downed = s.downed;
        in.dives = in.in_air = s.dives;
        in.a_prompt = s.prompt;
        in.bodies = s.bodies;
        in.body_count = s.body_count;
        in.warns = s.warns;
        for (int i = 0; i < in.warns.n; i++) in.warns.w[i].at += t0;
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        const bool x = out.value[15] > 0, y = out.value[13] > 0, a = out.value[14] > 0;
        o.x_presses += x && !o.x_was ? 1 : 0;
        if (x && o.x_at < 0) o.x_at = t;
        for (int h = 0; h < 2; h++) o.missed += ev.missed[h] ? 1 : 0, o.engaged += ev.engaged[h] != 0 ? 1 : 0;
        o.y_presses += y && !o.y_was ? 1 : 0;
        if (a && !o.a_was) {
            o.a_presses++;
            if (o.a_first < 0) o.a_first = t;
        }
        o.x_was = x, o.y_was = y, o.a_was = a;
        for (int h = 0; h < 2; h++) {
            o.punches += ev.punched[h] ? 1 : 0;
            o.grounds += ev.ground[h] ? 1 : 0;
            o.dives += ev.dive[h] ? 1 : 0;
            o.contacts += ev.contact[h].on ? 1 : 0;
            o.contact_punches += ev.contact_punch[h] ? 1 : 0;
            o.counter_strikes += ev.counter_strike[h] ? 1 : 0;
            o.blocks += ev.blocked[h] ? 1 : 0;
            o.peak = std::max(o.peak, std::max(ev.punch_peak[h], ev.stroke_peak[h]));
        }
        o.guards += ev.guard ? 1 : 0;
        o.slams += ev.slam ? 1 : 0;
        o.waits += ev.finisher_wait ? 1 : 0;
        if (ev.finisher_by != 0) o.finisher_by = ev.finisher_by;
    }
    return o;
}
Vec3 ease(Vec3 a, Vec3 b, double t, double t0, double len) {
    double u = (t - t0) / len;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    return a + (b - a) * static_cast<float>(u * u * (3 - 2 * u));
}
// the right fist from `a` to `b` at t0 over len (the left hangs still)
std::function<void(double, Hand*)> right_blow(Vec3 a, Vec3 b, double t0, double len) {
    return [=](double t, Hand* h) { h[1].pos = t < t0 - 0.4 ? Vec3{0.22f, 1.0f, 0.0f} : ease(a, b, t, t0, len); };
}

void motion_contact() {
    const EnemyBody body = standing(7, Vec3{0.12f, 0, -0.62f}, true);
    // a short jab, 12 cm (under the 15 cm of a blow in the air), into his chest (it meets him after some 9 cm)
    const auto jab = right_blow(Vec3{0.12f, 1.3f, -0.27f}, Vec3{0.12f, 1.3f, -0.39f}, 0.8, 0.07);
    Setup s;
    s.bodies = &body;
    s.body_count = 1;
    const Out on = drive(s, 1.6, jab);
    check(on.contacts == 1 && on.contact_punches == 1 && on.punches == 1 && on.x_presses == 1,
          "fists hit bodies On: a 12 cm jab meeting his chest is one contact and the punch at once (contacts %d, punches %d, X %d)",
          on.contacts, on.punches, on.x_presses);
    Setup off = s;
    off.contact = false;
    const Out o = drive(off, 1.6, jab);
    check(o.contacts == 0 && o.contact_punches == 0, "Off: no contact (1.0.0's: contacts %d, punches %d)", o.contacts, o.punches);
    Setup nobody = s;
    nobody.body_count = 0;
    const Out air = drive(nobody, 1.6, jab);
    check(air.contacts == 0 && air.punches == 0, "On, nobody there: the short jab in the air is no blow (punches %d)", air.punches);
}

// 1.0.1 (item 79, G8; option punch_touch): with a body near, only the fist that meets it attacks
void motion_touch_only() {
    const EnemyBody body = standing(7, Vec3{0.12f, 0, -0.72f}, true);
    const auto at_him = right_blow(Vec3{0.12f, 1.3f, -0.15f}, Vec3{0.12f, 1.3f, -0.55f}, 0.8, 0.13);
    const auto past = right_blow(Vec3{0.55f, 1.3f, -0.15f}, Vec3{0.75f, 1.3f, -0.55f}, 0.8, 0.13);
    Setup s;
    s.bodies = &body, s.body_count = 1;
    const Out as_ever = drive(s, 1.6, past);
    check(as_ever.x_presses == 1 && as_ever.missed == 0, "Off: a swing past him is an attack, as ever (X %d)", as_ever.x_presses);
    const Out hit_ever = drive(s, 1.6, at_him);
    s.touch_only = true;
    const Out miss = drive(s, 1.6, past);
    check(miss.x_presses == 0 && miss.punches == 0 && miss.missed == 1, "On: past him: no attack, and it says so once (X %d, missed %d)", miss.x_presses, miss.missed);
    const Out hit = drive(s, 1.6, at_him);
    check(hit.x_presses == 1 && hit.punches == 1 && hit.missed == 0 && hit.contacts == 1, "On: into him: one attack (X %d, punches %d, missed %d, contacts %d)", hit.x_presses, hit.punches, hit.missed, hit.contacts);
    check(hit.x_at >= hit_ever.x_at && hit.x_at - hit_ever.x_at < 0.12, "... as the fist gets there (%.0f ms later than a blow that only counts)", 1000 * (hit.x_at - hit_ever.x_at));
    const auto twice = [&](double t, Hand* h) {
        if (t < 1.4) past(t, h);
        else h[1].pos = t < 1.7 ? ease(Vec3{0.75f, 1.3f, -0.55f}, Vec3{0.12f, 1.3f, -0.15f}, t, 1.4, 0.28) : ease(Vec3{0.12f, 1.3f, -0.15f}, Vec3{0.12f, 1.3f, -0.55f}, t, 1.9, 0.13);
    };
    const Out both = drive(s, 2.8, twice);
    check(both.x_presses == 1 && both.missed == 1, "a miss, then a blow into him: that one attacks (X %d, missed %d)", both.x_presses, both.missed);
    Setup far = s;
    far.body_count = 0;
    check(drive(far, 1.6, past).x_presses == 1, "nobody that near: the game's own leap, as ever");
    Setup start = s;
    start.fighting = false, start.engage = true;
    const Out begun = drive(start, 1.6, past);
    check(begun.punches == 1 && begun.engaged == 1 && begun.missed == 0, "the fight not begun: any punch still begins it (punches %d, begun %d)", begun.punches, begun.engaged);
    Setup fin = s;
    fin.prompt = true;
    const Out f = drive(fin, 1.6, past);
    check(f.a_presses == 1 && f.missed == 0, "the finisher asks for a motion, not for his body (A %d)", f.a_presses);
    Setup warned = s;
    moves::Warn w;
    w.enemy = 11, w.way = Vec3{1, 0, 0}, w.dist = 1.6f, w.at = 0.75;
    warned.warns.add(w);
    const Out c = drive(warned, 1.4, right_blow(Vec3{0.25f, 1.3f, -0.2f}, Vec3{0.62f, 1.32f, -0.25f}, 0.8, 0.12));
    check(c.counter_strikes == 1 && c.y_presses == 1 && c.missed == 0, "a counter toward the one warned of needs no touch (Y %d)", c.y_presses);
}

void motion_counter() {
    // the attacker warned of on his right, 1.6 m away; a punch thrown out to the right
    Setup s;
    moves::Warn w;
    w.enemy = 11;
    w.way = Vec3{1, 0, 0};
    w.dist = 1.6f;
    w.at = 0.75;
    s.warns.add(w);
    const auto right = right_blow(Vec3{0.25f, 1.3f, -0.2f}, Vec3{0.62f, 1.32f, -0.25f}, 0.8, 0.12);
    const Out on = drive(s, 1.4, right);
    check(on.counter_strikes == 1 && on.y_presses == 1 && on.x_presses == 0,
          "counter by striking On: a punch toward the warned attacker is the counter, Y, not X (Y %d, X %d)", on.y_presses, on.x_presses);
    Setup off = s;
    off.counter = false;
    const Out o = drive(off, 1.4, right);
    check(o.counter_strikes == 0 && o.x_presses == 1 && o.y_presses == 0, "Off: an attack, X (1.0.0's: X %d, Y %d)", o.x_presses,
          o.y_presses);
    // a punch ahead, away from him: still an attack
    const auto ahead = right_blow(Vec3{0.2f, 1.3f, -0.15f}, Vec3{0.2f, 1.32f, -0.5f}, 0.8, 0.12);
    const Out a = drive(s, 1.4, ahead);
    check(a.counter_strikes == 0 && a.x_presses == 1, "On: a punch away from the warned side is still a punch (X %d, Y %d)", a.x_presses,
          a.y_presses);
    // too late: the warning over
    Setup late = s;
    late.warns.w[0].at = 0.8 - moves::kWarnLive - 0.1;
    const Out l = drive(late, 1.4, right);
    check(l.counter_strikes == 0 && l.x_presses == 1, "On: past the warning's window: an attack (X %d)", l.x_presses);
    // the guard: both forearms up before the face, held, while warned
    const auto guard = [](double t, Hand* h) {
        if (t > 0.6) h[0].pos = Vec3{-0.11f, 1.52f, -0.14f}, h[1].pos = Vec3{0.11f, 1.52f, -0.14f};
    };
    Setup g = s;
    g.warns.w[0].at = 0.65;
    const Out gu = drive(g, 1.0, guard);
    check(gu.guards == 1 && gu.y_presses == 1 && gu.x_presses == 0, "both forearms up while warned: the block (Y once: %d)", gu.y_presses);
    Setup goff = g;
    goff.counter = false;
    const Out go = drive(goff, 1.0, guard);
    check(go.guards == 0 && go.y_presses == 0, "Off: hands up is nothing (1.0.0's)");
}

void motion_finisher() {
    Setup s;
    s.prompt = true;
    // a light jab (under the 2.9 m/s of a hard blow) at 0.5 s
    const auto jab = right_blow(Vec3{0.2f, 1.3f, -0.10f}, Vec3{0.2f, 1.31f, -0.36f}, 0.5, 0.12);
    Setup off = s;
    off.finisher = false;
    const Out o = drive(off, 1.0, jab);
    check(o.a_presses == 1 && o.x_presses == 0 && o.finisher_by == moves::kFinPunch,
          "finishers by motion Off: a light jab (%.1f m/s) presses A at once (1.0.0's: A %d, X %d)", o.peak, o.a_presses, o.x_presses);
    const Out on = drive(s, 1.0, jab);
    check(on.a_presses == 0 && on.x_presses == 0 && on.waits == 1,
          "On: a light jab while the prompt is up under 1 s: nothing yet (A %d, X %d), told", on.a_presses, on.x_presses);
    const auto jab_late = right_blow(Vec3{0.2f, 1.3f, -0.10f}, Vec3{0.2f, 1.31f, -0.36f}, 1.2, 0.12);
    const Out late = drive(s, 1.7, jab_late);
    check(late.a_presses == 1 && late.finisher_by == moves::kFinLate, "On: the same jab once the prompt has been up 1 s: A (%d)",
          late.a_presses);
    const auto upper = right_blow(Vec3{0.18f, 1.05f, -0.25f}, Vec3{0.18f, 1.45f, -0.38f}, 0.5, 0.11);
    const Out up = drive(s, 1.0, upper);
    check(up.a_presses == 1 && (up.finisher_by == moves::kFinUpper || up.finisher_by == moves::kFinHeavy),
          "On: an uppercut: A at once (A %d, by %d)", up.a_presses, up.finisher_by);
    const auto hard = right_blow(Vec3{0.2f, 1.3f, -0.1f}, Vec3{0.2f, 1.31f, -0.45f}, 0.5, 0.1);
    const Out hd = drive(s, 1.0, hard);
    check(hd.a_presses == 1 && hd.finisher_by == moves::kFinHeavy, "On: a hard blow: A at once (A %d, by %d)", hd.a_presses, hd.finisher_by);
    // the slam: both fists raised over the head, then down together
    const auto slam = [](double t, Hand* h) {
        const float y = t < 0.5 ? 1.0f + static_cast<float>(t) * 1.3f : t < 0.8 ? 1.65f : std::max(1.05f, 1.65f - static_cast<float>(t - 0.8) * 3.2f);
        h[0].pos = Vec3{-0.15f, y, -0.3f};
        h[1].pos = Vec3{0.15f, y, -0.3f};
    };
    const Out sl = drive(s, 1.4, slam);
    check(sl.slams >= 1 && sl.a_presses == 1, "On: both fists slammed down: A, once (slams %d, A %d)",
          sl.slams, sl.a_presses);
    Setup slam_off = s;
    slam_off.finisher = false;
    const Out so = drive(slam_off, 1.4, slam);
    check(so.finisher_by != moves::kFinSlam, "Off: the slam is no finisher of its own (1.0.0's)");
}

}  // namespace

// item 99: a fist brought down at one who lies (the port tells the motion, MotionInput::downed) is no attack of the game's
void motion_ground() {
    using namespace moves;
    Setup s;
    const auto down = [](double t, Hand* h) {  // raised to the brow, then down to the belt
        const float k = static_cast<float>(std::clamp((t - 0.5) / 0.22, 0.0, 1.0));
        h[1].pos = Vec3{0.12f, t < 0.1 ? 1.0f : 1.62f - 0.75f * k, -0.38f};
    };
    const auto ahead = [](double t, Hand* h) {
        const float k = static_cast<float>(std::clamp((t - 0.5) / 0.16, 0.0, 1.0));
        h[1].pos = Vec3{0.15f, 1.32f + 0.05f * k, -0.10f - 0.50f * k};
    };
    const Out as_ever = drive(s, 1.3, down);
    check(as_ever.x_presses == 1 && as_ever.grounds == 0, "nobody lies: a hammer blow is a punch (X %d, down %d)", as_ever.x_presses, as_ever.grounds);
    s.downed = true;
    const Out g = drive(s, 1.3, down);
    check(g.x_presses == 0 && g.punches == 0 && g.grounds == 1, "one lies before him: the ground blow, no X (X %d, punches %d, down %d)", g.x_presses, g.punches, g.grounds);
    const Out p = drive(s, 1.3, ahead);
    check(p.x_presses == 1 && p.grounds == 0, "... a straight blow is a punch all the same (X %d, down %d)", p.x_presses, p.grounds);
    s.prompt = true;
    const Out f = drive(s, 1.3, down);
    check(f.a_presses == 1 && f.grounds == 0, "... at the finisher's prompt it is the finisher (A %d, down %d)", f.a_presses, f.grounds);
    s.prompt = false;
    Warn w;
    w.enemy = 5, w.at = 0.45, w.dist = 1, w.way = Vec3{0, 0, -1};
    s.warns.add(w);
    const Out c = drive(s, 1.3, ahead);
    check(c.y_presses == 1 && c.x_presses == 0 && c.grounds == 0, "... toward one who is about to strike: the counter (Y %d)", c.y_presses);
    // out of the air: that fist flies him at the enemy; no counter, no block of the same stroke (claims.h: kHandDive over kHandCounter)
    s.downed = false, s.dives = true;
    const Out a = drive(s, 1.3, ahead);
    check(a.dives == 1 && a.y_presses == 0 && a.counter_strikes == 0 && a.blocks == 0 && a.x_presses == 0, "... out of the air: the air attack alone (dives %d, Y %d, counters %d, blocks %d)", a.dives, a.y_presses, a.counter_strikes, a.blocks);
}

int main() {
    std::printf("-- the rules (combat_moves.h)\n");
    strokes();
    arrows();
    circles();
    warnings();
    guard_and_slam();
    finisher_rule();
    gate();
    std::printf("-- the marks (combat_marks.h)\n");
    marks_plan();
    std::printf("-- the fist against the body (combat_contact.h)\n");
    contact_math();
    std::printf("-- the motion (motion.cpp)\n");
    motion_contact();
    motion_touch_only();
    motion_counter();
    motion_finisher();
    motion_ground();
    std::printf("combat51_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
