// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 73, option blood): the splash of a bite, a comic one: dark red drops with a darker rim that fly, fall and are
// gone within a second, drawn in both eyes at their place in the world (overlay.cpp, combat_marks.h's quads). Pure: metres, z up.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "vr/combat_marks.h"

namespace tvr::blood {

using quest::Vec3;
constexpr int kMost = 40;
constexpr unsigned kRim = 0x4a0006, kInside = 0xb3101c;

struct Drop {
    double born = -10;
    float lives = 0;            // s; 0: none
    Vec3 at{0, 0, 0}, v{0, 0, 0};
    float size = 0;             // m
    int kind = kMarkDrop;
    float seed = 0;
};

class Splashes {
public:
    // A splash at `at` along `way` (unit), `hard` 0..1; `carry`: what it moves with (m/s).
    void add(Vec3 at, Vec3 way, float hard, Vec3 carry, double now) {
        hard = std::clamp(hard, 0.0f, 1.0f);
        const int n = 6 + static_cast<int>(8 * hard);
        for (int i = 0; i < n; i++) {
            Drop d;
            const Vec3 off{dice() - 0.5f, dice() - 0.5f, dice() - 0.35f};
            d.born = now, d.lives = 0.45f + 0.45f * dice();
            d.at = at + off * 0.05f;
            d.v = carry + way * (0.8f + 2.0f * dice() * hard) + off * 2.6f;
            d.size = 0.006f + 0.014f * dice() * dice();
            d.seed = dice() * 6.0f;
            put(d);
        }
        for (int i = 0; i < 2; i++) {  // (the burst itself: two big soft-edged shapes, soon gone)
            Drop d;
            d.kind = kMarkSplat;
            d.born = now, d.lives = 0.20f + 0.10f * dice();
            d.at = at + way * (0.06f + 0.08f * dice());
            d.v = carry + way * 0.7f;
            d.size = 0.05f + 0.06f * hard * dice();
            d.seed = dice() * 6.0f;
            put(d);
        }
    }
    void drip(Vec3 at, Vec3 carry, double now) {
        Drop d;
        d.born = now, d.lives = 0.8f;
        d.at = at + Vec3{dice() - 0.5f, dice() - 0.5f, 0} * 0.08f;
        d.v = carry;
        d.size = 0.006f + 0.006f * dice();
        put(d);
    }
    void step(float dt, double now) {
        for (Drop& d : m_drop) {
            if (d.lives <= 0) continue;
            if (now - d.born >= d.lives || now < d.born) {
                d.lives = 0;
                continue;
            }
            if (d.kind == kMarkDrop) d.v.z -= 9.81f * dt;
            else d.v = d.v * std::max(0.0f, 1.0f - 5.0f * dt);
            d.at = d.at + d.v * dt;
        }
    }
    int count() const {
        int n = 0;
        for (const Drop& d : m_drop) n += d.lives > 0 ? 1 : 0;
        return n;
    }
    void clear() { *this = Splashes{}; }
    // f(at, way it goes, drop, how solid 0..1)
    template <typename F>
    void each(double now, F&& f) const {
        for (const Drop& d : m_drop) {
            if (d.lives <= 0) continue;
            const float left = static_cast<float>(d.born + d.lives - now);
            f(d.at, d.v, d, std::clamp(left / 0.15f, 0.0f, 1.0f));
        }
    }

private:
    Drop m_drop[kMost];
    int m_next = 0;
    std::uint32_t m_seed = 0x2545f491u;
    float dice() {
        m_seed ^= m_seed << 13, m_seed ^= m_seed >> 17, m_seed ^= m_seed << 5;
        return static_cast<float>(m_seed & 0xffffu) / 65535.0f;
    }
    void put(const Drop& d) { m_drop[m_next++ % kMost] = d; }
};

}  // namespace tvr::blood
