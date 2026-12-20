// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (the owner's items G and K: "make the menus look more VR proper, including the intro Marvel logo
// of the game, and the game's main menu"; the menus and loading "never freeze or go black"): the stage the game's 2D
// is shown on whenever the city is not drawn around him (its intro logos, title and main menu, the loading, the pause
// and the other menus, a cutscene on the screen, the big-screen view).
//
//  - The backdrop: a calm lit place all round (our own design: a dusk sky, a far city's skyline with a few lit windows
//    all round the horizon, faint stars, a dark floor), made once here as the six faces of a cube map and given to the
//    headset as its own layer (XR_KHR_composition_layer_cube). The headset's compositor draws it at the display's rate
//    for wherever the head looks, so a game step that takes seconds (the loading) never shows black or a frozen view:
//    only what the game draws waits for it (Meta's own advice for loading screens: compositor layers).
//  - The screen curved: the game's picture on a cylinder about the eyes (XR_KHR_composition_layer_cylinder), as wide and
//    as far as the flat one was (the arc's length the Big screen width, its radius the Big screen distance), and the
//    pointer meets it on the cylinder (curved_hit): the same u, v the game is touched at.
//  - The pause snapshot (the world as the menu came up, one picture per eye) fades into the backdrop at its edges
//    (snapshot_fade) instead of ending in black.
// Pure math (no GL, no OpenXR): tools/test_stage.py checks it on the PC (tests/stage_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "rig.h"

namespace quest {

// ---- the backdrop

inline constexpr int kBackdropFace = 768;  // a face's pixels (about 8.5 a degree: its edges and windows are soft anyway)

// The direction of texel (s, t) of cube face `face` (0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z; s, t in 0..1, t = 0 the first
// row given to the face), the OpenGL cube map's own convention (its major-axis table read backwards), unit length.
inline Vec3 cube_dir(int face, float s, float t) {
    const float a = 2.0f * s - 1.0f, b = 2.0f * t - 1.0f;
    Vec3 d{};
    switch (face) {
        case 0: d = Vec3{1.0f, -b, -a}; break;
        case 1: d = Vec3{-1.0f, -b, a}; break;
        case 2: d = Vec3{a, 1.0f, b}; break;
        case 3: d = Vec3{a, -1.0f, -b}; break;
        case 4: d = Vec3{a, -b, 1.0f}; break;
        default: d = Vec3{-a, -b, -1.0f}; break;
    }
    const float l = length(d);
    return d * (1.0f / l);
}

// A repeatable 0..1 number for a whole number.
inline float stage_hash(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return static_cast<float>(x & 0xffffffU) / 16777215.0f;
}

struct StageRgb {
    float r = 0, g = 0, b = 0;  // sRGB, 0..1
};
inline StageRgb stage_mix(StageRgb a, StageRgb b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

// The skyline's height (radians above the horizon) at `azimuth` (radians): blocks of buildings all round, a few towers.
inline constexpr int kSkylineBlocks = 260;
inline float skyline_height(float azimuth, int* block = nullptr) {
    float u = (azimuth + kPi) / kTwoPi;
    u -= std::floor(u);
    const int i = std::min(kSkylineBlocks - 1, static_cast<int>(u * kSkylineBlocks));
    if (block != nullptr) *block = i;
    const float h = stage_hash(static_cast<std::uint32_t>(i) * 2654435761U + 17U);
    float e = 0.012f + 0.050f * h * h;
    if (stage_hash(static_cast<std::uint32_t>(i) * 40503U + 7U) > 0.94f) e += 0.035f;  // a tower
    return e;
}

// The backdrop's colour seen along `d` (unit; y up).
inline StageRgb backdrop_color(Vec3 d, std::uint32_t seed = 0) {
    const float e = std::asin(std::clamp(d.y, -1.0f, 1.0f));  // elevation
    const float az = std::atan2(d.x, -d.z);
    const StageRgb zenith{0.035f, 0.060f, 0.135f}, high{0.075f, 0.110f, 0.250f}, horizon{0.215f, 0.170f, 0.345f},
        glow{0.430f, 0.290f, 0.380f}, haze{0.150f, 0.125f, 0.215f}, floor{0.045f, 0.055f, 0.085f},
        building{0.070f, 0.068f, 0.118f}, window{0.88f, 0.72f, 0.46f};
    StageRgb c;
    if (e >= 0.0f) {
        const float t = std::pow(std::clamp(e / (0.5f * kPi), 0.0f, 1.0f), 0.45f);
        c = t < 0.45f ? stage_mix(horizon, high, t / 0.45f) : stage_mix(high, zenith, (t - 0.45f) / 0.55f);
        const float g = std::exp(-e / 0.075f);  // the city's glow low in the sky
        c = stage_mix(c, glow, 0.65f * g);
        // the skyline, dark against the glow, with a few warm windows
        int block = 0;
        const float h = skyline_height(az, &block);
        if (e < h) {
            c = building;
            const int col = static_cast<int>(std::floor((az + kPi) / kTwoPi * 2400.0f));
            const int row = static_cast<int>(std::floor(e / 0.0045f));
            const float lit = stage_hash(static_cast<std::uint32_t>(col) * 73856093U ^
                                         static_cast<std::uint32_t>(row) * 19349663U ^ static_cast<std::uint32_t>(block));
            if (lit > 0.90f && row > 0) c = stage_mix(c, window, 0.35f + 0.4f * (lit - 0.90f) / 0.10f);
        } else if (e > 0.16f) {
            // faint stars (the seed is the texel's: one star a texel at most)
            const float s = stage_hash(seed * 2246822519U + 3266489917U);
            if (s > 0.9975f) {
                const float b = (0.25f + 0.35f * (s - 0.9975f) / 0.0025f) * std::clamp((e - 0.16f) / 0.2f, 0.0f, 1.0f);
                c = {c.r + b * 0.9f, c.g + b * 0.92f, c.b + b};
            }
        }
    } else {
        // the floor: the horizon's haze down into a dark ground, a little of the city's light on it
        c = stage_mix(haze, floor, 1.0f - std::exp(e / 0.07f));
        c = stage_mix(c, glow, 0.10f * std::exp(e / 0.03f));
    }
    (void)az;
    return c;
}

// Face `face` of the backdrop, `size` x `size` RGBA8 (sRGB, opaque) into `rgba` (its first row t = 0). Near the horizon
// each texel is the mean of four samples (the skyline's edges and windows not stair-stepped).
inline void backdrop_face(int face, int size, std::uint8_t* rgba) {
    const float inv = 1.0f / static_cast<float>(size);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const std::uint32_t seed = static_cast<std::uint32_t>((face * size + y) * size + x);
            const Vec3 d = cube_dir(face, (static_cast<float>(x) + 0.5f) * inv, (static_cast<float>(y) + 0.5f) * inv);
            StageRgb c;
            if (std::fabs(d.y) < 0.16f) {
                for (int k = 0; k < 4; k++) {
                    const float ox = (k & 1) ? 0.75f : 0.25f, oy = (k & 2) ? 0.75f : 0.25f;
                    const StageRgb s = backdrop_color(
                        cube_dir(face, (static_cast<float>(x) + ox) * inv, (static_cast<float>(y) + oy) * inv), seed);
                    c.r += s.r * 0.25f, c.g += s.g * 0.25f, c.b += s.b * 0.25f;
                }
            } else {
                c = backdrop_color(d, seed);
            }
            // a touch of noise: no bands in the slow gradients
            const float n = (stage_hash(seed ^ 0x9e3779b9U) - 0.5f) * (1.5f / 255.0f);
            std::uint8_t* p = rgba + (static_cast<size_t>(y) * size + x) * 4;
            p[0] = static_cast<std::uint8_t>(std::clamp(c.r + n, 0.0f, 1.0f) * 255.0f + 0.5f);
            p[1] = static_cast<std::uint8_t>(std::clamp(c.g + n, 0.0f, 1.0f) * 255.0f + 0.5f);
            p[2] = static_cast<std::uint8_t>(std::clamp(c.b + n, 0.0f, 1.0f) * 255.0f + 0.5f);
            p[3] = 255;
        }
    }
}

// ---- the curved screen

// The game's picture on a cylinder about the eyes: `centre` the cylinder's middle (its axis the pose's y), the picture's
// middle at -z from it, `radius` metres, `angle` the arc (radians), `height` metres.
struct CurvedScreen {
    bool on = false;
    Pose centre;
    float radius = 0, angle = 0, width = 0, height = 0;
};

// The cylinder for a flat screen at `screen` (its middle, +z toward the eyes) `width` x `height` metres, curved with
// `radius` (the Big screen distance): the same middle, the arc as long as the flat screen was wide.
inline CurvedScreen curved_screen(const Pose& screen, float width, float height, float radius) {
    CurvedScreen c;
    if (!(radius > 0.3f) || !(width > 0.0f) || !(height > 0.0f)) return c;
    c.on = true;
    c.radius = radius;
    c.angle = std::min(width / radius, 0.9f * kTwoPi);
    c.width = c.angle * radius;
    c.height = height;
    c.centre = Pose{screen.position + rotate(screen.orientation, Vec3{0, 0, radius}), screen.orientation};
    return c;
}

struct CurvedHit {
    bool plane = false;  // the ray meets the cylinder ahead (u, v mean something, on the arc or past its sides)
    bool hit = false;    // and inside the picture
    Vec3 point, inward;  // where (tracking space), and the surface's way toward the axis there
    float distance = 0;
    float u = 0, v = 0;  // 0..1 from the picture's top left
};

// A ray from `origin` along `dir` (unit) against the curved screen: seen from inside the cylinder (the player is near its
// axis) the far root is the one ahead; from outside it, the near one.
inline CurvedHit curved_hit(const CurvedScreen& c, Vec3 origin, Vec3 dir) {
    CurvedHit out;
    if (!c.on) return out;
    const Quat inv = conjugate(c.centre.orientation);
    const Vec3 o = rotate(inv, origin - c.centre.position);
    const Vec3 d = rotate(inv, dir);
    const float a = d.x * d.x + d.z * d.z;
    if (a < 1e-8f) return out;
    const float b = 2.0f * (o.x * d.x + o.z * d.z);
    const float k = o.x * o.x + o.z * o.z - c.radius * c.radius;
    const float disc = b * b - 4.0f * a * k;
    if (disc < 0.0f) return out;
    const float root = std::sqrt(disc);
    const float t = k < 0.0f ? (-b + root) / (2.0f * a) : (-b - root) / (2.0f * a);
    if (!(t > 0.0f) || t > 20.0f) return out;
    const Vec3 p = o + d * t;
    const float theta = std::atan2(p.x, -p.z);
    if (std::fabs(theta) > 0.95f * kPi) return out;
    out.plane = true;
    out.u = 0.5f + theta / c.angle;
    out.v = 0.5f - p.y / c.height;
    out.distance = t;
    out.point = c.centre.position + rotate(c.centre.orientation, p);
    const float r = std::sqrt(p.x * p.x + p.z * p.z);
    out.inward = r > 1e-6f ? rotate(c.centre.orientation, Vec3{-p.x / r, 0.0f, -p.z / r}) : Vec3{0, 0, 1};
    out.hit = out.u >= 0.0f && out.u <= 1.0f && out.v >= 0.0f && out.v <= 1.0f;
    return out;
}

// The point of the curved picture at (u, v) (tracking space): the inverse of curved_hit, for the tests and the dot.
inline Vec3 curved_point(const CurvedScreen& c, float u, float v) {
    const float theta = (u - 0.5f) * c.angle;
    const Vec3 p{c.radius * std::sin(theta), (0.5f - v) * c.height, -c.radius * std::cos(theta)};
    return c.centre.position + rotate(c.centre.orientation, p);
}

// ---- the pause snapshot's edges

// How much of the snapshot is kept at (u, v) of its picture (0..1): whole inside, fading to nothing over the outer
// `margin` of each side (smooth), so the world under a menu ends in the backdrop, not in a black edge.
inline float snapshot_fade(float u, float v, float margin = 0.12f) {
    const auto ramp = [margin](float x) {
        const float t = std::clamp(x / margin, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    return ramp(u) * ramp(1.0f - u) * ramp(v) * ramp(1.0f - v);
}

}  // namespace quest
