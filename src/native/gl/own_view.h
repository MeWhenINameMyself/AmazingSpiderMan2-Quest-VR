// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (rule 88): what of a character's own head and neck gets into his own view, for the log. Every two seconds of
// first person the palette a frame drew him with, its camera and its cuts are copied, and a thread of its own draws him small
// (kSide dots a side an eye) and counts: dots of his head or neck in front, dots of his body, and how far the cloth's rings at his
// wrists and shoulders stand from where they sit on their joints at rest. No GL, nothing drawn, no frame waits for it (tests/own_view_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "gl/head_cut.h"
#include "gl/roster.h"

namespace tvr::glx::own_view {

constexpr int kSide = 96;
constexpr int kHeadSlot = 0, kNeckSlot = 25, kChestSlot = 53, kPelvisSlot = 26;
// (skin_ik.cpp kJoints: the slots; his left first)
struct Joint {
    int slot, above;  // (above: the slot of the bone it hangs on, whose share of a point says the ring round it)
};
constexpr Joint kWrist[2] = {{21, 20}, {47, 46}};
constexpr Joint kShoulder[2] = {{24, 2}, {50, 28}};
constexpr float kChest[3] = {-0.01065f, 1.78125f, 128.938f}, kPelvis[3] = {-0.01065f, 3.67868f, 94.3109f};

struct Ask {
    std::shared_ptr<const roster::Files> files;
    std::vector<float> palette;  // as drawn: bind pose to world, column-major, 16 numbers a slot
    Mat4 clip = Mat4::identity();                              // world to the game's own clip space
    Mat4 eye[2] = {Mat4::identity(), Mat4::identity()};        // that to each eye's
    float ahead[3] = {0, 0, 0};                                // the way he looks (world)
    bool cut_on = false;
    Mat4 cut{}, low{}, low2{};  // gl/head_cut.h
    bool cull = false, front_ccw = true;
    float scale = 1;  // the game's units in a cm of the model
};
struct Answer {
    int head[2] = {0, 0}, body[2] = {0, 0};  // dots of kSide * kSide, his left eye first
    float nearest_cm = -1;                   // of the head's dots, -1 none
    float down_deg = 180;                    // between his look and straight down along his own body
    float wrist_cm[2] = {-1, -1}, shoulder_cm[2] = {-1, -1};  // the cloth's ring from its place on the joint, -1 no ring
};

inline void turned(const float* m, const float* p, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
}

inline Answer look(const Ask& a) {
    Answer out;
    const int slots = static_cast<int>(a.palette.size() / 16);
    if (!a.files || slots < roster::kSlots) return out;
    const roster::Model& m = a.files->model;
    const std::uint8_t* const points = a.files->bytes.data() + m.points_at;
    struct Spot {
        float at[3], head;
    };
    std::vector<Spot> spots(m.points);
    double ring[4][4] = {}, rest[4][3] = {};
    for (std::uint32_t k = 0; k < m.points; k++) {
        const std::uint8_t* v = points + k * roster::kPointBytes;
        float p[3];
        std::memcpy(p, v, sizeof p);
        Spot& s = spots[k];
        s = Spot{{0, 0, 0}, 0};
        float share[4] = {0, 0, 0, 0}, above[4] = {0, 0, 0, 0};
        for (int e = 0; e < 4; e++) {
            if (v[28 + e] == 0) continue;
            const float w = static_cast<float>(v[28 + e]) / 255.0f;
            float q[3];
            turned(&a.palette[static_cast<std::size_t>(v[24 + e]) * 16], p, q);
            for (int i = 0; i < 3; i++) s.at[i] += q[i] * w;
            if (v[24 + e] == kHeadSlot || v[24 + e] == kNeckSlot) s.head += w;
            for (int h = 0; h < 2; h++) {
                if (v[24 + e] == kWrist[h].slot) share[h] += w;
                if (v[24 + e] == kWrist[h].above) above[h] += w;
                if (v[24 + e] == kShoulder[h].slot) share[2 + h] += w;
                if (v[24 + e] == kShoulder[h].above) above[2 + h] += w;
            }
        }
        for (int r = 0; r < 4; r++) {
            if (share[r] < 0.25f || above[r] < 0.25f) continue;
            for (int i = 0; i < 3; i++) ring[r][i] += s.at[i], rest[r][i] += p[i];
            ring[r][3] += 1;
        }
    }
    const float unit = std::max(a.scale, 1e-3f);
    for (int r = 0; r < 4; r++) {
        const Joint& j = r < 2 ? kWrist[r] : kShoulder[r - 2];
        if (ring[r][3] < 6) continue;
        // (where the ring would be if it sat on the joint as it does at rest: a wide suit's ring is not centred on the bone)
        const float sits[3] = {static_cast<float>(rest[r][0] / ring[r][3]), static_cast<float>(rest[r][1] / ring[r][3]), static_cast<float>(rest[r][2] / ring[r][3])};
        float at[3];
        turned(&a.palette[static_cast<std::size_t>(j.slot) * 16], sits, at);
        double d = 0;
        for (int i = 0; i < 3; i++) d += (ring[r][i] / ring[r][3] - at[i]) * (ring[r][i] / ring[r][3] - at[i]);
        (r < 2 ? out.wrist_cm[r] : out.shoulder_cm[r - 2]) = static_cast<float>(std::sqrt(d)) / unit;
    }
    float chest[3], pelvis[3];
    turned(&a.palette[kChestSlot * 16], kChest, chest);
    turned(&a.palette[kPelvisSlot * 16], kPelvis, pelvis);
    float dot = 0, l1 = 0, l2 = 0;
    for (int i = 0; i < 3; i++) dot += (pelvis[i] - chest[i]) * a.ahead[i], l1 += (pelvis[i] - chest[i]) * (pelvis[i] - chest[i]), l2 += a.ahead[i] * a.ahead[i];
    if (l1 > 0 && l2 > 0) out.down_deg = std::acos(std::clamp(dot / std::sqrt(l1 * l2), -1.0f, 1.0f)) * 57.29578f;

    std::vector<float> deep(static_cast<std::size_t>(kSide) * kSide);
    std::vector<std::uint8_t> of(deep.size());
    const std::uint8_t* const corners = a.files->bytes.data() + m.corners_at + m.level_first[roster::kNear] * std::size_t{2};
    for (int eye = 0; eye < 2; eye++) {
        std::fill(deep.begin(), deep.end(), 0.0f), std::fill(of.begin(), of.end(), std::uint8_t{0});  // (deep: 1 / w, the nearest the most)
        const float mark = a.eye[eye].at(0, 2);
        for (std::uint32_t k = 0; k + 2 < m.level_corners[roster::kNear]; k += 3) {
            const Spot* s[3];
            float c[3][4], x[3], y[3];  // the game's clip place
            bool in = true;
            for (int e = 0; e < 3 && in; e++) {
                std::uint16_t i;
                std::memcpy(&i, corners + (k + static_cast<std::uint32_t>(e)) * std::size_t{2}, 2);
                s[e] = &spots[i];
                for (int row = 0; row < 4; row++) {
                    c[e][row] = a.clip.at(row, 0) * s[e]->at[0] + a.clip.at(row, 1) * s[e]->at[1] + a.clip.at(row, 2) * s[e]->at[2] + a.clip.at(row, 3);
                }
                float q[4];
                for (int row = 0; row < 4; row++) q[row] = a.eye[eye].at(row, 0) * c[e][0] + a.eye[eye].at(row, 1) * c[e][1] + a.eye[eye].at(row, 2) * c[e][2] + a.eye[eye].at(row, 3) * c[e][3];
                in = q[3] > 0.5f * unit;  // (nearer than half a cm, or behind him)
                if (!in) break;
                x[e] = (q[0] / q[3] * 0.5f + 0.5f) * kSide, y[e] = (q[1] / q[3] * 0.5f + 0.5f) * kSide, c[e][2] = q[2], c[e][3] = q[3];
                // (from here on: [0], [1] the game's clip x and y, [3] w)
            }
            if (!in) continue;
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (!(std::fabs(area) > 1e-6f) || (a.cull && (area > 0) != a.front_ccw)) continue;
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min({x[0], x[1], x[2]})))), x1 = std::min(kSide - 1, static_cast<int>(std::ceil(std::max({x[0], x[1], x[2]}))));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min({y[0], y[1], y[2]})))), y1 = std::min(kSide - 1, static_cast<int>(std::ceil(std::max({y[0], y[1], y[2]}))));
            for (int py = y0; py <= y1; py++) {
                for (int px = x0; px <= x1; px++) {
                    const float fx = static_cast<float>(px) + 0.5f, fy = static_cast<float>(py) + 0.5f;
                    float l[3];
                    l[1] = ((fx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (fy - y[0])) / area;
                    l[2] = ((x[1] - x[0]) * (fy - y[0]) - (fx - x[0]) * (y[1] - y[0])) / area;
                    l[0] = 1 - l[1] - l[2];
                    if (l[0] < 0 || l[1] < 0 || l[2] < 0) continue;
                    const float w1 = l[0] / c[0][3] + l[1] / c[1][3] + l[2] / c[2][3];
                    const std::size_t at = static_cast<std::size_t>(py) * kSide + static_cast<std::size_t>(px);
                    if (!(w1 > deep[at])) continue;
                    float head = 0, cp[4] = {0, 0, 1 / w1, mark};
                    for (int e = 0; e < 3; e++) {
                        const float t = l[e] / c[e][3] / w1;
                        head += s[e]->head * t, cp[0] += c[e][0] * t, cp[1] += c[e][1] * t;
                    }
                    if (a.cut_on && near_fade_shown(a.cut, a.low, a.low2, cp) < 0.5f) continue;
                    deep[at] = w1, of[at] = head > 0.5f ? 2 : 1;
                }
            }
        }
        for (std::size_t i = 0; i < of.size(); i++) {
            if (of[i] == 1) out.body[eye]++;
            if (of[i] != 2) continue;
            out.head[eye]++;
            const float cm = 1 / deep[i] / unit;
            if (out.nearest_cm < 0 || cm < out.nearest_cm) out.nearest_cm = cm;
        }
    }
    return out;
}

// Ten seconds of answers, for one line of the log.
struct Sum {
    long looks = 0, with_head = 0;
    int head_most[2] = {0, 0};
    float most_down = 180, nearest_cm = -1;  // his look at the worst; the nearest dot of any
    double body = 0, wrist[2] = {0, 0}, shoulder[2] = {0, 0};
    long rings[4] = {0, 0, 0, 0};
    float ring_most[4] = {0, 0, 0, 0};
    void add(const Answer& a) {
        looks++, body += (a.body[0] + a.body[1]) * 0.5;
        if (a.head[0] + a.head[1] > 0) with_head++;
        if (a.head[0] + a.head[1] > head_most[0] + head_most[1]) head_most[0] = a.head[0], head_most[1] = a.head[1], most_down = a.down_deg;
        if (a.nearest_cm >= 0 && (nearest_cm < 0 || a.nearest_cm < nearest_cm)) nearest_cm = a.nearest_cm;
        for (int r = 0; r < 4; r++) {
            const float cm = r < 2 ? a.wrist_cm[r] : a.shoulder_cm[r - 2];
            if (cm < 0) continue;
            (r < 2 ? wrist[r] : shoulder[r - 2]) += cm, rings[r]++, ring_most[r] = std::max(ring_most[r], cm);
        }
    }
};

}  // namespace tvr::glx::own_view
