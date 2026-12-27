// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 79): what the powers look like, modelled here: a net of web thrown over somebody, web wound round him, the
// ring of a super jump. White: the frame tints each (his webs' colour, his fight colours). Metres; a flat one faces +z.
#include <cmath>
#include <vector>

#include "vr/prop_shapes.h"

namespace tvr::powers_model {

using shapes::P2;
using shapes::P3;
using shapes::Paint;

inline constexpr float kPi = 3.14159265f;
inline constexpr Paint kSilk{0.93f, 0.94f, 0.95f, 0.35f, 0.10f};

inline float dice(int k) {  // 0..1, the same for the same k
    unsigned s = static_cast<unsigned>(k) * 2654435761u + 0x9e3779b9u;
    s ^= s >> 15, s *= 0x85ebca6bu, s ^= s >> 13;
    return static_cast<float>(s & 0xffffu) / 65535.0f;
}

// The net: 1 m across, bent round what it lies on (its middle nearest to him who threw it), its spokes and sagging rings threads.
inline PropMesh net(int kind = 0) {
    PropMesh m;
    constexpr int kSpokes = 9;
    const auto on = [](float a, float r) { return P3{r * std::cos(a), r * std::sin(a), -0.55f * r * r}; };
    float at[kSpokes], out[kSpokes];
    for (int i = 0; i < kSpokes; i++) {
        at[i] = 2 * kPi * (static_cast<float>(i) + 0.55f * (dice(100 * kind + i) - 0.5f)) / kSpokes;
        out[i] = 0.36f + 0.14f * dice(100 * kind + 20 + i);
        std::vector<P3> path;
        for (int k = 0; k <= 5; k++) path.push_back(on(at[i], 0.01f + (out[i] - 0.01f) * static_cast<float>(k) / 5));
        shapes::bar(m, path, 0.0075f, 0.0045f, 5, true, kSilk);
        shapes::bar(m, {on(at[i], out[i] - 0.012f), on(at[i], out[i] + 0.006f)}, 0.019f, 0.006f, 6, true, kSilk);  // (where it sticks)
    }
    for (int ring = 0; ring < 4; ring++) {
        const float share = 0.22f + 0.21f * static_cast<float>(ring);
        for (int i = 0; i < kSpokes; i++) {
            const int j = (i + 1) % kSpokes;
            const float a = at[i], b = at[j] + (j == 0 ? 2 * kPi : 0.0f), ra = out[i] * share, rb = out[j] * share;
            std::vector<P3> path;
            for (int k = 0; k <= 4; k++) {
                const float t = static_cast<float>(k) / 4;
                path.push_back(on(a + (b - a) * t, (ra + (rb - ra) * t) * (1.0f - 0.30f * std::sin(kPi * t) * (0.7f + 0.6f * dice(200 + 9 * ring + i)))));
            }
            shapes::bar(m, path, 0.0055f, 0.0035f, 4, false, kSilk);
        }
    }
    shapes::bar(m, {{0, 0, -0.012f}, {0, 0, 0.006f}}, 0.030f, 0.030f, 10, true, kSilk);
    return m;
}

// Web wound round a body: z 0 at his hips, 1 at his neck (to be stretched), x to his side, y ahead; metres across.
inline PropMesh wound() {
    PropMesh m;
    for (int turn = 0; turn < 9; turn++) {
        const float z = 0.02f + 0.115f * static_cast<float>(turn), tilt = 0.10f * (dice(300 + turn) - 0.5f) * 2, tilt2 = 0.10f * (dice(320 + turn) - 0.5f) * 2;
        const float wide = 0.205f + 0.045f * std::sin(kPi * z) + 0.02f * z, deep = 0.155f + 0.02f * z;
        std::vector<P3> path;
        for (int k = 0; k <= 20; k++) {
            const float a = 2 * kPi * static_cast<float>(k) / 20;
            path.push_back({wide * std::cos(a), deep * std::sin(a), z + tilt * std::cos(a) + tilt2 * std::sin(a)});
        }
        shapes::bar(m, path, 0.016f, 0.005f, 5, false, kSilk, {0, 0, 1});
    }
    for (int k = 0; k < 7; k++) {  // threads across them
        const float a = 2 * kPi * dice(340 + k), b = a + 1.4f * (dice(350 + k) - 0.5f);
        std::vector<P3> path;
        for (int i = 0; i <= 6; i++) {
            const float t = static_cast<float>(i) / 6, w = a + (b - a) * t;
            path.push_back({0.243f * std::cos(w), 0.180f * std::sin(w), 0.04f + 0.90f * t});
        }
        shapes::bar(m, path, 0.0055f, 0.0045f, 4, false, kSilk);
    }
    return m;
}

// A stroke of lightning: along +z from 0 to 1 (to be stretched), jagged, one short fork; across in metres.
inline PropMesh bolt(int kind) {
    PropMesh m;
    const Paint p{1, 1, 1, 0, 1};
    std::vector<P3> path;
    constexpr int kParts = 9;
    for (int k = 0; k <= kParts; k++) {
        const float t = static_cast<float>(k) / kParts, wide = 0.16f * std::sin(kPi * t);
        path.push_back({wide * (2 * dice(500 + 40 * kind + k) - 1), wide * (2 * dice(520 + 40 * kind + k) - 1), t});
    }
    shapes::bar(m, path, 0.012f, 0.012f, 4, false, p);
    const P3 b = path[3 + kind % 4];
    const float a = 2 * kPi * dice(700 + kind);
    shapes::bar(m, {b, {b.x + 0.09f * std::cos(a), b.y + 0.09f * std::sin(a), b.z + 0.10f}, {b.x + 0.12f * std::cos(a + 0.8f), b.y + 0.12f * std::sin(a + 0.8f), b.z + 0.19f}}, 0.007f, 0.007f, 4, false, p);
    return m;
}

// One piece of a tendril: along +z from 0 to 1 (to be stretched), a thick one and two thinner wound round it once, so that pieces join.
inline PropMesh vine() {
    PropMesh m;
    const Paint wet{1, 1, 1, 0.95f, 0.03f};
    constexpr int kParts = 16;
    std::vector<P3> mid;
    for (int k = 0; k <= kParts; k++) mid.push_back({0, 0, static_cast<float>(k) / kParts});
    shapes::bar(m, mid, 0.011f, 0.011f, 8, false, wet);
    for (int s = 0; s < 3; s++) {
        std::vector<P3> path;
        for (int k = 0; k <= kParts; k++) {
            const float t = static_cast<float>(k) / kParts, a = 2 * kPi * (t * (s == 2 ? -1.0f : 1.0f) + 0.37f * static_cast<float>(s)), r = 0.0125f + 0.003f * std::sin(2 * kPi * t * 2 + static_cast<float>(s));
            path.push_back({r * std::cos(a), r * std::sin(a), t});
        }
        shapes::bar(m, path, s == 2 ? 0.0045f : 0.0075f, s == 2 ? 0.0045f : 0.0075f, 6, false, wet);
    }
    return m;
}
// ... a short feeler at the wrist: out along +z, curling to +x, thin at its end.
inline PropMesh feeler() {
    PropMesh m;
    const Paint wet{1, 1, 1, 0.95f, 0.03f};
    P3 was{0.018f, 0, -0.03f};
    for (int k = 1; k <= 9; k++) {
        const float t = static_cast<float>(k) / 9, a = 2.6f * t * t;
        const P3 at{0.020f + 0.032f * t + 0.030f * (1 - std::cos(a)), 0.010f * std::sin(3 * t), -0.03f + 0.085f * t + 0.020f * std::sin(a)};
        shapes::bar(m, {was, at}, 0.0072f * (1.08f - t), 0.0072f * (1.08f - t), 6, true, wet);
        was = at;
    }
    return m;
}
// Metal struck in: a dark star of creases round a hollow, 1 m across, flat, faces +z.
inline PropMesh dent() {
    PropMesh m;
    const Paint dark{0.045f, 0.045f, 0.05f, 0.5f, 0}, bare{0.62f, 0.63f, 0.66f, 0.9f, 0};
    std::vector<P3> hollow;
    for (int i = 0; i < 14; i++) {
        const float a = 2 * kPi * static_cast<float>(i) / 14, r = 0.13f + 0.05f * dice(800 + i);
        hollow.push_back({r * std::cos(a), r * std::sin(a), 0.004f});
    }
    for (int i = 0; i < 14; i++) shapes::face(m, {{0, 0, -0.010f}, hollow[static_cast<std::size_t>(i)], hollow[static_cast<std::size_t>((i + 1) % 14)]}, dark);
    for (int i = 0; i < 11; i++) {
        const float a = 2 * kPi * (static_cast<float>(i) + 0.6f * dice(820 + i)) / 11, len = 0.26f + 0.24f * dice(840 + i), bend = a + 0.5f * (dice(860 + i) - 0.5f), w = 0.016f + 0.012f * dice(880 + i);
        const P3 root{0.10f * std::cos(a), 0.10f * std::sin(a), 0.005f}, tip{len * std::cos(bend), len * std::sin(bend), 0.003f};
        const float s = -std::sin(a) * w, c = std::cos(a) * w;
        shapes::face(m, {{root.x - s, root.y - c, root.z}, {root.x + s, root.y + c, root.z}, tip}, dark);
        shapes::face(m, {{root.x + s, root.y + c, root.z}, {root.x + 1.5f * s, root.y + 1.5f * c, root.z + 0.012f}, tip}, bare);
    }
    return m;
}

// A comic's burst, 1 m across, flat, faces +z: 0 its ink edge and its white heart, 1 the ring between them in his colour.
inline PropMesh burst(int part) {
    PropMesh m;
    const Paint ink{0.02f, 0.02f, 0.03f, 0, 0}, white{1, 1, 1, 0, 0.45f};
    const auto star = [&](float out, float in, float z, const Paint& p) {
        constexpr int kSpikes = 11;
        P3 rim[2 * kSpikes];
        for (int i = 0; i < 2 * kSpikes; i++) {
            const float a = 2 * kPi * (static_cast<float>(i) + ((i & 1) == 0 ? 0.5f * (dice(930 + i) - 0.5f) : 0)) / (2 * kSpikes), r = (i & 1) == 0 ? out * (0.72f + 0.28f * dice(960 + i)) : in;
            rim[i] = {r * std::cos(a), r * std::sin(a), z};
        }
        for (int i = 0; i < 2 * kSpikes; i++) shapes::face(m, {{0, 0, z}, rim[i], rim[(i + 1) % (2 * kSpikes)]}, p);
    };
    if (part == 0) star(0.50f, 0.27f, 0, ink), star(0.25f, 0.12f, 0.016f, white);
    else star(0.42f, 0.215f, 0.008f, white);
    return m;
}
// Streaks behind a fast hand: along +z from 0 to 1, a few blades that end in points, ink at the side of each.
inline PropMesh streak() {
    PropMesh m;
    const Paint ink{0.02f, 0.02f, 0.03f, 0, 0}, light{1, 1, 1, 0, 0.45f};
    for (int i = 0; i < 5; i++) {
        const float a = 2 * kPi * static_cast<float>(i) / 5 + 0.4f, r = 0.022f + 0.022f * dice(990 + i), x = r * std::cos(a), y = r * std::sin(a), len = 0.55f + 0.45f * dice(1000 + i), from = 0.12f * dice(1010 + i);
        shapes::bar(m, {{x, y, from}, {x, y, from + 0.3f * (len - from)}}, 0.0042f, 0.0042f, 5, true, light);
        shapes::bar(m, {{x, y, from + 0.3f * (len - from)}, {x, y, from + 0.7f * (len - from)}}, 0.0028f, 0.0028f, 5, true, light);
        shapes::bar(m, {{x, y, from + 0.7f * (len - from)}, {x, y, len}}, 0.0014f, 0.0014f, 4, true, light);
        shapes::bar(m, {{x * 1.22f, y * 1.22f, from}, {x * 1.22f, y * 1.22f, 0.8f * len}}, 0.0016f, 0.0016f, 4, true, ink);
    }
    return m;
}

// The marks of claws, 1 m along +x, flat, facing +z: four bent blades side by side, thin at both ends.
inline PropMesh claws() {
    PropMesh m;
    const Paint light{1, 1, 1, 0, 1};
    constexpr int kSteps = 12;
    for (int c = 0; c < 4; c++) {
        const float y = 0.115f * (static_cast<float>(c) - 1.5f), from = -0.5f + 0.06f * dice(1100 + c), to = 0.5f - 0.10f * dice(1110 + c);
        P3 top[kSteps + 1], low[kSteps + 1];
        for (int i = 0; i <= kSteps; i++) {
            const float t = static_cast<float>(i) / kSteps, x = from + (to - from) * t, bend = 0.10f * (1 - 4 * (t - 0.5f) * (t - 0.5f)), wide = 0.020f * std::sin(kPi * t);
            top[i] = {x, y + bend + wide, 0}, low[i] = {x, y + bend - wide, 0};
        }
        for (int i = 0; i < kSteps; i++) shapes::face(m, {top[i], low[i], low[i + 1]}, light), shapes::face(m, {top[i], low[i + 1], top[i + 1]}, light);
    }
    return m;
}
// A web's thread along +z from 0 to 1.
inline PropMesh thread() {
    PropMesh m;
    shapes::bar(m, {{0, 0, 0}, {0, 0, 1}}, 0.004f, 0.004f, 6, true, Paint{1, 1, 1, 0.6f, 0.12f});
    return m;
}

// The ring a super jump leaves on the ground: flat, 1 m across, faces up (+z).
inline PropMesh ring() {
    PropMesh m;
    const Paint p{1, 1, 1, 0, 0.85f};
    constexpr int kParts = 40;
    for (int i = 0; i < kParts; i++) {
        const float a = 2 * kPi * static_cast<float>(i) / kParts, b = 2 * kPi * static_cast<float>(i + 1) / kParts;
        const float in = 0.40f + 0.05f * dice(400 + i / 2), out = 0.50f;
        shapes::face(m, {{in * std::cos(a), in * std::sin(a), 0}, {out * std::cos(a), out * std::sin(a), 0}, {out * std::cos(b), out * std::sin(b), 0}, {in * std::cos(b), in * std::sin(b), 0}}, p);
    }
    return m;
}

}  // namespace tvr::powers_model
