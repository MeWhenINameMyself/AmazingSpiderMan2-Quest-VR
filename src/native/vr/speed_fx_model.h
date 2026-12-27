// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101): what the Flash's speed looks like, modelled here (nobody else's pictures): lightning that crawls round a
// forearm, a stroke through the air, a crackle on the ground, a line of light that goes by, the threads of light behind a hand. All of it
// soft lights (props.cpp: a shine under 0 goes out toward its edge): a bright core in a soft coat, thin ends, nothing hard to its edge, so
// that they need no smoothed picture of their own (PropDraw over). White: the frame tints each. Metres; +z is their length, 0 to 1 (to be
// stretched to what the maker says it is made for).
#include <cmath>
#include <vector>

#include "vr/powers_model.h"

namespace tvr::speed_fx_model {

using powers_model::dice;
using powers_model::kPi;
using shapes::P3;
using shapes::Paint;

inline constexpr float kArmRound = 0.055f;  // m: the arm its lightning is made round
inline constexpr float kArmLong = 0.22f, kLineLong = 1.2f, kTrailLong = 0.40f, kStrokeLong = 0.35f;

// A soft tube along `path` (metres), as thick as `r` and as bright as `lit` say at each point (it fades out at an end, it never gets thinner than
// a dot of the picture there: that would sparkle); its z is then 0 to 1 for `len` metres, its skin's direction true once it is stretched to that.
inline void tube(PropMesh& m, const std::vector<P3>& path, const std::vector<float>& r, const std::vector<float>& lit, int sides, float len, const Paint& p) {
    const auto from = static_cast<int>(m.v.size());
    const int n = static_cast<int>(path.size());
    P3 x{1, 0, 0};
    for (int i = 0; i < n; i++) {
        const P3 way = shapes::unit(shapes::sub(path[static_cast<std::size_t>(std::min(n - 1, i + 1))], path[static_cast<std::size_t>(std::max(0, i - 1))]));
        if (i == 0 && std::fabs(way.x) > 0.9f) x = {0, 1, 0};
        const P3 y = shapes::unit(shapes::cross(way, x));  // (carried along: it does not twist)
        x = shapes::cross(y, way);
        const P3& c = path[static_cast<std::size_t>(i)];
        for (int k = 0; k < sides; k++) {
            const float a = 2 * kPi * static_cast<float>(k) / static_cast<float>(sides), u = std::cos(a), v = std::sin(a), w = r[static_cast<std::size_t>(i)];
            const P3 q{x.x * u + y.x * v, x.y * u + y.y * v, x.z * u + y.z * v};
            m.v.push_back({{c.x + q.x * w, c.y + q.y * w, (c.z + q.z * w) / len}, {q.x, q.y, q.z / len}, {p.r, p.g, p.b}, p.shine, p.glow * lit[static_cast<std::size_t>(i)]});
        }
    }
    for (int i = 0; i + 1 < n; i++) for (int k = 0; k < sides; k++) {
        const int a = from + i * sides + k, b = from + i * sides + (k + 1) % sides, c = a + sides, d = b + sides;
        for (const int q : {a, d, c, a, b, d}) m.idx.push_back(static_cast<std::uint16_t>(q));
    }
}
// A core and its coat along the same path, thin at both ends (at the end alone where `whole` says so: it comes out of another one).
inline void light(PropMesh& m, const std::vector<P3>& path, float core, float coat, float len, bool out_of = false, float glow = 1) {
    std::vector<float> a, b, lit;
    const auto n = static_cast<float>(path.size() - 1);
    for (std::size_t i = 0; i < path.size(); i++) {
        const float t = static_cast<float>(i) / n, s = out_of ? 1 - t : std::min(1.0f, 4 * std::min(t, 1 - t));
        a.push_back(core * (0.45f + 0.55f * s)), b.push_back(coat * (0.50f + 0.50f * s)), lit.push_back(s);
    }
    tube(m, path, a, lit, 5, len, Paint{1, 1, 1, -0.10f, 1.5f * glow}), tube(m, path, b, lit, 8, len, Paint{0.85f, 0.85f, 0.85f, -0.75f, 0.75f * glow});
}

// Lightning round a forearm of kArmRound m: it winds a part of the way round it as it goes, on and just over its skin, two forks that end
// in the air. +z along the arm.
inline PropMesh arm_bolt(int kind) {
    PropMesh m;
    constexpr int kParts = 13;
    std::vector<P3> path;
    const int s = 2000 + 60 * kind;
    const float winds = (kind & 1) != 0 ? 1.0f : -1.0f;
    for (int k = 0; k <= kParts; k++) {
        const float t = static_cast<float>(k) / kParts, in = std::sin(kPi * t);
        const float a = winds * 2.0f * (t - 0.5f) + 0.62f * in * (2 * dice(s + k) - 1), r = kArmRound * (1.0f + 0.20f * in * dice(s + 20 + k));
        path.push_back({r * std::cos(a), r * std::sin(a), kArmLong * std::clamp(t + 0.035f * (2 * dice(s + 40 + k) - 1) * in, 0.0f, 1.0f)});
    }
    light(m, path, 0.0016f, 0.0085f, kArmLong);
    for (int f = 0; f < 2; f++) {
        const P3 b = path[static_cast<std::size_t>(3 + 5 * f + kind % 2)];
        const P3 out = shapes::unit({b.x, b.y, 0});
        const float side = dice(s + 50 + f) - 0.5f, along = f == 0 ? -1.0f : 1.0f;
        const auto at = [&](float o, float a, float z) { return P3{b.x + out.x * o - out.y * a, b.y + out.y * o + out.x * a, b.z + z}; };
        light(m, {b, at(0.012f, 0.030f * side, along * 0.014f), at(0.016f, 0.012f + 0.050f * side, along * 0.026f), at(0.030f, 0.060f * side, along * 0.040f)}, 0.0011f, 0.0060f, kArmLong, true, 0.9f);
    }
    return m;
}
// A stroke through the air or along the ground: jagged, two forks.
inline PropMesh stroke(int kind) {
    PropMesh m;
    constexpr int kParts = 11;
    std::vector<P3> path;
    const int s = 2400 + 60 * kind;
    for (int k = 0; k <= kParts; k++) {
        const float t = static_cast<float>(k) / kParts, wide = 0.040f * std::sin(kPi * t) + (k == kParts ? 0.012f : 0.0f);
        path.push_back({wide * (2 * dice(s + k) - 1), wide * (2 * dice(s + 20 + k) - 1), kStrokeLong * t});
    }
    light(m, path, 0.0021f, 0.0105f, kStrokeLong);
    for (int f = 0; f < 2; f++) {
        const P3 b = path[static_cast<std::size_t>(3 + 4 * f + kind % 2)];
        const float a = 2 * kPi * dice(s + 50 + f), c = std::cos(a), d = std::sin(a);
        light(m, {b, {b.x + 0.020f * c, b.y + 0.020f * d, b.z + 0.028f}, {b.x + 0.030f * c - 0.012f * d, b.y + 0.030f * d + 0.012f * c, b.z + 0.045f}, {b.x + 0.055f * c, b.y + 0.055f * d, b.z + 0.075f}}, 0.0014f, 0.0070f, kStrokeLong, true, 0.9f);
    }
    return m;
}
// A line of light in the street: fat at a third, a long thin end. +z is the way he goes: he meets the thin end last.
inline PropMesh line() {
    PropMesh m;
    std::vector<P3> path;
    const float at[8] = {0, 0.03f, 0.10f, 0.22f, 0.38f, 0.58f, 0.80f, 1}, r[8] = {0.5f, 0.65f, 0.9f, 1, 0.9f, 0.75f, 0.6f, 0.5f}, l[8] = {0, 0.5f, 0.9f, 1, 0.8f, 0.5f, 0.22f, 0};
    std::vector<float> core, coat, lit;
    for (int i = 0; i < 8; i++) path.push_back({0, 0, kLineLong * at[i]}), core.push_back(0.0048f * r[i]), coat.push_back(0.0180f * r[i]), lit.push_back(l[i]);
    tube(m, path, core, lit, 5, kLineLong, Paint{1, 1, 1, -0.10f, 1.4f}), tube(m, path, coat, lit, 8, kLineLong, Paint{0.85f, 0.85f, 0.85f, -0.8f, 0.70f});
    return m;
}
// The light behind a hand: five threads that leave its fingers together and end one after the other.
inline PropMesh trail() {
    PropMesh m;
    for (int i = 0; i < 5; i++) {
        const float x = 0.016f * (static_cast<float>(i) - 2), len = 0.55f + 0.45f * dice(2800 + i), sway = 0.010f * (2 * dice(2810 + i) - 1);
        std::vector<P3> path;
        std::vector<float> core, coat, lit;
        for (int k = 0; k <= 7; k++) {
            const float t = static_cast<float>(k) / 7, s = std::min(1.0f, 5 * t) * (1 - t);
            path.push_back({x * (1 - 0.5f * t) + sway * std::sin(kPi * t), 0.012f * std::sin(1.3f * static_cast<float>(i)) + sway * t, kTrailLong * len * t});
            core.push_back(0.0010f + 0.0010f * s), coat.push_back(0.0040f + 0.0050f * s), lit.push_back(s);
        }
        tube(m, path, core, lit, 4, kTrailLong, Paint{1, 1, 1, -0.10f, 1.6f}), tube(m, path, coat, lit, 7, kTrailLong, Paint{0.85f, 0.85f, 0.85f, -0.8f, 0.90f});
    }
    return m;
}
// Under a foot that comes down fast: short arcs out over the ground, each lifted a little in its middle. Flat, faces +z, 1 m across.
inline PropMesh crackle(int kind) {
    PropMesh m;
    const int s = 2900 + 80 * kind;
    for (int i = 0; i < 6; i++) {
        const float a = 2 * kPi * (static_cast<float>(i) + 0.8f * dice(s + i)) / 6, len = 0.24f + 0.26f * dice(s + 10 + i);
        std::vector<P3> path;
        for (int k = 0; k <= 5; k++) {
            const float t = static_cast<float>(k) / 5, b = a + 0.55f * (k == 0 ? 0.0f : dice(s + 20 + 7 * i + k) - 0.5f), o = 0.05f + (len - 0.05f) * t;
            path.push_back({o * std::cos(b), o * std::sin(b), 0.012f + 0.10f * std::sin(kPi * t) * dice(s + 70 + i)});
        }
        light(m, path, 0.0022f, 0.0110f, 1);
    }
    return m;
}

}  // namespace tvr::speed_fx_model
