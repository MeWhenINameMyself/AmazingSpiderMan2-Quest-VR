// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51 c; the owner: "directional arrows to engage in specific attacks, circle hit points on enemies to
// hit for more damage ... tasm 2 aesthetic"): the fight's prompts IN THE WORLD, on the enemies, in both eyes (overlay.cpp draws
// them over the game's picture, hidden where the scene is nearer): never a flat panel.
//  - ARROW on the game's target after each landed blow: the way the next blow goes (combat_moves.h FlowPlan): a double chevron
//    beside him pointing across (a hook), up (an uppercut), down (a downed man: a hammer blow), or a ring with a dot on his chest
//    (straight in); at the finisher's prompt a triple chevron down over him (both fists slammed down).
//  - STRIKE CIRCLE on a weak point (head, chest, stomach): a ring that pulses, more damage where his fist meets it.
//  - COUNTER CUE on an attacker whose warning is live: Spider-Man's spider-sense lines round his head; an attacker off to the
//    side or behind: the cue at the edge of his view on that side, an arrow toward him.
// The look is TASM2's own: the game's own target ring is cyan (its lock-on ring over the target's head, seen in the owner's
// videos 011542 3:56, 4:42), so the offence prompts (arrows, the straight ring) are cyan round a white core like it; the weak
// point is the suit's red round white (Spider-Man's own colours); the counter cue is the spider-sense's danger red-orange. No
// shape or colour of Arkham Shadow's (its yellow chevrons, its cyan counter fist): the mechanics only.
// Every prompt STOPS the moment it no longer applies (item 53, the owner: "truly treat this project with love"): the arrow after
// FlowPlan::kShow or on his next landed blow, the circle met or after kCircleLife, the cue answered (countered, blocked, dodged),
// past its window, or a blow taken; all of them the moment the gate closes (the fight over, a cutscene, a menu, the phone, a QTE,
// a swing, a climb, a tutorial's own prompt). Pure (tests/combat51_test.cpp).
#include <algorithm>
#include <cmath>

#include "xr/rig.h"
#include "vr/combat_contact.h"
#include "vr/combat_moves.h"

namespace tvr {

enum MarkKind : int {
    kMarkNone = 0,
    kMarkArrow = 1,     // a double chevron along `way`
    kMarkStraight = 2,  // a ring with a dot: straight in
    kMarkCircle = 3,    // a strike circle
    kMarkCue = 4,       // the spider-sense lines (a counter now)
    kMarkSlam = 5,      // a triple chevron down: the finisher's slam
    kMarkDrop = 6,      // 1.0.1 (item 73, people_blood.h) a drop, long along `way`
    kMarkSplat = 7,     // ... a splash's burst; `pulse` its shape
    // 1.0.1 (item 99, fight_signs.h): the language of signs
    kMarkTrigger = 8,   // a trigger, filled up to `fill`: pull it, hold it
    kMarkBroken = 9,    // a broken circle: this one is not struck back
    kMarkFist = 10,     // a fist in a ring, the ring drawn up to `fill`: hold the fist back
    kMarkA = 11, kMarkB = 12, kMarkX = 13, kMarkY = 14,  // a button
    kMarkFloor = 15,    // a thin ring lying level (the target ring)
    kMarkTime = 16,     // a circle that runs out: drawn up to `fill`, its heart green in the last third
    kMarkLight = 17,    // a small light on a dark disc: whole and lit at `fill` 1, below it its rim drawn up to `fill`
    kMarkBar = 18,      // a bar lying along `way` on a dark plate, full up to `fill`
    kMarkCount = 19,    // a number (`fill` = it / 1000, three figures at most) on a dark plate
};
constexpr unsigned kMarkCyan = 0x3fd6ff;   // the game's target ring
constexpr unsigned kMarkRed = 0xe3262e;    // the suit's red
constexpr unsigned kMarkSense = 0xff5420;  // the spider-sense's danger

// Whose sign a mark belongs to: how urgent (fight_signs.h cut keeps the most urgent on an enemy, two enemies in view)
enum SignRank : int {
    kRankRing = 1, kRankOpen = 2, kRankNext = 3, kRankHeavy = 4, kRankCircle = 5, kRankWrap = 6, kRankFinisher = 7, kRankDanger = 8,
};
struct CombatMark {
    int kind = kMarkNone;
    quest::Vec3 at;     // room
    quest::Vec3 way;    // room: where an arrow points (unit)
    float size = 0.1f;  // m: half its width
    float alpha = 1;
    float pulse = 0;    // seconds it has shown (the shader's beat)
    unsigned rgb = kMarkCyan;    // the rim that glows round the line
    unsigned line = 0xffffff;    // 1.0.1 (item 83, combat_colours.h): the line
    int enemy = -1, rank = 0;    // 1.0.1 (item 99): whose sign, how urgent
    float fill = 1;              // ... how full (kMarkTrigger, kMarkFist, kMarkTime, kMarkLight)
    bool own = false;            // ... its colours are its own (the danger's arrow)
    bool edge = false;           // ... at the edge of his view, for one outside it
};
constexpr int kCombatMarksMax = 32;
constexpr int kBloodMarksMax = 40;  // (drawn kCombatMarksMax at a time)

namespace marks {

constexpr double kFadeIn = 0.10, kFadeOut = 0.20;  // s (combat51v: in about 0.1 s)
constexpr float kAside = 0.26f;    // m beside his chest an arrow stands (on the side it comes from)
constexpr float kOut = 0.12f;      // m out of the body toward him
constexpr float kOffView = 0.95f;  // rad off his view: the cue at the edge of the view
constexpr float kEdge = 0.85f;     // m from his neck, the edge cue

inline float fade(double shown_for, double left) {
    const double a = std::min({1.0, shown_for / kFadeIn, left / kFadeOut});
    return static_cast<float>(std::max(0.0, a));
}
inline float size_at(float dist) { return std::clamp(0.05f + 0.035f * dist, 0.07f, 0.16f); }

// The body's point at a part, out toward him (`eye`) by its size: where a circle (or the cue) stands.
inline quest::Vec3 part_point(const EnemyBody& b, int part, quest::Vec3 eye) {
    const quest::Vec3 p = part == kPartHead ? b.head : part == kPartStomach ? b.stomach : b.chest;
    const float r = part == kPartHead ? contact::kHead : contact::kTorso;
    quest::Vec3 to = moves::flat_unit(eye - p);
    if (quest::length(to) < 0.5f) to = quest::Vec3{0, 0, 1};
    return p + to * (r + 0.02f);
}

// What the frame knows for the prompts.
struct MarkIn {
    bool gate = false;          // combat_moves.h prompt_gate
    bool arrows = true, circles = true, cues = true;  // their options (combat_prompts, strike_circles, counter_strike)
    quest::Vec3 eye, neck, fwd, right;  // room: his eyes, his neck, level forward and right
    const EnemyBody* bodies = nullptr;
    int body_count = 0;
    int arrow = moves::kArrowNone;  // FlowPlan::want
    double arrow_for = 0, arrow_left = 0;
    const moves::Circle* circle = nullptr;
    const moves::Warnings* warns = nullptr;
    double now = 0;
};

inline const EnemyBody* body_of(const MarkIn& in, int id) {
    for (int i = 0; i < in.body_count && in.bodies != nullptr; i++) {
        if (in.bodies[i].id == id) return &in.bodies[i];
    }
    return nullptr;
}
inline const EnemyBody* target_of(const MarkIn& in) {
    for (int i = 0; i < in.body_count && in.bodies != nullptr; i++) {
        if (in.bodies[i].target) return &in.bodies[i];
    }
    return nullptr;
}

// The marks this frame (at most `most`). None at all while the gate is shut.
inline int plan(const MarkIn& in, CombatMark* out, int most) {
    if (!in.gate || out == nullptr || most <= 0) return 0;
    int n = 0;
    const auto put = [&](const CombatMark& m) {
        if (n < most && m.alpha > 0.01f) out[n++] = m;
    };
    const quest::Vec3 up{0, 1, 0};
    // the counter cues first (a blow is coming: they matter most)
    if (in.cues && in.warns != nullptr) {
        for (int i = 0; i < in.warns->n; i++) {
            const moves::Warn& w = in.warns->w[i];
            const double age = in.now - w.at, left = moves::kWarnLive - age;
            if (w.answered || age < 0 || left <= 0) continue;
            CombatMark m;
            m.enemy = w.enemy, m.rank = kRankDanger;
            m.kind = kMarkCue;
            m.rgb = kMarkSense;
            m.pulse = static_cast<float>(age);
            m.alpha = fade(age, left);
            const EnemyBody* b = body_of(in, w.enemy);
            const float off = quest::length(w.way) > 0.5f
                                  ? std::acos(std::clamp(moves::dot(moves::flat_unit(in.fwd), w.way), -1.0f, 1.0f))
                                  : 0.0f;
            if (b != nullptr && off < kOffView) {
                m.at = b->head + up * 0.24f;
                m.size = size_at(quest::length(m.at - in.eye)) * 1.15f;
                put(m);
            } else if (quest::length(w.way) > 0.5f) {  // off to the side or behind: at the edge of his view, toward him
                const quest::Vec3 side = moves::dot(w.way, in.right) >= 0 ? in.right : in.right * -1.0f;
                const quest::Vec3 toward = moves::flat_unit(moves::flat_unit(in.fwd) * 0.55f + side);
                m.at = in.neck + toward * kEdge + up * 0.05f;
                m.size = 0.07f;
                m.edge = true;
                put(m);
                CombatMark a = m;
                a.kind = kMarkArrow;
                a.way = side;
                a.at = m.at + side * 0.11f;
                a.size = 0.05f;
                put(a);
            }
        }
    }
    const EnemyBody* t = target_of(in);
    // the strike circle
    if (in.circles && in.circle != nullptr && in.circle->on) {
        const EnemyBody* b = body_of(in, in.circle->enemy);
        if (b != nullptr && !b->down) {
            CombatMark m;
            m.enemy = b->id, m.rank = kRankCircle;
            m.kind = kMarkCircle;
            m.rgb = kMarkRed;
            m.at = part_point(*b, in.circle->part, in.eye);
            m.size = moves::kCircleRadius;
            m.pulse = static_cast<float>(in.now - in.circle->since);
            m.alpha = fade(in.now - in.circle->since, in.circle->until - in.now);
            put(m);
        }
    }
    // the arrow on the target
    if (in.arrows && t != nullptr && in.arrow != moves::kArrowNone && in.arrow != moves::kArrowMash) {
        CombatMark m;
        m.enemy = t->id, m.rank = in.arrow == moves::kArrowSlam ? kRankFinisher : kRankNext;
        m.rgb = kMarkCyan;
        m.pulse = static_cast<float>(in.arrow_for);
        m.alpha = in.arrow == moves::kArrowSlam ? fade(in.arrow_for, 1.0) : fade(in.arrow_for, in.arrow_left);
        quest::Vec3 to = moves::flat_unit(in.eye - t->chest);
        if (quest::length(to) < 0.5f) to = in.fwd * -1.0f;
        const quest::Vec3 across{-to.z, 0, to.x};  // his right as seen from him (the player's right)
        const quest::Vec3 front = t->chest + to * (contact::kTorso + kOut);
        const float s = size_at(quest::length(front - in.eye));
        m.size = s;
        switch (in.arrow) {
            case moves::kArrowRight:  // a left hook: from his left across to the right
                m.kind = kMarkArrow, m.way = across, m.at = front - across * kAside;
                break;
            case moves::kArrowLeft:
                m.kind = kMarkArrow, m.way = across * -1.0f, m.at = front + across * kAside;
                break;
            case moves::kArrowUp:
                m.kind = kMarkArrow, m.way = up, m.at = t->stomach + to * (contact::kTorso + kOut) + up * -0.05f;
                break;
            case moves::kArrowDown:
                m.kind = kMarkArrow, m.way = up * -1.0f, m.at = (t->down ? t->head : t->chest) + to * kOut + up * 0.30f;
                break;
            case moves::kArrowSlam:
                m.kind = kMarkSlam, m.way = up * -1.0f, m.at = t->head + to * kOut + up * 0.32f, m.size = s * 1.2f;
                break;
            default:
                m.kind = kMarkStraight, m.way = to * -1.0f, m.at = front;
                break;
        }
        put(m);
    }
    return n;
}

// ---- drawing (overlay.cpp): a quad facing the eye a mark, clip space as build_strand's (web_strand.h)
struct MarkVertex {
    float clip[4];
    float ahead, u, v, alpha;      // metres ahead of the eye; the quad's -1..1; how solid
    float kind, pulse, ca, sa;     // MarkKind; its beat; the arrow's way on the quad (cos, sin)
    float r, g, b, glow;
    float line[4];                 // 1.0.1 (item 83): the line's colour
};
constexpr int kMarkVertices = kCombatMarksMax * 6;

// `eye`, `fov` (left, right, up, down, radians) as the overlay's eye: the vertices (6 a mark, triangles), how many.
inline int build(const CombatMark* m, int n, const quest::Pose& eye, const float fov[4], MarkVertex* v) {
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    if (!(tr - tl > 0.01f) || !(tu - td > 0.01f) || v == nullptr) return 0;
    const quest::Quat inv = quest::conjugate(eye.orientation);
    int k = 0;
    for (int i = 0; i < n && i < kCombatMarksMax; i++) {
        const quest::Vec3 c = quest::rotate(inv, m[i].at - eye.position);
        if (-c.z < 0.15f || !contact::finite(c)) continue;  // behind or at the eye: none
        const quest::Vec3 w = quest::rotate(inv, m[i].way);
        float ca = 1, sa = 0;
        const float wl = std::sqrt(w.x * w.x + w.y * w.y);
        if (wl > 1e-4f) ca = w.x / wl, sa = w.y / wl;
        const float s = m[i].size;
        const float corner[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
        const bool floor = m[i].kind == kMarkFloor;  // (it lies level in the room: its corners there)
        const quest::Vec3 fx = quest::rotate(inv, quest::Vec3{s, 0, 0}), fz = quest::rotate(inv, quest::Vec3{0, 0, -s});
        if (floor && c.z + std::fabs(fx.z) + std::fabs(fz.z) > -0.10f) continue;  // (part of it beside or behind the eye)
        for (const auto& q : corner) {
            const quest::Vec3 p = floor ? c + fx * q[0] + fz * q[1] : quest::Vec3{c.x + q[0] * s, c.y + q[1] * s, c.z};
            const float z = -p.z;
            MarkVertex& o = v[k++];
            o.clip[0] = (2.0f * p.x - (tr + tl) * z) / (tr - tl);
            o.clip[1] = (2.0f * p.y - (tu + td) * z) / (tu - td);
            o.clip[2] = 0;
            o.clip[3] = z;
            o.ahead = z;
            o.u = q[0];
            o.v = q[1];
            o.alpha = std::clamp(m[i].alpha, 0.0f, 1.0f);
            o.kind = static_cast<float>(m[i].kind);
            o.pulse = m[i].pulse;
            o.ca = ca;
            o.sa = sa;
            o.r = ((m[i].rgb >> 16) & 255) / 255.0f;
            o.g = ((m[i].rgb >> 8) & 255) / 255.0f;
            o.b = (m[i].rgb & 255) / 255.0f;
            o.glow = 1.0f;
            o.line[0] = ((m[i].line >> 16) & 255) / 255.0f;
            o.line[1] = ((m[i].line >> 8) & 255) / 255.0f;
            o.line[2] = (m[i].line & 255) / 255.0f;
            o.line[3] = std::clamp(m[i].fill, 0.0f, 1.0f);
        }
    }
    return k;
}

// ---- 1.0.1 (item 59 B): the marks in the headset's made frames (SpaceWarp, space_warp.h WarpWebs::marks). Until then a prompt
// moved there as the far scene behind it (a street 30 m off, while he moves past an enemy 2 m away): it stepped back at every
// real frame. Now it goes with its own movement, as his webs do.
constexpr float kMarkJump = 0.6f;  // m in a frame: further, it is another one (the next enemy's)
// Last frame's mark that is this one, moved on: its kind, the nearest; null: a new one.
inline const CombatMark* mark_was(const CombatMark& m, const CombatMark* then, int n) {
    const CombatMark* best = nullptr;
    float near = kMarkJump;
    for (int i = 0; i < n && then != nullptr; i++) {
        const float d = quest::length(then[i].at - m.at);
        if (then[i].kind == m.kind && (m.kind < kMarkLight || then[i].enemy == m.enemy) && d < near) near = d, best = &then[i];
    }
    return best;
}
// The vertices as build's, their r, g, b the mark's step instead: its NDC now less then (a new one: still in the room; no last
// eye: none). `depth_at(metres ahead)`: the game's window depth 0..1, below 0 when not known (the headset's is the other way
// round: then less now); their glow: a dot of the image, `height` dots tall, on the quad. `moved`, `fresh` count the marks.
template <class DepthAt>
inline int build_motion(const CombatMark* m, int n, const CombatMark* then, int then_n, const quest::Pose& eye,
                        const quest::Pose* eye_then, const float fov[4], int height, DepthAt depth_at, MarkVertex* v, long& moved,
                        long& fresh) {
    int k = 0;
    for (int i = 0; i < n && i < kCombatMarksMax; i++) {
        if (m[i].alpha < 0.5f || build(&m[i], 1, eye, fov, v + k) != 6) continue;  // (fading: the scene behind shows more)
        const CombatMark* w = mark_was(m[i], then, then_n);
        (w != nullptr ? moved : fresh)++;
        CombatMark old = m[i];
        if (w != nullptr) old.at = w->at, old.size = w->size;
        MarkVertex t[6];
        const bool last = eye_then != nullptr && build(&old, 1, *eye_then, fov, t) == 6;
        for (int c = 0; c < 6; c++) {
            MarkVertex& o = v[k + c];
            float s[3] = {0, 0, 0};
            if (last) {
                s[0] = o.clip[0] / o.clip[3] - t[c].clip[0] / t[c].clip[3];
                s[1] = o.clip[1] / o.clip[3] - t[c].clip[1] / t[c].clip[3];
                const float dn = depth_at(o.ahead), dt = depth_at(t[c].ahead);
                if (dn >= 0 && dt >= 0) s[2] = 2.0f * (dt - dn);
            }
            const bool fine = std::isfinite(s[0]) && std::isfinite(s[1]) && std::isfinite(s[2]);
            o.r = fine ? s[0] : 0.0f, o.g = fine ? s[1] : 0.0f, o.b = fine ? s[2] : 0.0f;
            o.glow = (std::tan(fov[2]) - std::tan(fov[3])) * o.ahead / static_cast<float>(std::max(1, height)) / m[i].size;
        }
        k += 6;
    }
    return k;
}

}  // namespace marks
}  // namespace tvr
