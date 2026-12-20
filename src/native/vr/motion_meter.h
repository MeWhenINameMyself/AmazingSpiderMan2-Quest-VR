// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.5: how smoothly his body is drawn, measured every frame and told in the 10 s log. Pure: no GL, no
// game (tests/body_smooth_test.cpp). It changes nothing he does.
#pragma once

#include <algorithm>
#include <cmath>

#include "xr.h"

namespace tvr {

inline float meter_dot(quest::Vec3 a, quest::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// One point drawn frame after frame. A pop: one step far past the steps before and after it (twice the longer + 2 cm):
// a quick move has quick neighbours, a jump has none.
struct PopCounter {
    static constexpr float kPast = 0.02f;  // metres
    quest::Vec3 last{0, 0, 0};
    float a = 0, b = 0;  // the two steps before this one
    int n = 0;
    long pops = 0;
    float most = 0;
    void gap() { n = 0; }
    void add(quest::Vec3 p) {
        if (!std::isfinite(p.x + p.y + p.z)) {
            gap();
            return;
        }
        const float c = n > 0 ? quest::length(p - last) : 0.0f;
        if (n >= 3 && b > 2.0f * std::max(a, c) + kPast) {
            pops++;
            most = std::max(most, b);
        }
        a = b, b = c, last = p;
        n = std::min(n + 1, 3);
    }
};

// A drawn hand against its controller (both in the room, metres).
struct HandMeter {
    quest::Vec3 ctl[3]{}, drawn[3]{};  // the last three, the newest first
    float dt[2]{};
    int n = 0;
    double jerk_drawn = 0, jerk_ctl = 0;  // (m/s3) squared, summed
    long jerk_n = 0;
    double behind = 0, speed2 = 0;        // for the lag: the offset along the controller's speed, and its speed squared
    long lag_n = 0;
    PopCounter offset;
    void gap() { n = 0, offset.gap(); }
    void add(quest::Vec3 c, quest::Vec3 d, float t, bool touching) {
        if (!(t > 1e-4f && t < 0.1f) || !std::isfinite(c.x + c.y + c.z + d.x + d.y + d.z)) {
            gap();
            return;
        }
        offset.add(d - c);
        if (n >= 1 && !touching) {
            const quest::Vec3 v = (c - ctl[0]) * (1.0f / t);
            const float v2 = meter_dot(v, v);
            if (v2 > 0.25f) {  // 0.5 m/s
                behind -= meter_dot(d - c, v);
                speed2 += v2;
                lag_n++;
            }
        }
        if (n >= 3) {
            const auto jerk2 = [&](quest::Vec3 p0, const quest::Vec3 p[3]) {
                const quest::Vec3 v0 = (p0 - p[0]) * (1 / t), v1 = (p[0] - p[1]) * (1 / dt[0]), v2 = (p[1] - p[2]) * (1 / dt[1]);
                const quest::Vec3 a0 = (v0 - v1) * (2 / (t + dt[0])), a1 = (v1 - v2) * (2 / (dt[0] + dt[1]));
                const quest::Vec3 j = (a0 - a1) * (1 / dt[0]);
                return static_cast<double>(meter_dot(j, j));
            };
            jerk_drawn += jerk2(d, drawn);
            jerk_ctl += jerk2(c, ctl);
            jerk_n++;
        }
        ctl[2] = ctl[1], ctl[1] = ctl[0], ctl[0] = c;
        drawn[2] = drawn[1], drawn[1] = drawn[0], drawn[0] = d;
        dt[1] = dt[0], dt[0] = t;
        n = std::min(n + 1, 3);
    }
    double lag_ms() const { return speed2 > 0 ? behind / speed2 * 1000.0 : 0.0; }
    double rms(bool of_drawn) const { return jerk_n > 0 ? std::sqrt((of_drawn ? jerk_drawn : jerk_ctl) / jerk_n) : 0.0; }
};

// What the 10 s line tells; start() begins the next window (the points kept are of the last frames: a gap).
struct BodyMeter {
    HandMeter hand[2];
    PopCounter elbow[2], knee[2];  // against his head
    long frames = 0, missed = 0;   // in first person, and those his body was not found in
    long made = 0;                 // frames his targets were made again at his first draw, and the eye's move by then (metres)
    double made_sum = 0;
    float made_most = 0;
    long moved = 0;                // frames they were moved along with his head instead (an old set)
    float moved_most = 0;
    void start() { *this = BodyMeter{}; }
    void gap() {
        for (int i = 0; i < 2; i++) hand[i].gap(), elbow[i].gap(), knee[i].gap();
    }
};

}  // namespace tvr
