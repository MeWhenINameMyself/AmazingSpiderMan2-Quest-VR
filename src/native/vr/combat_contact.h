// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51 h; the owner: "make sure ... fists actually make impact with body when punching ... proper enemy
// collision, impact, feel"): his fist MEETS an enemy's body. The SHARED header of item 51's two sides:
//  - the input side (cin: game_events.cpp enemy_bodies() reads each near enemy's skeleton, tasm2vr.cpp maps it to the room and
//    runs combat_touch() on each fist every frame of a fight) fills one CombatContact a hand a frame;
//  - the feedback side (cfx: the game's hit effect at `point` along `dir`, the enemy's reaction by `dir`, the haptic by `speed`,
//    the drawn hand's stop at the surface) reads them (tasm2vr.cpp g_combat_contact[2], set right after the pad's frame).
// Everything in the ROOM (tracking space, metres; x right, y up, -z the room's forward), as the hands are.
// A body is a few capsules on the enemy's own joints (Bip001_*: the same names his model and the people's have; civilians.cpp
// found them by the same walk). Where the joints cannot be read, one standing capsule and a head on his place (`joints`
// false; said once in the log). Pure (tests/combat51_test.cpp, tools/test_combat51.py).
#include <cmath>

#include "xr/rig.h"

namespace tvr {

// Where on the body (the reaction and the effect go by it; a boss's zoned hurts are head / chest / stomach / arms too).
enum CombatPart : int {
    kPartNone = 0,
    kPartHead = 1,
    kPartChest = 2,
    kPartStomach = 3,
    kPartArmLeft = 4,   // HIS left arm (the enemy's)
    kPartArmRight = 5,
    kPartLegLeft = 6,
    kPartLegRight = 7,
};

// How the contact came.
enum ContactBy : int {
    kByNone = 0,
    kByTouch = 1,  // his fist met the body (the real contact: the moment and the place it touched)
    kByGame = 2,   // the game's blow landed on its target (its hit, 0x2be7fc) with no touch just before: the body's point
                   // nearest his fist (the target out of reach: the game's lunge carried the blow)
};

// One contact (at most one a hand a frame).
struct CombatContact {
    bool on = false;
    int hand = -1;             // 0 his left, 1 his right
    quest::Vec3 point;         // on the body's surface
    quest::Vec3 dir;           // unit: the fist's way at the contact (the blow's direction)
    quest::Vec3 normal;        // unit: out of the body at `point`
    float speed = 0;           // m/s: the fist's speed at the contact
    float depth = 0;           // m: how far past the surface the real hand went (the drawn one stops at the surface)
    int enemy = -1;            // the game's id of the enemy (object +0x18)
    int part = kPartNone;
    bool is_circle = false;    // it met a strike circle (combat_moves.h StrikeCircles: more damage)
    int by = kByNone;
    int stroke = 0;            // combat_moves.h Stroke: the blow's kind (straight, hook, uppercut, hammer)
    bool joints = true;        // false: the body from his place (his joints not read)
};

// The body.
constexpr int kBodyCaps = 9;
struct BodyCap {
    quest::Vec3 a, b;  // the capsule's core (a == b: a sphere)
    float r = 0;
    int part = kPartNone;
};
struct EnemyBody {
    int id = -1;           // the game's id
    int type = 0;          // the enemy's type (object +0x490)
    bool joints = false;   // from his skeleton (else from his place)
    bool air = false;      // an air enemy (a drone, a flier: object +0x31c)
    bool down = false;     // lying (his head this low over his feet's level): a ground blow's
    bool target = false;   // the game's target now (his fighter part +0x80)
    int count = 0;
    BodyCap cap[kBodyCaps];
    quest::Vec3 head, chest, stomach, base;  // the weak points' places (combat_moves.h StrikeCircles) and his feet's
    float height = 0;      // m: head over feet
};

// The skeleton's joints the body is made from (the names game_events.cpp looks for, in this order).
enum BodyJoint : int {
    kJHead = 0, kJNeck, kJSpine2, kJPelvis,
    kJUpperArmL, kJForearmL, kJHandL, kJUpperArmR, kJForearmR, kJHandR, kJCalfL, kJCalfR,
    kJoints
};
inline const char* const* body_joint_names() {
    static const char* const k[kJoints] = {"Bip001_Head",      "Bip001_Neck",     "Bip001_Spine2",   "Bip001_Pelvis",
                                           "Bip001_L_UpperArm", "Bip001_L_Forearm", "Bip001_L_Hand",  "Bip001_R_UpperArm",
                                           "Bip001_R_Forearm", "Bip001_R_Hand",   "Bip001_L_Calf",   "Bip001_R_Calf"};
    return k;
}

namespace contact {

constexpr float kFist = 0.055f;      // m: the fist's own size (a ball round the grip)
constexpr float kHead = 0.12f;       // m: the capsules' sizes (a man's; the body a little wider than the bones)
constexpr float kTorso = 0.17f;
constexpr float kArm = 0.065f;
constexpr float kLeg = 0.09f;
constexpr float kDownHeight = 0.70f;  // m: a head this low over the feet: he lies (or crawls)
constexpr float kReachMost = 2.6f;   // m: a joint farther from his place than this is no joint of his (a node read wrong)

inline float dot(quest::Vec3 a, quest::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline quest::Vec3 unit(quest::Vec3 a) {
    const float l = quest::length(a);
    return l > 1e-6f ? a * (1.0f / l) : quest::Vec3{0, 0, 0};
}
inline bool finite(quest::Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

// The point of segment a-b nearest p.
inline quest::Vec3 nearest_on(quest::Vec3 p, quest::Vec3 a, quest::Vec3 b) {
    const quest::Vec3 ab = b - a;
    const float l2 = dot(ab, ab);
    const float t = l2 > 1e-9f ? std::fmax(0.0f, std::fmin(1.0f, dot(p - a, ab) / l2)) : 0.0f;
    return a + ab * t;
}

inline void add(EnemyBody& b, quest::Vec3 a, quest::Vec3 e, float r, int part) {
    if (b.count >= kBodyCaps || !finite(a) || !finite(e)) return;
    b.cap[b.count++] = BodyCap{a, e, r, part};
}

// From the joints (room space; `ok[j]` each one read). False (body untouched) without the head and the pelvis. `up`: the
// room's up (0, 1, 0).
inline bool body_from_joints(const quest::Vec3 j[kJoints], const bool ok[kJoints], const quest::Vec3& feet, EnemyBody& b) {
    if (!ok[kJHead] || !ok[kJPelvis]) return false;
    for (int i = 0; i < kJoints; i++) {
        if (ok[i] && (!finite(j[i]) || quest::length(j[i] - feet) > kReachMost)) return false;
    }
    b.count = 0;
    b.joints = true;
    const quest::Vec3 neck = ok[kJNeck] ? j[kJNeck] : j[kJHead] + (j[kJPelvis] - j[kJHead]) * 0.18f;
    const quest::Vec3 chest = ok[kJSpine2] ? j[kJSpine2] : j[kJPelvis] + (neck - j[kJPelvis]) * 0.62f;
    // the head: the joint is at its base (the skull's middle a little above, along the neck's line)
    const quest::Vec3 head = j[kJHead] + unit(j[kJHead] - neck) * 0.06f;
    add(b, head, head, kHead, kPartHead);
    // (the chest's capsule ends at the shoulders, below the neck by most of its girth: a blow at his face is on his head)
    const quest::Vec3 shoulders =
        quest::length(neck - chest) > kTorso * 0.7f ? neck - unit(neck - chest) * (kTorso * 0.7f) : chest;
    add(b, chest, shoulders, kTorso, kPartChest);
    add(b, j[kJPelvis], chest, kTorso, kPartStomach);
    const int arms[2][4] = {{kJUpperArmL, kJForearmL, kJHandL, kPartArmLeft}, {kJUpperArmR, kJForearmR, kJHandR, kPartArmRight}};
    for (const auto& a : arms) {
        if (ok[a[0]] && ok[a[1]]) add(b, j[a[0]], j[a[1]], kArm, a[3]);
        if (ok[a[1]] && ok[a[2]]) add(b, j[a[1]], j[a[2]], kArm, a[3]);
    }
    if (ok[kJCalfL]) add(b, j[kJPelvis], j[kJCalfL], kLeg, kPartLegLeft);
    if (ok[kJCalfR]) add(b, j[kJPelvis], j[kJCalfR], kLeg, kPartLegRight);
    b.head = head;
    b.chest = chest;
    b.stomach = j[kJPelvis] + (chest - j[kJPelvis]) * 0.45f;
    b.base = feet;
    b.height = head.y - feet.y;
    b.down = b.height < kDownHeight;
    return true;
}

// From his place alone (his feet, room space; an air enemy: his middle): a standing man (or a flier's ball).
inline void body_from_place(const quest::Vec3& feet, bool air, EnemyBody& b) {
    b.count = 0;
    b.joints = false;
    b.down = false;
    if (air) {
        add(b, feet, feet, 0.35f, kPartChest);
        b.head = b.chest = b.stomach = feet;
        b.base = feet;
        b.height = 0.7f;
        return;
    }
    const quest::Vec3 up{0, 1, 0};
    b.head = feet + up * 1.62f;
    b.chest = feet + up * 1.30f;
    b.stomach = feet + up * 1.05f;
    b.base = feet;
    b.height = 1.62f;
    add(b, b.head, b.head, kHead, kPartHead);
    add(b, feet + up * 0.95f, feet + up * 1.28f, kTorso + 0.03f, kPartChest);  // (its top the shoulders, 1.48 m)
    add(b, feet + up * 0.55f, feet + up * 0.95f, kTorso, kPartStomach);
    add(b, feet + up * 0.10f, feet + up * 0.55f, kLeg + 0.06f, kPartLegLeft);
}

struct Hit {
    bool on = false;
    quest::Vec3 point, normal;
    float depth = 0;   // m past the surface (the fist's ball against it)
    int part = kPartNone;
    float along = 0;   // 0..1: where along the fist's step it first touched
};

// The fist's ball (radius `fist`) moving from p0 to p1 this frame against the body: where it first touched (the step tried in
// six pieces: a fast fist moves 5 cm a frame), the surface point under it, the way out there. Off: no touch.
inline Hit touch_body(quest::Vec3 p0, quest::Vec3 p1, float fist, const EnemyBody& b) {
    Hit h;
    if (!finite(p0) || !finite(p1)) return h;
    constexpr int kPieces = 6;
    for (int k = 1; k <= kPieces && !h.on; k++) {
        const float s = static_cast<float>(k) / kPieces;
        const quest::Vec3 p = p0 + (p1 - p0) * s;
        float best = 1e9f;
        for (int i = 0; i < b.count; i++) {
            const BodyCap& c = b.cap[i];
            const quest::Vec3 q = nearest_on(p, c.a, c.b);
            const float d = quest::length(p - q) - c.r;
            if (d < fist && d < best) {
                best = d;
                h.on = true;
                h.part = c.part;
                const quest::Vec3 n = quest::length(p - q) > 1e-5f ? unit(p - q) : unit(p0 - p1);
                h.normal = n;
                h.point = q + n * c.r;
                h.depth = fist - d;
                h.along = s;
            }
        }
    }
    return h;
}

// The body's surface point nearest p (the game's blow landed with no touch: where the effect goes).
inline Hit nearest_on_body(quest::Vec3 p, const EnemyBody& b) {
    Hit h;
    float best = 1e9f;
    for (int i = 0; i < b.count; i++) {
        const BodyCap& c = b.cap[i];
        const quest::Vec3 q = nearest_on(p, c.a, c.b);
        const float d = quest::length(p - q) - c.r;
        if (d < best) {
            best = d;
            h.on = true;
            h.part = c.part;
            const quest::Vec3 n = quest::length(p - q) > 1e-5f ? unit(p - q) : quest::Vec3{0, 0, 1};
            h.normal = n;
            h.point = q + n * c.r;
            h.depth = std::fmax(0.0f, -d);
        }
    }
    return h;
}

// Session 87: where a blow that never reached him was going (the game's lunge carries it: it stops him a metre off, his fist ends
// short of the body): the fist's ball from `p` on along `way` (unit), at most `reach` m: the first body it meets. Off: it passes him.
inline Hit line_on_body(quest::Vec3 p, quest::Vec3 way, float reach, float fist, const EnemyBody& b) {
    Hit h;
    const quest::Vec3 d = unit(way);
    if (!finite(p) || !(quest::length(d) > 0.5f)) return h;
    constexpr float kStep = 0.12f;  // (touch_body tries it in six pieces: 2 cm each)
    quest::Vec3 at = p;
    for (float s = 0; s < reach && !h.on; s += kStep) {
        const quest::Vec3 to = p + d * (s + kStep);
        h = touch_body(at, to, fist, b);
        at = to;
    }
    return h;
}

// ... and what he aimed at with it (a strike circle's): that line's; or, for a swing across before him or up past him, where the fist
// itself went before him as seen from his neck. Off: a blow past him, wherever the body's nearest point is.
inline Hit aimed_on_body(quest::Vec3 neck, quest::Vec3 p, quest::Vec3 way, float reach, float fist, const EnemyBody& b) {
    const Hit h = line_on_body(p, way, reach, fist, b);
    return h.on ? h : line_on_body(p, p - neck, reach, fist, b);
}

}  // namespace contact
}  // namespace tvr
