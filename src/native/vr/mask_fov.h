// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59, perf87): the worn mask's cloth hides about 60% of each eye's picture, and the scene behind it
// was drawn as finely as the rest. The headset's foveation (GL_QCOM_texture_foveated, already on the scene's pictures) is given
// the mask's openings as its middles instead: whole in them, at its least under the cloth. The extension never draws coarser
// than it is asked to ("minimum"), so what shows through a lens keeps every dot; the scene's depth, its glow and its light rays
// are there under the cloth as before (a depth put before the scene would have taken those away from the opening's edges too).
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "gl/fov_density.h"
#include "vr/mask_shape.h"
#include "xr/rig.h"

namespace tvr {

constexpr float kMaskFovMore = 1.06f;  // an ellipse is so much larger than what it holds: the frame's soft edge, small moves
constexpr int kMaskFovMost = 2;        // ellipses an eye (what the headset takes: its focal points a picture)

struct MaskFov {   // one eye's, in the scene's own picture (-1..1 across and up)
    struct Ellipse {
        float x = 0, y = 0, rx = 0, ry = 0;
    };
    int n = 0;
    Ellipse e[kMaskFovMost];
    float asks = 1;                     // the share of the picture's dots asked for
};

// An ellipse as focal point numbers: whole to its edge, the least just outside, at every foveation level (the review, session 88: the
// levels from Medium up let go inside the edge, so the scene in an opening was coarser than that level draws it without the mask).
// Where the level alone asks for fewer dots it is the level's (gl_layer.cpp set_mask_foveation).
inline void mask_fov_gain(const MaskFov::Ellipse& e, float out[5]) {
    constexpr float kOut = 1.08f;
    const float k2 = (1 / glx::kFovLeast - 1) / (kOut * kOut - 1), k = std::sqrt(k2);
    out[0] = e.x, out[1] = e.y, out[2] = k / e.rx, out[3] = k / e.ry, out[4] = k2 - 1;
}

namespace mask_fov_detail {
using Poly = std::vector<float>;  // x, y pairs round it
// what of `p` is where a * x + b * y <= c
inline Poly clip(const Poly& p, float a, float b, float c) {
    Poly o;
    const size_t n = p.size() / 2;
    for (size_t i = 0; i < n; i++) {
        const float *u = &p[i * 2], *v = &p[(i + 1) % n * 2];
        const float du = a * u[0] + b * u[1] - c, dv = a * v[0] + b * v[1] - c;
        if (du <= 0) o.push_back(u[0]), o.push_back(u[1]);
        if ((du < 0 && dv > 0) || (du > 0 && dv < 0)) {
            const float t = du / (du - dv);
            o.push_back(u[0] + (v[0] - u[0]) * t), o.push_back(u[1] + (v[1] - u[1]) * t);
        }
    }
    return o;
}
inline Poly in_picture(Poly p) {
    for (const float s : {-1.0f, 1.0f}) p = clip(p, s, 0, 1.02f), p = clip(p, 0, s, 1.02f);
    return p;
}
inline Poly both(Poly a, const Poly& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
// The smallest upright ellipse of those tried round every place of `p`; `fine` how many are tried.
inline MaskFov::Ellipse round(const Poly& p, int fine) {
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    for (size_t i = 0; i < p.size(); i++) lo[i % 2] = std::min(lo[i % 2], p[i]), hi[i % 2] = std::max(hi[i % 2], p[i]);
    const float h[2] = {std::max(0.02f, (hi[0] - lo[0]) / 2), std::max(0.02f, (hi[1] - lo[1]) / 2)}, step = 0.24f / static_cast<float>(fine);
    MaskFov::Ellipse o;
    float best = 1e9f;
    for (int a = -fine; a <= fine; a++) for (int b = -fine; b <= fine; b++) for (int t = -fine; t <= fine; t++) {
        const float cx = (lo[0] + hi[0]) / 2 + h[0] * step * static_cast<float>(a), cy = (lo[1] + hi[1]) / 2 + h[1] * step * static_cast<float>(b);
        const float wide = std::exp2(0.5f * static_cast<float>(t) / static_cast<float>(fine)), rx = h[0] * wide, ry = h[1] / wide;
        float most = 0;
        for (size_t i = 0; i + 1 < p.size(); i += 2) {
            const float dx = (p[i] - cx) / rx, dy = (p[i + 1] - cy) / ry;
            most = std::max(most, dx * dx + dy * dy);
        }
        if (rx * ry * most < best) best = rx * ry * most, o = {cx, cy, rx * std::sqrt(most) * kMaskFovMore, ry * std::sqrt(most) * kMaskFovMore};
    }
    return o;
}
}  // namespace mask_fov_detail

// The ellipses of eye e (0 left) at `eye` in the head: both openings as that eye sees them (past the nose the other one's too),
// `place` a direction in that eye's own frame -> the scene's picture. `most` ellipses at the most. false: nothing to go by.
template <class Place>
bool mask_fov(const MaskShape& s, const MaskShell& h, int e, const quest::Pose& eye, Place place, int most, MaskFov& o) {
    using namespace mask_fov_detail;
    if (!s.ok || !h.ok || most < 1) return false;
    const quest::Quat to_eye = quest::conjugate(eye.orientation);
    Poly p[2];  // his own opening, the other one
    for (int k = 0; k < 2; k++) {
        const std::vector<float>& rim = s.eye[k == 0 ? e : 1 - e].rim;
        std::vector<quest::Vec3> d;
        for (size_t i = 0; i + 2 < rim.size(); i += 3) {
            float q[3];
            h.place(&rim[i], q);
            d.push_back(quest::rotate(to_eye, quest::Vec3{q[0], q[1], q[2]} - eye.position));
        }
        constexpr float kFront = -0.003f;  // (what is beside or behind his eye: cut off there)
        for (size_t i = 0; i < d.size(); i++) {
            const quest::Vec3 a = d[i], b = d[(i + 1) % d.size()];
            const auto put = [&](const quest::Vec3& v) {
                float x = 0, y = 0;
                if (!place(v, x, y) || !std::isfinite(x) || !std::isfinite(y)) return false;
                p[k].push_back(x), p[k].push_back(y);
                return true;
            };
            if (a.z <= kFront && !put(a)) return false;
            if ((a.z <= kFront) != (b.z <= kFront)) {
                const float t = (kFront - a.z) / (b.z - a.z);
                if (!put(a + (b - a) * t)) return false;
            }
        }
        p[k] = in_picture(p[k]);
    }
    if (p[0].size() < 6) return false;
    const auto asks = [](const MaskFov& f) {
        float g[kMaskFovMost][5];
        for (int i = 0; i < f.n; i++) mask_fov_gain(f.e[i], g[i]);
        return glx::fov_asks(g, f.n);
    };
    const Poly all = both(p[0], p[1]);
    o = MaskFov{};
    o.n = 1, o.e[0] = round(all, 4), o.asks = asks(o);
    if (most < 2) return true;
    Poly part[2] = {p[0], p[1]};
    float best = o.asks;
    bool two = false;
    const auto attempt = [&](const Poly& a, const Poly& b) {
        if (a.size() < 6 || b.size() < 6) return;
        MaskFov f;
        f.n = 2, f.e[0] = round(a, 1), f.e[1] = round(b, 1), f.asks = asks(f);
        if (f.asks < best) best = f.asks, part[0] = a, part[1] = b, two = true;
    };
    attempt(p[0], p[1]);
    for (const float turn : {0.0f, 0.785f, 1.571f, 2.356f}) {  // (his own cut in two, the other one with either half)
        const float a = std::cos(turn), b = std::sin(turn);
        float lo = 1e9f, hi = -1e9f;
        for (size_t i = 0; i < p[0].size(); i += 2) lo = std::min(lo, a * p[0][i] + b * p[0][i + 1]), hi = std::max(hi, a * p[0][i] + b * p[0][i + 1]);
        for (int k = 1; k < 6; k++) {
            const float c = lo + (hi - lo) * static_cast<float>(k) / 6;
            const Poly u = clip(p[0], a, b, c), v = clip(p[0], -a, -b, -c);
            attempt(both(u, p[1]), v);
            if (p[1].size() >= 6) attempt(u, both(v, p[1]));
        }
    }
    if (!two) return true;
    MaskFov f;
    f.n = 2, f.e[0] = round(part[0], 4), f.e[1] = round(part[1], 4), f.asks = asks(f);
    if (f.asks < o.asks) o = f;
    return true;
}

}  // namespace tvr
