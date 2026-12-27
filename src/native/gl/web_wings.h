// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 67; the owner: "have optional web wings ... physics where the wings ripple in the wind"): the net of web
// between each arm and his side. It stands in the game's own bind pose with the game's skin slots, as the characters do
// (gl/roster.h), so it goes wherever his arms and his trunk go: the player's arms, a selfie, his shadow, every suit. On top of
// that each net is a stretched skin of 9 x 9 places held at the arm and at the trunk: the wind's gusts run along it as waves,
// it bellies out the more the lower his arm hangs, and a quick arm drags it after.
// (measured on his own mesh, cm: x his left, y back, z up.) No GL in here: tests/web_wings_test.cpp. The drawing: gl/wings_draw.inl.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gl/roster.h"

namespace tvr::glx::wings {

// What the frame asks for. `grown` 0 none .. 1 whole (they shoot from the arms to his side); [0] his left, [1] his right.
struct Look {
    float grown = 0;
    unsigned rgb = 0xffffff;
    float wind = 0;                  // m/s, how fast the air passes him
    float spread[2] = {1, 1};        // 0 the arm hangs at his side .. 1 straight out
    float push[2] = {0, 0};          // m/s, how fast that arm goes backwards against his body
    float dt = 0;
};

constexpr int kN = 9;                       // places along the arm, and from the arm to the trunk
constexpr float kStep = 1.0f / 240, kMostOut = 9.0f;  // seconds; cm

struct Net {
    float out[kN][kN] = {}, v[kN][kN] = {};  // cm behind the flat net, cm/s
    float t = 0;                             // the gusts' clock
};

inline void step(Net& n, const Look& l, int side) {
    float dt = std::isfinite(l.dt) ? std::clamp(l.dt, 0.0f, 0.05f) : 0.0f;
    const float wind = std::isfinite(l.wind) ? std::clamp(l.wind, 0.0f, 70.0f) : 0.0f;
    const float spread = std::isfinite(l.spread[side]) ? std::clamp(l.spread[side], 0.0f, 1.0f) : 0.0f;
    const float push = std::isfinite(l.push[side]) ? std::clamp(l.push[side], -6.0f, 6.0f) : 0.0f;
    const float tight = 500.0f + 1300.0f * spread;           // how fast a wave runs, squared (places a second)
    const float gust = 95.0f * wind * (1.1f - 0.4f * spread);
    const float belly = (1 - spread) * (300.0f + 26.0f * wind) + 5.0f * wind;
    while (dt > 1e-5f) {
        const float h = std::min(dt, kStep);
        dt -= h;
        n.t += h * (1.0f + 0.11f * wind);  // (faster air: quicker ripples)
        if (n.t > 1000.0f) n.t -= 1000.0f;
        for (int i = 1; i < kN; i++) {
            for (int j = 1; j < kN - 1; j++) {
                // (its outer edge is free: what lies past it is what lies before it)
                const float past = i + 1 < kN ? n.out[i + 1][j] : n.out[i - 1][j];
                const float pull = n.out[i - 1][j] + past + n.out[i][j - 1] + n.out[i][j + 1] - 4 * n.out[i][j];
                const float a = 6.283f * n.t, x = static_cast<float>(i), y = static_cast<float>(j);
                const float blow = std::sin(1.25f * x - 2.0f * a + 0.7f * y + 1.9f * static_cast<float>(side)) + 0.6f * std::sin(2.1f * y - 3.1f * a - 0.8f * x) +
                                   0.45f * std::sin(0.6f * x + 1.1f * y - 1.3f * a);
                const float size = x / (kN - 1);
                n.v[i][j] += h * (tight * pull + size * (gust * blow + belly) - 420.0f * push * (1 - y / (kN - 1)) - 7.0f * n.v[i][j]);
            }
        }
        for (int i = 1; i < kN; i++) {
            for (int j = 1; j < kN - 1; j++) {
                n.out[i][j] += h * n.v[i][j];
                const float most = kMostOut * (0.25f + 0.75f * static_cast<float>(i) / (kN - 1));
                if (!std::isfinite(n.out[i][j]) || !std::isfinite(n.v[i][j])) n.out[i][j] = n.v[i][j] = 0;
                if (std::fabs(n.out[i][j]) > most) n.out[i][j] = std::copysign(most, n.out[i][j]), n.v[i][j] = 0;
            }
        }
    }
}

struct Place {
    float p[3];
    int slot[2];
    float weight;  // the second slot's
};
struct Slots {
    int upper, fore, fore1;
};
constexpr Slots kArm[2] = {{24, 19, 20}, {50, 45, 46}};  // skin_ik.cpp's table
constexpr int kSpine2 = 53, kSpine1 = 52, kSpine = 51, kPelvis = 26;
constexpr float kShoulder[3] = {21.4f, 5.3f, 139.6f}, kElbow[3] = {36.2f, 5.1f, 124.9f}, kWrist[3] = {52.2f, 0.4f, 108.8f}, kPit[3] = {16.6f, 3.0f, 131.0f};

// Under his left arm, `s` 0 the armpit .. 1 the cuff (the skin's inner side, a little in it: no gap)
inline Place under_arm(float s) {
    Place a{};
    const float at = 0.16f + 1.74f * s;  // 0..1 the upper arm, 1..2 the forearm
    const bool fore = at > 1;
    const float* const from = fore ? kElbow : kShoulder, *const to = fore ? kWrist : kElbow;
    const float f = fore ? at - 1 : at, off = 5.1f - 1.9f * s;
    for (int k = 0; k < 3; k++) a.p[k] = from[k] + (to[k] - from[k]) * f;
    a.p[0] -= 0.7071f * off, a.p[2] -= 0.7071f * off, a.p[1] -= 2.5f * (1 - s) + 1.0f;
    if (at < 1.15f) a.slot[0] = 0, a.slot[1] = 1, a.weight = std::clamp((at - 0.75f) / 0.4f, 0.0f, 1.0f);
    else a.slot[0] = 1, a.slot[1] = 2, a.weight = std::clamp((at - 1.35f) / 0.3f, 0.0f, 1.0f);
    return a;
}
// Down his left side, `s` 0 the armpit .. 1 the hip
inline Place his_side(float s) {
    Place a{};
    const float z = 129.0f - 29.0f * s;
    a.p[0] = z > 114 ? 13.4f + (z - 114) * 0.17f : 13.4f + (114 - z) * 0.21f;
    a.p[1] = 2.2f, a.p[2] = z;
    if (z > 121) a.slot[0] = kSpine2, a.slot[1] = kSpine1, a.weight = std::clamp((129 - z) / 16.0f, 0.0f, 0.5f);
    else if (z > 111) a.slot[0] = kSpine1, a.slot[1] = z > 116 ? kSpine2 : kSpine, a.weight = 0.5f - 0.1f * std::fabs(z - 116);
    else a.slot[0] = kSpine, a.slot[1] = kPelvis, a.weight = std::clamp((112 - z) / 9.0f, 0.0f, 1.0f);
    a.weight = std::clamp(a.weight, 0.0f, 1.0f);
    return a;
}

// 15 threads a side (8 across, 7 from the armpit outward), each two flat bands crossed: a thread from wherever it is seen.
constexpr int kThreads = (kN - 1) + (kN - 2), kPoints = 2 * kThreads * kN * 4, kCorners = 2 * kThreads * (kN - 1) * 2 * 12;
struct Point {
    float p[3];
    std::int8_t n[4];
    float uv[2];
    std::uint8_t slot[4], weight[4];
};
static_assert(sizeof(Point) == roster::kPointBytes);

struct Node {
    float p[3], n[3];
    std::uint8_t slot[4], weight[4];
};
inline Node node(const Net& net, int side, int i, int j, float grown) {
    const float s = static_cast<float>(i) / (kN - 1), k = static_cast<float>(j) / (kN - 1) * std::clamp(grown, 0.0f, 1.0f);
    const Place a = under_arm(s), b = his_side(s);
    Node o{};
    const float hang = 4 * k * (1 - k) * 0.24f * s, d = net.out[i][j] * grown;
    for (int e = 0; e < 3; e++) {
        o.p[e] = a.p[e] + (b.p[e] - a.p[e]) * k;
        o.p[e] += (kPit[e] - o.p[e]) * hang;  // (its edge curves in, as a web does between two holds)
    }
    o.p[1] += d;
    const auto at = [&](int u, int v) { return net.out[std::clamp(u, 0, kN - 1)][std::clamp(v, 0, kN - 1)] * grown; };
    o.n[0] = (at(i, j + 1) - at(i, j - 1)) / 9.0f, o.n[2] = (at(i + 1, j) - at(i - 1, j)) / 9.0f, o.n[1] = 1;
    const float len = std::sqrt(o.n[0] * o.n[0] + o.n[1] * o.n[1] + o.n[2] * o.n[2]);
    for (float& e : o.n) e /= len;
    const float w[4] = {(1 - k) * (1 - a.weight), (1 - k) * a.weight, k * (1 - b.weight), k * b.weight};
    const Slots& arm = kArm[side];
    const int from[2] = {a.slot[0] == 0 ? arm.upper : a.slot[0] == 1 ? arm.fore : arm.fore1, a.slot[1] == 1 ? arm.fore : arm.fore1};
    const int slot[4] = {from[0], from[1], b.slot[0], b.slot[1]};
    int left = 255, most = 0;
    for (int e = 0; e < 4; e++) {
        o.slot[e] = static_cast<std::uint8_t>(slot[e]), o.weight[e] = static_cast<std::uint8_t>(std::lround(255 * w[e]) > left ? left : std::lround(255 * w[e]));
        left -= o.weight[e];
        if (o.weight[e] > o.weight[most]) most = e;
    }
    o.weight[most] = static_cast<std::uint8_t>(o.weight[most] + left);  // (255 in all)
    if (side == 1) o.p[0] = -o.p[0], o.n[0] = -o.n[0];
    return o;
}

inline void build(const Net net[2], const Look& l, std::vector<Point>& out) {
    out.clear();
    out.reserve(static_cast<std::size_t>(kPoints));
    const float grown = std::isfinite(l.grown) ? std::clamp(l.grown, 0.0f, 1.0f) : 0.0f;
    for (int side = 0; side < 2; side++) {
        std::array<std::array<Node, kN>, kN> n;
        for (int i = 0; i < kN; i++) {
            for (int j = 0; j < kN; j++) n[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] = node(net[side], side, i, j, grown);
        }
        for (int t = 0; t < kThreads; t++) {
            const bool across = t < kN - 1;
            const auto at = [&](int q) -> const Node& {
                return across ? n[static_cast<std::size_t>(t + 1)][static_cast<std::size_t>(q)] : n[static_cast<std::size_t>(q)][static_cast<std::size_t>(t - (kN - 1) + 1)];
            };
            const float wide = across && t == kN - 2 ? 0.42f : 0.27f;  // (half of it, cm; the free edge is the thickest)
            for (int q = 0; q < kN; q++) {
                const Node &o = at(q), &a = at(std::max(0, q - 1)), &b = at(std::min(kN - 1, q + 1));
                float d[3] = {b.p[0] - a.p[0], b.p[1] - a.p[1], b.p[2] - a.p[2]};
                const float len = std::max(1e-3f, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
                for (float& e : d) e /= len;
                float s[3] = {d[1] * o.n[2] - d[2] * o.n[1], d[2] * o.n[0] - d[0] * o.n[2], d[0] * o.n[1] - d[1] * o.n[0]};
                const float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
                for (float& e : s) e = sl > 1e-3f ? e / sl : 0.0f;
                for (int c = 0; c < 4; c++) {
                    const float *const way = c < 2 ? s : o.n, *const face = c < 2 ? o.n : s;
                    const float sign = c % 2 == 0 ? -wide : wide;
                    Point p{};
                    for (int e = 0; e < 3; e++) p.p[e] = o.p[e] + way[e] * sign, p.n[e] = static_cast<std::int8_t>(std::lround(127 * std::clamp(face[e], -1.0f, 1.0f)));
                    p.uv[0] = p.uv[1] = 0.5f;
                    std::copy(o.slot, o.slot + 4, p.slot), std::copy(o.weight, o.weight + 4, p.weight);
                    out.push_back(p);
                }
            }
        }
    }
}
inline std::vector<std::uint16_t> corners() {  // both faces: seen from in front and from behind
    std::vector<std::uint16_t> c;
    c.reserve(static_cast<std::size_t>(kCorners));
    for (int t = 0; t < 2 * kThreads; t++) {
        for (int q = 0; q + 1 < kN; q++) {
            for (int band = 0; band < 2; band++) {
                const int a = (t * kN + q) * 4 + band * 2, b = a + 1, d = a + 4, e = a + 5;
                for (const int k : {a, b, e, a, e, d, a, e, b, a, d, e}) c.push_back(static_cast<std::uint16_t>(k));
            }
        }
    }
    return c;
}

}  // namespace tvr::glx::wings
