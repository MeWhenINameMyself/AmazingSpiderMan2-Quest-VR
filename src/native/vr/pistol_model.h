// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 78; the owner: "the gun is like on his thigh ... then you'll have a pistol to shoot"): the officers'
// service pistol, modelled here (nobody's product): a dark steel slide on a black grip, three white sight dots, an open trigger
// guard; its slide and trigger move. The frame: metres, the middle of the palm at 0, the barrel along -z, up y, his right x.
#include <algorithm>
#include <cmath>
#include <vector>
#include "vr/prop_shapes.h"

namespace tvr::pistol_model {

using shapes::P2;
using shapes::P3;
using shapes::Paint;

inline constexpr float kBarrelY = 0.054f, kMuzzleZ = -0.136f;  // where the shot leaves
inline constexpr float kSlideBack = 0.032f;                    // m the slide goes back
inline constexpr float kTriggerBack = 0.0055f;
inline constexpr float kSightY = 0.0745f;                      // the dots' height

inline constexpr Paint kGripPaint{0.105f, 0.107f, 0.113f, 0.16f}, kPanel{0.150f, 0.152f, 0.158f, 0.06f}, kSteel{0.215f, 0.222f, 0.236f, 0.72f},
    kDark{0.045f, 0.045f, 0.048f, 0.25f}, kBright{0.42f, 0.43f, 0.45f, 0.85f}, kDot{0.92f, 0.93f, 0.90f, 0.05f, 0.16f};

inline PropMesh frame() {
    PropMesh m;
    // the grip with its beavertail and the rail before the guard, one outline (forward, up)
    shapes::plate(m, {{-0.047f, -0.062f}, {-0.003f, -0.066f}, {0.012f, -0.022f}, {0.0225f, 0.004f}, {0.0235f, 0.0165f}, {0.034f, 0.0235f}, {0.084f, 0.0235f},
                      {0.1255f, 0.0265f}, {0.1275f, 0.0395f}, {-0.030f, 0.0395f}, {-0.0445f, 0.0355f}, {-0.0425f, 0.0305f}, {-0.0285f, 0.023f},
                      {-0.0265f, 0.0f}, {-0.0345f, -0.028f}},
                  -0.0142f, 0.0142f, 0.0035f, kGripPaint);
    for (int s = -1; s <= 1; s += 2) {  // the rough panels, a little proud of it
        const float a = s > 0 ? 0.0136f : -0.0152f, b = s > 0 ? 0.0152f : -0.0136f;
        shapes::plate(m, {{-0.0385f, -0.055f}, {-0.0075f, -0.058f}, {0.0065f, -0.020f}, {0.0155f, 0.006f}, {0.0135f, 0.014f}, {-0.0205f, 0.014f}, {-0.0215f, -0.002f},
                          {-0.0295f, -0.029f}}, a, b, 0.0006f, kPanel);
        for (int i = 0; i < 7; i++) {  // its ridges
            const float y = -0.0505f + 0.0088f * static_cast<float>(i), z = 0.0045f - 0.336f * (y + 0.0017f);  // (raked as the grip)
            shapes::block(m, {s > 0 ? 0.0148f : -0.0159f, y, -0.0125f + z}, {s > 0 ? 0.0159f : -0.0148f, y + 0.0034f, 0.0125f + z}, 0.0004f, kGripPaint);
        }
        shapes::block(m, {s > 0 ? 0.0138f : -0.0155f, 0.0265f, -0.063f}, {s > 0 ? 0.0155f : -0.0138f, 0.0305f, -0.052f}, 0.0005f, kSteel);  // the takedown lever
    }
    shapes::block(m, {-0.0157f, 0.0275f, -0.020f}, {-0.0138f, 0.0315f, 0.004f}, 0.0006f, kSteel);  // the slide stop, his thumb's side
    shapes::plate(m, {{-0.051f, -0.0715f}, {0.0015f, -0.0755f}, {0.0005f, -0.0655f}, {-0.0485f, -0.0615f}}, -0.0150f, 0.0150f, 0.002f, kGripPaint);  // the magazine's floor
    shapes::bar(m, {{0, 0.0255f, -0.0805f}, {0, 0.012f, -0.0815f}, {0, 0.001f, -0.0785f}, {0, -0.0045f, -0.071f}, {0, -0.0058f, -0.058f}, {0, -0.0045f, -0.043f},
                    {0, 0.001f, -0.031f}, {0, 0.008f, -0.0235f}}, 0.0056f, 0.0019f, 10, false, kGripPaint);  // the guard
    return m;
}
inline PropMesh trigger() {
    PropMesh m;
    shapes::plate(m, {{0.0445f, 0.026f}, {0.0520f, 0.026f}, {0.0480f, 0.014f}, {0.0490f, 0.004f}, {0.0530f, -0.0005f}, {0.0498f, -0.0022f}, {0.0445f, 0.003f}, {0.0425f, 0.014f}},
                  -0.0034f, 0.0034f, 0.0009f, kDark);
    return m;
}
inline PropMesh slide() {
    PropMesh m;
    shapes::plate(m, {{-0.0455f, 0.0398f}, {0.1335f, 0.0398f}, {0.1350f, 0.0440f}, {0.1350f, 0.0600f}, {0.1290f, 0.0672f}, {-0.0420f, 0.0672f}, {-0.0455f, 0.0635f}},
                  -0.0128f, 0.0128f, 0.0032f, kSteel);
    for (int s = -1; s <= 1; s += 2) {
        for (int i = 0; i < 6; i++) {  // the cuts he pulls it by
            const float z = 0.0155f + 0.0043f * static_cast<float>(i);
            shapes::block(m, {s > 0 ? 0.0124f : -0.0134f, 0.0435f, z}, {s > 0 ? 0.0134f : -0.0124f, 0.0630f, z + 0.0021f}, 0.0004f, kDark);
        }
    }
    shapes::block(m, {0.0020f, 0.0560f, -0.043f}, {0.0131f, 0.0676f, -0.014f}, 0.0005f, kBright);  // the port with the barrel's steel in it
    shapes::bar(m, {{0, kBarrelY, -0.128f}, {0, kBarrelY, kMuzzleZ - 0.0005f}}, 0.0068f, 0.0068f, 18, true, kBright);
    shapes::bar(m, {{0, kBarrelY, -0.130f}, {0, kBarrelY, kMuzzleZ - 0.0010f}}, 0.0045f, 0.0045f, 16, true, kDark);  // the bore
    shapes::bar(m, {{0, 0.0445f, -0.128f}, {0, 0.0445f, -0.1354f}}, 0.0030f, 0.0030f, 12, true, kDark);
    // the sights: a blade with a dot before, a notch between two behind
    shapes::block(m, {-0.0020f, 0.0665f, -0.1265f}, {0.0020f, 0.0762f, -0.1195f}, 0.0004f, kDark);
    for (int s = -1; s <= 1; s += 2) {
        shapes::block(m, {s > 0 ? 0.0030f : -0.0090f, 0.0665f, 0.0290f}, {s > 0 ? 0.0090f : -0.0030f, 0.0762f, 0.0370f}, 0.0005f, kDark);
        const float x = static_cast<float>(s) * 0.0060f;
        shapes::bar(m, {{x, kSightY - 0.0015f, 0.0360f}, {x, kSightY - 0.0015f, 0.0373f}}, 0.0013f, 0.0013f, 10, true, kDot);
    }
    shapes::bar(m, {{0, kSightY - 0.0015f, -0.1200f}, {0, kSightY - 0.0015f, -0.1192f}}, 0.0013f, 0.0013f, 10, true, kDot);
    return m;
}
// The holster on the thigh, in the same frame as the pistol in it: a shell round the slide and the guard, a
// plate to the leg, the straps' buckles. The thigh lies along -z; its bone is `leg_reach` toward -x from the shell's middle, at y kLegY, z kLegZ.
inline PropMesh holster() {
    PropMesh m;
    const Paint shell{0.085f, 0.086f, 0.092f, 0.30f}, buckle{0.20f, 0.20f, 0.21f, 0.6f};
    const std::vector<P2> side = {{0.020f, 0.0005f}, {0.082f, -0.0100f}, {0.146f, 0.0235f}, {0.146f, 0.0720f}, {0.012f, 0.0720f}, {0.008f, 0.0420f}};
    shapes::plate(m, side, 0.0162f, 0.0196f, 0.0010f, shell);
    shapes::plate(m, side, -0.0196f, -0.0162f, 0.0010f, shell);
    shapes::plate(m, {{0.082f, -0.0100f}, {0.146f, 0.0235f}, {0.146f, 0.0275f}, {0.082f, -0.0060f}}, -0.0180f, 0.0180f, 0.0006f, shell);
    shapes::plate(m, {{0.143f, 0.0235f}, {0.147f, 0.0235f}, {0.147f, 0.0720f}, {0.143f, 0.0720f}}, -0.0180f, 0.0180f, 0.0006f, shell);
    shapes::plate(m, {{0.020f, 0.0685f}, {0.146f, 0.0685f}, {0.146f, 0.0722f}, {0.020f, 0.0722f}}, -0.0180f, 0.0180f, 0.0006f, shell);
    shapes::plate(m, {{0.030f, 0.0100f}, {0.150f, 0.0100f}, {0.150f, 0.0900f}, {0.030f, 0.0900f}}, -0.0262f, -0.0190f, 0.0020f, shell);  // against the leg
    for (const float z : {-0.052f, -0.128f}) shapes::block(m, {-0.0205f, 0.028f, z - 0.015f}, {-0.0150f, 0.052f, z + 0.015f}, 0.0015f, buckle);  // (over the strap)
    return m;
}
constexpr float kLegY = 0.040f, kLegZ = -0.090f, kPlateIn = 0.0262f, kPlateLo = -0.030f, kPlateHi = 0.050f;  // m (the plate's edges beside the bone)
constexpr float kHolsterTurn = 0.42f;  // round the leg from its outside toward its front, where the hand finds it before the hip
constexpr float kNoThigh[8] = {10.0f, 11.0f, 12.0f, 14.5f, 13.0f, 12.5f, 12.0f, 11.0f};  // cm: a row that gives none
struct Legging {   // one character's thigh (characters.txt `thigh`), m
    float r[8] = {};
    explicit Legging(const float cm[8]) {
        const float* from = cm[0] > 0 ? cm : kNoThigh;
        for (int i = 0; i < 8; i++) r[i] = from[i] * 0.01f;
    }
    float at(float a) const {  // the cloth's distance from the bone at `a` from outward (radians, toward the front)
        const float t = a / 0.78539816f, f = std::floor(t), k = t - f;
        const int i = ((static_cast<int>(f) % 8) + 8) % 8;
        return r[i] * (1 - k) + r[(i + 1) % 8] * k;
    }
    float reach() const {  // the bone to the shell's middle: its plate lies on the cloth, on the fullest place under it
        float most = 0;
        for (int i = -40; i <= 40; i++) {
            const float a = static_cast<float>(i) * 0.02f, d = at(kHolsterTurn + a);
            if (const float off = d * std::sin(a); off > kPlateLo - 0.004f && off < kPlateHi + 0.004f) most = std::max(most, d * std::cos(a));
        }
        return most + 0.002f + kPlateIn;
    }
};
// The two straps, pulled tight round the cloth and over the plate, in the thigh's own frame: x outward, y ahead, z up it, its bone 0.
inline PropMesh straps(const Legging& leg) {
    PropMesh m;
    const Paint strap{0.110f, 0.110f, 0.114f, 0.03f};
    std::vector<P2> p;
    for (int i = 0; i < 36; i++) {
        const float a = 6.2831853f * static_cast<float>(i) / 36.0f, d = leg.at(a) + 0.0035f;
        p.push_back({d * std::cos(a), d * std::sin(a)});
    }
    const float out = leg.reach() - 0.0178f, cs = std::cos(kHolsterTurn), sn = std::sin(kHolsterTurn);
    for (const float y : {kPlateLo, kPlateHi}) p.push_back({out * cs - y * sn, out * sn + y * cs});
    std::sort(p.begin(), p.end(), [](const P2& a, const P2& b) { return a.a != b.a ? a.a < b.a : a.b < b.b; });
    std::vector<P2> hull(p.size() * 2);  // a strap under pull is the hull of what it goes round
    std::size_t n = 0;
    const auto left = [](const P2& o, const P2& a, const P2& b) { return (a.a - o.a) * (b.b - o.b) - (a.b - o.b) * (b.a - o.a) > 0; };
    for (std::size_t i = 0; i < p.size(); hull[n++] = p[i++]) while (n >= 2 && !left(hull[n - 2], hull[n - 1], p[i])) n--;
    for (std::size_t i = p.size() - 1, low = n + 1; i-- > 0; hull[n++] = p[i]) while (n >= low && !left(hull[n - 2], hull[n - 1], p[i])) n--;
    hull.resize(n);  // (its first point again at the end)
    for (const float z : {-0.052f - kLegZ, -0.128f - kLegZ}) {  // (where the shell has its buckles)
        std::vector<P3> ring;
        for (const P2& q : hull) ring.push_back({q.a, q.b, z});
        shapes::bar(m, ring, 0.0125f, 0.0016f, 8, false, strap, {0, 0, 1});
    }
    return m;
}
// The other leg's: the same, its sides changed (each corner's order too, so its faces still look outward).
inline PropMesh mirrored(PropMesh m) {
    for (PropVertex& v : m.v) v.pos[0] = -v.pos[0], v.nrm[0] = -v.nrm[0];
    for (std::size_t i = 0; i + 2 < m.idx.size(); i += 3) std::swap(m.idx[i + 1], m.idx[i + 2]);
    return m;
}
// The flash: a few bright blades round the muzzle and one ahead; the shot's line, one metre long, to be stretched.
inline PropMesh flash() {
    PropMesh m;
    const Paint hot{1.0f, 0.93f, 0.70f, 0, 1.0f}, warm{1.0f, 0.60f, 0.22f, 0, 0.75f};
    for (int k = 0; k < 7; k++) {
        const float a = 6.2831853f * static_cast<float>(k) / 7.0f, c = std::cos(a), s = std::sin(a), r = (k & 1) != 0 ? 0.030f : 0.042f;
        shapes::face(m, {{-s * 0.006f, c * 0.006f, 0}, {s * 0.006f, -c * 0.006f, 0}, {c * r, s * r, -0.018f}}, warm);
        shapes::face(m, {{-s * 0.004f, c * 0.004f, 0}, {s * 0.004f, -c * 0.004f, 0}, {c * r * 0.5f, s * r * 0.5f, -0.060f}}, hot);
    }
    shapes::bar(m, {{0, 0, 0}, {0, 0, -0.022f}, {0, 0, -0.085f}}, 0.0075f, 0.0075f, 10, false, hot);
    return m;
}
inline PropMesh line() {
    PropMesh m;
    shapes::bar(m, {{0, 0, 0}, {0, 0, -1}}, 0.0022f, 0.0022f, 6, false, {1.0f, 0.88f, 0.58f, 0, 0.55f});
    return m;
}
// What flies where it hits: a star of short sparks.
inline PropMesh sparks() {
    PropMesh m;
    for (int k = 0; k < 14; k++) {
        const float a = 2.39996f * static_cast<float>(k), u = 0.15f + 0.85f * static_cast<float>((k * 5) % 14) / 14.0f, r = std::sqrt(std::max(0.0f, 1 - u * u));
        const P3 d{r * std::cos(a), r * std::sin(a), u};
        const P3 s = shapes::unit(shapes::cross(d, {0.31f, 0.95f, 0.1f}));
        const float w = 0.012f;
        shapes::face(m, {{d.x * 0.15f - s.x * w, d.y * 0.15f - s.y * w, d.z * 0.15f - s.z * w}, {d.x * 0.15f + s.x * w, d.y * 0.15f + s.y * w, d.z * 0.15f + s.z * w}, {d.x, d.y, d.z}},
                     {1.0f, 0.78f, 0.38f, 0, 0.9f});
    }
    return m;
}

}  // namespace tvr::pistol_model
