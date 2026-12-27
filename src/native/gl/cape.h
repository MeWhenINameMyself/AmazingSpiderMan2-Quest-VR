// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 104; the owner: "his actual cape goes to both his hands, working similar to arkham shadows cape glide"): a
// character's own cape as cloth. The cape is found in his model by what it is (pack93's file says nothing of it): the piece that hangs on his
// hips alone and reaches the ground. Over it lies a lattice, kCols across and kRows down: its top row stays on his shoulders as his skin puts
// it, the rest falls, swings, flutters in the air that passes him, stays behind his back and his legs, and never comes before his eyes. Each
// of its points keeps its place in the lattice (the folds with it), so it is the same cape, moved. When he glides, his fists hold its edges.
// All of it is reckoned about his hips, in cm, on the world's axes: a jump of the world is no jump of the cloth. What comes out stands in the
// bind of his hips' joint (slot 26), so it is drawn with his own palette like the rest of him: every view, his shadow, a selfie.
// No GL in here: tests/cape_test.cpp. Its points: gl/cape_points.h. The drawing: gl/cape_draw.inl.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <vector>

#include "gl/roster.h"

namespace tvr::glx::cape {

struct V {
    float x = 0, y = 0, z = 0;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V a) { return std::sqrt(dot(a, a)); }
inline V unit(V a, V or_else = {0, 0, 1}) {
    const float l = len(a);
    return l > 1e-6f ? a * (1.0f / l) : or_else;
}
inline bool sound(V a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

constexpr int kCols = 13, kRows = 11, kNodes = kCols * kRows;
constexpr float kTopZ = 127.0f, kDownZ = 1.0f, kRowCm = (kTopZ - kDownZ) / (kRows - 1);  // the lattice in the bind pose
constexpr int kGrab = 4;             // the row his fists take: 50 cm down the edge from the shoulder; the rest trails behind them
constexpr float kStep = 1.0f / 140;  // s, the longest step
constexpr int kPasses = 7;
constexpr float kEasyStep = 1.0f / 65;  // it hangs still or is out of his view
constexpr int kEasyPasses = 4;
constexpr int kFarPasses = 3;        // he is metres off: as many steps (one alone hangs 10 cm off in a run), fewer rounds
constexpr float kUnfold = 0.90f;     // held out the folds open: that much wider at the most
// joints in the bind pose (gl/skin_ik.cpp's table; cm; x his left, y back, z up), and their slots: [0] his left, [1] his right
constexpr int kPelvis = 26, kSpine2 = 53, kNeck = 25, kHead = 0;
constexpr int kThigh[2] = {22, 48}, kCalf[2] = {1, 27}, kFoot[2] = {18, 44}, kToe[2] = {23, 49}, kUpper[2] = {24, 50}, kFore[2] = {19, 45}, kHand[2] = {21, 47};
constexpr V kPelvisAt{0, 3.68f, 94.31f}, kSpine2At{0, 1.78f, 128.94f}, kHeadAt{0, 1.0f, 168.0f}, kThighAt{9.41f, 3.68f, 94.31f}, kCalfAt{23.93f, 5.10f, 54.61f}, kFootAt{39.39f, 9.48f, 12.43f},
    kToeAt{41.81f, -4.31f, 2.83f}, kUpperAt{21.44f, 5.29f, 139.61f}, kForeAt{36.16f, 5.14f, 124.91f}, kPalmAt{54.66f, -0.47f, 102.31f};
constexpr V side_of(V left, int h) { return {h == 0 ? left.x : -left.x, left.y, left.z}; }

struct Point {  // as the characters' (gl/roster.h kPointBytes)
    float p[3];
    std::int8_t n[4];
    float uv[2];
    std::uint8_t slot[4], weight[4];
};
static_assert(sizeof(Point) == roster::kPointBytes);

// The cape of one model, found once as it is loaded.
struct Cape {
    struct Place {                   // of all points that stand there (a seam's, the two faces')
        int node = 0;                // its cell's first corner
        float w[4] = {0, 0, 0, 0};   // the four corners' shares
        float off[3] = {0, 0, 0};    // from the lattice, in its own frame: across, down, out
        float free = 0;              // 0 as his skin has it .. 1 the cloth's
        std::uint32_t first = 0;     // one of the points
    };
    std::vector<Point> own;          // its points as the model has them
    std::vector<Place> place;
    std::vector<std::uint16_t> at;   // each point's place ...
    std::vector<std::array<float, 3>> normal;  // ... and its normal in the lattice's frame there
    std::vector<std::uint16_t> corners;  // of `own`, the three levels one after the other
    std::uint32_t first[roster::kLevels] = {}, count[roster::kLevels] = {};
    std::uint32_t upto[roster::kLevels] = {};  // so many of `own`, from the first, are all a level's triangles have (the lighter lists' points come first)
    std::vector<std::uint8_t> is;        // by the model's points: of the cape
    std::array<V, kNodes> bind{};
    std::array<std::array<std::uint8_t, 4>, kCols> top_slot{}, top_weight{};
    std::array<float, kRows> margin{};   // cm its folds need between the lattice and his legs
    enum { kAcross, kDown, kDown2, kAcross2, kSlant, kSlant2, kTies };
    std::array<std::array<float, kTies>, kNodes> rest{};  // cm to the next: along each way (kSlant2: from the one beside it, the other way)
    float grab_wide = 100;               // cm of it from edge to edge where his fists take it
    bool ok() const { return !own.empty() && !place.empty(); }
};

namespace detail {
inline int row_of(float z, float& t) {
    const float v = std::clamp((kTopZ - z) / kRowCm, 0.0f, static_cast<float>(kRows - 1));
    const int r = std::min(static_cast<int>(v), kRows - 2);
    return t = v - static_cast<float>(r), r;
}
template <class Node, class Place>
V mix(const Node& at, const Place& q) {
    const auto n = static_cast<std::size_t>(q.node);
    return at[n] * q.w[0] + at[n + 1] * q.w[1] + at[n + kCols] * q.w[2] + at[n + kCols + 1] * q.w[3];
}
struct Ways {  // across (to his left), down, out (away from his back in the bind pose)
    V a, d, o;
};
inline Ways ways(V across, V down, float hand = 1) {  // (`hand` -1: the world's axes are the other way round)
    Ways w;
    w.d = unit(down, {0, 0, -1});
    w.a = unit(across - w.d * dot(across, w.d), {1, 0, 0});
    w.o = cross(w.d, w.a) * -hand;  // (bind: down x across = (0,0,-1) x (1,0,0) = (0,-1,0): his front)
    return w;
}
struct Frames {
    std::array<V, kNodes> a, d;
};
template <class Node>
void frames(const Node& at, Frames& f) {
    for (int r = 0; r < kRows; r++) {
        for (int c = 0; c < kCols; c++) {
            const auto n = [&](int rr, int cc) { return at[static_cast<std::size_t>(std::clamp(rr, 0, kRows - 1) * kCols + std::clamp(cc, 0, kCols - 1))]; };
            const auto i = static_cast<std::size_t>(r * kCols + c);
            f.a[i] = unit(n(r, c + 1) - n(r, c - 1), {1, 0, 0}), f.d[i] = unit(n(r + 1, c) - n(r - 1, c), {0, 0, -1});
        }
    }
}
struct Bases {
    std::array<V, kNodes> a, d, o;
};
inline void bases(const Frames& f, float hand, Bases& b) {
    for (std::size_t i = 0; i < kNodes; i++) {
        const Ways w = ways(f.a[i], f.d[i], hand);
        b.a[i] = w.a, b.d[i] = w.d, b.o[i] = w.o;
    }
}
}  // namespace detail

// Which of the model's points are its cape: joined by their places (a seam's copies stand on each other) into pieces, the piece with a point
// near the ground that hangs on his hips alone. False: it has none (`why`).
inline bool make(const std::uint8_t* points, std::uint32_t n_points, const std::uint8_t* corners, const std::uint32_t level_first[roster::kLevels], const std::uint32_t level_corners[roster::kLevels],
                 Cape& out, const char*& why) {
    out = Cape{};
    if (points == nullptr || corners == nullptr || n_points == 0) return why = "no model", false;
    const auto read = [&](std::uint32_t i) {
        Point p;
        std::memcpy(&p, points + static_cast<std::size_t>(i) * roster::kPointBytes, sizeof p);
        return p;
    };
    const auto corner = [&](std::uint32_t k) {
        std::uint16_t c;
        std::memcpy(&c, corners + static_cast<std::size_t>(k) * 2, 2);
        return static_cast<std::uint32_t>(c);
    };
    std::vector<std::uint32_t> order(n_points), join(n_points);
    std::iota(order.begin(), order.end(), 0u), std::iota(join.begin(), join.end(), 0u);
    std::vector<Point> all(n_points);
    for (std::uint32_t i = 0; i < n_points; i++) all[i] = read(i);
    std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return std::memcmp(all[a].p, all[b].p, 12) < 0; });
    const auto root = [&](std::uint32_t x) {
        while (join[x] != x) x = join[x] = join[join[x]];
        return x;
    };
    for (std::size_t k = 1; k < order.size(); k++) if (std::memcmp(all[order[k]].p, all[order[k - 1]].p, 12) == 0) join[root(order[k])] = root(order[k - 1]);
    for (std::uint32_t k = 0; k + 2 < level_corners[roster::kNear]; k += 3) {
        const std::uint32_t a = corner(level_first[roster::kNear] + k);
        for (std::uint32_t e = 1; e < 3; e++) join[root(corner(level_first[roster::kNear] + k + e))] = root(a);
    }
    std::uint32_t which = n_points;
    float low = 25.0f;
    for (std::uint32_t i = 0; i < n_points; i++) {
        const Point& p = all[i];
        int hips = 0;
        for (int e = 0; e < 4; e++) hips += p.slot[e] == kPelvis ? p.weight[e] : 0;
        if (hips < 250 || !(p.p[2] < low) || !(p.p[1] > 5)) continue;
        low = p.p[2], which = root(i);
    }
    if (which == n_points) return why = "nothing hangs on his hips down to the ground", false;
    out.is.assign(n_points, 0);
    std::vector<std::uint16_t> to(n_points, 0);
    float half[kRows] = {};
    for (const int l : {static_cast<int>(roster::kShadow), static_cast<int>(roster::kFar), static_cast<int>(roster::kNear)}) {  // (copies no triangle has are left where they are)
        std::vector<std::uint8_t> used(n_points, 0);
        for (std::uint32_t k = 0; k < level_corners[l]; k++) used[corner(level_first[l] + k)] = 1;
        for (std::uint32_t i = 0; i < n_points; i++) {
            if (used[i] == 0 || out.is[i] != 0 || root(i) != which) continue;
            out.is[i] = 1, to[i] = static_cast<std::uint16_t>(out.own.size());
            out.own.push_back(all[i]);
        }
        out.upto[l] = static_cast<std::uint32_t>(out.own.size());
    }
    for (int l = 0; l < roster::kLevels; l++) {
        out.first[l] = static_cast<std::uint32_t>(out.corners.size());
        for (std::uint32_t k = 0; k + 2 < level_corners[l]; k += 3) {
            const std::uint32_t c[3] = {corner(level_first[l] + k), corner(level_first[l] + k + 1), corner(level_first[l] + k + 2)};
            if (out.is[c[0]] && out.is[c[1]] && out.is[c[2]]) for (const std::uint32_t q : c) out.corners.push_back(to[q]);
        }
        out.count[l] = static_cast<std::uint32_t>(out.corners.size()) - out.first[l];
    }
    // ---- the lattice: as wide as it is at each height, its middle surface without the folds
    for (int r = 0; r < kRows; r++) {
        const float z = kTopZ - kRowCm * static_cast<float>(r);
        for (const Point& p : out.own) if (std::fabs(p.p[2] - z) < 0.6f * kRowCm) half[r] = std::max(half[r], std::fabs(p.p[0]));
        if (half[r] < 10.0f) return out = Cape{}, why = "it has a gap from his shoulders to the ground", false;
        for (int c = 0; c < kCols; c++) {
            V at{half[r] * (static_cast<float>(c) / (kCols / 2) - 1), 0, z};
            float sum = 0, y = 0;
            for (const Point& p : out.own) {
                const float dx = (p.p[0] - at.x) / 13.0f, dz = (p.p[2] - z) / 7.0f, w = std::exp(-dx * dx - dz * dz);
                if (p.p[2] <= kTopZ + 3) sum += w, y += w * p.p[1];
            }
            at.y = y / std::max(1e-6f, sum);
            out.bind[static_cast<std::size_t>(r * kCols + c)] = at;
        }
    }
    for (int c = 0; c < kCols; c++) {  // the top row hangs where his skin is there
        const V at = out.bind[static_cast<std::size_t>(c)];
        float best = 1e9f;
        for (const Point& p : out.own) {
            const float d = len(V{p.p[0], p.p[1], p.p[2]} - at);
            if (d >= best) continue;
            best = d;
            std::copy(p.slot, p.slot + 4, out.top_slot[static_cast<std::size_t>(c)].begin()), std::copy(p.weight, p.weight + 4, out.top_weight[static_cast<std::size_t>(c)].begin());
        }
    }
    detail::Frames f;
    detail::frames(out.bind, f);
    detail::Bases bases;
    detail::bases(f, 1, bases);
    std::array<float, kRows> in{};
    std::vector<std::uint32_t> sorted(out.own.size());
    std::iota(sorted.begin(), sorted.end(), 0u);
    std::sort(sorted.begin(), sorted.end(), [&](std::uint32_t a, std::uint32_t b) { return std::memcmp(out.own[a].p, out.own[b].p, 12) < 0; });
    out.at.resize(out.own.size()), out.normal.resize(out.own.size());
    for (std::size_t k = 0; k < sorted.size(); k++) {
        const std::uint32_t i = sorted[k];
        const Point& p = out.own[i];
        // (copies hung on other joints are places of their own)
        const Point* const before = k > 0 ? &out.own[sorted[k - 1]] : nullptr;
        if (before == nullptr || std::memcmp(before->p, p.p, 12) != 0 || std::memcmp(before->slot, p.slot, 8) != 0) {
            Cape::Place q;
            float t = 0;
            const int r = detail::row_of(p.p[2], t);
            const float wide = half[r] + (half[r + 1] - half[r]) * t;
            const float u = std::clamp((p.p[0] / wide + 1) * (kCols / 2), 0.0f, static_cast<float>(kCols - 1));
            const int c = std::min(static_cast<int>(u), kCols - 2);
            const float a = u - static_cast<float>(c);
            q.node = r * kCols + c, q.first = i;
            q.w[0] = (1 - a) * (1 - t), q.w[1] = a * (1 - t), q.w[2] = (1 - a) * t, q.w[3] = a * t;
            const V off = V{p.p[0], p.p[1], p.p[2]} - detail::mix(out.bind, q);
            const V x = detail::mix(bases.a, q), y = detail::mix(bases.d, q), z = detail::mix(bases.o, q);
            const float d = dot(x, cross(y, z));
            q.off[0] = dot(off, cross(y, z)) / d, q.off[1] = dot(off, cross(z, x)) / d, q.off[2] = dot(off, cross(x, y)) / d;
            const float v = std::clamp((kTopZ - p.p[2]) / (1.15f * kRowCm), 0.0f, 1.0f);
            q.free = v * v * (3 - 2 * v);
            if (q.free > 0) in[static_cast<std::size_t>(r)] = std::max(in[static_cast<std::size_t>(r)], -q.off[2]);
            out.place.push_back(q);
        }
        const Cape::Place& q = out.place.back();
        const V n = V{static_cast<float>(p.n[0]), static_cast<float>(p.n[1]), static_cast<float>(p.n[2])} * (1.0f / 127), x = detail::mix(bases.a, q), y = detail::mix(bases.d, q), z = detail::mix(bases.o, q);
        out.at[i] = static_cast<std::uint16_t>(out.place.size() - 1);
        out.normal[i] = {dot(n, x), dot(n, y), dot(n, z)};
    }
    for (int r = 0; r < kRows; r++) {
        for (int c = 0; c < kCols; c++) {
            const auto at = [&](int rr, int cc) { return out.bind[static_cast<std::size_t>(std::min(rr, kRows - 1) * kCols + std::min(cc, kCols - 1))]; };
            out.rest[static_cast<std::size_t>(r * kCols + c)] = {len(at(r, c + 1) - at(r, c)), len(at(r + 1, c) - at(r, c)), len(at(r + 2, c) - at(r, c)), len(at(r, c + 2) - at(r, c)), len(at(r + 1, c + 1) - at(r, c)), len(at(r + 1, c) - at(r, c + 1))};
        }
    }
    out.grab_wide = 0;
    for (int c = 0; c + 1 < kCols; c++) out.grab_wide += out.rest[static_cast<std::size_t>(kGrab * kCols + c)][Cape::kAcross];
    for (std::size_t r = 0; r < kRows; r++) out.margin[r] = 2.5f + 0.55f * std::min(12.0f, std::max(in[r], r > 0 ? in[r - 1] : 0.0f));
    return true;
}

// What the frame asks for (the VR side's).
struct Look {
    bool on = false;                 // the cloth moves (off: the cape as his skin has it)
    bool held = false;               // his fists hold its edges
    bool own_eyes = false;           // first person: it stays out of his view
    bool feet = false;               // he stands: it lies on the ground, not in it
    bool unseen = false;             // his own eyes look the other way: it needs no fine steps
    bool far = false;                // the game's camera is some metres off (the lighter model is drawn): fewer rounds do
    float up[3] = {0, 0, 1};         // the world's
    float dt = 0;
};
// Is it behind him where his own eyes do not go? `down`: how far his look points up (1) or down (-1), `ahead`: how much of it goes the way his chest faces.
inline bool out_of_sight(float down, float ahead) { return down > -0.40f && ahead > 0.85f; }
struct Told {                        // rule 88
    float wind = 0, stretch = 0, near_eyes = 1e9f, drawn_mm = 0;
    float fist[2] = {0, 0};          // cm from each fist to the edge it holds
    int back = 0, bad = 0;
    bool easy = false;               // stepped coarsely: it hangs still, or nobody sees it
    bool far = false;                // stepped in fewer rounds: he is metres off
};
struct Cloth {
    std::array<V, kNodes> x{}, v{};
    std::array<V, kCols> top{};
    V fist[2][kGrab + 1], hips, way, was_way;   // fist: the edge along his arm, the last in his fist; way: how fast he goes, cm/s
    bool live = false, placed = false;
    V trail{0, 0, -1};               // held out: which way it goes from his arms, down and back
    float hold = 0, open = 0, clock = 0;
    float quiet = 0, moved = 0;      // s it has hung still; cm its liveliest place went in the last frame
    float span = 0, reach[2] = {0, 0};  // cm: the farthest his fists were from each other in this hold, and from his shoulders
    Told told;
};

// His palette about his hips: cm on the world's axes.
struct Body {
    float m[roster::kSlots][12];     // column-major 3 x 4
    float scale = 1, hand = 1;
    V hips;                          // world, the game's units
    bool ok = false;
    V at(int slot, V b) const {
        const float* a = m[slot];
        return {a[0] * b.x + a[3] * b.y + a[6] * b.z + a[9], a[1] * b.x + a[4] * b.y + a[7] * b.z + a[10], a[2] * b.x + a[5] * b.y + a[8] * b.z + a[11]};
    }
    V turn(int slot, V b) const {
        const float* a = m[slot];
        return {a[0] * b.x + a[3] * b.y + a[6] * b.z, a[1] * b.x + a[4] * b.y + a[7] * b.z, a[2] * b.x + a[5] * b.y + a[8] * b.z};
    }
};
inline Body body_of(const float* palette) {  // kSlots matrices of 16, column-major, bind to world
    Body b;
    const float* p = palette + kPelvis * 16;
    b.scale = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (!(b.scale > 0.05f && b.scale < 20.0f)) return b;
    for (int i = 0; i < 3; i++) (&b.hips.x)[i] = p[i] * kPelvisAt.x + p[4 + i] * kPelvisAt.y + p[8 + i] * kPelvisAt.z + p[12 + i];
    if (!sound(b.hips)) return b;
    b.ok = true;
    const float k = 1 / b.scale;
    if (dot(cross({p[0], p[1], p[2]}, {p[4], p[5], p[6]}), {p[8], p[9], p[10]}) < 0) b.hand = -1;
    for (int s = 0; s < roster::kSlots; s++) {
        const float* q = palette + s * 16;
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < 3; i++) {
                b.m[s][3 * c + i] = (q[4 * c + i] - (c == 3 ? (&b.hips.x)[i] : 0.0f)) * k;
                b.ok = b.ok && std::isfinite(b.m[s][3 * c + i]);
            }
        }
    }
    return b;
}
inline V skinned(const Body& b, const std::uint8_t* slot, const std::uint8_t* weight, V p) {
    V o;
    for (int e = 0; e < 4; e++) if (weight[e] != 0) o = o + b.at(slot[e], p) * (static_cast<float>(weight[e]) / 255.0f);
    return o;
}
// What his skin carries of it (over his shoulders, down to where the cloth begins) lies behind his upper arms, as the cloth below it does: an arm
// that goes back takes it along and never comes through. As far as his arm is where the model was made with it, it stays the model's own.
struct Arms {
    static constexpr float kSkin = 12.5f;  // cm from the middle of his upper arm to the cape behind it
    V a[2], arm[2], to[2];
    float along[2] = {1, 1}, how[2] = {0, 0};
    Arms(const Body& b, float share) {
        const V back = unit(b.turn(kSpine2, {0, 1, 0}), {0, 1, 0});
        for (int h = 0; h < 2; h++) {
            const V from = side_of(kUpperAt, h), made = unit(b.turn(kSpine2, side_of(kForeAt, h) - from));
            a[h] = b.at(kUpper[h], from), arm[h] = b.at(kFore[h], side_of(kForeAt, h)) - a[h], along[h] = std::max(1e-3f, dot(arm[h], arm[h]));
            const V way = unit(arm[h]), off = back - way * dot(way, back);
            const float across = len(off);  // (little: it points straight back, there is no "behind it")
            to[h] = off * (1 / std::max(1e-3f, across));
            how[h] = share * std::clamp((across - 0.3f) / 0.3f, 0.0f, 1.0f) * std::clamp((1 - dot(way, made)) / 0.008f, 0.0f, 1.0f);
        }
    }
    // `behind`: how far back the place is in the model itself (what lies before his arm stays there); beside the arm it slopes away steeply: nothing leaps
    static float share_of(float behind) {
        const float in = std::clamp((behind - kUpperAt.y - 1) / 4, 0.0f, 1.0f);
        return in * in * (3 - 2 * in);
    }
    V clear(V p, float behind) const { return clear_by(p, share_of(behind)); }
    V clear_by(V p, float share) const {
        for (int h = 0; h < 2 && share > 0; h++) {
            if (how[h] <= 0) continue;
            const float k = std::clamp(dot(p - a[h], arm[h]) / along[h], 0.0f, 1.0f), need = kSkin - 2.5f * (1 - std::min(1.0f, k / 0.3f));
            const V d = p - (a[h] + arm[h] * k);
            const float is = dot(d, to[h]);
            if (is >= kSkin) continue;  // (it never has to lie further back than that)
            const float beside = std::sqrt(std::max(0.0f, dot(d, d) - is * is));
            const float least = beside < need ? std::sqrt(need * need - beside * beside) : 2.5f * (need - beside);
            if (is < least) p = p + to[h] * (std::min(12.0f, least - is) * share * how[h]);
        }
        return p;
    }
};

// Held out, its edge lies along the back of his arm from the shoulder to the fist: row 1 .. kGrab.
inline V on_arm(const Body& b, int side, int row) {
    const V sh = b.at(kUpper[side], side_of(kUpperAt, side)), el = b.at(kFore[side], side_of(kForeAt, side)), palm = b.at(kHand[side], side_of(kPalmAt, side));
    if (row >= kGrab) return palm;
    const float one = len(el - sh), two = len(palm - el), at = 15 + (one + two - 15) * static_cast<float>(row) / kGrab;
    const V p = at < one ? sh + (el - sh) * (at / std::max(1e-3f, one)) : el + (palm - el) * ((at - one) / std::max(1e-3f, two));
    return p + unit(b.turn(kSpine2, {0, 1, 0})) * 8.5f + unit(b.turn(kSpine2, {0, 0, 1})) * 2.0f;
}
// Where a place of the lattice is while the cape hangs as it was made: his chest's at the top, his hips' below.
inline V hangs(const Cape& cape, const Body& b, int node) {
    const int r = node / kCols, c = node % kCols;
    const V p = cape.bind[static_cast<std::size_t>(node)];
    if (r == 0) return skinned(b, cape.top_slot[static_cast<std::size_t>(c)].data(), cape.top_weight[static_cast<std::size_t>(c)].data(), p);
    const float k = std::clamp(static_cast<float>(r) / 4.0f, 0.0f, 1.0f);
    return b.at(kSpine2, p) * (1 - k) + b.at(kPelvis, p) * k;
}
inline void lay(const Cape& cape, Cloth& c, const Body& b) {  // as it hangs, at rest
    for (int i = 0; i < kNodes; i++) c.x[static_cast<std::size_t>(i)] = hangs(cape, b, i), c.v[static_cast<std::size_t>(i)] = V{};
    for (std::size_t i = 0; i < kCols; i++) c.top[i] = c.x[i];
    for (int h = 0; h < 2; h++) for (int r = 1; r <= kGrab; r++) c.fist[h][r] = on_arm(b, h, r);
    c.live = true;
}

// Its lattice is told off (outside his back, his legs, his arms, his head; first person: out of his view). `held`: his arms hold it.
struct Stays {
    V spine, side, back, up;
    V a[4], b[4], off[4];            // his arms' (off: away from it, behind him and across it)
    float r[4];
    int n = 0;
    // His legs, thigh, shin and boot, as they are seen from right behind him: the cape hangs behind them wherever they go. A shin thrown
    // back in a run carries it like a tent pole, it never comes through (place on `side` and `up`, how far behind, from `spine`).
    struct Leg {
        float x = 0, y = 0, z = 0, ux = 0, uy = 0, l = 0, dz = 0, lean = 0, r = 0;  // its way seen from behind, how long that is, what it goes back by; lean: the share of its length that goes back
    } leg[6];
    int legs = 0;
    V head;
    bool eyes = false, feet = false;
    V down{0, 0, -1};
    float ground = 1e9f;             // along `down`
    // cm it had to be moved
    float out(V& p, float margin) const {
        const V from = p;
        // (a wedge: behind his back in the middle, further ahead the further out: a place at its edge is moved by nothing, so it never leaps)
        const auto wedge = [&] {
            const V q = p - spine;
            const float high = dot(q, up), lat = std::fabs(dot(q, side)), behind = dot(q, back);
            const auto past = [](float x, float from) { return x > from ? x - from : 0.0f; };
            float need = 14.5f + 0.5f * margin - 3 * past(lat, 12) - 4 * past(-36, high) - 4 * past(high, 26);
            // nothing of it beside or before his face
            if (eyes) need = std::max(need, 16 - 2 * past(lat, 22) - 4 * past(20, high) - 2 * past(high, 130));
            if (behind < need) p = p + back * (need - behind);
        };
        wedge();
        if (!eyes) {
            const V w = p - head;
            const float l = len(w);
            if (l < 17) p = p + (dot(w, back) > 0 && l > 1e-3f ? w * ((17 - l) / l) : back * (17 - dot(w, back)));
        }
        for (int j = 0; j < 2 * n; j++) {  // (again: out of the one may be into the other)
            const int i = j % n;
            const V ab = b[i] - a[i], w = p - a[i];
            const float k = std::clamp(dot(w, ab) / std::max(1e-3f, dot(ab, ab)), 0.0f, 1.0f), need_r = r[i] + margin;
            const V on = a[i] + ab * k;
            V d = p - on;
            const float l = len(d);
            if (l >= need_r) continue;
            // (out behind him, the deeper in the more so: it never comes through to the front, and what only touches is not thrown round it)
            d = l > 1e-3f ? d * (1 / l) : back;
            const V& to = off[i];
            const float f = dot(d, to), least = j < n ? 0.25f : 0.85f;
            if (f < least) d = unit(d + to * ((least - f) * std::min(1.0f, (need_r - l) / 4)), to);
            p = on + d * need_r;
        }
        wedge();  // (his back, then his legs: they have the last word)
        {
            const V q = p - spine;
            const float x = dot(q, side), y = dot(q, up), z = dot(q, back);
            float need = z;
            for (int i = 0; i < legs; i++) {
                const Leg& l = leg[i];
                const float reach = l.r + margin, px = x - l.x, py = y - l.y;
                if (l.z + std::max(0.0f, l.dz) + reach <= need) continue;
                const float along = px * l.ux + py * l.uy, beside2 = std::max(0.0f, px * px + py * py - along * along), near = std::clamp(along, 0.0f, l.l);
                const float off2 = beside2 + (along - near) * (along - near);
                if (off2 >= reach * reach) {  // (beside it it slopes away, steeply: a place that comes over its edge is moved by nothing, so it never leaps)
                    need = std::max(need, l.z + near / l.l * l.dz - 2.5f * (std::sqrt(off2) - reach));
                    continue;
                }
                // (its skin's furthest back over this place: a leaning leg's is not over the nearest of its middle)
                const float room = reach * reach - beside2, at = std::clamp(along + l.lean * std::sqrt(std::max(0.0f, room)), 0.0f, l.l);
                need = std::max(need, l.z + at / l.l * l.dz + std::sqrt(std::max(0.0f, room - (along - at) * (along - at))));
            }
            if (need > z) p = p + back * (need - z);
        }
        if (feet && dot(p, down) > ground) p = p - down * (dot(p, down) - ground);
        return len(p - from);
    }
};
inline Stays stays_of(const Body& b, const Look& l, bool held) {
    Stays s;
    s.spine = b.at(kSpine2, kSpine2At);
    s.side = unit(b.turn(kSpine2, {1, 0, 0}), {1, 0, 0}), s.back = unit(b.turn(kSpine2, {0, 1, 0}), {0, 1, 0}), s.up = unit(b.turn(kSpine2, {0, 0, 1}), {0, 0, 1});
    const auto put = [&](V p, V q, float r) {
        const V along = unit(q - p);
        s.a[s.n] = p, s.b[s.n] = q, s.r[s.n] = r, s.off[s.n++] = unit(s.back - along * dot(along, s.back), s.up);
    };
    for (int h = 0; h < 2; h++) {
        const V elbow = b.at(kFore[h], side_of(kForeAt, h));
        put(b.at(kUpper[h], side_of(kUpperAt, h)), elbow, 7.5f), put(elbow, b.at(kHand[h], side_of(kPalmAt, h)), held ? 7.0f : 6.0f);
    }
    const auto step = [&](V p, V q, float r) {
        const V w = p - s.spine, d = q - p;
        Stays::Leg& l = s.leg[s.legs++];
        const float dx = dot(d, s.side), dy = dot(d, s.up);
        l.x = dot(w, s.side), l.y = dot(w, s.up), l.z = dot(w, s.back), l.dz = dot(d, s.back), l.r = r;
        l.l = std::max(0.01f, std::sqrt(dx * dx + dy * dy)), l.ux = dx / l.l, l.uy = dy / l.l, l.lean = l.dz / std::max(0.01f, len(d));
    };
    for (int h = 0; h < 2; h++) {
        const V knee = b.at(kCalf[h], side_of(kCalfAt, h)), ankle = b.at(kFoot[h], side_of(kFootAt, h));
        step(b.at(kThigh[h], side_of(kThighAt, h)), knee, 9.5f);
        step(knee, ankle, 7.5f);
        step(ankle, b.at(kToe[h], side_of(kToeAt, h)), 6.5f);  // (the boot, its heel in the shin's end)
    }
    s.head = b.at(kSpine2, kHeadAt);  // (never by his head's own joint: first person folds that one away)
    s.eyes = l.own_eyes;
    s.down = unit(V{l.up[0], l.up[1], l.up[2]} * -1.0f, {0, 0, -1});
    s.feet = l.feet;
    s.ground = std::max(dot(b.at(kToe[0], side_of(kToeAt, 0)), s.down), dot(b.at(kToe[1], side_of(kToeAt, 1)), s.down)) + 2.0f;
    return s;
}

inline void step(const Cape& cape, Cloth& c, const Body& b, const Look& l) {
    c.told = Told{};
    if (!cape.ok() || !b.ok) return void(c.live = false);
    const float dt = std::isfinite(l.dt) ? std::clamp(l.dt, 0.0f, 0.05f) : 0.0f;
    if (!c.live) {  // (nothing of where it was before: no wind of it, no fist)
        const float clock = c.clock;
        c = Cloth{};
        c.clock = clock;
        lay(cape, c, b);
    }
    // ---- how fast he goes: the air that passes him, and what the cloth feels as he speeds up
    V pushed;
    if (c.placed && dt > 1e-4f) {
        V now = (b.hips - c.hips) * (1 / (dt * b.scale));
        if (len(now) > 14000) now = c.was_way = c.way = V{};  // (put elsewhere: no wind of it)
        c.way = c.way + (now - c.way) * std::min(1.0f, dt / 0.04f);
        pushed = (c.way - c.was_way) * (1 / dt);
        if (const float a = len(pushed); a > 4500) pushed = pushed * (4500 / a);
        c.was_way = c.way;
    }
    c.hips = b.hips, c.placed = true;
    if (dt <= 0) return;
    // (held out it is a wing, and lies on the air: what is behind his fists droops more than it streams)
    const V up = unit(V{l.up[0], l.up[1], l.up[2]}), air = c.way * -(1 - 0.35f * c.open);
    const float wind = len(air);
    c.told.wind = wind * 0.01f;
    c.hold = std::clamp(c.hold + (l.held ? dt / 0.14f : -dt / 0.05f), 0.0f, 1.0f);
    c.open += ((l.held ? 1.0f : 0.0f) - c.open) * std::min(1.0f, dt / (l.held ? 0.16f : 0.22f));
    const Stays stays = stays_of(b, l, l.held);
    std::array<V, kCols> top_to;
    const Arms arms(b, 1 - c.open);
    for (int i = 0; i < kCols; i++) top_to[static_cast<std::size_t>(i)] = arms.clear(hangs(cape, b, i), cape.bind[static_cast<std::size_t>(i)].y);
    for (int s = 0; s < 2 && c.open > 0.001f; s++) {  // (a raised arm lifts the cloth on its shoulder with it)
        constexpr float kWith[3] = {1.0f, 0.55f, 0.2f};
        for (int k = 0; k < 3; k++) {
            V& t = top_to[static_cast<std::size_t>(s == 0 ? kCols - 1 - k : k)];
            t = t + (on_arm(b, s, 0) - t) * (kWith[k] * c.open);
        }
    }
    std::array<V, kNodes> hang;
    for (int i = 0; i < kNodes; i++) hang[static_cast<std::size_t>(i)] = hangs(cape, b, i);
    V arm_to[2][kGrab + 1];
    for (int s = 0; s < 2; s++) for (int r = 1; r <= kGrab; r++) arm_to[s][r] = on_arm(b, s, r);
    const V fist_to[2] = {arm_to[0][kGrab], arm_to[1][kGrab]};
    const int edge[2] = {kGrab * kCols + kCols - 1, kGrab * kCols};  // (his left is +x: the last column)
    const auto edge_row = [](int i) { const int r = i / kCols, q = i % kCols; return r >= 1 && r <= kGrab && (q == 0 || q == kCols - 1); };
    if (c.open > 0.001f) {  // a wing: from his arms down and back, flatter the faster he is; the air only ripples and swells it (it is no kite)
        const V back = unit(b.turn(kSpine2, {0, 1, 0}));
        V way = c.way * (-1 / std::max(1.0f, wind)) * std::min(1.5f, wind / 1100) - up;
        if (const float f = dot(way, back); f < 0.35f) way = way + back * (0.35f - f);
        if (const float f = dot(way, up); f > -0.2f) way = way - up * (f + 0.2f);  // (never over his arms)
        c.trail = unit(c.trail + (unit(way) - c.trail) * std::min(1.0f, dt / 0.15f));
        const V top = top_to[kCols / 2] + back * 2.0f;
        for (int i = kCols; i < kNodes; i++) {
            const int r = i / kCols, q = i % kCols, e = std::min(r, kGrab);
            const float u = std::fabs(static_cast<float>(q - kCols / 2)) / (kCols / 2), k = u * u * (1.5f - 0.5f * u), row = static_cast<float>(r);
            const V edge = arm_to[q > kCols / 2 ? 0 : 1][e] + c.trail * (0.94f * kRowCm * static_cast<float>(r - e)), middle = top + c.trail * (0.94f * kRowCm * row);
            // (between them on a line, sagging to his back)
            hang[static_cast<std::size_t>(i)] = hang[static_cast<std::size_t>(i)] + (middle + (edge - middle) * (0.45f * u + 0.55f * k) - hang[static_cast<std::size_t>(i)]) * c.open;
        }
    } else {
        c.trail = V{0, 0, -1};
    }
    const float upright = std::max(0.0f, dot(unit(b.turn(kPelvis, {0, 0, 1})), up));
    const float shape = 16.0f * upright * upright * (1 - c.open) / (1 + wind / 250) + 260.0f * c.open * c.open;
    // (as wide as he holds it, no wider: it is taut between his fists, and bellies when he brings them in)
    if (!l.held) c.span = c.reach[0] = c.reach[1] = 0;
    else c.span = std::max(c.span, len(fist_to[0] - fist_to[1]));
    // (its edges are up along his arms while its middle hangs down his back: each row as long as that asks; below his fists it narrows again)
    std::array<float, kRows> wide{};
    for (int r = 1; r < kRows; r++) {
        float half = 0;
        for (int q = 0; q < kCols / 2; q++) half += cape.rest[static_cast<std::size_t>(r * kCols + q)][Cape::kAcross];
        const int e = std::min(r, kGrab);
        const V middle = top_to[kCols / 2] + c.trail * (0.94f * kRowCm * static_cast<float>(e));
        const float level = 1.04f * 0.5f * c.span / std::max(1.0f, half), fan = 0.5f * (len(arm_to[0][e] - middle) + len(arm_to[1][e] - middle)) / std::max(1.0f, half);
        const float past = static_cast<float>(r - e) / (kRows - 1 - kGrab);
        wide[static_cast<std::size_t>(r)] = 1 + c.open * std::clamp(std::max(r >= kGrab ? level : 0.0f, fan) * (1 - 0.25f * past) - 1, 0.0f, 1 + kUnfold);
    }
    wide[0] = 1;
    float longer[2] = {1, 1};
    for (int s = 0; s < 2 && l.held; s++) {
        float way = len(arm_to[s][1] - top_to[s == 0 ? kCols - 1 : 0]);
        for (int r = 1; r < kGrab; r++) way += len(arm_to[s][r + 1] - arm_to[s][r]);
        c.reach[s] = std::max(c.reach[s], way);
        longer[s] = 1 + c.open * std::clamp(1.02f * c.reach[s] / (kGrab * kRowCm) - 1, 0.0f, 0.6f);
    }
    // What it costs: it hangs still (half a second now), or it is behind his own eyes: one step a frame and fewer rounds do. In his fists never.
    {
        float shift = 0;
        for (int i = 0; i < kCols; i++) shift = std::max(shift, len(top_to[static_cast<std::size_t>(i)] - c.top[static_cast<std::size_t>(i)]));
        const bool still = wind < 40 && shift < 40 * dt && c.moved < 45 * dt;
        c.quiet = still ? std::min(1.0f, c.quiet + dt) : 0.0f;
        c.told.easy = c.open < 0.01f && !l.held && (c.quiet >= 0.5f || l.unseen);
        c.told.far = !c.told.easy && l.far && c.open < 0.01f && !l.held;
    }
    const int passes = c.told.easy ? kEasyPasses : c.told.far ? kFarPasses : kPasses;
    const int steps = std::max(1, static_cast<int>(std::ceil(dt / (c.told.easy ? kEasyStep : kStep))));
    const float h = dt / static_cast<float>(steps);
    detail::Frames f;
    std::array<V, kNodes> was, hit;
    const std::array<V, kNodes> before = c.x;
    for (int k = 1; k <= steps; k++) {
        const float part = static_cast<float>(k) / static_cast<float>(steps);
        c.clock += h * (1 + wind / 900);
        if (c.clock > 1000) c.clock -= 1000;
        detail::frames(c.x, f);
        was = c.x, hit.fill(V{});
        for (int i = kCols; i < kNodes; i++) {
            const auto n = static_cast<std::size_t>(i);
            const float row = static_cast<float>(i / kCols), col = static_cast<float>(i % kCols), a = 6.2832f * c.clock;
            const V out = detail::ways(f.a[n], f.d[n], b.hand).o;
            // (gusts that run down it: more of them the faster he is, a breath in still air)
            const float gust = (26 + 0.16f * wind) * (std::sin(1.3f * a - 0.85f * row + 0.5f * col) + 0.6f * std::sin(2.3f * a - 1.3f * row - 0.8f * col) + 0.4f * std::sin(0.45f * a + 0.7f * col)) * row / (kRows - 1);
            const V w = air + out * gust - c.v[n];
            const float across = dot(w, out), fast = len(w);
            V blow = out * (across * (1.1f + 0.0028f * fast)) + w * 0.85f;
            if (const float most = 0.6f * fast / h; len(blow) > most) blow = blow * (most / std::max(1e-3f, len(blow)));
            const V acc = up * (-981.0f * (1 - 0.8f * c.open)) - pushed * (1 - 0.7f * c.open) + blow * (1 - 0.88f * c.open) + (hang[n] - c.x[n]) * shape - c.v[n] * (5.0f * c.open);
            c.v[n] = c.v[n] + acc * h;
            c.x[n] = c.x[n] + c.v[n] * h;
        }
        // ---- what holds it: his shoulders, his fists
        const auto pins = [&] {
            for (std::size_t i = 0; i < kCols; i++) c.x[i] = c.top[i] + (top_to[i] - c.top[i]) * part;
            if (c.hold <= 0) return;
            for (int s = 0; s < 2; s++) {
                for (int r = 1; r <= kGrab; r++) {
                    V& e = c.x[static_cast<std::size_t>(r * kCols + (s == 0 ? kCols - 1 : 0))];
                    const V at = c.fist[s][r] + (arm_to[s][r] - c.fist[s][r]) * part;
                    e = c.hold >= 1 ? at : e + (at - e) * std::min(1.0f, c.hold * 0.5f);
                }
            }
        };
        const auto fixed = [&](int i) { return i < kCols || (c.hold >= 1 && edge_row(i)); };
        // `less`: how much of it is taken back when it is too short (cloth folds: little)
        const auto tie = [&](int i, int j, float rest, float stiff, float less) {
            V &p = c.x[static_cast<std::size_t>(i)], &q = c.x[static_cast<std::size_t>(j)];
            const float wp = fixed(i) ? 0.0f : 1.0f, wq = fixed(j) ? 0.0f : 1.0f;
            if (wp + wq == 0) return;
            const V d = q - p;
            const float at = len(d);
            if (at < 1e-4f) return;
            const float k2 = (at - rest) / at * (at > rest ? stiff : less) / (wp + wq);
            p = p + d * (k2 * wp), q = q - d * (k2 * wq);
        };
        for (int pass = 0; pass < passes; pass++) {
            pins();
            for (int r = 0; r < kRows; r++) {
                const float out = wide[static_cast<std::size_t>(r)];
                for (int q = 0; q < kCols; q++) {
                    const int i = r * kCols + q;
                    const auto& rest = cape.rest[static_cast<std::size_t>(i)];
                    // (the edge from his shoulder to his fist is as long as his arm)
                    const float down = r >= kGrab ? 1.0f : q < 3 ? 1 + (longer[1] - 1) * static_cast<float>(3 - q) / 3 : q > kCols - 4 ? 1 + (longer[0] - 1) * static_cast<float>(q - kCols + 4) / 3 : 1.0f;
                    if (r > 0 && q + 1 < kCols) tie(i, i + 1, rest[Cape::kAcross] * out, 0.9f, 0.12f);
                    if (r + 1 < kRows) tie(i, i + kCols, rest[Cape::kDown] * down, 1.0f, 0.30f);
                    if (pass % 2 == 1) continue;  // (what gives it body: every other time)
                    if (r + 2 < kRows) tie(i, i + 2 * kCols, rest[Cape::kDown2] * down, 0.0f, 0.24f);
                    if (r > 0 && q + 2 < kCols) tie(i, i + 2, rest[Cape::kAcross2] * out, 0.0f, 0.12f);
                    if (r + 1 < kRows && q + 1 < kCols) {
                        const float w = 1 + 0.6f * (out - 1);
                        tie(i, i + kCols + 1, rest[Cape::kSlant] * w, 0.35f, 0.08f);
                        tie(i + 1, i + kCols, rest[Cape::kSlant2] * w, 0.35f, 0.08f);
                    }
                }
            }
            // (no thread is longer than itself, however hard the air pulls)
            for (int i = kCols; i < kNodes; i++) {
                const int q = i % kCols;
                const float most = 1.09f * kRowCm * static_cast<float>(i / kCols) * (q < 3 ? longer[1] : q > kCols - 4 ? longer[0] : 1.0f);
                const V d = c.x[static_cast<std::size_t>(i)] - c.x[static_cast<std::size_t>(q)];
                if (const float a = len(d); a > most && !fixed(i)) c.x[static_cast<std::size_t>(i)] = c.x[static_cast<std::size_t>(q)] + d * (most / a);
            }
            if (pass == (passes - 1) / 2 || pass == passes - 1) {
                for (int i = kCols; i < kNodes; i++) {
                    if (fixed(i)) continue;
                    // (moved out of the way it is not thrown: what it was moved is no speed of its own)
                    const auto n = static_cast<std::size_t>(i);
                    const V at = c.x[n];
                    const float by = stays.out(c.x[n], cape.margin[static_cast<std::size_t>(i / kCols)] * (1 - 0.6f * c.open));
                    if (by <= 0) continue;
                    was[n] = was[n] + (c.x[n] - at), hit[n] = hit[n] + (c.x[n] - at);
                    if (by > 0.5f && pass == passes - 1 && k == steps) c.told.back++;
                }
            }
        }
        pins();
        const float keep = std::exp(-1.1f * h);
        for (int i = kCols; i < kNodes; i++) {
            const auto n = static_cast<std::size_t>(i);
            // (a free corner cracks like a whip; the eye takes that for an error: no place of it goes faster against him than this)
            if (const V go = c.x[n] - was[n]; len(go) > 2700 * h && !fixed(i)) {
                c.x[n] = was[n] + go * (2700 * h / len(go));
                stays.out(c.x[n], cape.margin[static_cast<std::size_t>(i / kCols)] * (1 - 0.6f * c.open));  // (held back it may stand in him)
            }
            c.v[n] = (c.x[n] - was[n]) * (keep / h);
            if (const float a = len(hit[n]); a > 1e-3f) {
                const V o = hit[n] * (1 / a);
                if (const float in = dot(c.v[n], o); in < 0) c.v[n] = c.v[n] - o * in;
            }

            if (!sound(c.x[n]) || !sound(c.v[n]) || len(c.x[n]) > 1000) {
                c.told.bad++;
                lay(cape, c, b);
                break;
            }
        }
    }
    c.top = top_to;
    c.moved = 0;
    for (std::size_t i = kCols; i < kNodes; i++) c.moved = std::max(c.moved, dot(c.x[i] - before[i], c.x[i] - before[i]));
    c.moved = std::sqrt(c.moved);
    for (int s = 0; s < 2; s++) {
        std::copy(arm_to[s], arm_to[s] + kGrab + 1, c.fist[s]);
        c.told.fist[s] = len(c.x[static_cast<std::size_t>(edge[s])] - fist_to[s]);
    }
    for (int i = kCols; i < kNodes; i++) {
        const auto n = static_cast<std::size_t>(i);
        c.told.stretch = std::max(c.told.stretch, len(c.x[n] - c.x[n - kCols]) / len(cape.bind[n] - cape.bind[n - kCols]));
        const V q = c.x[n] - stays.head;
        if (dot(q, stays.back) < 8) c.told.near_eyes = std::min(c.told.near_eyes, len(q));
    }
}

}  // namespace tvr::glx::cape
