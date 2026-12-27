// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 73): what is bitten off somebody the player holds as Venom, in his own axes (metres from his feet, x his
// right, y the way he faces, z up). Pure. A bitten one never moves a limb again (people_hold.cpp holds his pose), so his axes will do.
//  - a bite at the head, an arm or a leg takes it from there to its end: everything of it is drawn onto the stump;
//  - a bite at the trunk leaves a hollow there.
// Both are dark red (gl_layer.cpp: the characters' vertex shaders move the skin itself, in every picture: both eyes, the light's, the
// selfie's). After three to five bites nothing worth one is left: he is eaten whole.
#include <algorithm>
#include <cmath>

#include "vr/combat_contact.h"
#include "xr/rig.h"

namespace tvr::bites {

using quest::Vec3;

struct Piece {
    Vec3 a, b;      // a limb: from the bite to its end; a hollow: a its middle
    Vec3 to;        // a limb: the stump; a hollow: the way into him (unit)
    float r = 0;    // m; under 0: a hollow
};
constexpr int kPieces = 5;        // what the palette's spare row carries (10 numbers each, and one before them)
constexpr float kHeadR = 0.19f, kArmR = 0.10f, kLegR = 0.13f, kHollowR = 0.17f;
constexpr float kReach = 0.45f;   // m: a mouth farther than this from all of him bites nothing

enum Part : int { kHeadPart = 0, kLeftArm, kRightArm, kLeftLeg, kRightLeg, kTrunk, kParts };

struct Joints {
    Vec3 at[kJoints];
    bool ok[kJoints] = {};
};
// A chain of up to four points, from the trunk out.
struct Chain {
    Vec3 p[4];
    int n = 0;
    float r = 0;
};
inline Vec3 on(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline Chain chain_of(const Joints& j, Part part) {
    Chain c;
    const auto put = [&](int k) {
        if (j.ok[k]) c.p[c.n++] = j.at[k];
    };
    if (part == kHeadPart) {
        put(kJNeck), put(kJHead);
        c.r = kHeadR;
        if (c.n == 2) c.p[1] = on(c.p[0], c.p[1], 1.0f + 0.22f / std::max(0.05f, quest::length(c.p[1] - c.p[0])));  // (the top of it)
    } else if (part == kLeftArm || part == kRightArm) {
        const int k = part == kLeftArm ? kJUpperArmL : kJUpperArmR;
        put(k), put(k + 1), put(k + 2);
        c.r = kArmR;
        if (c.n == 3) c.p[2] = on(c.p[1], c.p[2], 1.0f + 0.18f / std::max(0.05f, quest::length(c.p[2] - c.p[1])));  // (his fingers)
    } else if (part == kLeftLeg || part == kRightLeg) {
        const int k = part == kLeftLeg ? kJCalfL : kJCalfR;
        if (j.ok[kJPelvis] && j.ok[k]) {
            const Vec3 hip = on(j.at[kJPelvis], j.at[k], 0.25f);
            c.p[0] = hip, c.p[1] = j.at[k];
            const Vec3 way = j.at[k] - j.at[kJPelvis];
            c.p[2] = j.at[k] + way * (0.52f / std::max(0.1f, quest::length(way)));  // (his foot, as if the leg were straight)
            c.n = 3;
        }
        c.r = kLegR;
    }
    return c;
}
struct Spot {
    float far = 1e9f;
    int seg = 0;
    float t = 0;
    Vec3 at{0, 0, 0};
};
inline Spot nearest_of(const Chain& c, Vec3 p) {
    Spot s;
    for (int i = 0; i + 1 < c.n; i++) {
        const Vec3 ab = c.p[i + 1] - c.p[i];
        const float l2 = contact::dot(ab, ab), t = l2 > 1e-8f ? std::clamp(contact::dot(p - c.p[i], ab) / l2, 0.0f, 1.0f) : 0.0f;
        const Vec3 at = c.p[i] + ab * t;
        const float far = quest::length(p - at);
        if (far < s.far) s = Spot{far, i, t, at};
    }
    return s;
}

struct Record {
    int n = 0;           // bites
    int pieces = 0;
    Piece p[kPieces];
    bool gone[kParts] = {};
    int trunk = 0;       // bites of the trunk
    int last = kTrunk;   // what the last bite took (for the log)
    Vec3 hips{0, 0, 0.97f}, head{0, 0, 1.63f};  // his own, as he hangs since the first bite

    bool whole() const { return n >= 5 || (n >= 3 && gone[kHeadPart] && trunk >= 2) || trunk >= 4; }

    // `mouth` in his own axes. False: nothing of him there.
    bool add(Vec3 mouth, const Joints& j) {
        if (whole() || !std::isfinite(mouth.x + mouth.y + mouth.z)) return false;
        Part best = kTrunk;
        Spot spot;
        Chain chain;
        for (int k = 0; k < kTrunk; k++) {
            if (gone[k]) continue;
            const Chain c = chain_of(j, static_cast<Part>(k));
            if (c.n < 2) continue;
            const Spot s = nearest_of(c, mouth);
            if (s.far - c.r < spot.far - chain.r) best = static_cast<Part>(k), spot = s, chain = c;
        }
        Chain t;
        if (j.ok[kJPelvis]) t.p[t.n++] = j.at[kJPelvis];
        if (j.ok[kJSpine2]) t.p[t.n++] = j.at[kJSpine2];
        if (t.n < 2) t.p[0] = Vec3{0, 0, 0.95f}, t.p[1] = Vec3{0, 0, 1.35f}, t.n = 2;  // (his joints unread)
        const Spot trunk_at = nearest_of(t, mouth);
        const float trunk_far = trunk_at.far - 0.17f;
        const bool at_trunk = trunk_far <= spot.far - chain.r || chain.n < 2;
        if (std::min(trunk_far, chain.n < 2 ? 1e9f : spot.far - chain.r) > kReach) return false;
        if (at_trunk) {
            Vec3 out = mouth - trunk_at.at;
            const float l = quest::length(out);
            out = l > 0.02f ? out * (1.0f / l) : Vec3{0, 1, 0};
            if (pieces < kPieces) {
                Piece q;
                q.a = trunk_at.at + out * 0.16f, q.b = q.a, q.to = out * -1.0f, q.r = -(kHollowR + 0.02f * static_cast<float>(trunk));
                p[pieces++] = q;
            }
            trunk++, last = kTrunk;
        } else {
            // (never closer to the trunk than its own root: the shoulder, the hip, the neck's base)
            Vec3 from = spot.at;
            const Vec3 stump = from;
            for (int i = spot.seg; i + 1 < chain.n && pieces < kPieces; i++) {
                Piece q;
                q.a = from, q.b = chain.p[i + 1], q.to = stump, q.r = chain.r;
                p[pieces++] = q;
                from = chain.p[i + 1];
            }
            gone[best] = true, last = best;
        }
        if (n++ == 0) {
            if (j.ok[kJPelvis]) hips = j.at[kJPelvis];
            if (j.ok[kJHead]) head = j.at[kJHead];
        }
        return true;
    }
};
constexpr const char* kPartNames[kParts] = {"the head", "the left arm", "the right arm", "the left leg", "the right leg", "the trunk"};

// ---- what the drawing gets: one bitten body, the world's units
struct Drawn {
    int id = 0;
    float middle[3] = {};       // of his weight: which draws are his
    float hips[3] = {}, head[3] = {};  // ... by where his hips and his head are (a head may be a mesh of its own)
    int n = 0;                  // numbers in v: 10 a piece (a, b, to, r)
    float v[kPieces * 10] = {};
};
constexpr int kBodies = 3;

// The mark in a palette (`bones`: `count` column-major matrices): the matrices' last rows (0 0 0 1 in the game's, which its shaders never
// read): the first's: `middle` and 100 + how many pieces; then three rows a piece: a and r, b, to. How many pieces fitted.
constexpr int kMarkBones = 1 + 3 * kPieces;  // (a palette this long carries them all)
inline int mark(float* bones, int count, const Drawn& d) {
    const int fit = std::min(d.n / 10, (count - 1) / 3);
    if (fit <= 0) return 0;
    const auto row = [&](int k, const float* v, float w) {
        for (int c = 0; c < 3; c++) bones[k * 16 + c * 4 + 3] = v[c];
        bones[k * 16 + 15] = w;
    };
    row(0, d.middle, 100.0f + static_cast<float>(fit));
    for (int i = 0; i < fit; i++) {
        const float* v = d.v + i * 10;
        row(1 + i * 3, v, v[9]), row(2 + i * 3, v + 3, 0.0f), row(3 + i * 3, v + 6, 0.0f);
    }
    return fit;
}
// Whether these bones are his: one of them puts the bind's hips at his hips, or the bind's head at his head (1 unit a centimetre, z up:
// the people's own rig. The bone's own joint stays put however the limb is bent).
constexpr float kBindHips = 97.0f, kBindHead = 163.0f;
inline bool his(const float* bones, int count, const Drawn& d, float scale) {
    const float most = 0.24f * scale;
    for (int k = 0; k < count; k++) {
        const float* m = bones + k * 16;
        float hips = 0, head = 0;
        for (int c = 0; c < 3; c++) {
            const float a = m[8 + c] * kBindHips + m[12 + c] - d.hips[c], b = m[8 + c] * kBindHead + m[12 + c] - d.head[c];
            hips += a * a, head += b * b;
        }
        if (hips < most * most || head < most * most) return true;
    }
    return false;
}
// The shader's own sum (gl_layer.cpp, line for line), for the test: where a vertex goes, and how red it is.
inline Vec3 moved(Vec3 p, const Drawn& d, float& red) {
    red = 0;
    Vec3 q = p - Vec3{d.middle[0], d.middle[1], d.middle[2]};
    for (int i = 0; i < d.n / 10; i++) {
        const float* v = d.v + i * 10;
        const Vec3 a{v[0], v[1], v[2]}, b{v[3], v[4], v[5]}, to{v[6], v[7], v[8]};
        const float r = v[9];
        if (r < 0) {
            const Vec3 o = q - a;
            const float c = contact::dot(o, o) - r * r;
            if (c < 0) {
                const float s = contact::dot(o, to);
                q = q + to * ((std::sqrt(s * s - c) - s) * 0.92f);
                red = 1;
            }
        } else {
            const Vec3 ab = b - a;
            const float t = std::clamp(contact::dot(q - a, ab) / std::max(contact::dot(ab, ab), 0.0001f), 0.0f, 1.0f);
            const Vec3 off = q - a - ab * t;
            if (contact::dot(q - a, ab) > 0 && contact::dot(off, off) < r * r) q = to, red = 1;
        }
    }
    return q + Vec3{d.middle[0], d.middle[1], d.middle[2]};
}

}  // namespace tvr::bites
