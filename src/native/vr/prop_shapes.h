// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 78): building the port's own small models (vr/props.h) from a few true shapes: a plate cut to an
// outline with bevelled edges, a round bar along a path. Every edge catches the light: nothing is a bare box. Pure.
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "vr/props.h"

namespace tvr::shapes {

struct P2 {
    float a, b;
};
struct Paint {
    float r, g, b, shine, glow = 0;
};
struct P3 {
    float x, y, z;
};
inline P3 sub(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline P3 cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline P3 unit(P3 a) {
    const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    return l > 1e-12f ? P3{a.x / l, a.y / l, a.z / l} : P3{0, 1, 0};
}

// One flat face, its corners in turn (seen from outside against the clock).
inline void face(PropMesh& m, std::initializer_list<P3> c, const Paint& p) {
    const P3* q = c.begin();
    const P3 n = unit(cross(sub(q[1], q[0]), sub(q[2], q[0])));
    const auto at = static_cast<std::uint16_t>(m.v.size());
    for (const P3& v : c) m.v.push_back({{v.x, v.y, v.z}, {n.x, n.y, n.z}, {p.r, p.g, p.b}, p.shine, p.glow});
    for (size_t i = 2; i < c.size(); i++) {
        m.idx.push_back(at), m.idx.push_back(static_cast<std::uint16_t>(at + i - 1)), m.idx.push_back(static_cast<std::uint16_t>(at + i));
    }
}

inline float turn(P2 a, P2 b, P2 c) { return (b.a - a.a) * (c.b - a.b) - (b.b - a.b) * (c.a - a.a); }
inline float area(const std::vector<P2>& o) {
    float s = 0;
    for (size_t i = 0; i < o.size(); i++) s += o[i].a * o[(i + 1) % o.size()].b - o[(i + 1) % o.size()].a * o[i].b;
    return s * 0.5f;
}
// An outline (against the clock, any shape without holes) in triangles.
inline std::vector<int> fill(const std::vector<P2>& o) {
    std::vector<int> left, out;
    for (size_t i = 0; i < o.size(); i++) left.push_back(static_cast<int>(i));
    int tries = 0;
    for (size_t i = 0; left.size() > 2 && tries < 4000; tries++) {
        const size_t n = left.size();
        const int a = left[i % n], b = left[(i + 1) % n], c = left[(i + 2) % n];
        bool ear = turn(o[a], o[b], o[c]) > 1e-12f;
        for (size_t k = 0; ear && k < n; k++) {
            const int q = left[k];
            if (q == a || q == b || q == c) continue;
            ear = !(turn(o[a], o[b], o[q]) >= 0 && turn(o[b], o[c], o[q]) >= 0 && turn(o[c], o[a], o[q]) >= 0);
        }
        if (ear) {
            out.push_back(a), out.push_back(b), out.push_back(c);
            left.erase(left.begin() + static_cast<std::ptrdiff_t>((i + 1) % n));
        } else {
            i++;
        }
    }
    return out;
}
// The outline drawn in by `by` metres (each corner along its middle line).
inline std::vector<P2> inset(const std::vector<P2>& o, float by) {
    std::vector<P2> r;
    const size_t n = o.size();
    for (size_t i = 0; i < n; i++) {
        const P2 p = o[(i + n - 1) % n], q = o[i], s = o[(i + 1) % n];
        P2 u{q.a - p.a, q.b - p.b}, v{s.a - q.a, s.b - q.b};
        const float lu = std::max(1e-9f, std::hypot(u.a, u.b)), lv = std::max(1e-9f, std::hypot(v.a, v.b));
        u.a /= lu, u.b /= lu, v.a /= lv, v.b /= lv;
        P2 m{-(u.b + v.b), u.a + v.a};  // (inward, for an outline against the clock)
        const float lm = std::max(0.35f, std::hypot(m.a, m.b)), k = by * 2.0f / (lm * lm);
        r.push_back({q.a + m.a * k, q.b + m.b * k});
    }
    return r;
}

// A plate: the outline in the model's (z forward = -z, y up) plane, its `a` = forward metres, `b` = up; from x0 to x1, its edges
// bevelled by `bevel`. Outline corners against the clock as seen from his right side (+x).
inline void plate(PropMesh& m, std::vector<P2> o, float x0, float x1, float bevel, const Paint& p) {
    // seen from +x with y up, -z (forward) points LEFT: forward grows to the left, so the outline's sense turns round
    for (P2& q : o) q.a = -q.a;  // now a = z
    if (area(o) > 0) std::reverse(o.begin(), o.end());
    std::vector<P2> cc = o;  // against the clock in (−z, y) = seen from +x
    for (P2& q : cc) q.a = -q.a;
    if (area(cc) < 0) std::reverse(cc.begin(), cc.end());
    const std::vector<P2> in = inset(cc, bevel);
    const std::vector<int> t = fill(in);
    const auto v = [](const P2& q, float x) { return P3{x, q.b, -q.a}; };
    // (cc is against the clock with `a` forward to the right: that is the view from his LEFT side, -x)
    for (size_t i = 0; i + 2 < t.size() + 1 && i + 2 < t.size() + 2; i += 3) {
        if (i + 2 >= t.size()) break;
        const P2 a = in[static_cast<size_t>(t[i])], b = in[static_cast<size_t>(t[i + 1])], c = in[static_cast<size_t>(t[i + 2])];
        face(m, {v(a, x1), v(b, x1), v(c, x1)}, p);
        face(m, {v(a, x0), v(c, x0), v(b, x0)}, p);
    }
    for (size_t i = 0; i < cc.size(); i++) {
        const size_t j = (i + 1) % cc.size();
        face(m, {v(cc[i], x0 + bevel), v(cc[j], x0 + bevel), v(cc[j], x1 - bevel), v(cc[i], x1 - bevel)}, p);
        face(m, {v(cc[i], x1 - bevel), v(cc[j], x1 - bevel), v(in[j], x1), v(in[i], x1)}, p);
        face(m, {v(in[i], x0), v(in[j], x0), v(cc[j], x0 + bevel), v(cc[i], x0 + bevel)}, p);
    }
}
inline void block(PropMesh& m, P3 lo, P3 hi, float bevel, const Paint& p) {
    plate(m, {{-hi.z, lo.y}, {-lo.z, lo.y}, {-lo.z, hi.y}, {-hi.z, hi.y}}, lo.x, hi.x, bevel, p);
}

// A round (or flat: `wide` along `across`, x at first, `thick` the other way) bar along a path of points.
inline void bar(PropMesh& m, const std::vector<P3>& path, float wide, float thick, int sides, bool caps, const Paint& p, P3 across = {1, 0, 0}) {
    if (path.size() < 2) return;
    const auto from = static_cast<int>(m.v.size());
    for (size_t i = 0; i < path.size(); i++) {
        const P3 t = unit(sub(path[std::min(i + 1, path.size() - 1)], path[i > 0 ? i - 1 : 0]));
        const float al = t.x * across.x + t.y * across.y + t.z * across.z;
        const P3 side = std::fabs(al) < 0.95f ? unit(sub(across, {al * t.x, al * t.y, al * t.z})) : unit(cross(t, {0, 1, 0.3f}));
        const P3 up = cross(t, side);
        for (int k = 0; k < sides; k++) {
            const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(sides), c = std::cos(a), s = std::sin(a);
            const P3 n = unit({side.x * c / wide + up.x * s / thick, side.y * c / wide + up.y * s / thick, side.z * c / wide + up.z * s / thick});
            m.v.push_back({{path[i].x + side.x * c * wide + up.x * s * thick, path[i].y + side.y * c * wide + up.y * s * thick,
                            path[i].z + side.z * c * wide + up.z * s * thick}, {n.x, n.y, n.z}, {p.r, p.g, p.b}, p.shine, p.glow});
        }
    }
    const auto id = [&](size_t i, int k) { return static_cast<std::uint16_t>(from + static_cast<int>(i) * sides + k % sides); };
    for (size_t i = 0; i + 1 < path.size(); i++) {
        for (int k = 0; k < sides; k++) {
            for (const std::uint16_t q : {id(i, k), id(i + 1, k + 1), id(i + 1, k), id(i, k), id(i, k + 1), id(i + 1, k + 1)}) m.idx.push_back(q);
        }
    }
    for (int e = 0; caps && e < 2; e++) {
        const size_t i = e == 0 ? 0 : path.size() - 1;
        const P3 t = unit(e == 0 ? sub(path[0], path[1]) : sub(path[i], path[i - 1]));
        const auto mid = static_cast<std::uint16_t>(m.v.size());
        m.v.push_back({{path[i].x, path[i].y, path[i].z}, {t.x, t.y, t.z}, {p.r, p.g, p.b}, p.shine, p.glow});
        for (int k = 0; k < sides; k++) {
            PropVertex q = m.v[id(i, k)];
            q.nrm[0] = t.x, q.nrm[1] = t.y, q.nrm[2] = t.z;
            m.v.push_back(q);
        }
        for (int k = 0; k < sides; k++) {
            const auto a = static_cast<std::uint16_t>(mid + 1 + k), b = static_cast<std::uint16_t>(mid + 1 + (k + 1) % sides);
            m.idx.push_back(mid), m.idx.push_back(e == 0 ? b : a), m.idx.push_back(e == 0 ? a : b);
        }
    }
}

}  // namespace tvr::shapes
