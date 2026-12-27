// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 80): the Green Goblin's pumpkin bomb, made in code (metres, 15 cm across, y up): a dark orange metal pumpkin with ribs, its
// eyes and grin alight, a stalk with the fuse.
#pragma once

#include <cmath>

#include "vr/prop_shapes.h"

namespace tvr::bomb_model {

inline PropMesh pumpkin() {
    using shapes::P3;
    using shapes::Paint;
    PropMesh m;
    constexpr int kRound = 40, kUp = 16;  // ten ribs
    constexpr float kR = 0.075f, kTurn = 6.2831853f, kHalf = 3.14159265f;
    const auto on = [&](int i, float b, float out) {
        const float a = kTurn * static_cast<float>(i) / kRound, rib = 0.915f + 0.085f * std::sqrt(std::fabs(std::sin(a * 5.0f)));
        const float deep = 0.14f * std::exp(-10.0f * std::sin(b)), r = kR * std::sin(b) * (1 + (rib - 1) * std::sin(b)) * out;
        return P3{r * std::cos(a), kR * 0.86f * std::cos(b) * (1 - deep) * out, r * std::sin(a)};
    };
    for (int j = 0; j < kUp; j++) {
        for (int i = 0; i < kRound; i++) {
            const float b0 = kHalf * static_cast<float>(j) / kUp, b1 = kHalf * static_cast<float>(j + 1) / kUp;
            const P3 a = on(i, b0, 1), b = on(i + 1, b0, 1), c = on(i + 1, b1, 1), d = on(i, b1, 1);
            const float k = i % 4 == 0 || i % 4 == 3 ? 0.62f : 1.0f;  // (the grooves are darker)
            const Paint skin{0.66f * k, 0.21f * k, 0.03f * k, 0.6f};
            if (j > 0) shapes::face(m, {a, b, c}, skin);
            if (j + 1 < kUp) shapes::face(m, {a, c, d}, skin);
        }
    }
    // Its face, on the -z side, cut out and alight: strips over the skin. `at` degrees from its middle, tops and bottoms in degrees from the
    // stalk down. A dark rim under them.
    const auto over = [&](float at, float b, float out) {  // (between two of the skin's edges, straight, as the skin is)
        const float i = kRound * (0.75f + at / 360.0f), f = i - std::floor(i);
        const P3 p = on(static_cast<int>(std::floor(i)), b / 180 * kHalf, out), q = on(static_cast<int>(std::floor(i)) + 1, b / 180 * kHalf, out);
        return P3{p.x + (q.x - p.x) * f, p.y + (q.y - p.y) * f, p.z + (q.z - p.z) * f};
    };
    const auto cut = [&](float from, float to, auto&& top, auto&& low) {
        const int n = static_cast<int>((to - from) / 3.0f + 0.5f);
        for (int layer = 0; layer < 2; layer++) {
            const float w = layer == 0 ? 2.2f : 0.0f, out = layer == 0 ? 1.012f : 1.024f;
            const Paint ink = layer == 0 ? Paint{0.05f, 0.02f, 0.01f, 0.1f} : Paint{1.0f, 0.70f, 0.12f, 0.1f, 1.0f};
            for (int i = 0; i < n; i++) {
                const float u0 = from + (to - from) * static_cast<float>(i) / static_cast<float>(n), u1 = from + (to - from) * static_cast<float>(i + 1) / static_cast<float>(n);
                const float a0 = u0 - (i == 0 ? w : 0), a1 = u1 + (i + 1 == n ? w : 0), t0 = top(u0) - w, t1 = top(u1) - w, l0 = low(u0) + w, l1 = low(u1) + w;
                constexpr int kRows = 3;  // (it follows the curve downwards too)
                for (int k = 0; k < kRows; k++) {
                    const float s0 = static_cast<float>(k) / kRows, s1 = static_cast<float>(k + 1) / kRows;
                    const P3 a = over(a0, t0 + (l0 - t0) * s0, out), b = over(a1, t1 + (l1 - t1) * s0, out), c = over(a1, t1 + (l1 - t1) * s1, out), d = over(a0, t0 + (l0 - t0) * s1, out);
                    if (l1 - t1 > 0.05f) shapes::face(m, {a, b, c}, ink);
                    if (l0 - t0 > 0.05f) shapes::face(m, {a, c, d}, ink);
                }
            }
        }
    };
    const auto flat = [](float v) { return [v](float) { return v; }; };
    for (float side : {-1.0f, 1.0f}) {  // angry eyes: high outside, low inside
        const float from = side > 0 ? 12.0f : -39.0f, to = side > 0 ? 39.0f : -12.0f;
        cut(from, to, [&](float a) { return 76.0f - 22.0f * (std::fabs(a) - 12.0f) / 27.0f; }, flat(78.0f));
    }
    cut(-4.5f, 4.5f, [](float a) { return 84.0f + 1.6f * std::fabs(a); }, flat(91.5f));
    const auto tooth = [](float a) { return std::fabs(std::fmod(a + 540.0f, 18.0f) - 9.0f) / 9.0f; };  // 1 .. 0 .. 1 in 18 degrees
    cut(-54.0f, 54.0f, [&](float a) { return 103.0f - 0.0052f * a * a + 5.0f * tooth(a + 9.0f); }, [&](float a) { return 121.0f - 0.0098f * a * a - 7.0f * tooth(a); });
    shapes::bar(m, {{0, 0.052f, 0}, {0.002f, 0.070f, 0}, {0.008f, 0.082f, 0.002f}, {0.018f, 0.090f, 0.004f}}, 0.009f, 0.009f, 10, true, Paint{0.13f, 0.15f, 0.08f, 0.35f});
    shapes::bar(m, {{0.017f, 0.0893f, 0.0038f}, {0.021f, 0.0922f, 0.0046f}}, 0.006f, 0.006f, 10, true, Paint{1.0f, 0.30f, 0.12f, 0, 1.0f});
    return m;
}

// The glider's nine jets (measured on its model, cm: x his left, y back, z up; how wide) and its two guns' mouths.
struct Jet { float x, y, z, r; };
constexpr Jet kJets[9] = {{0, 40.8f, -25.2f, 2.8f},      {7.9f, 49.2f, -2.2f, 2.4f},    {-7.9f, 49.2f, -2.2f, 2.4f},  {45.6f, 37.2f, -11.0f, 2.7f}, {-45.6f, 37.2f, -11.0f, 2.7f},
                          {72.4f, 55.2f, -16.0f, 2.6f}, {-72.4f, 55.2f, -16.0f, 2.6f}, {79.6f, 42.3f, -14.7f, 2.3f}, {-79.6f, 42.3f, -14.7f, 2.3f}};
constexpr Jet kMuzzle[2] = {{35.3f, -82.2f, -17.5f, 1.0f}, {-35.3f, -82.2f, -17.5f, 1.0f}};  // left, right

// A jet's flame along -z, 1 long and 1 wide (radius) at its mouth: white blue inside, orange outside. Light: added to the picture.
inline PropMesh jet() {
    using shapes::P3;
    using shapes::Paint;
    PropMesh m;
    constexpr int kRound = 12, kLong = 7;
    const auto cone = [&](float wide, float far, const Paint& mouth, const Paint& tail) {  // (each ring a little paler: it has no end one sees)
        const auto r = [&](float s) { return wide * (1 - s) * (1 + 0.9f * s); };
        for (int k = 0; k < kLong; k++) {
            const float s0 = static_cast<float>(k) / kLong, s1 = static_cast<float>(k + 1) / kLong, t = s0, fade = (1 - s0) * (1 - s0);
            const Paint ink{mouth.r + (tail.r - mouth.r) * t, mouth.g + (tail.g - mouth.g) * t, mouth.b + (tail.b - mouth.b) * t, 0, mouth.glow * fade};
            for (int i = 0; i < kRound; i++) {
                const float a = 6.2831853f * static_cast<float>(i) / kRound, b = 6.2831853f * static_cast<float>(i + 1) / kRound;
                const P3 p{r(s0) * std::cos(a), r(s0) * std::sin(a), -far * s0}, q{r(s0) * std::cos(b), r(s0) * std::sin(b), -far * s0};
                const P3 u{r(s1) * std::cos(a), r(s1) * std::sin(a), -far * s1}, v{r(s1) * std::cos(b), r(s1) * std::sin(b), -far * s1};
                shapes::face(m, {p, u, q}, ink);
                if (k + 1 < kLong) shapes::face(m, {q, u, v}, ink);
            }
        }
    };
    cone(1.0f, 1.0f, {1.0f, 0.50f, 0.14f, 0, 0.45f}, {0.80f, 0.20f, 0.03f, 0, 0});
    cone(0.62f, 0.55f, {0.62f, 0.84f, 1.0f, 0, 0.9f}, {1.0f, 0.62f, 0.25f, 0, 0});
    return m;
}

}  // namespace tvr::bomb_model
