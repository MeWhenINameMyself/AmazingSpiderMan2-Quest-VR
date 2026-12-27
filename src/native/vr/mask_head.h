// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 84): the mask of a character, cut out of his own head model and pictures (gl/mask_tap.h CharacterHead)
// into the very form a suit's mask has (mask_shape.h MaskShape), so that everything after it is the same for him: worn, tapped,
// pulled off, in the hand, on the ground. His models are no suits of the game's: their eyes are no holes but
//   - pieces of their own (Miles in the hoodie, No Way Home, Black and Gold, Symbiote),
//   - painted in the picture (Miles, Spider-Gwen), or
//   - only what the shapes round them leave free (Spider-Man 2099).
// So each eye's outline is found first, seen as that lens faces, by whichever of the three he has; then the head's triangles are
// made fine along it and cut on it: outside is cloth, inside is his lens. Whatever cannot be found is said (MaskShape::why), and
// the view stays clear. Pure (no GL); it runs on a thread of its own. Tests: tests/mask_head_test.cpp.
// Bind space: centimetres, Z up, he looks along -Y, his left is +X.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

#include "vr/mask_shape.h"

namespace tvr {

struct MaskHead {
    enum { kCloth, kRim, kLens };  // gl/roster.h's words for a head's pieces; what stays on (a hood, hair) is not given
    struct Piece {
        int kind = kCloth, picture = 0;
        MaskMesh mesh;
    };
    std::vector<Piece> pieces;
    // RGBA of a picture at a place of it (repeated)
    std::function<const std::uint8_t*(int picture, float u, float v)> texel;
    std::vector<std::array<int, 2>> size;  // each picture's own, dots (not given: taken for fine ones)
    float dots(int picture) const {  // ... all of them
        const auto p = static_cast<std::size_t>(picture);
        return p < size.size() ? static_cast<float>(size[p][0]) * static_cast<float>(size[p][1]) : 0.0f;
    }
};

namespace mask_head_detail {
using mask_detail::cross;
using mask_detail::dot;
using mask_detail::unit;
constexpr int kDots = 280;            // the look at an eye: so many dots a side
constexpr float kReach = 6.6f;        // ... which show so many cm to each side
constexpr float kDot = 2 * kReach / kDots;
constexpr float kDeep = 3.2f;         // what lies this far before or behind the lens is still at the eye (never the back of the head)

struct Corner {  // a vertex of the whole head
    float uv[2], nrm[3];
    std::uint32_t place;
};
struct Tri {
    std::uint32_t v[3];  // corners
    std::uint8_t kind;
    std::uint8_t picture;
    std::uint8_t over = 0;  // of a layer that lies on other cloth of his (settle)
};
struct Head {
    std::vector<float> place;  // 3 each: one for all vertices within half a millimetre
    std::vector<Corner> corner;
    std::vector<Tri> tri;
    const float* at(std::uint32_t c) const { return &place[corner[c].place * 3]; }
};

struct Look {  // an eye looked at from before it, flat (no perspective), dot by dot: the nearest surface
    float c[3], f[3], r[3], u[3];  // the middle, the way out of the face, right and up as seen from inside
    std::vector<float> ahead, rgb, spot;  // how far out along f; 0..1; the place (3)
    std::vector<int> tri;                 // -1: nothing there
    std::vector<float> uv;
    void flat(const float p[3], float& x, float& y) const {
        const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
        x = dot(d, r), y = dot(d, u);
    }
    float out(const float p[3]) const {
        const float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
        return dot(d, f);
    }
};
inline bool face(Look& l, const float middle[3], const float way[3]) {
    std::copy(middle, middle + 3, l.c), std::copy(way, way + 3, l.f);
    if (!unit(l.f)) return false;
    const float up[3] = {0, 0, 1};
    cross(l.f, up, l.r);
    if (!unit(l.r)) return false;
    cross(l.r, l.f, l.u);
    return true;
}
// a dot's colour, evenly between the texels
inline void colour(const MaskHead& h, int picture, float u, float v, float out[3]) {
    constexpr float kHalf = 0.5f / 1024;
    float s[3] = {};
    for (const float du : {-kHalf, kHalf}) {
        for (const float dv : {-kHalf, kHalf}) {
            const std::uint8_t* t = h.texel(picture, u + du, v + dv);
            for (int i = 0; i < 3; i++) s[i] += static_cast<float>(t[i]);
        }
    }
    for (int i = 0; i < 3; i++) out[i] = s[i] / 1020.0f;
}
inline void see(const MaskHead& h, const Head& m, Look& l) {
    constexpr auto kAll = static_cast<std::size_t>(kDots) * kDots;
    l.ahead.assign(kAll, -1e9f), l.tri.assign(kAll, -1);
    l.rgb.assign(kAll * 3, 0), l.spot.assign(kAll * 3, 0), l.uv.assign(kAll * 2, 0);
    for (std::size_t t = 0; t < m.tri.size(); t++) {
        float p[3][3];
        bool far = false;
        for (int k = 0; k < 3; k++) {
            const float* at = m.at(m.tri[t].v[k]);
            l.flat(at, p[k][0], p[k][1]);
            p[k][2] = l.out(at);
            far = far || p[k][2] < -2 * kDeep;
            p[k][0] = (p[k][0] + kReach) / kDot, p[k][1] = (p[k][1] + kReach) / kDot;
        }
        if (far) continue;
        const float d = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
        if (std::fabs(d) < 1e-9f) continue;
        const int x0 = std::max(0, static_cast<int>(std::min({p[0][0], p[1][0], p[2][0]}))), x1 = std::min(kDots - 1, static_cast<int>(std::max({p[0][0], p[1][0], p[2][0]})) + 1);
        const int y0 = std::max(0, static_cast<int>(std::min({p[0][1], p[1][1], p[2][1]}))), y1 = std::min(kDots - 1, static_cast<int>(std::max({p[0][1], p[1][1], p[2][1]})) + 1);
        for (int y = y0; y <= y1; y++) {
            for (int x = x0; x <= x1; x++) {
                const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                const float b = ((px - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (py - p[0][1])) / d;
                const float c = ((p[1][0] - p[0][0]) * (py - p[0][1]) - (px - p[0][0]) * (p[1][1] - p[0][1])) / d;
                const float w[3] = {1 - b - c, b, c};
                if (w[0] < -1e-4f || w[1] < -1e-4f || w[2] < -1e-4f) continue;
                const float out = w[0] * p[0][2] + w[1] * p[1][2] + w[2] * p[2][2];
                const auto i = static_cast<std::size_t>(y) * kDots + static_cast<std::size_t>(x);
                if (out <= l.ahead[i]) continue;
                l.ahead[i] = out, l.tri[i] = static_cast<int>(t);
                for (std::size_t j = 0; j < 3; j++) l.spot[i * 3 + j] = w[0] * m.at(m.tri[t].v[0])[j] + w[1] * m.at(m.tri[t].v[1])[j] + w[2] * m.at(m.tri[t].v[2])[j];
                for (std::size_t j = 0; j < 2; j++) l.uv[i * 2 + j] = w[0] * m.corner[m.tri[t].v[0]].uv[j] + w[1] * m.corner[m.tri[t].v[1]].uv[j] + w[2] * m.corner[m.tri[t].v[2]].uv[j];
            }
        }
    }
    for (std::size_t i = 0; i < kAll; i++) {
        if (l.tri[i] >= 0) colour(h, m.tri[static_cast<std::size_t>(l.tri[i])].picture, l.uv[i * 2], l.uv[i * 2 + 1], &l.rgb[i * 3]);
    }
}

using Dots = std::vector<std::uint8_t>;  // kDots x kDots, 1 or 0
// how far each dot is from the nearest one set, in dots (chamfer, within 4%)
inline std::vector<float> how_far(const Dots& set) {
    constexpr std::ptrdiff_t kW = kDots + 2;  // (an empty dot all round: no asking for the picture's edge)
    std::vector<float> wide(static_cast<std::size_t>(kW * kW), 1e6f), d(set.size());
    const auto row = [&](int y) { return wide.data() + (y + 1) * kW + 1; };
    for (int y = 0; y < kDots; y++) {
        float* p = row(y);
        const float* o = p - kW;
        const std::uint8_t* s = &set[static_cast<std::size_t>(y) * kDots];
        // (the row above in one go, then the row's own way along: this is half of what a mask costs)
        for (int x = 0; x < kDots; x++) {
            const float up = o[x] + 1, a = o[x - 1] + 1.4142f, b = o[x + 1] + 1.4142f, c = a < b ? a : b, u = up < c ? up : c;
            p[x] = s[x] != 0 ? 0.0f : u < 1e6f ? u : 1e6f;
        }
        float w = 1e6f;
        for (int x = 0; x < kDots; x++) w = w + 1 < p[x] ? w + 1 : p[x], p[x] = w;
    }
    for (int y = kDots - 1; y >= 0; y--) {
        float* p = row(y);
        const float* o = p + kW;
        for (int x = 0; x < kDots; x++) {
            const float down = o[x] + 1, a = o[x - 1] + 1.4142f, b = o[x + 1] + 1.4142f, c = a < b ? a : b, u = down < c ? down : c;
            p[x] = u < p[x] ? u : p[x];
        }
        float w = 1e6f;
        for (int x = kDots - 1; x >= 0; x--) w = w + 1 < p[x] ? w + 1 : p[x], p[x] = w;
        std::copy(p, p + kDots, &d[static_cast<std::size_t>(y) * kDots]);
    }
    return d;
}
// Everything joined to dot `from` without crossing `wall`. False: it runs out of the picture (`out` is what was reached all the same).
inline bool pour(const Dots& wall, std::size_t from, Dots& out) {
    out.assign(wall.size(), 0);
    if (wall[from]) return false;
    std::vector<int> todo{static_cast<int>(from)};
    out[from] = 1;
    bool in = true;
    while (!todo.empty()) {
        const int p = todo.back(), x = p % kDots, y = p / kDots;
        todo.pop_back();
        const auto go = [&](bool there, int q) {
            if (!there) in = false;
            else if (!wall[static_cast<std::size_t>(q)] && !out[static_cast<std::size_t>(q)]) out[static_cast<std::size_t>(q)] = 1, todo.push_back(q);
        };
        go(x > 0, p - 1), go(x < kDots - 1, p + 1), go(y > 0, p - kDots), go(y < kDots - 1, p + kDots);
    }
    return in;
}
// how far each dot is from the nearest one set, by a way that does not cross `wall` (dots; 1e6: there is none)
inline std::vector<float> way_to(const Dots& wall, const Dots& set) {
    std::vector<float> d(set.size(), 1e6f);
    std::vector<std::vector<int>> at(4);  // (by whole dots: a step is 1 or 1.4 long, so four rounds hold all that is open)
    std::size_t open = 0;
    for (std::size_t i = 0; i < set.size(); i++) if (set[i] && !wall[i]) d[i] = 0, at[0].push_back(static_cast<int>(i)), open++;
    for (std::size_t round = 0; open > 0; round++) {
        std::vector<int> now;
        now.swap(at[round % 4]);
        open -= now.size();
        for (std::size_t k = 0; k < now.size(); k++) {
            const int p = now[k], x = p % kDots, y = p / kDots;
            if (static_cast<std::size_t>(d[static_cast<std::size_t>(p)]) < round) continue;  // (it was reached by a shorter way)
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if ((dx == 0 && dy == 0) || x + dx < 0 || y + dy < 0 || x + dx >= kDots || y + dy >= kDots) continue;
                    const auto q = static_cast<std::size_t>(p + dy * kDots + dx);
                    const float w = d[static_cast<std::size_t>(p)] + (dx != 0 && dy != 0 ? 1.4142f : 1.0f);
                    if (wall[q] || w >= d[q] - 1e-4f) continue;
                    d[q] = w;
                    at[static_cast<std::size_t>(w) % 4].push_back(static_cast<int>(q)), open++;
                }
            }
        }
    }
    return d;
}
// What is shut in by `wall` round dot `from`, a gap in it closed as if by a hand's width of thread: the least width that does it,
// up to `most` cm. `gap` says it (cm). False: open all the same.
inline bool shut_in(const Dots& wall, std::size_t from, float most, Dots& out, float& gap) {
    if (wall[from]) return false;
    gap = 0;
    if (pour(wall, from, out)) return true;
    const std::vector<float> d = how_far(wall);
    const Dots first = out;  // (what is reached with no thread at all: said when it stays open)
    std::vector<float> threads;
    for (float r = 1; r * 2 * kDot <= most && d[from] > r; r = r * 1.25f + 0.5f) threads.push_back(r);  // (never as wide as the eye)
    Dots thick(wall.size());
    const auto with = [&](float r) {
        for (std::size_t i = 0; i < wall.size(); i++) thick[i] = d[i] <= r;
        return pour(thick, from, out);
    };
    // (a wider thread shuts all that a finer one does: open with the widest, open with all)
    if (threads.empty() || !with(threads.back())) {
        out = first;
        return false;
    }
    for (const float r : threads) {
        if (!with(r)) continue;
        {  // back out to the wall itself, into its corners too: what is nearer to the inside than to the outside, by the way
            Dots beyond(wall.size());
            for (std::size_t i = 0; i < wall.size(); i++) beyond[i] = !thick[i] && !out[i];
            const std::vector<float> a = way_to(wall, out), b = way_to(wall, beyond);
            for (std::size_t i = 0; i < wall.size(); i++) out[i] = !wall[i] && a[i] < 1e5f && a[i] <= b[i];
        }
        gap = 2 * r * kDot;
        return true;
    }
    return false;
}
// one whole piece, no holes in it, no hairs on it
inline void whole(Dots& set, float hairs) {
    mask_keep_biggest(set, kDots);
    Dots outside(set.size(), 0);  // (what the outside does not reach is inside)
    MaskRuns free(set, kDots, false);
    std::vector<std::uint8_t> open(free.run.size(), 0);
    const auto of = [&](std::size_t r) { return static_cast<std::size_t>(free.root(static_cast<int>(r))); };
    for (std::size_t r = 0; r < open.size(); r++) {
        const auto& q = free.run[r];
        if (q.from < kDots || q.to > (kDots - 1) * kDots || q.from % kDots == 0 || q.to % kDots == 0) open[of(r)] = 1;
    }
    for (std::size_t r = 0; r < open.size(); r++) if (open[of(r)]) std::fill(outside.begin() + free.run[r].from, outside.begin() + free.run[r].to, std::uint8_t{1});
    for (std::size_t i = 0; i < set.size(); i++) set[i] = !outside[i];
    if (hairs <= 0) return;
    // narrower than `hairs` cm: taken off (thinner by half of it, then thicker again), so a stray stroke is no part of the lens
    const float r = hairs / kDot / 2;
    const std::vector<float> in = how_far(outside);
    Dots core(set.size());
    for (std::size_t i = 0; i < set.size(); i++) core[i] = in[i] > r;
    mask_keep_biggest(core, kDots);
    const std::vector<float> back = how_far(core);
    for (std::size_t i = 0; i < set.size(); i++) set[i] = set[i] && back[i] <= r + 1.0f;
    mask_keep_biggest(set, kDots);
}
inline float area_of(const Dots& set) {
    long n = 0;
    for (const std::uint8_t s : set) n += s;
    return static_cast<float>(n) * kDot * kDot;
}

enum How { kNone, kPiece, kRound, kPainted };
// how round it is: 1 a disc, 0.6 a lens with two corners, 0.2 a crescent
inline float compact(const Dots& set) {
    long edge = 0;
    for (int y = 1; y + 1 < kDots; y++) {
        for (int x = 1; x + 1 < kDots; x++) {
            const auto i = static_cast<std::size_t>(y) * kDots + static_cast<std::size_t>(x);
            if (set[i]) edge += (set[i - 1] == 0) + (set[i + 1] == 0) + (set[i - kDots] == 0) + (set[i + kDots] == 0);
        }
    }
    const float round = static_cast<float>(edge) * kDot * 0.785f;  // (a stair's steps are 4 / pi longer than the line they follow)
    return round > 0 ? std::min(1.0f, 12.566f * area_of(set) / (round * round)) : 0.0f;
}

// The eye's lens in the look: dots of it. `near` how far from the look's middle it may be looked for, cm.
inline How outline(const Head& m, const Look& l, float near, Dots& out, float& gap) {
    const std::size_t all = l.tri.size();
    const auto kind = [&](std::size_t i) { return l.tri[i] < 0 ? -1 : static_cast<int>(m.tri[static_cast<std::size_t>(l.tri[i])].kind); };
    const auto light = [&](std::size_t i) { return 0.3f * l.rgb[i * 3] + 0.6f * l.rgb[i * 3 + 1] + 0.1f * l.rgb[i * 3 + 2]; };
    gap = 0;
    // 1. a piece of its own: what is seen of it (half dark, half light: its picture holds the lens and what is round it, the light part)
    out.assign(all, 0);
    long n = 0, dark = 0, pale = 0, rim = 0;
    for (std::size_t i = 0; i < all; i++) {
        rim += kind(i) == MaskHead::kRim;
        if (kind(i) != MaskHead::kLens) continue;
        out[i] = 1, n++;
        dark += light(i) < 0.25f, pale += light(i) > 0.6f;
    }
    if (static_cast<float>(n) * kDot * kDot > 2.0f) {
        if (dark * 7 > n && pale * 7 > n) {
            for (std::size_t i = 0; i < all; i++) out[i] = out[i] && light(i) > 0.45f;
        }
        whole(out, 0.25f);
        return area_of(out) > 2.0f ? kPiece : kNone;
    }
    const auto places = [&](int step, const auto& f) {
        const int w = static_cast<int>(near / kDot), mid = kDots / 2;
        for (int y = mid - w; y <= mid + w; y += step) for (int x = mid - w; x <= mid + w; x += step) f(static_cast<std::size_t>(y) * kDots + static_cast<std::size_t>(x));
    };
    Dots best, now;
    float top = 0, g = 0;
    // 2. shapes round it, no lens: what they shut in
    if (static_cast<float>(rim) * kDot * kDot > 2.0f) {
        Dots wall(all);
        for (std::size_t i = 0; i < all; i++) wall[i] = kind(i) != MaskHead::kCloth;
        const std::vector<float> d = how_far(wall);
        std::size_t from = 0;
        places(3, [&](std::size_t i) { if (d[i] > (top > 0 ? d[from] : 0.0f)) from = i, top = 1; });
        if (top > 0 && shut_in(wall, from, 3.2f, now, g)) {
            whole(now, 0.3f);
            if (area_of(now) > 3 && area_of(now) < 45) {
                out = now, gap = g;
                return kRound;
            }
        }
        top = 0;
    }
    // 3. painted: the dots of nearly one colour that another colour shuts in; of several the one that stands out most, near the middle
    for (const float unlike : {0.15f, 0.23f, 0.32f}) {
        Dots seen(all, 0), wall(all);
        std::vector<float> unlikes(all);
        places(8, [&](std::size_t i) {
            if (seen[i] || l.tri[i] < 0) return;
            float s[3] = {};
            for (const int k : {0, 1, -1, kDots, -kDots, 2, -2, 2 * kDots, -2 * kDots}) for (std::size_t j = 0; j < 3; j++) s[j] += l.rgb[(i + static_cast<std::size_t>(k)) * 3 + j] / 9;
            // how unlike two colours are: by their hue and strength more than by their light (a lens is shaded, its rim is another colour)
            for (std::size_t q = 0; q < all; q++) {
                const float r = l.rgb[q * 3] - s[0], g_ = l.rgb[q * 3 + 1] - s[1], b = l.rgb[q * 3 + 2] - s[2], y = 0.3f * r + 0.6f * g_ + 0.1f * b;
                unlikes[q] = std::sqrt(0.5625f * y * y + 1.96f * ((r - y) * (r - y) + (g_ - y) * (g_ - y) + (b - y) * (b - y)));
            }
            const auto off = [&](std::size_t q) { return unlikes[q]; };
            for (std::size_t q = 0; q < all; q++) wall[q] = l.tri[q] < 0 || off(q) > unlike;
            const bool shut = shut_in(wall, i, 0.5f, now, g);
            for (std::size_t q = 0; q < all; q++) seen[q] = seen[q] || (now[q] && off(q) < 0.4f * unlike);
            if (!shut) return;
            const float before = area_of(now);
            if (before < 3) return;  // (whatever comes of it below: under 4, or too much of a ring)
            whole(now, 0.25f);
            const float a = area_of(now);
            if (a < 4 || a > 45 || before < 0.75f * a) return;  // (a ring round something is no lens)
            // how far its colour is from what is round it, and its middle from the look's
            const std::vector<float> d = how_far(now);
            double apart = 0, x = 0, y = 0, in = 0;
            long round = 0;
            for (std::size_t q = 0; q < all; q++) {
                if (now[q]) x += static_cast<double>(q % kDots), y += static_cast<double>(q / kDots), in++;
                else if (d[q] < 0.3f / kDot && l.tri[q] >= 0) apart += off(q), round++;
            }
            const float away = static_cast<float>(std::hypot(x / in - kDots / 2, y / in - kDots / 2)) * kDot;
            const float score = static_cast<float>(apart / std::max(1L, round)) * std::sqrt(std::min(a, 20.0f)) * std::exp(-away * away / 12.0f) *
                                (0.5f + 0.5f * (s[0] + s[1] + s[2]) / 3) * compact(now);
            if (score > top) top = score, best = now, gap = g;
        });
    }
    if (top <= 0) return kNone;
    out = best;
    return kPainted;
}

inline float seg(const float p[2], const float a[2], const float b[2]) {
    const float d[2] = {b[0] - a[0], b[1] - a[1]}, q[2] = {p[0] - a[0], p[1] - a[1]};
    const float l = d[0] * d[0] + d[1] * d[1], t = l > 0 ? std::clamp((q[0] * d[0] + q[1] * d[1]) / l, 0.0f, 1.0f) : 0.0f;
    return std::hypot(q[0] - d[0] * t, q[1] - d[1] * t);
}
// how far p is from the closed line `loop` (x, y pairs); < 0 inside
inline float off_line(const std::vector<float>& loop, const float p[2]) {
    float best = 1e9f;
    bool in = false;
    const std::size_t n = loop.size() / 2;
    for (std::size_t k = 0; k < n; k++) {
        const float *a = &loop[k * 2], *b = &loop[(k + 1) % n * 2];
        best = std::min(best, seg(p, a, b));
        if ((a[1] > p[1]) != (b[1] > p[1]) && p[0] < a[0] + (p[1] - a[1]) / (b[1] - a[1]) * (b[0] - a[0])) in = !in;
    }
    return in ? -best : best;
}

// The whole head as one list: vertices at one place share it, a triangle that is there twice (the other side of thin cloth, added so
// that it can be seen from behind) is one, facing out.
inline Head gather(const MaskHead& h) {
    Head m;
    std::map<std::array<int, 3>, std::uint32_t> at;
    std::map<std::array<std::uint32_t, 3>, std::size_t> had;
    for (const MaskHead::Piece& p : h.pieces) {
        const auto base = static_cast<std::uint32_t>(m.corner.size());
        for (std::size_t v = 0; v < p.mesh.verts(); v++) {
            std::array<int, 3> k;
            for (std::size_t i = 0; i < 3; i++) k[i] = static_cast<int>(std::lround(p.mesh.pos[v * 3 + i] * 20.0f));
            const auto [it, fresh] = at.emplace(k, static_cast<std::uint32_t>(m.place.size() / 3));
            if (fresh) m.place.insert(m.place.end(), &p.mesh.pos[v * 3], &p.mesh.pos[v * 3] + 3);
            Corner c;
            std::copy(&p.mesh.uv[v * 2], &p.mesh.uv[v * 2] + 2, c.uv), std::copy(&p.mesh.nrm[v * 3], &p.mesh.nrm[v * 3] + 3, c.nrm);
            c.place = it->second;
            m.corner.push_back(c);
        }
        for (std::size_t t = 0; t + 2 < p.mesh.idx.size(); t += 3) {
            Tri q;
            for (std::size_t k = 0; k < 3; k++) q.v[k] = base + p.mesh.idx[t + k];
            q.kind = static_cast<std::uint8_t>(p.kind), q.picture = static_cast<std::uint8_t>(p.picture);
            std::array<std::uint32_t, 3> key{m.corner[q.v[0]].place, m.corner[q.v[1]].place, m.corner[q.v[2]].place};
            std::sort(key.begin(), key.end());
            if (key[0] == key[1] || key[1] == key[2]) continue;
            const auto out = [&](const Tri& a) {
                float s = 0;
                for (const std::uint32_t c : a.v) {
                    const float *x = m.at(c), *n = m.corner[c].nrm, d[3] = {x[0], x[1] - 1.0f, x[2] - std::min(x[2], 172.0f)};
                    s += dot(d, n);
                }
                return s;
            };
            const auto [it, fresh] = had.emplace(key, m.tri.size());
            if (fresh) m.tri.push_back(q);
            else if (out(q) > out(m.tri[it->second])) m.tri[it->second] = q;
        }
    }
    return m;
}

// the places on the cloth's open edges
inline std::vector<std::uint32_t> open_edge(const MaskShape& s) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> n;
    for (std::size_t t = 0; t + 2 < s.cloth.idx.size(); t += 3) {
        for (std::size_t k = 0; k < 3; k++) n[std::minmax(s.weld[s.cloth.idx[t + k]], s.weld[s.cloth.idx[t + (k + 1) % 3]])]++;
    }
    std::vector<std::uint32_t> out;
    for (const auto& [e, c] : n) if (c == 1) out.push_back(e.first), out.push_back(e.second);
    return out;
}

// What lies on his mask as a layer of its own (black-gold's gold lines, a frame's edge) dips into the cloth under it here and there:
// outside that is hidden, inside it is seen as splinters of gold in the lining. Each such layer is lifted off the cloth, a hair and
// as far as it dips. Tells by how much the most was.
inline float settle(Head& m) {
    constexpr float kFar = 0.35f, kHair = 0.03f, kCell = 0.9f;
    const std::size_t n = m.tri.size();
    std::vector<int> patch(n);
    for (std::size_t t = 0; t < n; t++) patch[t] = static_cast<int>(t);
    const auto root = [&](int t) {
        while (patch[static_cast<std::size_t>(t)] != t) t = patch[static_cast<std::size_t>(t)] = patch[static_cast<std::size_t>(patch[static_cast<std::size_t>(t)])];
        return t;
    };
    std::vector<float> nrm(n * 3), size(n);
    std::unordered_map<std::uint64_t, int> edge;
    std::unordered_map<std::uint64_t, std::vector<int>> cell;
    const auto key = [](int x, int y, int z) { return (static_cast<std::uint64_t>(x + 512) << 40) | (static_cast<std::uint64_t>(y + 512) << 20) | static_cast<std::uint64_t>(z + 512); };
    const auto at = [](float x) { return static_cast<int>(std::floor(x / kCell)); };
    for (std::size_t t = 0; t < n; t++) {
        const Tri& q = m.tri[t];
        if (q.kind == MaskHead::kLens) continue;
        const float *a = m.at(q.v[0]), *b = m.at(q.v[1]), *c = m.at(q.v[2]);
        float x[3], y[3], z[3];
        for (int i = 0; i < 3; i++) x[i] = b[i] - a[i], y[i] = c[i] - a[i];
        cross(x, y, z);
        size[t] = 0.5f * std::sqrt(dot(z, z));
        if (!unit(z)) continue;
        float out[3] = {};
        for (const std::uint32_t v : q.v) for (int i = 0; i < 3; i++) out[i] += m.corner[v].nrm[i];
        const float way = dot(z, out) < 0 ? -1.0f : 1.0f;
        for (std::size_t i = 0; i < 3; i++) nrm[t * 3 + i] = z[i] * way;
        for (int k = 0; k < 3; k++) {
            const auto e = std::minmax(m.corner[q.v[k]].place, m.corner[q.v[(k + 1) % 3]].place);
            const auto [it, fresh] = edge.emplace((static_cast<std::uint64_t>(e.first) << 32) | e.second, static_cast<int>(t));
            if (!fresh) patch[static_cast<std::size_t>(root(static_cast<int>(t)))] = root(it->second);
        }
        for (int i = at(std::min({a[0], b[0], c[0]})); i <= at(std::max({a[0], b[0], c[0]})); i++)
            for (int j = at(std::min({a[1], b[1], c[1]})); j <= at(std::max({a[1], b[1], c[1]})); j++)
                for (int k = at(std::min({a[2], b[2], c[2]})); k <= at(std::max({a[2], b[2], c[2]})); k++) cell[key(i, j, k)].push_back(static_cast<int>(t));
    }
    // how far over (+) and under (-) a place of a triangle the nearest cloth of another layer is; 9: none within reach
    const auto near = [&](std::size_t t, const float p[3], const std::vector<std::uint8_t>* lies, float reach, float& over, float& under) {
        over = under = 9;
        const float* d = &nrm[t * 3];
        for (int s = -1; s <= 1; s++) {
            const auto it = cell.find(key(at(p[0] + d[0] * reach * static_cast<float>(s)), at(p[1] + d[1] * reach * static_cast<float>(s)), at(p[2] + d[2] * reach * static_cast<float>(s))));
            if (it == cell.end()) continue;
            for (const int o : it->second) {
                const auto u = static_cast<std::size_t>(o);
                if (root(o) == root(static_cast<int>(t)) || dot(&nrm[u * 3], d) < 0.5f || (lies != nullptr && (*lies)[static_cast<std::size_t>(root(o))])) continue;
                const float *a = m.at(m.tri[u].v[0]), *b = m.at(m.tri[u].v[1]), *c = m.at(m.tri[u].v[2]);
                float x[3], y[3], h[3], q[3], g[3];
                for (int i = 0; i < 3; i++) x[i] = b[i] - a[i], y[i] = c[i] - a[i], g[i] = p[i] - a[i];
                cross(d, y, h);
                const float det = dot(x, h);
                if (std::fabs(det) < 1e-9f) continue;
                const float v = dot(g, h) / det;
                cross(g, x, q);
                const float w = dot(d, q) / det, far = dot(y, q) / det;
                if (v < 0 || w < 0 || v + w > 1 || std::fabs(far) > reach) continue;
                (far >= 0 ? over : under) = std::min(far >= 0 ? over : under, std::fabs(far));
            }
        }
    };
    const auto spots = [&](std::size_t t, const auto& give) {
        static constexpr float kAt[7][3] = {{0.34f, 0.33f, 0.33f}, {0.96f, 0.02f, 0.02f}, {0.02f, 0.96f, 0.02f}, {0.02f, 0.02f, 0.96f}, {0.49f, 0.49f, 0.02f}, {0.02f, 0.49f, 0.49f}, {0.49f, 0.02f, 0.49f}};
        const float *a = m.at(m.tri[t].v[0]), *b = m.at(m.tri[t].v[1]), *c = m.at(m.tri[t].v[2]);
        for (const auto& w : kAt) {
            float p[3];
            for (int i = 0; i < 3; i++) p[i] = a[i] * w[0] + b[i] * w[1] + c[i] * w[2];
            give(p, w);
        }
    };
    std::vector<float> all(n, 0.0f), up(n, 0.0f), down(n, 0.0f);
    for (std::size_t t = 0; t < n; t++) {
        if (m.tri[t].kind == MaskHead::kLens || !(size[t] > 0)) continue;
        const auto r = static_cast<std::size_t>(root(static_cast<int>(t)));
        spots(t, [&](const float p[3], const float*) {
            float over, under;
            near(t, p, nullptr, kFar, over, under);
            all[r] += size[t], (under < over ? down : up)[r] += std::min(under, over) < 9 ? size[t] : 0;
        });
    }
    std::vector<std::uint8_t> lies(n, 0);
    bool some = false;
    for (std::size_t r = 0; r < n; r++) if (down[r] > 0.4f * all[r] && down[r] > 1.5f * up[r]) lies[r] = 1, some = true;
    if (!some) return 0;
    std::vector<float> lift(m.place.size() / 3, 0.0f), way(m.place.size(), 0.0f);
    for (std::size_t t = 0; t < n; t++) {
        if (m.tri[t].kind == MaskHead::kLens || !(size[t] > 0) || !lies[static_cast<std::size_t>(root(static_cast<int>(t)))]) continue;
        const Tri& q = m.tri[t];
        for (const std::uint32_t v : q.v) for (std::size_t i = 0; i < 3; i++) way[m.corner[v].place * 3 + i] += nrm[t * 3 + i] * size[t];
        spots(t, [&](const float p[3], const float* w) {
            float over, under;
            near(t, p, &lies, kFar, over, under);
            const float need = over < 9 && over < under ? over + kHair : under < kHair ? kHair - under : 0;
            for (int k = 0; k < 3; k++) if (w[k] > 0.1f) lift[m.corner[q.v[k]].place] = std::max(lift[m.corner[q.v[k]].place], need);
        });
    }
    float most = 0;
    for (std::size_t p = 0; p < lift.size(); p++) {
        if (!(lift[p] > 0) || !unit(&way[p * 3])) continue;
        for (std::size_t i = 0; i < 3; i++) m.place[p * 3 + i] += way[p * 3 + i] * lift[p];
        most = std::max(most, lift[p]);
    }
    // (what of it his eyes in the mask are to see is found once it is known how the mask sits: mask_layers)
    for (std::size_t t = 0; t < n; t++) m.tri[t].over = m.tri[t].kind != MaskHead::kLens && size[t] > 0 && lies[static_cast<std::size_t>(root(static_cast<int>(t)))] ? 1 : 0;
    return most;
}
// The head's triangles cut along a line: `off` of a place is under zero on the one side of it and over zero on the other.
struct Cut {
    Head& m;
    std::vector<float> d;  // per place
    std::vector<std::uint8_t> on_line;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> places, corners;
    template <class Off> Cut(Head& head, const Off& off) : m(head), d(head.place.size() / 3), on_line(d.size(), 0) {
        for (std::size_t k = 0; k < d.size(); k++) {
            d[k] = off(&m.place[k * 3]);
            if (std::fabs(d[k]) < 0.012f) d[k] = 0, on_line[k] = 1;  // (on the line: no splinters)
        }
    }
    std::uint32_t crossing(std::uint32_t a, std::uint32_t b) {
        const auto [it, fresh] = corners.emplace(std::minmax(a, b), 0u);
        if (!fresh) return it->second;
        const std::uint32_t lo = it->first.first, hi = it->first.second, pl = m.corner[lo].place, ph = m.corner[hi].place;
        const auto e = std::minmax(pl, ph);
        const auto [at, first] = places.emplace(e, static_cast<std::uint32_t>(m.place.size() / 3));
        const float te = d[e.first] / (d[e.first] - d[e.second]);
        if (first) {
            for (std::size_t i = 0; i < 3; i++) {
                const float x = m.place[e.first * 3 + i] + (m.place[e.second * 3 + i] - m.place[e.first * 3 + i]) * te;
                m.place.push_back(x);
            }
            on_line.push_back(1);
        }
        const float t = pl == e.first ? te : 1 - te;
        Corner c;
        for (int i = 0; i < 2; i++) c.uv[i] = m.corner[lo].uv[i] + (m.corner[hi].uv[i] - m.corner[lo].uv[i]) * t;
        for (int i = 0; i < 3; i++) c.nrm[i] = m.corner[lo].nrm[i] + (m.corner[hi].nrm[i] - m.corner[lo].nrm[i]) * t;
        if (!unit(c.nrm)) std::copy(m.corner[lo].nrm, m.corner[lo].nrm + 3, c.nrm);
        c.place = at->second;
        m.corner.push_back(c);
        return it->second = static_cast<std::uint32_t>(m.corner.size() - 1);
    }
    template <class Put> void split(const Tri& t, const Put& give) {
        const float w[3] = {d[m.corner[t.v[0]].place], d[m.corner[t.v[1]].place], d[m.corner[t.v[2]].place]};
        int inside = 0, outside = 0;
        for (const float x : w) inside += x < 0, outside += x > 0;
        const auto put = [&](bool in, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
            Tri q = t;
            q.v[0] = a, q.v[1] = b, q.v[2] = c;
            give(in, q);
        };
        if (inside == 0 || outside == 0) {
            give(inside > 0, t);
        } else if (inside + outside == 2) {  // one corner on the line: two triangles
            int z = 0;
            while (w[z] != 0) z++;
            const std::uint32_t a = t.v[z], b = t.v[(z + 1) % 3], c = t.v[(z + 2) % 3], x = crossing(b, c);
            put(w[(z + 1) % 3] < 0, a, b, x), put(w[(z + 2) % 3] < 0, a, x, c);
        } else {
            int one = 0;  // the corner alone on its side
            while ((w[one] < 0) != (inside == 1)) one++;
            const std::uint32_t a = t.v[one], b = t.v[(one + 1) % 3], c = t.v[(one + 2) % 3], x = crossing(a, b), y = crossing(a, c);
            put(inside == 1, a, x, y), put(inside != 1, x, b, c), put(inside != 1, x, c, y);
        }
    }
};
// Its hem: his model's head ends at his neck where the next piece of his body goes on, in a jag, a notch or with a bit of the
// shoulder. A mask ends evenly: one line round the neck, higher at the nape, as low as his cloth goes everywhere round (what hangs
// free above it, a chin without a neck under it, stays as it is).
struct Hem {
    float z = -1e9f, rise = 0;  // height = z + rise * y
    float off(const float p[3]) const { return p[2] - z - rise * p[1]; }
};
inline Hem hem_of(const Head& m, float eyes) {
    constexpr int kWays = 48;
    float low[kWays], y[kWays], wide[kWays], wide_y[kWays];  // the lowest cloth each way round, and the highest that is shoulder already
    std::fill(low, low + kWays, 1e9f), std::fill(y, y + kWays, 0.0f), std::fill(wide, wide + kWays, -1e9f), std::fill(wide_y, wide_y + kWays, 0.0f);
    // every bit of his cloth below his eyes, along its edges
    const auto walk = [&](const auto& give) {
        for (const Tri& t : m.tri) {
            if (t.kind == MaskHead::kLens) continue;
            for (int k = 0; k < 3; k++) {
                const float *a = m.at(t.v[k]), *b = m.at(t.v[(k + 1) % 3]);
                if (std::min(a[2], b[2]) > eyes - 5) continue;
                const int n = 1 + static_cast<int>(std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) / 0.3f);
                for (int i = 0; i <= n; i++) {
                    const float f = static_cast<float>(i) / static_cast<float>(n);
                    const float p[3] = {a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f};
                    give(p);
                }
            }
        }
    };
    float half[24] = {}, neck = 1e9f, chin = 1e9f;  // his neck's half width, where it is narrowest; and the lowest of his chin
    walk([&](const float p[3]) {
        const int s = static_cast<int>((eyes - 6 - p[2]) * 2);
        if (s >= 0 && s < 24) half[s] = std::max(half[s], std::fabs(p[0]));
        if (p[1] < -6.5f) chin = std::min(chin, p[2]);
    });
    for (const float h : half) if (h > 3) neck = std::min(neck, h);
    walk([&](const float p[3]) {
        if (std::hypot(p[0], p[1] - 1) < 2) return;
        const int w = std::clamp(static_cast<int>((std::atan2(p[0], 1 - p[1]) + 3.14159265f) / 6.2831853f * kWays), 0, kWays - 1);
        if (p[2] < low[w]) low[w] = p[2], y[w] = p[1];
        if (p[2] < eyes - 12 && p[2] > wide[w] && std::fabs(p[0]) > 1.4f * neck) wide[w] = p[2], wide_y[w] = p[1];
    });
    Hem best;
    float least = 1e9f;
    for (float rise = 0; rise < 0.51f; rise += 0.05f) {
        for (float z = eyes - 20; z < eyes - 8.5f && z - rise * 6.5f < chin - 0.3f; z += 0.1f) {  // (never through his chin)
            float cost = 0;
            for (int w = 0; w < kWays; w++) {
                const float over = z + rise * y[w] - low[w];
                cost += over >= 0 ? 0.12f * over : over > -4.0f ? 1.0f - over : 1.6f;
                cost += 5 * std::max(0.0f, wide[w] - z - rise * wide_y[w]);
            }
            if (cost < least - 1e-4f) least = cost, best.z = z, best.rise = rise;
        }
    }
    return best;
}
// Edges longer than `most` cm near the line are halved, on both sides of the edge alike, until none is left.
template <class Off>
void refine(Head& m, float most, const Off& off) {
    std::vector<float> d;
    for (int round = 0; round < 8; round++) {
        const std::size_t n = m.place.size() / 3;
        for (std::size_t k = d.size(); k < n; k++) d.push_back(off(&m.place[k * 3]));
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> half;  // an edge between places -> its middle
        const auto wants = [&](std::uint32_t a, std::uint32_t b) {
            const float *p = &m.place[a * 3], *q = &m.place[b * 3];
            const float l = std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
            return l > most && std::min(std::fabs(d[a]), std::fabs(d[b])) < l + 0.3f;
        };
        for (const Tri& t : m.tri) {
            for (int k = 0; k < 3; k++) {
                const std::uint32_t a = m.corner[t.v[k]].place, b = m.corner[t.v[(k + 1) % 3]].place;
                const auto e = std::minmax(a, b);
                if (!wants(a, b) || half.count(e) != 0) continue;
                half[e] = static_cast<std::uint32_t>(m.place.size() / 3);
                for (std::size_t i = 0; i < 3; i++) {
                    const float mid = (m.place[e.first * 3 + i] + m.place[e.second * 3 + i]) * 0.5f;
                    m.place.push_back(mid);
                }
            }
        }
        if (half.empty()) return;
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> made;  // an edge between corners -> the new corner
        const auto middle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t place) {
            const auto [it, fresh] = made.emplace(std::minmax(a, b), static_cast<std::uint32_t>(m.corner.size()));
            if (fresh) {
                Corner c;
                for (int i = 0; i < 2; i++) c.uv[i] = (m.corner[a].uv[i] + m.corner[b].uv[i]) * 0.5f;
                for (int i = 0; i < 3; i++) c.nrm[i] = m.corner[a].nrm[i] + m.corner[b].nrm[i];
                if (!unit(c.nrm)) std::copy(m.corner[a].nrm, m.corner[a].nrm + 3, c.nrm);
                c.place = place;
                m.corner.push_back(c);
            }
            return it->second;
        };
        std::vector<Tri> next;
        for (const Tri& t : m.tri) {
            std::uint32_t mid[3];
            int cut = 0, last = 0;
            for (int k = 0; k < 3; k++) {
                const auto it = half.find(std::minmax(m.corner[t.v[k]].place, m.corner[t.v[(k + 1) % 3]].place));
                mid[k] = it == half.end() ? ~0u : middle(t.v[k], t.v[(k + 1) % 3], it->second);
                if (mid[k] != ~0u) cut++, last = k;
            }
            const auto put = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
                Tri q = t;
                q.v[0] = a, q.v[1] = b, q.v[2] = c;
                next.push_back(q);
            };
            if (cut == 0) {
                next.push_back(t);
            } else if (cut == 3) {
                put(t.v[0], mid[0], mid[2]), put(mid[0], t.v[1], mid[1]), put(mid[2], mid[1], t.v[2]), put(mid[0], mid[1], mid[2]);
            } else if (cut == 1) {
                const int k = last;
                put(t.v[k], mid[k], t.v[(k + 2) % 3]), put(mid[k], t.v[(k + 1) % 3], t.v[(k + 2) % 3]);
            } else {
                int k = 0;  // the edge left whole is the one after k + 1
                while (mid[k] == ~0u || mid[(k + 1) % 3] == ~0u) k++;
                const std::uint32_t a = t.v[k], b = t.v[(k + 1) % 3], c = t.v[(k + 2) % 3], x = mid[k], y = mid[(k + 1) % 3];
                put(x, b, y), put(a, x, y), put(a, y, c);
            }
        }
        m.tri = std::move(next);
    }
}
}  // namespace mask_head_detail

// The mask out of the head. `s.ok` false: `s.why` says what there was not.
inline MaskShape mask_of_head(const MaskHead& h, const MaskEye* straight = nullptr) {  // (`straight`: his two eyes as found before he was set straight)
    using namespace mask_head_detail;
    MaskShape s;
    if (!h.texel) {
        s.why = "his pictures were not given";
        return s;
    }
    Head m = gather(h);
    if (m.tri.size() < 150) {
        s.why = "too little of his head in his model";
        return s;
    }
    s.lifted = settle(m);
    std::vector<float> loop[2];
    Look look[2];
    float gap = 0;
    int how[2] = {kNone, kNone};
    Dots cut[2];
    for (int e = 0; e < 2; e++) {
        const float side = e == 0 ? 1.0f : -1.0f;
        Look& l = look[e];
        Dots& dots = cut[e];
        // from straight ahead and a little to the side first, then as the lens found there faces
        float c[3] = {4.0f * side, -7.0f, 172.0f}, f[3] = {0.45f * side, -0.89f, 0};
        if (straight != nullptr) std::copy(straight[e].c, straight[e].c + 3, c), std::copy(straight[e].f, straight[e].f + 3, f);
        for (int turn = straight != nullptr ? 1 : 0; turn < 3; turn++) {
            if (!face(l, c, f)) {
                s.why = "a lens that faces nowhere";
                return s;
            }
            see(h, m, l);
            float g = 0;
            int found = outline(m, l, turn == 0 ? 2.6f : 0.7f, dots, g);
            // (a head that sits lower or higher than his, Spider-Gwen's is 5 cm lower: looked for there too before it is given up)
            for (const float up : {-2.5f, -5.0f, -7.5f, 2.5f, 5.0f}) {
                if (found != kNone || turn != 0) break;
                const float at[3] = {c[0], c[1], c[2] + up};
                if (!face(l, at, f)) continue;
                see(h, m, l);
                g = 0, found = outline(m, l, 2.6f, dots, g);
            }
            if (found == kNone) {
                s.why = "no lens found: no piece, none painted, none shut in";
                return s;
            }
            how[e] = found, gap = std::max(gap, g);
            float n[3] = {}, mid[3] = {}, k = 0;
            for (std::size_t i = 0; i < dots.size(); i++) {
                if (!dots[i] || l.tri[i] < 0) continue;
                const Tri& t = m.tri[static_cast<std::size_t>(l.tri[i])];
                float x[3], y[3], z[3];
                for (int j = 0; j < 3; j++) x[j] = m.at(t.v[1])[j] - m.at(t.v[0])[j], y[j] = m.at(t.v[2])[j] - m.at(t.v[0])[j];
                cross(x, y, z);
                if (!unit(z)) continue;
                const float out = dot(z, l.f) < 0 ? -1.0f : 1.0f;
                for (std::size_t j = 0; j < 3; j++) n[j] += z[j] * out, mid[j] += l.spot[i * 3 + j];
                k++;
            }
            if (!(k > 0) || !unit(n)) {
                s.why = "a lens that faces nowhere";
                return s;
            }
            for (int j = 0; j < 3; j++) c[j] = mid[j] / k, f[j] = n[j];
            if (f[1] > -0.2f || std::fabs(f[2]) > 0.5f) {
                s.why = "a lens that does not face forward";
                return s;
            }
        }
        MaskEye& eye = s.eye[e];
        eye.lens = true;
        std::copy(l.c, l.c + 3, eye.c);
        if (!mask_eye_basis(eye, l.f)) {
            s.why = "a lens that faces nowhere";
            return s;
        }
        // its edge, evenly round it, on the surface
        std::vector<float> line;
        for (const auto& [x, y] : mask_trace(dots, kDots)) {
            const auto i = static_cast<std::size_t>(y) * kDots + static_cast<std::size_t>(x);
            if (l.tri[i] >= 0) line.insert(line.end(), &l.spot[i * 3], &l.spot[i * 3] + 3);
        }
        // (painted with coarse dots, Miles's 2.7 mm: its steps are no shape of the lens, so evened over some of them)
        int even = 5;
        if (how[e] == kPainted) {
            float cm = 0, of = 0;
            for (std::size_t i = 0; i < dots.size(); i += 7) {
                if (!dots[i] || l.tri[i] < 0) continue;
                const Tri& t = m.tri[static_cast<std::size_t>(l.tri[i])];
                float x[3], y[3], z[3];
                for (int j = 0; j < 3; j++) x[j] = m.at(t.v[1])[j] - m.at(t.v[0])[j], y[j] = m.at(t.v[2])[j] - m.at(t.v[0])[j];
                cross(x, y, z);
                const float *a = m.corner[t.v[0]].uv, *b = m.corner[t.v[1]].uv, *q = m.corner[t.v[2]].uv;
                cm += std::sqrt(dot(z, z)), of += std::fabs((b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0])) * h.dots(t.picture);
            }
            s.grain = of > 0 ? std::sqrt(cm / of) : 0.0f;
            even += static_cast<int>(20 * std::clamp((s.grain - 0.12f) / 0.15f, 0.0f, 1.0f));
        }
        eye.rim = mask_even(line, kMaskRim, even);
        if (eye.rim.size() != static_cast<std::size_t>(kMaskRim) * 3) {
            s.why = "a lens without an edge";
            return s;
        }
        for (std::size_t k = 0; k < eye.rim.size(); k += 3) {
            float x, y;
            l.flat(&eye.rim[k], x, y);
            loop[e].push_back(x), loop[e].push_back(y);
        }
        // what is just outside the edge: the frame's own colours, a little evened along it
        std::vector<float> beside(static_cast<std::size_t>(kMaskRim) * 4, 0.0f);  // colour, how many
        for (std::size_t k = 0; k < static_cast<std::size_t>(kMaskRim); k++) {
            const float *a = &loop[e][(k + kMaskRim - 1) % kMaskRim * 2], *b = &loop[e][(k + 1) % kMaskRim * 2], *q = &loop[e][k * 2];
            float o[2] = {b[1] - a[1], a[0] - b[0]};
            const float ol = std::max(1e-6f, std::hypot(o[0], o[1]));
            const float t[2] = {q[0] + o[0] / ol * 0.05f, q[1] + o[1] / ol * 0.05f};
            const float way = off_line(loop[e], t) > 0 ? 1.0f : -1.0f;
            for (const float beyond : {0.10f, 0.16f, 0.22f, 0.28f}) {
                const float past = beyond + std::min(0.3f, s.grain);  // (coarse dots: not the ones that are half lens)
                const int x = static_cast<int>((q[0] + o[0] / ol * way * past + kReach) / kDot), y = static_cast<int>((q[1] + o[1] / ol * way * past + kReach) / kDot);
                if (x < 0 || y < 0 || x >= kDots || y >= kDots) continue;
                const auto i = static_cast<std::size_t>(y) * kDots + static_cast<std::size_t>(x);
                if (l.tri[i] < 0 || dots[i] || m.tri[static_cast<std::size_t>(l.tri[i])].kind == MaskHead::kLens) continue;
                for (std::size_t j = 0; j < 3; j++) beside[k * 4 + j] += l.rgb[i * 3 + j];
                beside[k * 4 + 3]++;
            }
        }
        for (int turn = 0; turn < 4; turn++) {
            const std::vector<float> was = beside;
            for (std::size_t k = 0; k < static_cast<std::size_t>(kMaskRim); k++) {
                for (std::size_t j = 0; j < 4; j++) beside[k * 4 + j] = was[k * 4 + j] + 0.5f * (was[(k + 1) % kMaskRim * 4 + j] + was[(k + kMaskRim - 1) % kMaskRim * 4 + j]);
            }
        }
        for (std::size_t k = 0; k < static_cast<std::size_t>(kMaskRim); k++) {
            if (!(beside[k * 4 + 3] > 0)) {
                s.why = "a lens with nothing round it";
                return s;
            }
            for (std::size_t j = 0; j < 3; j++) eye.rim_colour.push_back(beside[k * 4 + j] / beside[k * 4 + 3]);
        }
    }
    {  // his two lenses are each other's mirror picture, near enough; if not, what was found is no pair of lenses
        const float big = std::max(area_of(cut[0]), area_of(cut[1])), small = std::min(area_of(cut[0]), area_of(cut[1]));
        const float *a = s.eye[0].c, *b = s.eye[1].c;
        // his face may look a little to one side of his model (Miles: by 10 degrees and 2 cm): turned and moved straight first
        const float mid[2] = {0.5f * (a[0] + b[0]), 0.5f * (a[1] + b[1])}, way[2] = {s.eye[0].f[0] + s.eye[1].f[0], s.eye[0].f[1] + s.eye[1].f[1]};
        const float turn = std::atan2(way[0], -way[1]), c = std::cos(turn), n = std::sin(turn), off = mid[0] * c + mid[1] * n;
        if (big > 1.6f * small || std::fabs(a[2] - b[2]) > 1.2f || std::fabs(turn) > 0.45f || std::fabs(off) > 2.5f || (straight != nullptr && std::fabs(off) > 0.6f)) {
            s.why = "what looks like his lenses are no pair";
            return s;
        }
        if (straight == nullptr && (std::fabs(turn) > 0.03f || std::fabs(off) > 0.15f)) {
            MaskHead again = h;
            const auto round = [&](std::vector<float>& p, float back) {
                for (std::size_t k = 0; k + 2 < p.size(); k += 3) {
                    const float x = p[k], y = p[k + 1];
                    p[k] = x * c + y * n - back, p[k + 1] = y * c - x * n;
                }
            };
            for (MaskHead::Piece& q : again.pieces) round(q.mesh.pos, off), round(q.mesh.nrm, 0);
            MaskEye eyes[2] = {s.eye[0], s.eye[1]};
            for (MaskEye& e : eyes) {
                std::vector<float> at(e.c, e.c + 3), faces(e.f, e.f + 3);
                round(at, off), round(faces, 0);
                std::copy(at.begin(), at.end(), e.c), std::copy(faces.begin(), faces.end(), e.f);
            }
            MaskShape t = mask_of_head(again, eyes);
            t.turned = turn * 57.2958f, t.moved = off;
            return t;
        }
    }
    {  // its hem first
        const Hem hem = hem_of(m, 0.5f * (s.eye[0].c[2] + s.eye[1].c[2]));
        s.hem = hem.z, s.hem_rise = hem.rise;
        Cut knife(m, [&](const float p[3]) { return hem.off(p); });
        std::vector<Tri> keep;
        for (const Tri& t : std::vector<Tri>(m.tri)) knife.split(t, [&](bool below, const Tri& q) { if (!below) keep.push_back(q); });
        m.tri = std::move(keep);
    }
    // the head cut along both edges
    const auto off = [&](const float p[3]) {
        const int e = p[0] > 0 ? 0 : 1;
        const float out = look[e].out(p);
        if (std::fabs(out) > kDeep) return 50.0f;
        float q[2];
        look[e].flat(p, q[0], q[1]);
        if (std::fabs(q[0]) > kReach || std::fabs(q[1]) > kReach) return 50.0f;
        return off_line(loop[e], q);
    };
    refine(m, 0.38f, off);
    Cut knife(m, off);
    const std::vector<float>& d = knife.d;
    const std::vector<std::uint8_t>& on_line = knife.on_line;
    std::vector<Tri> out, in[2], glass;
    for (std::size_t k = 0; k < m.tri.size(); k++) {
        const Tri t = m.tri[k];
        const int e = m.at(t.v[0])[0] + m.at(t.v[1])[0] + m.at(t.v[2])[0] > 0 ? 0 : 1;
        if (t.kind == MaskHead::kLens) {
            glass.push_back(t);
            continue;
        }
        knife.split(t, [&](bool to_lens, const Tri& q) { (to_lens ? in[e] : out).push_back(q); });
    }
    if (!glass.empty()) {  // (a lens piece goes on a little under its frame, as he has it; more of it would stand out of the lining)
        Cut cutter(m, [&](const float p[3]) { return off(p) - 0.12f; });
        for (const Tri& t : glass) {
            const int e = m.at(t.v[0])[0] + m.at(t.v[1])[0] + m.at(t.v[2])[0] > 0 ? 0 : 1;
            cutter.split(t, [&](bool inside, const Tri& q) { if (inside) in[e].push_back(q); });
        }
    }
    // a lens: of his lens pieces if he has them, else of the mask itself; the one nearest to the look where there are layers
    const auto build = [&](const std::vector<Tri>& from, MaskMesh& to, std::vector<std::uint32_t>* places, const auto& take) {
        std::unordered_map<std::uint32_t, std::uint32_t> at;
        for (const Tri& t : from) {
            if (!take(t)) continue;
            const std::uint32_t p[3] = {m.corner[t.v[0]].place, m.corner[t.v[1]].place, m.corner[t.v[2]].place};
            if (p[0] == p[1] || p[1] == p[2] || p[2] == p[0]) continue;
            for (const std::uint32_t c : t.v) {
                const auto [it, fresh] = at.emplace(c, static_cast<std::uint32_t>(to.verts()));
                if (fresh) {
                    to.pos.insert(to.pos.end(), m.at(c), m.at(c) + 3);
                    to.nrm.insert(to.nrm.end(), m.corner[c].nrm, m.corner[c].nrm + 3);
                    to.uv.insert(to.uv.end(), m.corner[c].uv, m.corner[c].uv + 2);
                    if (places != nullptr) places->push_back(m.corner[c].place);
                }
                to.idx.push_back(it->second);
            }
        }
    };
    for (int e = 0; e < 2; e++) {
        std::map<int, float> votes;
        for (const Tri& t : in[e]) {
            if ((t.kind == MaskHead::kLens) != (how[e] == kPiece)) continue;
            float x[3], y[3], z[3];
            for (int j = 0; j < 3; j++) x[j] = m.at(t.v[1])[j] - m.at(t.v[0])[j], y[j] = m.at(t.v[2])[j] - m.at(t.v[0])[j];
            cross(x, y, z);
            votes[t.picture] += std::sqrt(dot(z, z));
        }
        float most = 0;
        int picture = -1;
        for (const auto& [p, n] : votes) if (n > most) most = n, picture = p;
        if (picture < 0 || (e == 1 && picture != s.lens_picture)) {
            s.why = "no lens of one picture";
            return s;
        }
        s.lens_picture = picture;
        const std::size_t before = s.lens.tris();
        build(in[e], s.lens, nullptr, [&](const Tri& t) { return t.picture == picture && (t.kind == MaskHead::kLens) == (how[e] == kPiece); });
        if (s.lens.tris() < before + 6) {
            s.why = "a lens of nothing";
            return s;
        }
    }
    // the cloth, picture by picture; a lens piece's edge under its frame is no cloth
    std::map<std::pair<int, bool>, long> pictures;
    for (const Tri& t : out) pictures[{t.picture, t.over != 0}]++;
    for (const auto& [way, n] : pictures) {
        MaskGroup g;
        g.first = static_cast<int>(s.cloth.idx.size()), g.picture = way.first, g.over = way.second;
        build(out, s.cloth, &s.weld, [&](const Tri& t) { return t.picture == g.picture && (t.over != 0) == g.over; });
        g.count = static_cast<int>(s.cloth.idx.size()) - g.first;
        if (g.count <= 0) continue;
        {  // a picture in crumbs, a few dots each: a wide filter there reads its neighbours' colours (Miles: 757 of them, 27 dots each)
            std::vector<std::uint32_t> of(s.cloth.verts());
            for (std::size_t k = 0; k < of.size(); k++) of[k] = static_cast<std::uint32_t>(k);
            const auto root = [&](std::uint32_t k) { while (of[k] != k) k = of[k] = of[of[k]]; return k; };
            float area = 0;
            for (std::size_t k = static_cast<std::size_t>(g.first); k < s.cloth.idx.size(); k += 3) {
                const std::uint32_t* v = &s.cloth.idx[k];
                of[root(v[1])] = root(v[0]), of[root(v[2])] = root(v[0]);
                const float *a = &s.cloth.uv[v[0] * 2], *b = &s.cloth.uv[v[1] * 2], *c = &s.cloth.uv[v[2] * 2];
                area += 0.5f * std::fabs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]));
            }
            std::vector<std::uint32_t> crumbs;
            for (std::size_t k = static_cast<std::size_t>(g.first); k < s.cloth.idx.size(); k++) crumbs.push_back(root(s.cloth.idx[k]));
            std::sort(crumbs.begin(), crumbs.end());
            const auto count = std::unique(crumbs.begin(), crumbs.end()) - crumbs.begin();
            const float one = area * h.dots(g.picture) / static_cast<float>(count);
            g.crumbs = one > 1 && one < 400;
        }
        s.group.push_back(g);
    }
    s.place = m.place;
    for (int e = 0; e < 2; e++) {
        MaskEye& eye = s.eye[e];
        std::vector<std::uint8_t> had(s.place.size() / 3, 0);
        const auto take = [&](std::uint32_t w) {
            if (!had[w] && (s.place[w * 3] > 0) == (e == 0)) had[w] = 1, eye.ring.push_back(w);
        };
        for (const std::uint32_t w : s.weld) if (on_line[w]) take(w);
        // (cloth with a hole of its own under the lens piece: that hole's edge)
        if (how[e] == kPiece) for (const std::uint32_t w : open_edge(s)) if (w < d.size() && d[w] > 0 && d[w] < 0.6f) take(w);
        float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, area = 0, was[2] = {};
        for (std::size_t k = 0; k <= eye.rim.size() / 3; k++) {
            float t[2];
            mask_eye_tan(eye, &eye.rim[k % (eye.rim.size() / 3) * 3], t);
            for (int i = 0; i < 2; i++) lo[i] = std::min(lo[i], t[i]), hi[i] = std::max(hi[i], t[i]);
            if (k > 0) area += (was[0] * t[1] - was[1] * t[0]) / 2;
            was[0] = t[0], was[1] = t[1];
        }
        eye.width = eye.glass_width = (hi[0] - lo[0]) * eye.dist, eye.height = eye.glass_height = (hi[1] - lo[1]) * eye.dist;
        eye.area = std::fabs(area) * eye.dist * eye.dist;
        if (eye.ring.size() < 8 || eye.width < 1.5f || eye.height < 1.0f) {
            s.why = "an eye opening with no size";
            return s;
        }
        eye.ok = true;
    }
    s.how = how[0] == how[1] ? how[0] : kPainted, s.gap = gap;
    s.holes = 2, s.parts = static_cast<int>(s.group.size());
    s.ok = s.cloth.tris() >= 100;
    if (!s.ok) s.why = "too little cloth round his lenses";
    return s;
}
// What of his cloth his eyes in the mask see, dot by dot from each eye as it is worn:
//  - of the layers on it (gold lines, a frame's edge) those before a place where there is no cloth of his. The others are left out of the
//    view: drawn in at the nose they would stand out of the lining as splinters; so no layer is missed where it was all there was;
//  - what shows no wider than half a millimetre, a layer through a crack between two edges of his cloth or one cloth that comes a hair through another,
//    is drawn in the colour of the cloth beside it (MaskGroup::within), and as it is only in the hand.
// Tells how many layers' triangles are kept.
inline int mask_layers(MaskShape& s, const MaskShell& h) {
    using namespace mask_head_detail;
    bool any = false;
    for (const MaskGroup& g : s.group) any = any || g.over || g.picture != s.group[0].picture;
    if (!any) return 0;
    constexpr std::size_t kN = 900;
    constexpr float kTan = 1.7f;  // (60 degrees to each side: past the edge of every view)
    const std::size_t tris = s.cloth.tris();
    std::vector<const MaskGroup*> of(tris, nullptr);
    for (const MaskGroup& g : s.group) for (int t = g.first / 3; t < (g.first + g.count) / 3; t++) of[static_cast<std::size_t>(t)] = &g;
    std::vector<std::uint8_t> seen(tris, 0);  // 1: in slivers alone; 2: more
    for (int e = 0; e < 2; e++) {
        const float eye = e == 0 ? -h.half_ipd : h.half_ipd;
        const auto dots = [&](const MaskMesh& m, std::size_t t, const auto& give) {  // (dot, 1 / its way ahead); false: no more of it
            float x[3], y[3], w[3];
            for (std::size_t k = 0; k < 3; k++) {
                float p[3];
                h.place(&m.pos[m.idx[t * 3 + k] * 3], p);
                if (p[2] > -0.003f) return;  // (beside or behind the eye)
                x[k] = ((p[0] - eye) / -p[2] / kTan * 0.5f + 0.5f) * kN, y[k] = (p[1] / -p[2] / kTan * 0.5f + 0.5f) * kN, w[k] = -1 / p[2];
            }
            const float d = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (std::fabs(d) < 1e-6f) return;
            constexpr int kLast = static_cast<int>(kN) - 1;
            const int y0 = std::max(0, static_cast<int>(std::ceil(std::min({y[0], y[1], y[2]}) - 0.5f))), y1 = std::min(kLast, static_cast<int>(std::floor(std::max({y[0], y[1], y[2]}) - 0.5f)));
            const int x0 = std::max(0, static_cast<int>(std::ceil(std::min({x[0], x[1], x[2]}) - 0.5f))), x1 = std::min(kLast, static_cast<int>(std::floor(std::max({x[0], x[1], x[2]}) - 0.5f)));
            for (int j = y0; j <= y1; j++) {
                for (int i = x0; i <= x1; i++) {
                    const float a = static_cast<float>(i) + 0.5f - x[0], b = static_cast<float>(j) + 0.5f - y[0];
                    const float u = (a * (y[2] - y[0]) - (x[2] - x[0]) * b) / d, v = ((x[1] - x[0]) * b - a * (y[1] - y[0])) / d;
                    if (u >= -1e-4f && v >= -1e-4f && u + v <= 1.0001f && !give(static_cast<std::size_t>(j) * kN + static_cast<std::size_t>(i), w[0] + u * (w[1] - w[0]) + v * (w[2] - w[0]))) return;
                }
            }
        };
        constexpr int kEmpty = -1, kGlass = -2;
        std::vector<int> what(kN * kN, kEmpty);  // the nearest at each dot: a triangle of his plain cloth, his lens, nothing
        std::vector<float> near_(kN * kN, 0);
        const auto put = [&](int it) {
            return [&, it](std::size_t i, float w) {
                if (w > near_[i]) near_[i] = w, what[i] = it;
                return true;
            };
        };
        for (std::size_t t = 0; t < s.lens.tris(); t++) dots(s.lens, t, put(kGlass));
        for (std::size_t t = 0; t < tris; t++) if (of[t] != nullptr && !of[t]->over) dots(s.cloth, t, put(static_cast<int>(t)));
        // a dot is of a place kWide dots across and high of one picture, or only of a sliver
        const auto kind = [&](std::size_t i) { return what[i] < 0 ? what[i] : of[static_cast<std::size_t>(what[i])]->picture; };
        constexpr std::size_t kWide = 5;  // (a degree: half a millimetre of the cloth at his nose)
        std::vector<std::uint8_t> wide(kN * kN, 0), run(kN * kN, 0), high(kN * kN, 0);
        for (std::size_t y = 0; y < kN; y++) {
            for (std::size_t x = 0; x < kN; x++) {
                const std::size_t i = y * kN + x;
                const int k = kind(i);
                run[i] = x > 0 && kind(i - 1) == k ? static_cast<std::uint8_t>(std::min<std::size_t>(run[i - 1] + 1u, kWide)) : std::uint8_t{1};
                if (run[i] < kWide) continue;
                high[i] = y > 0 && high[i - kN] > 0 && kind(i - kN) == k ? static_cast<std::uint8_t>(std::min<std::size_t>(high[i - kN] + 1u, kWide)) : std::uint8_t{1};
                for (std::size_t q = 0; high[i] == kWide && q < kWide * kWide; q++) wide[i - (q / kWide) * kN - q % kWide] = 1;
            }
        }
        const auto told = [&](std::size_t t, std::size_t i) { seen[t] = std::max<std::uint8_t>(seen[t], wide[i] != 0 ? 2 : 1); };
        for (std::size_t i = 0; i < what.size(); i++) if (what[i] >= 0) told(static_cast<std::size_t>(what[i]), i);
        for (std::size_t t = 0; t < tris; t++) {
            if (of[t] == nullptr || !of[t]->over) continue;
            dots(s.cloth, t, [&](std::size_t i, float) {
                if (what[i] == kEmpty) told(t, i);
                return seen[t] < 2;
            });
        }
    }
    // the slivers in the colour of the cloth beside them (another picture's: a crack may lie in the same one's)
    std::map<int, std::vector<std::uint32_t>> closed;  // (group of that cloth: triangles)
    for (std::size_t t = 0; t < tris; t++) {
        if (seen[t] != 1 || of[t] == nullptr || of[t]->within) continue;
        const std::uint32_t v[3] = {s.cloth.idx[t * 3], s.cloth.idx[t * 3 + 1], s.cloth.idx[t * 3 + 2]};
        float c[3] = {}, best = 1e30f;
        for (std::size_t q = 0; q < 9; q++) c[q % 3] += s.cloth.pos[v[q / 3] * 3 + q % 3] / 3;
        int at = -1;
        std::uint32_t beside = 0;
        for (std::size_t q = 0; q < tris * 3; q++) {
            const MaskGroup* const g = of[q / 3];
            if (g == nullptr || g->over || g->within || seen[q / 3] != 2 || g->picture == of[t]->picture) continue;
            const std::uint32_t u = s.cloth.idx[q];
            const float* a = &s.cloth.pos[u * 3];
            const float far = (a[0] - c[0]) * (a[0] - c[0]) + (a[1] - c[1]) * (a[1] - c[1]) + (a[2] - c[2]) * (a[2] - c[2]);
            if (far < best) best = far, beside = u, at = static_cast<int>(g - s.group.data());
        }
        if (at < 0) {
            seen[t] = 2;  // (nothing beside it: as it is)
            continue;
        }
        const float uv[2] = {s.cloth.uv[beside * 2], s.cloth.uv[beside * 2 + 1]};
        for (const std::uint32_t u : v) {
            const float p[3] = {s.cloth.pos[u * 3], s.cloth.pos[u * 3 + 1], s.cloth.pos[u * 3 + 2]}, d[3] = {s.cloth.nrm[u * 3], s.cloth.nrm[u * 3 + 1], s.cloth.nrm[u * 3 + 2]};
            const std::uint32_t place = s.weld[u];
            closed[at].push_back(static_cast<std::uint32_t>(s.cloth.verts()));
            s.cloth.pos.insert(s.cloth.pos.end(), p, p + 3), s.cloth.nrm.insert(s.cloth.nrm.end(), d, d + 3), s.cloth.uv.insert(s.cloth.uv.end(), uv, uv + 2), s.weld.push_back(place);
        }
    }
    int kept = 0;
    std::vector<MaskGroup> group;
    for (const MaskGroup& g : s.group) {
        std::vector<std::uint32_t> part[2];  // drawn in the mask, only in the hand
        for (int t = g.first / 3; t < (g.first + g.count) / 3; t++) {
            const std::uint8_t k = seen[static_cast<std::size_t>(t)];
            auto& to = part[g.within || (g.over ? k == 2 : k != 1) ? 0 : 1];
            to.insert(to.end(), &s.cloth.idx[static_cast<std::size_t>(t) * 3], &s.cloth.idx[static_cast<std::size_t>(t) * 3] + 3);
        }
        kept += g.over ? static_cast<int>(part[0].size() / 3) : 0;
        std::copy(part[1].begin(), part[1].end(), std::copy(part[0].begin(), part[0].end(), s.cloth.idx.begin() + g.first));
        for (int k = 0; k < 2; k++) {
            MaskGroup q = g;
            q.first = g.first + (k == 0 ? 0 : static_cast<int>(part[0].size())), q.count = static_cast<int>(part[k].size()), q.over = k == 1;
            if (q.count > 0) group.push_back(q);
        }
    }
    for (const auto& [at, idx] : closed) {
        MaskGroup q = s.group[static_cast<std::size_t>(at)];
        q.first = static_cast<int>(s.cloth.idx.size()), q.count = static_cast<int>(idx.size()), q.over = false, q.within = true;
        s.cloth.idx.insert(s.cloth.idx.end(), idx.begin(), idx.end());
        group.push_back(q);
    }
    s.group = std::move(group);
    return kept;
}
// The lens's own colour: the mean of its picture over it (all of it is glass; never quite black: it is seen as cords and as a veil).
inline void mask_head_tint(const MaskHead& h, const MaskShape& s, float tint[3]) {
    double sum[3] = {}, n = 0;
    for (std::size_t t = 0; t + 2 < s.lens.idx.size(); t += 3) {
        float uv[2] = {};
        for (std::size_t k = 0; k < 3; k++) for (std::size_t i = 0; i < 2; i++) uv[i] += s.lens.uv[s.lens.idx[t + k] * 2 + i] / 3;
        const std::uint8_t* px = h.texel(s.lens_picture, uv[0], uv[1]);
        for (int i = 0; i < 3; i++) sum[i] += px[i] / 255.0;
        n++;
    }
    for (int i = 0; i < 3; i++) tint[i] = n > 0 ? std::max(0.05f, static_cast<float>(sum[i] / n)) : 1.0f;
}
inline const char* mask_how(int how) {
    static const char* const kWords[] = {"the suit's holes", "pieces of their own", "what the shapes round them leave free", "painted in his picture"};
    return kWords[std::clamp(how, 0, 3)];
}

}  // namespace tvr
