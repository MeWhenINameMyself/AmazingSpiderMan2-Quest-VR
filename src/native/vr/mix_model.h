// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 89b): what the hands' powers look like, modelled here (nobody else's pictures): a ball of light, a ring of
// signs, a round shield to throw, a rocket, a beam's core, a puff of flame or frost. The lights are white: the frame tints each. Metres.
#include <cmath>
#include <vector>

#include "vr/powers_model.h"

namespace tvr::mix_model {

using powers_model::dice;
using powers_model::kPi;
using shapes::P3;
using shapes::Paint;

// The lights are soft (props.cpp: a shine under 0 is how soon a light goes out toward its edge): their skins turn like a ball's or a bar's.
inline void round_off(PropMesh& m, size_t from, float z, const P3& c = {0, 0, 0}) {
    for (size_t i = from; i < m.v.size(); i++) {
        const float* q = m.v[i].pos;
        const P3 n = shapes::unit({q[0] - c.x, q[1] - c.y, z * (q[2] - c.z)});
        m.v[i].nrm[0] = n.x, m.v[i].nrm[1] = n.y, m.v[i].nrm[2] = n.z;
    }
}
// A ball round `c`, radius `r`, its skin uneven by `rough` (a puff).
inline void ball(PropMesh& m, float r, int round, int rows, float rough, int seed, const Paint& p, const P3& c = {0, 0, 0}) {
    const size_t from = m.v.size();
    const auto at = [&](int i, int k) {
        const float a = 2 * kPi * static_cast<float>(i % round) / static_cast<float>(round), e = kPi * (static_cast<float>(k) / static_cast<float>(rows) - 0.5f);
        const float s = r * (1 + (k == 0 || k == rows ? 0.0f : rough * (dice(seed + 31 * k + i % round) - 0.5f)));
        return P3{c.x + s * std::cos(e) * std::cos(a), c.y + s * std::cos(e) * std::sin(a), c.z + s * std::sin(e)};
    };
    for (int k = 0; k < rows; k++) {
        for (int i = 0; i < round; i++) {
            if (k == 0) shapes::face(m, {at(0, 0), at(i + 1, 1), at(i, 1)}, p);
            else if (k == rows - 1) shapes::face(m, {at(i, k), at(i + 1, k), at(0, rows)}, p);
            else shapes::face(m, {at(i, k), at(i + 1, k), at(i + 1, k + 1), at(i, k + 1)}, p);
        }
    }
    if (p.glow > 0) round_off(m, from, 1, c);
}
inline PropMesh orb() {  // 1 m through: a dense heart in a thin shell
    PropMesh m;
    ball(m, 0.24f, 16, 10, 0, 0, Paint{1, 1, 1, -0.45f, 1.45f});
    ball(m, 0.50f, 20, 12, 0.05f, 700, Paint{0.60f, 0.60f, 0.60f, -1.0f, 1.0f});
    return m;
}
inline PropMesh puff(int kind) {  // about 1 m through: four soft billows, one behind the other along +z
    PropMesh m;
    const int s = 900 + 97 * kind;
    for (int k = 0; k < 4; k++) {
        const P3 c{0.30f * (dice(s + 70 + k) - 0.5f), 0.30f * (dice(s + 80 + k) - 0.5f), 0.20f * (static_cast<float>(k) - 1.5f)};
        ball(m, 0.24f + 0.10f * dice(s + 90 + k), 12, 8, 0.12f, s + 11 * k, Paint{0.75f, 0.75f, 0.75f, -1.0f, 0.60f}, c);
    }
    ball(m, 0.22f, 12, 8, 0.10f, s + 60, Paint{0.95f, 0.95f, 0.95f, -1.0f, 0.60f});
    return m;
}
inline PropMesh beam() {  // from 0 to 1 along +z, 1 m across: a hard core in a soft coat
    PropMesh m;
    const auto tube = [&](float r, const Paint& p) {
        constexpr int kRound = 14;
        const size_t from = m.v.size();
        for (int i = 0; i < kRound; i++) {
            const float a = 2 * kPi * static_cast<float>(i) / kRound, b = 2 * kPi * static_cast<float>(i + 1) / kRound;
            shapes::face(m, {{r * std::cos(a), r * std::sin(a), 0}, {r * std::cos(b), r * std::sin(b), 0}, {r * std::cos(b), r * std::sin(b), 1}, {r * std::cos(a), r * std::sin(a), 1}}, p);
        }
        round_off(m, from, 0);
    };
    tube(0.20f, Paint{1, 1, 1, -0.35f, 1.40f}), tube(0.50f, Paint{0.60f, 0.60f, 0.60f, -0.9f, 0.90f});
    return m;
}
// A ring of signs, 1 m across, faces +z: two rims, a seven-pointed star between them, small strokes round it.
inline PropMesh signs() {
    PropMesh m;
    const Paint p{1, 1, 1, 0, 0.90f};
    const auto on = [](float a, float r) { return P3{r * std::cos(a), r * std::sin(a), 0}; };
    for (const float r : {0.49f, 0.41f, 0.20f}) {
        std::vector<P3> path;
        for (int i = 0; i <= 36; i++) path.push_back(on(2 * kPi * static_cast<float>(i) / 36, r));
        shapes::bar(m, path, 0.007f, 0.007f, 4, false, p);
    }
    for (int i = 0; i < 7; i++) shapes::bar(m, {on(2 * kPi * static_cast<float>(i) / 7, 0.41f), on(2 * kPi * static_cast<float>(i + 3) / 7, 0.41f)}, 0.006f, 0.006f, 4, false, p);
    for (int i = 0; i < 24; i++) {
        const float a = 2 * kPi * (static_cast<float>(i) + 0.4f * dice(1200 + i)) / 24;
        shapes::bar(m, {on(a, 0.43f), on(a + 0.05f * (dice(1230 + i) - 0.5f), 0.47f)}, 0.009f, 0.006f, 4, true, p);
    }
    return m;
}
constexpr float kDiscHigh = 0.11f;  // m from its middle up to the forearm that bears it: he looks over its rim
// A round shield of steel, 0.60 m across, thrown flat: bowed toward +z, a dark band, a bright rim, a plain boss in its middle.
// Captain America's own (`star`): the same size and straps, evenly bowed: red, white and red rings round a white star on blue.
inline PropMesh disc(bool star = false) {
    PropMesh m;
    const Paint steel{0.70f, 0.72f, 0.75f, 0.65f, 0}, dark{0.10f, 0.13f, 0.22f, 0.55f, 0}, back{0.44f, 0.44f, 0.46f, 0.35f, 0}, leather{0.30f, 0.19f, 0.11f, 0.10f, 0};
    struct Rim { float r, z; const Paint* p; };
    const Rim rim[] = {{0.000f, 0.070f, &steel}, {0.055f, 0.068f, &steel}, {0.060f, 0.060f, &dark}, {0.150f, 0.050f, &dark}, {0.156f, 0.049f, &steel}, {0.235f, 0.028f, &steel},
                       {0.240f, 0.026f, &dark}, {0.286f, 0.010f, &steel}, {0.298f, 0.004f, &steel}, {0.300f, -0.002f, &steel}, {0.292f, -0.006f, &back}, {0.150f, 0.030f, &back}, {0.000f, 0.046f, &back}};
    const Paint red{0.62f, 0.05f, 0.07f, 0.60f, 0}, white{0.82f, 0.83f, 0.85f, 0.60f, 0}, blue{0.06f, 0.16f, 0.46f, 0.60f, 0};
    const auto bow = [](float r) { return 0.004f + 0.066f * (1 - (r / 0.300f) * (r / 0.300f)); };
    const Rim own[] = {{0.000f, bow(0), &blue}, {0.040f, bow(0.040f), &blue}, {0.080f, bow(0.080f), &blue}, {0.120f, bow(0.120f), &blue}, {0.150f, bow(0.150f), &red}, {0.180f, bow(0.180f), &red},
                       {0.210f, bow(0.210f), &white}, {0.240f, bow(0.240f), &white}, {0.270f, bow(0.270f), &red}, {0.298f, bow(0.298f), &red}, {0.300f, -0.002f, &steel}, {0.292f, -0.006f, &back}, {0.150f, 0.030f, &back}, {0.000f, 0.046f, &back}};
    constexpr int kRound = 56;
    const Rim* const shape = star ? own : rim;
    const int rims = static_cast<int>(star ? sizeof own / sizeof own[0] : sizeof rim / sizeof rim[0]);
    for (int k = 0; k + 1 < rims; k++) {
        for (int i = 0; i < kRound; i++) {
            const float a = 2 * kPi * static_cast<float>(i) / kRound, b = 2 * kPi * static_cast<float>(i + 1) / kRound;
            const auto on = [&](const Rim& q, float t) { return P3{q.r * std::cos(t), q.r * std::sin(t), q.z}; };
            const Rim &in = shape[k], &out = shape[k + 1];
            if (in.r < 1e-4f) shapes::face(m, {on(in, 0), on(out, a), on(out, b)}, *out.p);
            else if (out.r < 1e-4f) shapes::face(m, {on(in, a), on(out, 0), on(in, b)}, *out.p);
            else shapes::face(m, {on(in, a), on(out, a), on(out, b), on(in, b)}, *out.p);
        }
    }
    for (int i = 0; star && i < 10; i++) {  // the star, one point up (toward the forearm that bears it), a hair over the bowed blue all the way out
        const auto tip = [&](int n, float part) { const float r = part * (n % 2 == 0 ? 0.114f : 0.0436f), a = kPi * (0.5f + 0.2f * static_cast<float>(n)); return P3{r * std::cos(a), r * std::sin(a), bow(r) + 0.0022f}; };
        for (int k = 0; k < 4; k++) {
            const float in = 0.25f * static_cast<float>(k), out = in + 0.25f;
            if (k == 0) shapes::face(m, {tip(i, 0), tip(i, out), tip(i + 1, out)}, white);
            else shapes::face(m, {tip(i, in), tip(i, out), tip(i + 1, out), tip(i + 1, in)}, white);
        }
    }
    for (const float x : {-0.075f, 0.055f}) {  // two straps over his forearm, which lies along x, kDiscHigh over its middle
        shapes::bar(m, {{x, kDiscHigh - 0.062f, 0.036f}, {x, kDiscHigh - 0.050f, -0.050f}, {x, kDiscHigh - 0.022f, -0.066f}, {x, kDiscHigh + 0.022f, -0.066f}, {x, kDiscHigh + 0.050f, -0.050f}, {x, kDiscHigh + 0.062f, 0.026f}},
                    0.032f, 0.005f, 6, false, leather, {1, 0, 0});
    }
    return m;
}
inline PropMesh rocket() {  // 0.22 m, its nose at +z
    PropMesh m;
    const Paint body{0.62f, 0.10f, 0.09f, 0.50f, 0}, nose{0.80f, 0.66f, 0.26f, 0.60f, 0}, tail{0.16f, 0.16f, 0.17f, 0.40f, 0};
    shapes::bar(m, {{0, 0, -0.10f}, {0, 0, 0.05f}}, 0.034f, 0.034f, 10, true, body);
    ball(m, 0.017f, 10, 6, 0, 0, tail);
    for (int k = 0; k < 4; k++) {
        const float r0 = 0.017f * std::cos(0.38f * static_cast<float>(k)), r1 = 0.017f * std::cos(0.38f * static_cast<float>(k + 1)), z0 = 0.05f + 0.014f * static_cast<float>(k), z1 = z0 + 0.014f;
        for (int i = 0; i < 10; i++) {
            const float a = 2 * kPi * static_cast<float>(i) / 10, b = 2 * kPi * static_cast<float>(i + 1) / 10;
            shapes::face(m, {{r0 * std::cos(a), r0 * std::sin(a), z0}, {r0 * std::cos(b), r0 * std::sin(b), z0}, {r1 * std::cos(b), r1 * std::sin(b), z1}, {r1 * std::cos(a), r1 * std::sin(a), z1}}, nose);
        }
    }
    for (int i = 0; i < 4; i++) {
        const float a = kPi * (0.25f + 0.5f * static_cast<float>(i)), c = std::cos(a), s = std::sin(a);
        shapes::bar(m, {{0.017f * c, 0.017f * s, -0.085f}, {0.040f * c, 0.040f * s, -0.105f}}, 0.004f, 0.030f, 4, true, tail, {-s, c, 0});
    }
    return m;
}

// A ring of driven air, 1 m across, faces +z: one soft band, thin outside, torn inside (nothing hard to its edge).
inline PropMesh air() {
    PropMesh m;
    constexpr int kParts = 48;
    const float r[4] = {0.500f, 0.465f, 0.430f, 0.330f}, z[4] = {-0.030f, 0.0f, 0.004f, -0.020f}, lit[4] = {0, 1, 0.75f, 0};  // (dark at both its edges)
    for (int k = 0; k < 3; k++) {
        const size_t from = m.v.size();
        for (int i = 0; i < kParts; i++) {
            const float a = 2 * kPi * static_cast<float>(i) / kParts, b = 2 * kPi * static_cast<float>(i + 1) / kParts;
            const auto on = [&](int j, float t, int seed) { const float s = r[j] - (j == 3 ? 0.09f * dice(1700 + seed % kParts) : 0.0f); return P3{s * std::cos(t), s * std::sin(t), z[j]}; };
            shapes::face(m, {on(k, a, i), on(k, b, i + 1), on(k + 1, b, i + 1), on(k + 1, a, i)}, Paint{1, 1, 1, 0, 0.80f});
        }
        for (size_t i = from; i < m.v.size(); i++) for (float& c : m.v[i].rgb) c = lit[(i - from) % 4 < 2 ? k : k + 1];
    }
    return m;
}
// The stretched arm: from 0 to 1 along +z, closed where it comes out of his fist, 0.075 m across, thinner on the way; and the fist at its end (it points along +z).
inline PropMesh limb() {
    PropMesh m;
    const Paint p{0.80f, 0.80f, 0.80f, 0.20f, 0}, seam{0.62f, 0.62f, 0.62f, 0.20f, 0};
    constexpr int kRound = 14, kRows = 16;
    const auto row = [](int k) { return k <= 1 ? 0.006f * static_cast<float>(k) : static_cast<float>(k - 1) / (kRows - 1); };
    const auto thick = [](float t) { return t <= 0 ? 0.004f : 0.0375f - 0.013f * std::sin(kPi * t) * (1 - 0.35f * t) - 0.003f * t; };
    for (int k = 0; k < kRows; k++) {
        const float z0 = row(k), z1 = row(k + 1), r0 = thick(z0), r1 = thick(z1);
        for (int i = 0; i < kRound; i++) {
            const float a = 2 * kPi * static_cast<float>(i) / kRound, b = 2 * kPi * static_cast<float>(i + 1) / kRound;
            shapes::face(m, {{r0 * std::cos(a), r0 * std::sin(a), z0}, {r0 * std::cos(b), r0 * std::sin(b), z0}, {r1 * std::cos(b), r1 * std::sin(b), z1}, {r1 * std::cos(a), r1 * std::sin(a), z1}}, k % 4 == 3 ? seam : p);
        }
    }
    return m;
}
inline PropMesh fist() {  // 0.11 m: a palm's block with four knuckles before it and the thumb across them
    PropMesh m;
    const Paint p{0.80f, 0.80f, 0.80f, 0.20f, 0}, knuckle{0.70f, 0.70f, 0.70f, 0.20f, 0};
    shapes::bar(m, {{0, 0, -0.045f}, {0, 0, -0.02f}, {0, 0, 0.045f}}, 0.088f, 0.066f, 12, true, p, {0, 1, 0});
    for (int i = 0; i < 4; i++) {
        const float x = -0.033f + 0.022f * static_cast<float>(i);
        shapes::bar(m, {{x, 0.026f, 0.030f}, {x, 0.022f, 0.056f}, {x, -0.004f, 0.060f}, {x, -0.024f, 0.044f}}, 0.023f, 0.023f, 8, true, knuckle, {1, 0, 0});
    }
    shapes::bar(m, {{-0.046f, 0.0f, 0.010f}, {-0.036f, -0.022f, 0.052f}, {0.006f, -0.026f, 0.060f}}, 0.022f, 0.022f, 8, true, p, {0, 1, 0});
    return m;
}

}  // namespace tvr::mix_model
