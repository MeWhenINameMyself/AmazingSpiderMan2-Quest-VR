// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51 b, c, g; the owner: "proper physics based/gesture based combat mapped to every possible move the
// game has ... directional arrows to engage in specific attacks, circle hit points on enemies to hit for more damage ... proper
// ways to do finisher, all combat mechanics"). The input side's rules, plain math (motion.cpp and tasm2vr.cpp use them;
// tests/combat51_test.cpp drives them). Arkham Shadow's MECHANICS as the base (work75/readings/combat51.md, combat51v.md: a
// next-blow direction after each landed blow, alternating; weak-point rings that take more damage; a counter by a blow toward
// the warning attacker; a finisher by a big motion); TASM2's own moves and look.
//  - Stroke: what a blow was (straight, a hook from either side, an uppercut, a hammer blow down: a ground blow at a downed man).
//  - FlowPlan: the arrow on the game's target for the NEXT blow, after each landed one (alternating hooks, then a straight and an
//    uppercut; down at a downed man, up at a flier; the finisher's slam while its prompt is up). A blow that follows it is clean;
//    three clean in a row open a strike circle on him. A blow the other way is an ordinary blow (no penalty: never harder).
//  - Circles: the weak point lit on an enemy (head, chest or stomach: in turn) for a while; his fist meeting it there deals more
//    damage (circle_bonus: a share more of what the game's blow took, never his last bit: the game's own blow ends him).
//  - Warnings: the spider-sense warnings of the last moment (game_events.cpp's hook on the enemy's VoidHint: who, which side);
//    counter_target(): a blow (or a block) toward a warning attacker is the counter (Y), not an attack (X).
//  - Guard: both forearms up before the face while warned: the block (Y). Slam: both fists raised and brought down together.
//  - finisher_motion(): which motions answer the game's finisher prompt (HUD 18 Punsh, its A): the slam, a heavy blow, an uppercut,
//    a hammer blow; a light jab only once the prompt has been up a while (it never fails for want of knowing).
#include <cmath>

#include "rig.h"

namespace tvr {
namespace moves {

inline float dot(quest::Vec3 a, quest::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline quest::Vec3 flat_unit(quest::Vec3 a) {
    const float l = std::sqrt(a.x * a.x + a.z * a.z);
    return l > 1e-5f ? quest::Vec3{a.x / l, 0, a.z / l} : quest::Vec3{0, 0, 0};
}

// ---- the blow's kind
enum Stroke : int {
    kStrokeNone = 0,
    kStrokeStraight = 1,   // a jab or a cross: out ahead
    kStrokeHookLeft = 2,   // swung from his left across to the right (a left hook)
    kStrokeHookRight = 3,  // swung from his right across to the left
    kStrokeUpper = 4,      // up (an uppercut: lifts a man, reaches a flier)
    kStrokeHammer = 5,     // down (a hammer blow: a ground blow at a downed man)
};
constexpr float kUpShare = 0.55f;    // this much of the way up (or down): an uppercut (a hammer blow)
constexpr float kHookShare = 0.50f;  // this much of it across (and more than ahead): a hook
// `dir`: the blow's way (unit, room); `fwd`, `right`: his head's level forward and right (unit).
inline int classify(quest::Vec3 dir, quest::Vec3 fwd, quest::Vec3 right) {
    const float l = quest::length(dir);
    if (!(l > 1e-4f)) return kStrokeNone;
    const quest::Vec3 d = dir * (1.0f / l);
    if (d.y >= kUpShare) return kStrokeUpper;
    if (d.y <= -kUpShare) return kStrokeHammer;
    const float side = dot(d, right), ahead = dot(d, fwd);
    if (std::fabs(side) >= kHookShare && std::fabs(side) > ahead) return side > 0 ? kStrokeHookLeft : kStrokeHookRight;
    return kStrokeStraight;
}
inline const char* stroke_name(int s) {
    switch (s) {
        case kStrokeStraight: return "straight";
        case kStrokeHookLeft: return "hook from the left";
        case kStrokeHookRight: return "hook from the right";
        case kStrokeUpper: return "uppercut";
        case kStrokeHammer: return "hammer blow";
        default: return "none";
    }
}

// ---- the arrows (what the in-world prompt on the target asks for next)
enum Arrow : int {
    kArrowNone = 0,
    kArrowStraight = 1,  // into him
    kArrowRight = 2,     // left to right across him (a left hook)
    kArrowLeft = 3,      // right to left (a right hook)
    kArrowUp = 4,        // an uppercut
    kArrowDown = 5,      // a hammer blow down (a downed man)
    kArrowSlam = 6,      // the finisher: both fists down
    kArrowMash = 7,      // the takedown's mash: punch, punch, punch (a gauge)
};
inline bool arrow_takes(int arrow, int stroke) {
    switch (arrow) {
        case kArrowStraight: return stroke == kStrokeStraight;
        case kArrowRight: return stroke == kStrokeHookLeft;
        case kArrowLeft: return stroke == kStrokeHookRight;
        case kArrowUp: return stroke == kStrokeUpper;
        case kArrowDown: return stroke == kStrokeHammer || stroke == kStrokeStraight;  // (a straight blow down at him too)
        default: return false;
    }
}
inline const char* arrow_name(int a) {
    switch (a) {
        case kArrowStraight: return "straight";
        case kArrowRight: return "left hook";
        case kArrowLeft: return "right hook";
        case kArrowUp: return "uppercut";
        case kArrowDown: return "down";
        case kArrowSlam: return "slam";
        case kArrowMash: return "mash";
        default: return "none";
    }
}

// What the arrow knows of the fight this frame.
struct FlowIn {
    bool shown = false;     // prompts may show (prompt_gate)
    int target = -1;        // the game's target id (-1 none)
    bool target_down = false, target_air = false;
    bool finisher = false;  // the finisher prompt (HUD 18)
    bool mash = false;      // the takedown's tap-fast mash
};

// The plan of the next blow: after each landed blow, the next direction (combat51v: it shows after each landed hit and stays
// about a second); a blow that followed the arrow is clean, kCleanRun clean in a row open a strike circle.
struct FlowPlan {
    static constexpr double kShow = 1.1;     // s an arrow stays after a landed blow
    static constexpr double kFirst = 0.0;    // (the first of a fight: at once)
    static constexpr int kCleanRun = 3;
    static constexpr int kCycle = 4;         // left hook, right hook, straight, uppercut
    int step = 0;        // where in the cycle
    int clean = 0;       // clean blows in a row
    int arrow = kArrowNone;   // the arrow standing (the one a blow is judged by)
    int target = -1;
    double since = -10;  // when it came
    long clean_total = 0, blows = 0;  // (the log)
    static int cycle_arrow(int step) {
        static const int k[kCycle] = {kArrowRight, kArrowLeft, kArrowStraight, kArrowUp};
        return k[((step % kCycle) + kCycle) % kCycle];
    }
    // The arrow wanted now (none: nothing shown). The finisher and the mash first; a downed man down, a flier up.
    int want(const FlowIn& in, double now) const {
        if (!in.shown || in.target < 0) return kArrowNone;
        if (in.finisher) return kArrowSlam;
        if (in.mash) return kArrowMash;
        if (now - since > kShow) return kArrowNone;
        if (in.target_down) return kArrowDown;
        if (in.target_air) return kArrowUp;
        return arrow;
    }
    // A new target (or the fight's first look at one): an arrow at once.
    void look(const FlowIn& in, double now) {
        if (in.target >= 0 && in.target != target) {
            target = in.target;
            arrow = cycle_arrow(step);
            since = now - kFirst;
        }
    }
    // A blow of his landed (the game's hit), thrown as `stroke` (kStrokeNone: not known). True: it was clean. The next arrow.
    // (Session 87: `asked`, the arrow that stood as he THREW it (combat_blow.h): the one he answered. The game lands the blow 60 to
    // 450 ms later, and in a flurry another arrow stands by then. A blow the way of either is clean.)
    bool answers(int stroke, const FlowIn& in, double now, int asked = kArrowNone) const {
        return arrow_takes(want(in, now), stroke) || arrow_takes(asked, stroke);
    }
    bool landed(int stroke, const FlowIn& in, double now, int asked = kArrowNone) {
        const bool ok = answers(stroke, in, now, asked);
        blows++;
        clean = ok ? clean + 1 : 0;
        clean_total += ok ? 1 : 0;
        step++;
        arrow = cycle_arrow(step);
        since = now;
        if (in.target >= 0) target = in.target;
        return ok;
    }
    bool run_done() {  // kCleanRun clean in a row: a circle (and the run starts over)
        if (clean < kCleanRun) return false;
        clean = 0;
        return true;
    }
};

// ---- strike circles (weak points)
constexpr double kCircleLife = 2.6;     // s a circle stays lit
constexpr float kCircleRadius = 0.11f;  // m: a contact this near its middle is on it (a fist's width each side)
constexpr float kCircleAimed = 0.17f;   // m: ... where a blow that stopped short of him was going (session 87; the game stops him a
                                        // metre off: at 40 cm, 10 degrees of aim are 7 cm more)
constexpr float kCircleShare = 0.6f;    // the more damage: this share of the game's own blow again
constexpr double kBonusWait = 0.8;      // s the game's blow is looked for after the circle was met
struct Circle {
    bool on = false;
    int enemy = -1;
    int part = 0;           // combat_contact.h CombatPart: kPartHead, kPartChest or kPartStomach
    double since = -10, until = -10;
    int opened = 0;         // why: 1 a clean run, 2 a counter
};
struct Circles {
    Circle c;
    int next_part = 0;      // in turn: head, chest, stomach
    long opened = 0, met = 0, missed = 0;  // (the log)
    void open(int enemy, double now, int why) {
        static const int parts[3] = {1, 2, 3};
        if (c.on && c.enemy == enemy) return;  // (one at a time on him)
        c.on = true;
        c.enemy = enemy;
        c.part = parts[next_part % 3];
        next_part++;
        c.since = now;
        c.until = now + kCircleLife;
        c.opened = why;
        opened++;
    }
    void step(double now, bool shown) {
        if (c.on && (now >= c.until || !shown)) {
            c.on = false;
            missed++;
        }
    }
    // A contact on `enemy` at `point` with the circle's middle at `mid`: on it (the circle is spent).
    bool meet(int enemy, quest::Vec3 point, quest::Vec3 mid) {
        if (!c.on || enemy != c.enemy) return false;
        if (quest::length(point - mid) > kCircleRadius) return false;
        spend();
        return true;
    }
    void spend() {  // (met: also by a blow that was going to it, session 87)
        c.on = false;
        met++;
    }
};

// The more damage of a circle: his health `before` the game's blow and `after` it (the game's own damage done): the new
// health, a share of the blow again, never below what keeps him standing for the game's own last blow (the game ends him, its
// own way: a defeat, a drop, a finisher). Not a blow (after not below before): `after` as it is.
inline float circle_bonus(float before, float after, float share) {
    if (!(before > 0) || !(after > 0) || !(after < before) || !(share > 0)) return after;
    const float keep = std::fmin(after, std::fmax(1.0f, 0.04f * before));
    return std::fmax(keep, after - (before - after) * share);
}

// ---- spider-sense warnings (who warns, from which side, when) and the counter by a blow toward him
constexpr double kWarnLive = 0.95;  // s a warning stays answerable (the game's counter window is about that; combat51v 0.3-0.6
                                    // s seen + the port's lead)
constexpr float kCounterCone = 0.80f;   // rad: a blow this near the way to him (seen from above) is toward him
constexpr float kCounterNear = 1.3f;    // m: nearer than this, wider
constexpr float kCounterNearCone = 1.15f;
constexpr int kWarnMost = 4;
enum WarnSide : int { kSideDown = 0, kSideUp = 1, kSideRight = 2, kSideLeft = 3, kSideAir = 4, kSideUnknown = 5 };
// The game's VoidHint event name's side (0x27ec70 reads it so: _L 3, _R 2, _D 0, _U 1, _A 4, in that order of its checks).
inline int warn_side_of(const char* name) {
    if (name == nullptr) return kSideUnknown;
    const char* k[5] = {"_L", "_R", "_D", "_U", "_A"};
    const int side[5] = {kSideLeft, kSideRight, kSideDown, kSideUp, kSideAir};
    for (int i = 0; i < 5; i++) {
        for (const char* p = name; *p != 0; p++) {
            if (p[0] == k[i][0] && p[1] == k[i][1]) return side[i];
        }
    }
    return kSideUnknown;
}
struct Warn {
    int enemy = -1;
    int side = kSideUnknown;
    quest::Vec3 way;       // from his neck to the attacker, level, unit (zero: not placed)
    float dist = 0;        // m
    double at = -10;
    bool answered = false;
};
struct Warnings {
    Warn w[kWarnMost];
    int n = 0;
    // A warning of an attacker whose last one began within kWarnLive is that same warning (the game may say it again during
    // one attack): kept as it is (answered stays answered: the cue never comes back, the counter is never given twice).
    void add(const Warn& a) {
        for (int i = 0; i < n; i++) {
            if (w[i].enemy == a.enemy) {
                if (a.at - w[i].at <= kWarnLive) return;
                w[i] = a;
                return;
            }
        }
        if (n < kWarnMost) {
            w[n++] = a;
            return;
        }
        int old = 0;
        for (int i = 1; i < n; i++) old = w[i].at < w[old].at ? i : old;
        w[old] = a;
    }
    void expire(double now) {  // (an answered one is kept until its window ends: see add)
        int k = 0;
        for (int i = 0; i < n; i++) {
            if (now - w[i].at <= kWarnLive) w[k++] = w[i];
        }
        n = k;
    }
    bool live(double now) const {
        for (int i = 0; i < n; i++) {
            if (now - w[i].at <= kWarnLive && !w[i].answered) return true;
        }
        return false;
    }
};
// Which live warning a blow (or a block) along `dir` (room) answers: its index, -1 none (a warning not placed answers none:
// the blow stays a blow).
inline int counter_target(quest::Vec3 dir, const Warnings& ws, double now) {
    const quest::Vec3 d = flat_unit(dir);
    if (quest::length(d) < 0.5f) return -1;
    int best = -1;
    float best_off = 10;
    for (int i = 0; i < ws.n; i++) {
        const Warn& w = ws.w[i];
        if (w.answered || now - w.at > kWarnLive || quest::length(w.way) < 0.5f) continue;
        const float off = std::acos(std::fmax(-1.0f, std::fmin(1.0f, dot(d, w.way))));
        const float cone = w.dist < kCounterNear ? kCounterNearCone : kCounterCone;
        if (off <= cone && off < best_off) {
            best_off = off;
            best = i;
        }
    }
    return best;
}

// A block toward the warned side: a hand (fist or open) thrown out toward him, at chest to head height, this fast, this far.
constexpr float kBlockSpeed = 1.3f;
constexpr float kBlockTravel = 0.10f;
constexpr float kBlockShare = 0.70f;  // of the hand's speed along the way to him

// ---- the guard: both forearms up before the face (Arkham's crossed arms), held a moment, while warned: Y (the block)
struct Guard {
    static constexpr float kAhead = 0.08f, kAheadMost = 0.50f;  // m before the neck
    static constexpr float kBelow = 0.20f, kAbove = 0.30f;       // m below / above the neck
    static constexpr float kStill = 0.9f;                         // m/s: held (not a blow)
    static constexpr float kApart = 0.45f;                        // m between the hands at most
    static constexpr double kHold = 0.12;
    double since = -1;
    bool used = false;   // this guard pressed already (one press a guard)
    // `pos`, `vel` of both hands (valid both), the neck, his level forward. True: the guard presses now.
    bool step(const quest::Vec3 pos[2], const quest::Vec3 vel[2], bool valid, quest::Vec3 neck, quest::Vec3 fwd, bool warned,
              double now) {
        bool up = valid && quest::length(pos[0] - pos[1]) <= kApart;
        for (int h = 0; h < 2 && up; h++) {
            const quest::Vec3 r = pos[h] - neck;
            const float ahead = dot(r, fwd);
            up = ahead >= kAhead && ahead <= kAheadMost && r.y >= -kBelow && r.y <= kAbove && quest::length(vel[h]) <= kStill;
        }
        if (!up) {
            since = -1;
            used = false;
            return false;
        }
        if (since < 0) since = now;
        if (!warned || used || now - since < kHold) return false;
        used = true;
        return true;
    }
};

// 1.0.1 (item 59 D): both hands where the guard takes them, moving or still: in a fight the map on the wrist begins no glance
// there (minimap.h WristGlance; crossed before the face one wrist often faces the eyes).
inline bool guard_place(const quest::Vec3 pos[2], quest::Vec3 neck, quest::Vec3 fwd) {
    if (!(quest::length(pos[0] - pos[1]) <= Guard::kApart)) return false;
    for (int h = 0; h < 2; h++) {
        const quest::Vec3 r = pos[h] - neck;
        const float ahead = dot(r, fwd);
        if (!(ahead >= Guard::kAhead && ahead <= Guard::kAheadMost && r.y >= -Guard::kBelow && r.y <= Guard::kAbove)) return false;
    }
    return true;
}

// ---- the slam: both fists raised over the shoulders, then brought down together, fast (a finisher's motion)
struct Slam {
    static constexpr float kRaised = -0.05f;   // m: a fist this high against the neck (or higher) is raised
    static constexpr double kRaisedFor = 0.8;  // s it counts as raised after
    static constexpr float kDown = 1.5f;       // m/s down, each
    static constexpr float kApart = 0.60f;     // m between the fists at most
    static constexpr double kTogether = 0.15;  // s between the two going down
    double raised_at[2] = {-10, -10};
    double down_at[2] = {-10, -10};
    double last = -10;
    bool step(const quest::Vec3 pos[2], const quest::Vec3 vel[2], const bool fist[2], const bool valid[2], quest::Vec3 neck,
              double now) {
        for (int h = 0; h < 2; h++) {
            if (!valid[h] || !fist[h]) {
                raised_at[h] = down_at[h] = -10;
                continue;
            }
            if (pos[h].y - neck.y >= kRaised) raised_at[h] = now;
            if (-vel[h].y >= kDown && now - raised_at[h] <= kRaisedFor) down_at[h] = now;
        }
        const bool both = now - down_at[0] <= kTogether && now - down_at[1] <= kTogether &&
                          quest::length(pos[0] - pos[1]) <= kApart && valid[0] && valid[1];
        if (!both || now - last < 0.6) return false;
        last = now;
        raised_at[0] = raised_at[1] = down_at[0] = down_at[1] = -10;
        return true;
    }
};

// ---- the finisher by a fitting motion (option finisher_motion; off: any punch, as until 1.0.0)
enum FinisherBy : int { kFinNone = 0, kFinPunch = 1, kFinSlam = 2, kFinHeavy = 3, kFinUpper = 4, kFinHammer = 5, kFinLate = 6 };
constexpr float kHeavyPeak = 2.9f;      // m/s: a blow this hard is heavy
constexpr double kFinisherLate = 1.0;   // s the prompt has been up: then any punch (it never fails for want of the motion)
inline int finisher_motion(bool on, bool punched, int stroke, float peak, bool slam, double prompt_for) {
    if (slam) return kFinSlam;
    if (!punched) return kFinNone;
    if (!on) return kFinPunch;
    if (peak >= kHeavyPeak) return kFinHeavy;
    if (stroke == kStrokeUpper) return kFinUpper;
    if (stroke == kStrokeHammer) return kFinHammer;
    if (prompt_for >= kFinisherLate) return kFinLate;
    return kFinNone;
}
inline const char* finisher_name(int f) {
    switch (f) {
        case kFinPunch: return "a punch";
        case kFinSlam: return "both fists slammed down";
        case kFinHeavy: return "a heavy blow";
        case kFinUpper: return "an uppercut";
        case kFinHammer: return "a hammer blow";
        case kFinLate: return "a punch (the prompt up a while)";
        default: return "none";
    }
}

// ---- where the prompts (arrows, circles, counter cues) may show: every one of these (combat51.md 2.5), and a fight on or the
// game's engage prompt up. Never in the game's scripted parts, its own QTEs, cutscenes, the phone, menus, a tutorial's own
// prompt, a chase where blows are off, photo mode, while he swings, climbs or holds a wall.
struct GateIn {
    bool first_person = false, play = false, fight = false, engage = false;
    bool menus = false, cutscene = false, game_cam = false, phone = false, tutorial = false, card = false;
    bool qte = false, photo = false, chase = false, swinging = false, climbing = false, boss_target = false;
    bool mash = false;      // 1.0.1 (item 99): that event is the takedown's tap-fast
    int mash_gauge = 0;     // ... and its gauge
    bool qte_blow = false;  // 1.0.1 (item 99): that event is one enemy's blow with a side to it (the game's swipe arrow alone)
};
inline bool prompt_gate(const GateIn& g) {
    return g.first_person && g.play && (g.fight || g.engage) && !g.menus && !g.cutscene && !g.game_cam && !g.phone &&
           !g.tutorial && !g.card && !g.qte && !g.photo && !g.chase && !g.swinging && !g.climbing && !g.boss_target;
}
// 1.0.1 (item 99): while the game's own arrow for an enemy's blow is up, the danger's sign alone may show: it says the same on him
inline bool danger_gate(GateIn g) {
    if (!g.qte_blow) return false;
    g.qte = false;
    return prompt_gate(g);
}
// ... and while the takedown's tap-fast is up, its ring alone (the game holds him then: its own camera is no bar, a cutscene is)
inline bool mash_gate(GateIn g) {
    if (!g.mash) return false;
    g.qte = false;
    return prompt_gate(g);
}

}  // namespace moves
}  // namespace tvr
