// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 104): the cape's points worked out one by one, as the port did it before gl/cape_points.h (word for word but for the name):
// slow and plain, the truth that tests/cape_test.cpp holds the quick way against. Not in the app.
#pragma once
#include "gl/cape.h"

namespace tvr::glx::cape::plain {

// Its points as they are now, in the bind of his hips' joint. Each place once, its copies share it.
inline void build(const Cape& cape, const Cloth& c, const Body& b, std::vector<Point>& out) {
    if (out.size() != cape.own.size()) {  // (what never changes)
        out = cape.own;
        for (Point& r : out) for (int e = 0; e < 4; e++) r.slot[e] = kPelvis, r.weight[e] = e == 0 ? 255 : 0;
    }
    detail::Frames f;
    detail::frames(c.x, f);
    detail::Bases base;
    detail::bases(f, b.hand, base);
    // all of the lattice turned into that bind first (a turn alone, the scale is out: its way back is its transpose)
    const float* m = b.m[kPelvis];
    const V o{m[9], m[10], m[11]};
    const auto turned = [&](V p) { return V{m[0] * p.x + m[1] * p.y + m[2] * p.z, m[3] * p.x + m[4] * p.y + m[5] * p.z, m[6] * p.x + m[7] * p.y + m[8] * p.z}; };
    std::array<V, kNodes> x;
    for (std::size_t i = 0; i < kNodes; i++) x[i] = turned(c.x[i] - o), base.a[i] = turned(base.a[i]), base.d[i] = turned(base.d[i]), base.o[i] = turned(base.o[i]);
    const float flat = 1 - 0.6f * c.open;
    const Arms arms(b, 1 - c.open);
    struct Here {
        V p, a, d, o;
    };
    static thread_local std::vector<Here> here;
    here.resize(cape.place.size());
    for (std::size_t i = 0; i < here.size(); i++) {
        const Cape::Place& q = cape.place[i];
        Here& h = here[i];
        h.a = detail::mix(base.a, q), h.d = detail::mix(base.d, q), h.o = detail::mix(base.o, q);
        h.p = detail::mix(x, q) + h.a * q.off[0] + h.d * q.off[1] + h.o * (q.off[2] * flat);
        if (q.free < 1) {
            const Point& p = cape.own[q.first];
            h.p = turned(arms.clear(skinned(b, p.slot, p.weight, {p.p[0], p.p[1], p.p[2]}), p.p[1]) - o) * (1 - q.free) + h.p * q.free;
        }
    }
    const auto byte = [](float v) { return static_cast<std::int8_t>(static_cast<int>(v * 127 + 200.5f) - 200); };  // (v is of a unit way)
    for (std::size_t i = 0; i < out.size(); i++) {
        const std::size_t at = cape.at[i];
        const Here& h = here[at];
        const std::array<float, 3>& k = cape.normal[i];
        V n = h.a * (k[0] * flat) + h.d * (k[1] * flat) + h.o * k[2];
        const float free = cape.place[at].free;
        if (free < 1) {
            const Point& p = cape.own[i];
            V s;
            for (int e = 0; e < 4; e++) if (p.weight[e] != 0) s = s + b.turn(p.slot[e], {static_cast<float>(p.n[0]), static_cast<float>(p.n[1]), static_cast<float>(p.n[2])}) * (static_cast<float>(p.weight[e]) / 32385.0f);
            n = turned(s) * (1 - free) + n * free;
        }
        n = unit(n);
        Point& r = out[i];
        r.p[0] = h.p.x, r.p[1] = h.p.y, r.p[2] = h.p.z;
        r.n[0] = byte(n.x), r.n[1] = byte(n.y), r.n[2] = byte(n.z);
    }
}

}  // namespace tvr::glx::cape::plain
