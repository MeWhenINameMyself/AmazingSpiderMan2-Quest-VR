// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57): the mask of the suit he wears, out of the game's own model as it is drawn (gl/mask_tap.h):
// its cloth (the head's triangles), its eye openings (the holes in that cloth: every suit's lens piece fills one, the paper bag's
// are open), its lenses, and where to look from so an opening is seen as its lens faces: its true shape. Pure (no GL).
// Bind space: centimetres, Z up, he looks along -Y, his left is +X.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace tvr {

struct MaskMesh {
    std::vector<float> pos, nrm, uv;  // 3, 3, 2 a vertex
    std::vector<std::uint32_t> idx;
    size_t verts() const { return pos.size() / 3; }
    size_t tris() const { return idx.size() / 3; }
    void clear() { pos.clear(), nrm.clear(), uv.clear(), idx.clear(); }
};

struct MaskEye {  // one opening, [0] his left
    bool ok = false;
    bool lens = false;               // a lens piece fills it (false: an open hole)
    std::vector<std::uint32_t> ring; // its edge: welded vertices of the cloth, in order round it
    float c[3] = {}, f[3] = {}, r[3] = {}, u[3] = {};  // its middle; the way it faces; right and up as seen from inside
    float dist = 9.0f;               // the look at it is from this far inside
    float width = 0, height = 0;     // the hole's, cm
    float area = 0;                  // cm2
    // what is seen through (mask_glass): the glass's own edge, evenly round it, 3 a place, bind space; the frame painted on the
    // lens piece round it (its mean width, cm; 0: none, the glass fills the hole)
    std::vector<float> rim;
    float glass_width = 0, glass_height = 0, frame = 0;
    std::vector<float> rim_colour;   // a character's (mask_head.h): what is just outside each place of the edge, 3 a place (none: a suit's)
};
struct MaskGroup {  // a character's cloth is of several pictures: so many of its indices from there have that one
    int first = 0, count = 0, picture = 0;
    bool over = false;  // lies on his other cloth: not seen from in the mask
    bool within = false;  // closes a crack of it, seen from in the mask alone (mask_layers)
    bool crumbs = false;  // its picture is in crumbs a few dots wide: read close up without a look beside (kMaskFs, u_crumbs)
};

struct MaskShape {
    bool ok = false;
    const char* why = "";
    MaskMesh cloth, lens;
    std::vector<std::uint32_t> weld;       // cloth vertex -> welded place
    std::vector<float> place;              // 3 a welded place
    MaskEye eye[2];
    int holes = 0, parts = 0, left_out = 0;
    // a character's mask, cut from his own head (mask_head.h); empty: a suit's, all of one picture
    std::vector<MaskGroup> group;
    int lens_picture = -1;
    int how = 0;      // how his lenses were found (mask_how)
    float gap = 0;    // the widest gap closed for it, cm
    float grain = 0;   // (a painted lens: how wide a dot of its picture is on him, cm)
    float lifted = 0;  // the most a layer of its own was lifted off the cloth it dipped into, cm
    float hem = 0, hem_rise = 0;  // (the line round his neck a character's mask was cut at: height at his middle, and its rise to the nape)
    float turned = 0, moved = 0;  // his face looked so many degrees to his left, and stood so many cm to it: set straight
};

namespace mask_detail {
inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void cross(const float* a, const float* b, float* o) {
    const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    o[0] = x, o[1] = y, o[2] = z;
}
inline bool unit(float* a) {
    const float l = std::sqrt(dot(a, a));
    if (!(l > 1e-8f)) return false;
    a[0] /= l, a[1] /= l, a[2] /= l;
    return true;
}
struct Sets {
    std::vector<int> up;
    explicit Sets(size_t n) : up(n) {
        for (size_t i = 0; i < n; i++) up[i] = static_cast<int>(i);
    }
    int root(int a) {
        while (up[static_cast<size_t>(a)] != a) a = up[static_cast<size_t>(a)] = up[static_cast<size_t>(up[static_cast<size_t>(a)])];
        return a;
    }
    void join(int a, int b) { up[static_cast<size_t>(root(a))] = root(b); }
};
}  // namespace mask_detail

// Places within half a millimetre are one (the model's seams).
inline void mask_weld(const std::vector<float>& pos, std::vector<std::uint32_t>& weld, std::vector<float>& place) {
    std::map<std::array<int, 3>, std::uint32_t> at;
    weld.clear(), place.clear();
    for (size_t v = 0; v + 2 < pos.size(); v += 3) {
        std::array<int, 3> k;
        for (int i = 0; i < 3; i++) k[static_cast<size_t>(i)] = static_cast<int>(std::lround(pos[v + static_cast<size_t>(i)] * 20.0f));
        const auto [it, fresh] = at.emplace(k, static_cast<std::uint32_t>(place.size() / 3));
        if (fresh) place.insert(place.end(), pos.begin() + static_cast<std::ptrdiff_t>(v), pos.begin() + static_cast<std::ptrdiff_t>(v) + 3);
        weld.push_back(it->second);
    }
}

// The holes in the cloth, each as its places in order round it.
inline std::vector<std::vector<std::uint32_t>> mask_holes(const std::vector<std::uint32_t>& idx, const std::vector<std::uint32_t>& weld) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edge;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const std::uint32_t v[3] = {weld[idx[t]], weld[idx[t + 1]], weld[idx[t + 2]]};
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
        for (int i = 0; i < 3; i++) edge[std::minmax(v[i], v[(i + 1) % 3])]++;
    }
    std::map<std::uint32_t, std::vector<std::uint32_t>> next;
    for (const auto& [e, n] : edge) {
        if (n == 1) next[e.first].push_back(e.second), next[e.second].push_back(e.first);
    }
    std::vector<std::vector<std::uint32_t>> out;
    while (!next.empty()) {
        std::vector<std::uint32_t> ring;
        std::uint32_t at = next.begin()->first;
        for (;;) {
            ring.push_back(at);
            auto it = next.find(at);
            if (it == next.end() || it->second.empty()) {
                if (it != next.end()) next.erase(it);
                break;
            }
            const std::uint32_t to = it->second.back();
            it->second.pop_back();
            if (it->second.empty()) next.erase(it);
            auto back = next.find(to);
            if (back != next.end()) {
                auto& b = back->second;
                const auto f = std::find(b.begin(), b.end(), at);
                if (f != b.end()) b.erase(f);
                if (b.empty() && to != ring.front()) next.erase(back);
            }
            if (to == ring.front()) break;
            at = to;
            if (ring.size() > 4096) break;
        }
        if (ring.size() >= 3) out.push_back(std::move(ring));
    }
    return out;
}

// The look at an opening from `dist` cm behind it, along the way it faces.
inline bool mask_eye_basis(MaskEye& e, const float normal[3]) {
    using namespace mask_detail;
    std::copy(normal, normal + 3, e.f);
    if (!unit(e.f)) return false;
    if (e.f[1] > 0) e.f[0] = -e.f[0], e.f[1] = -e.f[1], e.f[2] = -e.f[2];  // (out of the face, -Y)
    const float up[3] = {0, 0, 1};
    cross(e.f, up, e.r);
    if (!unit(e.r)) return false;
    cross(e.r, e.f, e.u);
    return true;
}
// a bind place as the look sees it: tangents (right, up) and how far ahead
inline float mask_eye_tan(const MaskEye& e, const float p[3], float t[2]) {
    using namespace mask_detail;
    const float d[3] = {p[0] - e.c[0] + e.f[0] * e.dist, p[1] - e.c[1] + e.f[1] * e.dist, p[2] - e.c[2] + e.f[2] * e.dist};
    const float z = dot(d, e.f);
    const float q = std::fabs(z) > 1e-3f ? z : 1e-3f;
    t[0] = dot(d, e.r) / q, t[1] = dot(d, e.u) / q;
    return z;
}

// `cloth`: the head's triangles; `lens`: his lens piece's (none: the bag). Everything of the mask from them.
inline MaskShape mask_shape(MaskMesh cloth, MaskMesh lens) {
    using namespace mask_detail;
    MaskShape s;
    if (cloth.tris() < 40) {
        s.why = "too little of the head's cloth was read";
        return s;
    }
    std::vector<std::uint32_t> weld;
    std::vector<float> place;
    mask_weld(cloth.pos, weld, place);
    const auto rings = mask_holes(cloth.idx, weld);
    s.holes = static_cast<int>(rings.size());
    // an eye: a hole in the face, all on one side; of two on a side (a head under the bag) the one farther out
    int pick[2] = {-1, -1};
    float front[2] = {1e9f, 1e9f};
    for (size_t k = 0; k < rings.size(); k++) {
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, mid[3] = {};
        for (const std::uint32_t v : rings[k]) {
            for (int i = 0; i < 3; i++) {
                const float x = place[v * 3 + static_cast<size_t>(i)];
                lo[i] = std::min(lo[i], x), hi[i] = std::max(hi[i], x), mid[i] += x / static_cast<float>(rings[k].size());
            }
        }
        const bool one_side = lo[0] > 0.2f || hi[0] < -0.2f;
        const float across = std::max(hi[0] - lo[0], hi[1] - lo[1]);
        if (!one_side || mid[1] > -2.0f || mid[2] < 158.0f || mid[2] > 184.0f || across < 1.5f || across > 14.0f || hi[2] - lo[2] < 1.2f) continue;
        const int side = mid[0] > 0 ? 0 : 1;
        if (mid[1] < front[side]) front[side] = mid[1], pick[side] = static_cast<int>(k);
    }
    if (pick[0] < 0 || pick[1] < 0) {
        s.why = "no eye openings in the head's cloth";
        return s;
    }
    // the cloth's own piece: whatever hangs together with the eyes (the head under the bag is no part of the bag)
    Sets sets(place.size() / 3);
    for (size_t t = 0; t + 2 < cloth.idx.size(); t += 3) {
        sets.join(static_cast<int>(weld[cloth.idx[t]]), static_cast<int>(weld[cloth.idx[t + 1]]));
        sets.join(static_cast<int>(weld[cloth.idx[t]]), static_cast<int>(weld[cloth.idx[t + 2]]));
    }
    const int own = sets.root(static_cast<int>(rings[static_cast<size_t>(pick[0])][0]));
    const int own2 = sets.root(static_cast<int>(rings[static_cast<size_t>(pick[1])][0]));
    std::vector<std::uint32_t> keep;
    std::map<int, int> parts;
    for (size_t t = 0; t + 2 < cloth.idx.size(); t += 3) {
        const int r = sets.root(static_cast<int>(weld[cloth.idx[t]]));
        parts[r]++;
        if (r == own || r == own2) keep.insert(keep.end(), {cloth.idx[t], cloth.idx[t + 1], cloth.idx[t + 2]});
        else s.left_out++;
    }
    s.parts = static_cast<int>(parts.size());
    cloth.idx = std::move(keep);
    // each lens piece's triangles by side; what is on his back (one suit wears a badge of the same stuff) is no lens
    std::vector<std::uint32_t> glass[2];
    for (size_t t = 0; t + 2 < lens.idx.size(); t += 3) {
        float m[3] = {};
        for (int k = 0; k < 3; k++) {
            for (int i = 0; i < 3; i++) m[i] += lens.pos[lens.idx[t + static_cast<size_t>(k)] * 3 + static_cast<size_t>(i)] / 3;
        }
        if (m[1] > 2.0f || m[2] < 158.0f || m[2] > 186.0f) continue;
        auto& g = glass[m[0] > 0 ? 0 : 1];
        g.insert(g.end(), {lens.idx[t], lens.idx[t + 1], lens.idx[t + 2]});
    }
    lens.idx = glass[0];
    lens.idx.insert(lens.idx.end(), glass[1].begin(), glass[1].end());
    for (int e = 0; e < 2; e++) {
        MaskEye& eye = s.eye[e];
        eye.ring = rings[static_cast<size_t>(pick[e])];
        eye.lens = glass[e].size() >= 9;
        // the way it faces and its middle: its lens's triangles weighed by their size, or the hole's own edge
        float n[3] = {}, c[3] = {}, whole = 0;
        const auto add = [&](const float* a, const float* b, const float* d) {
            float x[3], y[3], z[3];
            for (int i = 0; i < 3; i++) x[i] = b[i] - a[i], y[i] = d[i] - a[i];
            cross(x, y, z);
            const float area = std::sqrt(dot(z, z));
            for (int i = 0; i < 3; i++) n[i] += z[i], c[i] += (a[i] + b[i] + d[i]) / 3 * area;
            whole += area;
        };
        if (eye.lens) {
            for (size_t t = 0; t < glass[e].size(); t += 3) add(&lens.pos[glass[e][t] * 3], &lens.pos[glass[e][t + 1] * 3], &lens.pos[glass[e][t + 2] * 3]);
        } else {
            float m[3] = {};
            for (const std::uint32_t v : eye.ring) {
                for (int i = 0; i < 3; i++) m[i] += place[v * 3 + static_cast<size_t>(i)] / static_cast<float>(eye.ring.size());
            }
            for (size_t k = 0; k < eye.ring.size(); k++) add(m, &place[eye.ring[k] * 3], &place[eye.ring[(k + 1) % eye.ring.size()] * 3]);
        }
        if (!(whole > 1e-3f)) {
            s.why = "an eye opening with no size";
            return s;
        }
        for (int i = 0; i < 3; i++) eye.c[i] = c[i] / whole;
        if (!mask_eye_basis(eye, n)) {
            s.why = "an eye opening that faces nowhere";
            return s;
        }
        float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, area = 0, was[2] = {};
        for (size_t k = 0; k <= eye.ring.size(); k++) {
            float t[2];
            mask_eye_tan(eye, &place[eye.ring[k % eye.ring.size()] * 3], t);
            for (int i = 0; i < 2; i++) lo[i] = std::min(lo[i], t[i]), hi[i] = std::max(hi[i], t[i]);
            if (k > 0) area += (was[0] * t[1] - was[1] * t[0]) / 2;
            was[0] = t[0], was[1] = t[1];
        }
        eye.width = (hi[0] - lo[0]) * eye.dist, eye.height = (hi[1] - lo[1]) * eye.dist;
        eye.area = std::fabs(area) * eye.dist * eye.dist;
        eye.ok = true;
    }
    s.cloth = std::move(cloth);
    s.lens = std::move(lens);
    s.weld = std::move(weld);
    s.place = std::move(place);
    s.ok = true;
    return s;
}

// How well a lens piece brought to bind space sits in the cloth's eye holes: the mean way (cm) from each hole's edge to the
// nearest of its vertices (his lenses are drawn a step apart from his body: the frame where they agree is the one kept).
inline std::vector<float> mask_ring_places(const MaskMesh& cloth) {
    std::vector<std::uint32_t> weld;
    std::vector<float> place, out;
    mask_weld(cloth.pos, weld, place);
    for (const auto& ring : mask_holes(cloth.idx, weld)) {
        float mid[3] = {};
        for (const std::uint32_t v : ring) {
            for (size_t i = 0; i < 3; i++) mid[i] += place[v * 3 + i] / static_cast<float>(ring.size());
        }
        if (mid[1] > -2.0f || mid[2] < 158.0f || std::fabs(mid[0]) < 1.0f) continue;
        for (const std::uint32_t v : ring) out.insert(out.end(), {place[v * 3], place[v * 3 + 1], place[v * 3 + 2]});
    }
    return out;
}
inline float mask_gap(const std::vector<float>& ring, const std::vector<float>& lens) {
    double sum = 0;
    for (size_t v = 0; v < ring.size(); v += 3) {
        float best = 1e9f;
        for (size_t k = 0; k + 2 < lens.size(); k += 3) {
            const float x = lens[k] - ring[v], y = lens[k + 1] - ring[v + 1], z = lens[k + 2] - ring[v + 2];
            best = std::min(best, x * x + y * y + z * z);
        }
        sum += std::sqrt(best);
    }
    return ring.empty() ? 1e9f : static_cast<float>(sum * 3 / static_cast<double>(ring.size()));
}
inline float mask_lens_gap(const MaskMesh& cloth, const std::vector<float>& lens) { return mask_gap(mask_ring_places(cloth), lens); }

// The biggest opening alone counts (specks of the texture's compression are none).
// The pieces a picture of dots falls into (joined side by side, not corner to corner), row by row in runs: item 84, a character's
// mask asks for them some hundred times.
struct MaskRuns {
    struct Run {
        int from, to, of;  // dots from..to - 1 of the picture; its piece's first run
    };
    std::vector<Run> run;
    int root(int r) {
        while (run[static_cast<size_t>(r)].of != r) r = run[static_cast<size_t>(r)].of = run[static_cast<size_t>(run[static_cast<size_t>(r)].of)].of;
        return r;
    }
    MaskRuns(const std::vector<std::uint8_t>& dots, int n, bool set) {
        size_t above = 0;  // (the first run of the row above that may still touch)
        for (int y = 0; y * n < static_cast<int>(dots.size()); y++) {
            const size_t row = run.size();
            const std::uint8_t* d = &dots[static_cast<size_t>(y * n)];
            for (int x = 0; x < n;) {
                while (x < n && (d[x] != 0) != set) x++;
                if (x >= n) break;
                const int from = x;
                while (x < n && (d[x] != 0) == set) x++;
                run.push_back({y * n + from, y * n + x, static_cast<int>(run.size())});
            }
            for (size_t r = row; r < run.size(); r++) {
                while (above < row && run[above].to + n <= run[r].from) above++;
                for (size_t a = above; a < row && run[a].from + n < run[r].to; a++) {
                    const int p = root(static_cast<int>(a)), q = root(static_cast<int>(r));
                    if (p != q) run[static_cast<size_t>(std::max(p, q))].of = std::min(p, q);
                }
            }
            above = row;
        }
    }
};
inline void mask_keep_biggest(std::vector<std::uint8_t>& open, int n) {
    MaskRuns p(open, n, true);
    std::vector<int> count(p.run.size(), 0);
    for (size_t r = 0; r < p.run.size(); r++) count[static_cast<size_t>(p.root(static_cast<int>(r)))] += p.run[r].to - p.run[r].from;
    int best = -1;
    for (size_t r = 0; r < count.size(); r++) if (count[r] > (best < 0 ? 0 : count[static_cast<size_t>(best)])) best = static_cast<int>(r);
    std::fill(open.begin(), open.end(), std::uint8_t{0});
    for (size_t r = 0; r < p.run.size(); r++) if (p.root(static_cast<int>(r)) == best) std::fill(open.begin() + p.run[r].from, open.begin() + p.run[r].to, std::uint8_t{1});
}

// The edge of the open dots, in order round it (Moore's walk), from a picture n x n.
inline std::vector<std::pair<int, int>> mask_trace(const std::vector<std::uint8_t>& open, int n) {
    const auto on = [&](int x, int y) { return x >= 0 && y >= 0 && x < n && y < n && open[static_cast<size_t>(y * n + x)] != 0; };
    static constexpr int kX[8] = {1, 1, 0, -1, -1, -1, 0, 1}, kY[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    std::vector<std::pair<int, int>> out;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            if (!on(x, y)) continue;
            int cx = x, cy = y, back = 5;
            for (int guard = 0; guard < n * 16; guard++) {
                out.emplace_back(cx, cy);
                int k = 0;
                for (; k < 8; k++) {
                    const int d = (back + 1 + k) & 7;
                    if (on(cx + kX[d], cy + kY[d])) {
                        cx += kX[d], cy += kY[d];
                        back = (d + 4) & 7;
                        break;
                    }
                }
                if (k == 8 || (cx == x && cy == y)) break;
            }
            return out;
        }
    }
    return out;
}

// `n` places evenly round a closed line of 3D places.
inline std::vector<float> mask_even(const std::vector<float>& line, int n, int smooth) {
    std::vector<float> out;
    const size_t c = line.size() / 3;
    if (c < 3) return out;
    std::vector<double> along(c + 1, 0);
    for (size_t k = 0; k < c; k++) {
        const float *a = &line[k * 3], *b = &line[(k + 1) % c * 3];
        along[k + 1] = along[k] + std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    }
    size_t k = 0;
    for (int i = 0; i < n; i++) {
        const double at = along[c] * i / n;
        while (k + 1 < c && along[k + 1] <= at) k++;
        const float t = static_cast<float>((at - along[k]) / std::max(1e-9, along[k + 1] - along[k]));
        for (size_t j = 0; j < 3; j++) out.push_back(line[k * 3 + j] + (line[(k + 1) % c * 3 + j] - line[k * 3 + j]) * t);
    }
    for (int s = 0; s < smooth; s++) {
        const std::vector<float> was = out;
        const auto m = static_cast<size_t>(n);
        for (size_t i = 0; i < m; i++) {
            for (size_t j = 0; j < 3; j++) out[i * 3 + j] = 0.5f * was[i * 3 + j] + 0.25f * (was[(i + 1) % m * 3 + j] + was[(i + m - 1) % m * 3 + j]);
        }
    }
    return out;
}

// What is seen through each opening: the lens piece's glass (its texture's alpha low; 1 where a frame is painted, `alpha`(u, v)),
// looked at as it faces, its edge walked and put back on the lens. The bag's hole, and a lens all glass: the hole's own edge.
constexpr int kMaskRim = 96;
template <class A>
void mask_glass(MaskShape& s, A&& alpha) {
    using namespace mask_detail;
    constexpr int kN = 256;
    for (int e = 0; e < 2 && s.ok; e++) {
        MaskEye& eye = s.eye[e];
        std::vector<float> ring;
        for (const std::uint32_t v : eye.ring) ring.insert(ring.end(), {s.place[v * 3], s.place[v * 3 + 1], s.place[v * 3 + 2]});
        eye.rim = mask_even(ring, kMaskRim, 1);
        eye.frame = 0;
        if (eye.lens) {
            const float half = std::max(eye.width, eye.height) / eye.dist * 0.75f;
            struct Tri { float t[3][2], z[3], uv[3][2], p[3][3]; };
            std::vector<Tri> tris;
            for (size_t t = 0; t + 2 < s.lens.idx.size(); t += 3) {
                Tri q;
                float x = 0;
                for (size_t k = 0; k < 3; k++) {
                    const std::uint32_t v = s.lens.idx[t + k];
                    std::copy(&s.lens.pos[v * 3], &s.lens.pos[v * 3] + 3, q.p[k]);
                    q.z[k] = mask_eye_tan(eye, q.p[k], q.t[k]);
                    q.uv[k][0] = s.lens.uv[v * 2], q.uv[k][1] = s.lens.uv[v * 2 + 1];
                    x += q.p[k][0];
                }
                if ((x > 0) == (e == 0) && q.z[0] > 0.3f && q.z[1] > 0.3f && q.z[2] > 0.3f) tris.push_back(q);
            }
            std::vector<float> depth(kN * kN, 1e9f), place(kN * kN * 3, 0.0f);
            std::vector<std::uint8_t> open(kN * kN, 0), any(kN * kN, 0);
            for (const Tri& q : tris) {
                float a[3][2];
                for (int k = 0; k < 3; k++) for (int i = 0; i < 2; i++) a[k][i] = (q.t[k][i] / half + 1) * 0.5f * kN;
                const float d = (a[1][0] - a[0][0]) * (a[2][1] - a[0][1]) - (a[2][0] - a[0][0]) * (a[1][1] - a[0][1]);
                if (std::fabs(d) < 1e-9f) continue;
                const int x0 = std::max(0, static_cast<int>(std::min({a[0][0], a[1][0], a[2][0]}))), x1 = std::min(kN - 1, static_cast<int>(std::max({a[0][0], a[1][0], a[2][0]})) + 1);
                const int y0 = std::max(0, static_cast<int>(std::min({a[0][1], a[1][1], a[2][1]}))), y1 = std::min(kN - 1, static_cast<int>(std::max({a[0][1], a[1][1], a[2][1]})) + 1);
                for (int y = y0; y <= y1; y++) {
                    for (int x = x0; x <= x1; x++) {
                        const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                        const float b = ((px - a[0][0]) * (a[2][1] - a[0][1]) - (a[2][0] - a[0][0]) * (py - a[0][1])) / d;
                        const float c = ((a[1][0] - a[0][0]) * (py - a[0][1]) - (px - a[0][0]) * (a[1][1] - a[0][1])) / d;
                        const float w0 = 1 - b - c;
                        if (w0 < -1e-4f || b < -1e-4f || c < -1e-4f) continue;
                        const float w[3] = {w0 / q.z[0], b / q.z[1], c / q.z[2]}, z = 1 / (w[0] + w[1] + w[2]);
                        const auto i = static_cast<size_t>(y * kN + x);
                        if (z >= depth[i]) continue;
                        depth[i] = z, any[i] = 1;
                        float uv[2] = {};
                        for (int k = 0; k < 3; k++) {
                            for (int j = 0; j < 2; j++) uv[j] += w[k] * q.uv[k][j] * z;
                            for (size_t j = 0; j < 3; j++) place[i * 3 + j] = (k == 0 ? 0.0f : place[i * 3 + j]) + w[k] * q.p[k][j] * z;
                        }
                        open[i] = alpha(uv[0], uv[1]) < 0.9f ? 1 : 0;
                    }
                }
            }
            mask_keep_biggest(open, kN);
            long n_open = 0, n_any = 0;
            for (size_t i = 0; i < open.size(); i++) n_open += open[i], n_any += any[i];
            if (n_open > n_any / 5 && n_open < n_any * 93 / 100) {  // a frame is painted round it
                std::vector<float> line;
                for (const auto& [x, y] : mask_trace(open, kN)) {
                    const float* p = &place[static_cast<size_t>(y * kN + x) * 3];
                    line.insert(line.end(), p, p + 3);
                }
                const std::vector<float> rim = mask_even(line, kMaskRim, 5);
                if (!rim.empty()) {
                    double sum = 0;
                    for (size_t k = 0; k < rim.size(); k += 3) {
                        float best = 1e9f;
                        for (size_t r = 0; r < eye.rim.size(); r += 3) {
                            best = std::min(best, std::hypot(rim[k] - eye.rim[r], rim[k + 1] - eye.rim[r + 1], rim[k + 2] - eye.rim[r + 2]));
                        }
                        sum += best;
                    }
                    eye.frame = static_cast<float>(sum / kMaskRim);
                    eye.rim = rim;
                }
            }
        }
        float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        for (size_t k = 0; k < eye.rim.size(); k += 3) {
            float t[2];
            mask_eye_tan(eye, &eye.rim[k], t);
            for (int i = 0; i < 2; i++) lo[i] = std::min(lo[i], t[i]), hi[i] = std::max(hi[i], t[i]);
        }
        eye.glass_width = (hi[0] - lo[0]) * eye.dist, eye.glass_height = (hi[1] - lo[1]) * eye.dist;
    }
}

// ---- The mask worn: the same model as a shell round the player's own two eyes, in the head's frame (metres: x right, y up, z
// back, the middle between the eyes at 0). The game's lenses sit 9 to 11 cm apart, a player's eyes 6.4: worn as it is, both eyes
// would look into the nose. So the strip between the lenses is drawn in (`nose` cm on each side) till each eye is behind its own
// lens; everything from the lens outward keeps its form. Its size (`scale`, 1 the game's own) and the eyes' place in it are such
// that each eye sees well to every side through its lens, as far down as up (mask_shell).
struct MaskShell {
    bool ok = false;
    float nose = 0, corner = 0;  // cm: drawn in on each side; the lens hole's inner corner, from the middle
    float at_y = 0, at_z = 0;    // where the eyes are in the model (bind y, z)
    float scale = 1.0f;          // about the middle of the eyes
    float clear = 0;             // tangents from straight ahead to the opening's edge, the nearest (the worse eye)
    float across = 0, inward = 0, down = 0, up = 0;  // tangents: how far one sees from straight ahead, the worse eye
    float half_ipd = 0.032f;     // metres: half of what is between the player's eyes
    float near_cm = 0;           // the nearest place of the mask to an eye, cm as worn
    float place(const float p[3], float out[3]) const {  // bind -> head frame; its size there (metres a cm)
        const float a = std::fabs(p[0]), w = a <= corner ? a * (1 - nose / std::max(corner, 1e-3f)) : a - nose, k = scale * 0.01f;
        out[0] = (p[0] > 0 ? -w : w) * k, out[1] = (p[2] - at_z) * k, out[2] = (p[1] - at_y) * k;
        return k;
    }
};
constexpr float kMaskHalfIpd = 0.032f;

// straight ahead of eye e (0 left): how far inside its opening it looks (tangents; < 0 outside)
inline float mask_gaze(const MaskShape& s, const MaskShell& h, int e, const float dir[2], float half_ipd, float* across = nullptr, float* tall = nullptr, float* down = nullptr) {
    const MaskEye& eye = s.eye[e];
    const size_t n = eye.rim.size() / 3;
    float best = 1e9f, lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    bool in = false;
    std::vector<float> t(n * 2);
    for (size_t k = 0; k < n; k++) {
        float p[3];
        h.place(&eye.rim[k * 3], p);
        const float z = std::max(0.002f, -p[2]);
        t[k * 2] = (p[0] - (e == 0 ? -half_ipd : half_ipd)) / z, t[k * 2 + 1] = p[1] / z;
        for (size_t i = 0; i < 2; i++) lo[i] = std::min(lo[i], t[k * 2 + i]), hi[i] = std::max(hi[i], t[k * 2 + i]);
    }
    for (size_t k = 0; k < n; k++) {
        const float *a = &t[k * 2], *b = &t[(k + 1) % n * 2];
        const float d[2] = {b[0] - a[0], b[1] - a[1]}, q[2] = {dir[0] - a[0], dir[1] - a[1]};
        const float l = d[0] * d[0] + d[1] * d[1], u = l > 0 ? std::clamp((q[0] * d[0] + q[1] * d[1]) / l, 0.0f, 1.0f) : 0.0f;
        best = std::min(best, std::hypot(q[0] - d[0] * u, q[1] - d[1] * u));
        if ((a[1] > dir[1]) != (b[1] > dir[1]) && dir[0] < a[0] + (dir[1] - a[1]) / (b[1] - a[1]) * d[0]) in = !in;
    }
    if (across != nullptr) *across = e == 0 ? -lo[0] : hi[0];
    if (tall != nullptr) *tall = hi[1] - lo[1];
    if (down != nullptr) *down = -lo[1];
    return in ? best : -best;
}

// How far eye e sees from straight ahead before its opening's edge: outward, inward, down, up (tangents). false: it looks at cloth.
inline bool mask_reach(const MaskShape& s, const MaskShell& h, int e, float half_ipd, float r[4]) {
    const std::vector<float>& rim = s.eye[e].rim;
    const size_t n = rim.size() / 3;
    const float side = e == 0 ? -1.0f : 1.0f;
    float first[2], a[2] = {};
    int hits[4] = {};
    for (int i = 0; i < 4; i++) r[i] = 1e9f;
    for (size_t k = 0; k <= n; k++) {
        float b[2] = {first[0], first[1]};
        if (k < n) {
            float p[3];
            h.place(&rim[k * 3], p);
            const float z = std::max(0.004f, -p[2]);
            b[0] = (p[0] - side * half_ipd) / z * side, b[1] = p[1] / z;  // (+ outward, + up)
        }
        if (k == 0) {
            first[0] = b[0], first[1] = b[1];
        } else {
            for (int axis = 0; axis < 2; axis++) {
                const float ca = a[1 - axis], cb = b[1 - axis];
                if ((ca > 0) == (cb > 0)) continue;
                const float x = a[axis] + (b[axis] - a[axis]) * ca / (ca - cb);
                const int i = axis == 0 ? (x > 0 ? 0 : 1) : (x > 0 ? 3 : 2);
                hits[i]++, r[i] = std::min(r[i], std::fabs(x));
            }
        }
        a[0] = b[0], a[1] = b[1];
    }
    return hits[0] % 2 == 1 && hits[1] % 2 == 1 && hits[2] % 2 == 1 && hits[3] % 2 == 1;
}

// What each eye sees through its lens (outward, inward, down, up): at least so far, for his hands, the street and the enemies'
// bodies are below straight ahead; and no further than so, for the lens's own edge must stand in the view (a headset shows about
// 1.4 outward): then it is a mask's lens he looks through and not a wedge on his nose.
constexpr float kMaskWant[4] = {0.90f, 0.32f, 0.66f, 0.72f}, kMaskMost[4] = {1.05f, 0.85f, 0.85f, 0.95f};
// the least that is still a mask to play in, the most that still shows its lens (every suit, eyes 58 to 72 mm apart: tests/mask_test.cpp)
constexpr float kMaskLeast[4] = {0.80f, 0.30f, 0.48f, 0.55f}, kMaskWidest = 1.33f;
inline MaskShell mask_shell(const MaskShape& s, float half_ipd = kMaskHalfIpd) {
    MaskShell h;
    if (!s.ok || s.eye[0].rim.size() < 9 || s.eye[1].rim.size() < 9) return h;
    h.half_ipd = half_ipd;
    float in = 1e9f, lo = 1e9f, hi = -1e9f, front = 1e9f;
    for (const MaskEye& e : s.eye) {
        for (const std::uint32_t v : e.ring) in = std::min(in, std::fabs(s.place[v * 3]));
        for (size_t k = 0; k < e.rim.size(); k += 3) lo = std::min(lo, e.rim[k + 2]), hi = std::max(hi, e.rim[k + 2]), front = std::min(front, e.rim[k + 1]);
    }
    h.corner = in;
    // the nearest place in the view; `beside` the nearest of all, his temples' too, as cloth between its places and not only at them
    const auto nearest = [&](const MaskShell& t, float& beside) {
        float d2 = 1e9f, all = 1e9f;
        const auto look = [&](const float p[3]) {
            const float x = std::fabs(p[0]) - half_ipd, off = x * x + p[1] * p[1];
            all = std::min(all, off + p[2] * p[2]);
            if (p[2] < 0 && off < p[2] * p[2] * 2.9f) d2 = std::min(d2, off + p[2] * p[2]);
        };
        for (size_t k = 0; k + 2 < s.cloth.idx.size(); k += 3) {
            float p[3][3], m[3];
            for (size_t c = 0; c < 3; c++) t.place(&s.cloth.pos[s.cloth.idx[k + c] * 3], p[c]), look(p[c]);
            for (size_t c = 0; c < 3; c++) {
                for (size_t i = 0; i < 3; i++) m[i] = (p[c][i] + p[(c + 1) % 3][i]) * 0.5f;
                look(m);
            }
            for (size_t i = 0; i < 3; i++) m[i] = (p[0][i] + p[1][i] + p[2][i]) / 3;
            look(m);
        }
        beside = 100 * std::sqrt(all);
        return d2 < 1e8f ? 100 * std::sqrt(d2) : 0.0f;
    };
    // his eye inside the mask's side at its height and depth: how much cloth is further out than the eye there (cm)
    const auto room_beside = [&](const MaskShell& t) {
        float out = 1e9f;
        for (size_t k = 0; k + 2 < s.cloth.idx.size(); k += 3) {
            float p[3][3];
            for (size_t c = 0; c < 3; c++) t.place(&s.cloth.pos[s.cloth.idx[k + c] * 3], p[c]);
            if ((p[0][0] > 0) != (p[1][0] > 0) || (p[0][0] > 0) != (p[2][0] > 0)) continue;
            // where the line straight out from the eye's middle goes through it
            float w[3], sum = 0;
            for (size_t c = 0; c < 3; c++) {
                const float *a = p[c], *b = p[(c + 1) % 3];
                sum += w[(c + 2) % 3] = a[1] * b[2] - a[2] * b[1];
            }
            if (!((w[0] >= 0 && w[1] >= 0 && w[2] >= 0) || (w[0] <= 0 && w[1] <= 0 && w[2] <= 0)) || std::fabs(sum) < 1e-12f) continue;
            out = std::min(out, 100 * (std::fabs((w[0] * p[0][0] + w[1] * p[1][0] + w[2] * p[2][0]) / sum) - half_ipd));
        }
        return out;
    };
    // how well a size, a gap (cm left between the nose's middle and the lens, as worn) and a place of the eyes do; and what is seen
    const auto fit = [&](const float at[4], float best, MaskShell& t) {
        t = h;
        t.scale = at[0], t.nose = std::max(0.0f, in - at[1] / at[0]), t.at_y = at[2], t.at_z = at[3];
        float r[2][4], l[4], score = 0;
        if (!mask_reach(s, t, 0, half_ipd, r[0]) || !mask_reach(s, t, 1, half_ipd, r[1])) return -1e9f;
        for (int i = 0; i < 4; i++) {
            l[i] = std::min(r[0][i], r[1][i]);
            score -= 6.0f * std::max(0.0f, 1.0f - l[i] / kMaskWant[i]) + (i == 0 ? 9.0f : i == 1 ? 2.0f : 7.0f) * std::max(0.0f, std::atan(l[i]) - std::atan(kMaskMost[i]));
        }
        score -= 0.2f * std::fabs(std::log(l[2] / l[3])) + 0.05f * std::fabs(at[0] - 1.0f);
        if (score <= best) return -1e9f;
        float beside = 0;
        t.near_cm = nearest(t, beside);
        t.across = l[0], t.inward = l[1], t.down = l[2], t.up = l[3];
        return score - 5.0f * std::max(0.0f, 1.3f - t.near_cm) - 8.0f * std::max(0.0f, 0.8f - std::min(beside, room_beside(t)));  // (never at his eyelashes)
    };
    float best = -1e9f;
    for (float size = 0.50f; size < 1.41f; size += 0.05f) {
        float top = -1e9f, at[4] = {size, 0, 0, 0};
        MaskShell t, own;
        for (const float gap : {0.1f, 0.4f}) {
            for (float y = front + 1.0f; y <= 5.0f; y += 0.5f) {
                for (float z = lo; z <= hi; z += 0.5f) {
                    const float c[4] = {size, gap, y, z}, f = fit(c, top, t);
                    if (f > top) top = f, own = t, std::copy(c, c + 4, at);
                }
            }
        }
        // from there in ever smaller steps
        for (float step = 1.0f; top > -1e8f && step > 0.1f;) {
            bool on = false;
            for (int i = 0; i < 8; i++) {
                float c[4] = {at[0], at[1], at[2], at[3]};
                constexpr float kStep[4] = {0.03f, 0.15f, 0.4f, 0.4f};
                c[i / 2] += (i % 2 != 0 ? step : -step) * kStep[i / 2];
                if (c[0] < 0.5f || c[0] > 1.4f || c[1] < 0.1f || c[1] > 0.7f) continue;
                const float f = fit(c, top, t);
                if (f > top + 1e-4f) top = f, own = t, std::copy(c, c + 4, at), on = true;
            }
            if (!on) step *= 0.5f;
        }
        if (top > best) best = top, h = own;
    }
    const float zero[2] = {0, 0};
    if (best > -1e8f) h.clear = std::min(mask_gaze(s, h, 0, zero, half_ipd), mask_gaze(s, h, 1, zero, half_ipd));
    h.ok = h.clear > 0.05f;
    return h;
}

// The lens's own colour: the mean of its glass's texels (`texel(u, v)` RGBA, its alpha low where it is glass).
template <class A>
void mask_lens_tint(const MaskShape& s, A&& texel, float tint[3]) {
    double sum[3] = {}, n = 0;
    for (size_t t = 0; t + 2 < s.lens.idx.size(); t += 3) {
        for (int k = 0; k < 10; k++) {
            const float a = static_cast<float>(k % 4 + 1) / 6.0f, b = static_cast<float>(k / 4 + 1) / 6.0f, c = 1 - a - b;
            float uv[2];
            for (size_t i = 0; i < 2; i++) uv[i] = s.lens.uv[s.lens.idx[t] * 2 + i] * a + s.lens.uv[s.lens.idx[t + 1] * 2 + i] * b + s.lens.uv[s.lens.idx[t + 2] * 2 + i] * c;
            const unsigned char* px = texel(uv[0], uv[1]);
            if (px[3] >= 230) continue;
            for (int i = 0; i < 3; i++) sum[i] += px[i] / 255.0;
            n++;
        }
    }
    for (int i = 0; i < 3; i++) tint[i] = n > 0 ? static_cast<float>(sum[i] / n) : 1.0f;
}

// The suit's name for the log, by its lens piece's own index count (gl_layer his_lens_count).
inline const char* mask_suit_name(int lens_count) {
    switch (lens_count) {
        case 756: return "his own suit";
        case 366: return "Big Time";
        case 204: return "Ends of the Earth";
        case 402: return "Future Foundation";
        case 438: return "Iron Spider";
        case 672: return "Scarlet Spider";
        case 1362: return "Superior";
        case 798: return "Symbiote";
        case 1392: return "Ultimate";
        case 0: return "Bag-Man (open eye holes, no lens)";
        default: return "a suit not known by its lens";
    }
}

}  // namespace tvr
