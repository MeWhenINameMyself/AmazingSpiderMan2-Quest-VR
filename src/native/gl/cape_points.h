// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 104): the points of a character's cape (gl/cape.h) from its cloth, each frame, for the graphics chip. The same
// points as one by one (tests/cape_plain.h, to a thousandth of a mm), for a fraction of the time: the game's own thread, on which this runs,
// has none to spare. What makes it cheap: each place is worked out once and each of its normals once (a seam's copies and the other face
// take them over), four numbers at a time; what his skin alone moves is not asked of the cloth, nor the other way round; a level that is
// drawn with few triangles (far away, the sun's map) has few points; and a pass that cannot see the cape has none.
// No GL in here. Tests: tests/cape_test.cpp.
#pragma once

#include "gl/cape.h"

namespace tvr::glx::cape {

using F4 = float __attribute__((vector_size(16)));
using I4 = std::int32_t __attribute__((vector_size(16)));
struct M4 {  // three ways and a place (its fourth number is nothing)
    F4 x, y, z, at;
};
inline F4 f4(V a, float w = 0) { return F4{a.x, a.y, a.z, w}; }
inline F4 all4(float s) { return F4{s, s, s, s}; }

struct Moving {  // what changes of a point; the rest of it (its picture's place, its joint) stands in a buffer of its own
    float p[3];
    std::int8_t n[4];
};
static_assert(sizeof(Moving) == 16);

// What one level's triangles need, in the order it is worked out: the places his skin alone moves, those between, the cloth's own.
struct Plan {
    struct Skin {
        F4 at, weight;               // where the model has it; its joints' shares
        std::uint8_t slot[4] = {};
        int joints = 0;
    };
    struct Sheet {
        F4 weight, off;              // its cell's corners' shares; from the lattice: across, down, out
        int node = 0;
        float free = 1;
    };
    struct Put {
        std::uint16_t point = 0, normal = 0;
    };
    std::vector<F4> arms;            // how far his upper arms push the skin's places back, four at a time
    std::vector<Skin> skin;          // the first `skins`: his skin's alone, then those between, as many as ...
    std::vector<Sheet> sheet;        // ... the first of these, then the cloth's own
    std::size_t alone = 0, between = 0;
    std::vector<F4> of_skin, of_sheet;  // its normals: in the model, in the lattice's frame
    std::vector<std::uint32_t> normals_to, puts_to;  // by place: the end of its own
    std::vector<Put> put;            // normal: twice its number, one more for the other way round
    std::vector<std::uint8_t> slots; // the joints any of them has
    std::uint32_t points = 0;        // so many from the first on
};
struct Plans {
    Plan level[roster::kLevels];
    std::vector<Point> rest;         // its points as they stay: all on his hips' joint
    // of the whole of it, for `out_of_view`: the boxes of what each joint carries; cm the folds stand off the lattice at most
    struct Box {
        int slot = 0;
        V low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    };
    std::vector<Box> box;
    float folds = 0;
};

inline Plan plan_of(const Cape& c, std::uint32_t points) {
    Plan p;
    p.points = points;
    const auto kind = [&](std::size_t place) { return c.place[place].free <= 0 ? 0 : c.place[place].free < 1 ? 1 : 2; };
    std::vector<std::uint32_t> order(points);
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) {
        const std::size_t x = c.at[a], y = c.at[b];
        if (kind(x) != kind(y)) return kind(x) < kind(y);
        if (c.place[x].node != c.place[y].node) return c.place[x].node < c.place[y].node;
        return x != y ? x < y : a < b;
    });
    for (std::size_t k = 0; k < order.size();) {
        const std::size_t place = c.at[order[k]];
        const Cape::Place& q = c.place[place];
        const int which = kind(place);
        const Point& first = c.own[q.first];
        if (which < 2) {
            Plan::Skin s;
            s.at = F4{first.p[0], first.p[1], first.p[2], 1}, s.weight = F4{};
            if (p.skin.size() % 4 == 0) p.arms.push_back(F4{});
            p.arms.back()[p.skin.size() % 4] = Arms::share_of(first.p[1]);
            for (int e = 0; e < 4; e++) {
                if (first.weight[e] == 0) continue;
                s.slot[s.joints] = first.slot[e], s.weight[s.joints++] = static_cast<float>(first.weight[e]) / 255.0f;
                if (std::find(p.slots.begin(), p.slots.end(), first.slot[e]) == p.slots.end()) p.slots.push_back(first.slot[e]);
            }
            p.skin.push_back(s);
            (which == 0 ? p.alone : p.between)++;
        }
        if (which > 0) p.sheet.push_back({F4{q.w[0], q.w[1], q.w[2], q.w[3]}, F4{q.off[0], q.off[1], q.off[2], 0}, q.node, q.free});
        const std::size_t from = p.of_skin.size();
        for (; k < order.size() && c.at[order[k]] == place; k++) {
            const Point& r = c.own[order[k]];
            const F4 n{static_cast<float>(r.n[0]), static_cast<float>(r.n[1]), static_cast<float>(r.n[2]), 0};
            std::size_t at = from;
            int turned = 0;
            for (; at < p.of_skin.size(); at++) {
                const F4 a = p.of_skin[at] * 127.0f - n, b = p.of_skin[at] * 127.0f + n;
                if (std::fabs(a[0]) + std::fabs(a[1]) + std::fabs(a[2]) < 0.01f) break;
                if (std::fabs(b[0]) + std::fabs(b[1]) + std::fabs(b[2]) < 0.01f) {
                    turned = 1;
                    break;
                }
            }
            if (at == p.of_skin.size()) {
                const std::array<float, 3>& s = c.normal[order[k]];
                p.of_skin.push_back(n * (1.0f / 127)), p.of_sheet.push_back(F4{s[0], s[1], s[2], 0});
            }
            p.put.push_back({static_cast<std::uint16_t>(order[k]), static_cast<std::uint16_t>(2 * at + static_cast<std::size_t>(turned))});
        }
        p.normals_to.push_back(static_cast<std::uint32_t>(p.of_skin.size())), p.puts_to.push_back(static_cast<std::uint32_t>(p.put.size()));
    }
    while (p.of_skin.size() % 4 != 0) p.of_skin.push_back(F4{0, 0, 1, 0}), p.of_sheet.push_back(F4{0, 0, 1, 0});
    return p;
}
inline Plans plans_of(const Cape& c) {
    Plans s;
    if (!c.ok() || c.own.size() > 32767) return s;
    for (int l = 0; l < roster::kLevels; l++) s.level[l] = plan_of(c, c.upto[l]);
    s.rest = c.own;
    for (Point& r : s.rest) for (int e = 0; e < 4; e++) r.slot[e] = kPelvis, r.weight[e] = e == 0 ? 255 : 0;
    for (const Cape::Place& q : c.place) {
        if (q.free > 0) s.folds = std::max(s.folds, std::fabs(q.off[0]) + std::fabs(q.off[1]) + std::fabs(q.off[2]));
        const Point& p = c.own[q.first];
        for (int e = 0; e < 4 && q.free < 1; e++) {
            if (p.weight[e] == 0) continue;
            auto b = std::find_if(s.box.begin(), s.box.end(), [&](const Plans::Box& x) { return x.slot == p.slot[e]; });
            if (b == s.box.end()) b = s.box.insert(b, Plans::Box{p.slot[e], {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}});
            for (int i = 0; i < 3; i++) (&b->low.x)[i] = std::min((&b->low.x)[i], p.p[i]), (&b->high.x)[i] = std::max((&b->high.x)[i], p.p[i]);
        }
    }
    return s;
}

namespace detail {
struct F4x3 {
    F4 x, y, z;
};
inline F4 dot4(const F4x3& a, const F4x3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
// Four of three rows of numbers, one after another in `m`, each to its own way.
inline void turn4(const F4x3& r, F4 M4::*to, M4* out, int n) {
    const F4 a = __builtin_shufflevector(r.x, r.y, 0, 4, 1, 5), b = __builtin_shufflevector(r.x, r.y, 2, 6, 3, 7), z = r.z;
    const F4 q[4] = {__builtin_shufflevector(a, z, 0, 1, 4, 4), __builtin_shufflevector(a, z, 2, 3, 5, 5), __builtin_shufflevector(b, z, 0, 1, 6, 6), __builtin_shufflevector(b, z, 2, 3, 7, 7)};
    for (int i = 0; i < n; i++) out[i].*to = q[i];
}
// The lattice in the bind of his hips' joint (its matrix `m`): each place, and its ways across, down and out (as `frames` and `ways` have them).
inline void nodes(const std::array<V, kNodes>& x, const float* m, float hand, std::array<M4, kNodes>& out) {
    constexpr int kPad = (kNodes + 3) / 4 * 4;
    alignas(16) float at[3][kPad], across[3][kPad], down[3][kPad];
    for (int i = 0; i < kPad; i++) {
        const int n = std::min(i, kNodes - 1), r = n / kCols, c = n % kCols;
        const V p = x[static_cast<std::size_t>(n)], a = x[static_cast<std::size_t>(c < kCols - 1 ? n + 1 : n)] - x[static_cast<std::size_t>(c > 0 ? n - 1 : n)],
                d = x[static_cast<std::size_t>(r < kRows - 1 ? n + kCols : n)] - x[static_cast<std::size_t>(r > 0 ? n - kCols : n)];
        at[0][i] = p.x - m[9], at[1][i] = p.y - m[10], at[2][i] = p.z - m[11];
        across[0][i] = a.x, across[1][i] = a.y, across[2][i] = a.z, down[0][i] = d.x, down[1][i] = d.y, down[2][i] = d.z;
    }
    const auto turned = [&](const F4x3& p) { return F4x3{p.x * m[0] + p.y * m[1] + p.z * m[2], p.x * m[3] + p.y * m[4] + p.z * m[5], p.x * m[6] + p.y * m[7] + p.z * m[8]}; };
    for (int i = 0; i < kPad; i += 4) {
        const auto four = [&](const float (&f)[3][kPad]) {
            F4x3 r;
            std::memcpy(&r.x, f[0] + i, 16), std::memcpy(&r.y, f[1] + i, 16), std::memcpy(&r.z, f[2] + i, 16);
            return r;
        };
        F4x3 a = four(across), d = four(down);
        const F4 da = dot4(d, d), kd = 1.0f / __builtin_elementwise_sqrt(da + 1e-30f);
        d = {d.x * kd, d.y * kd, d.z * kd};
        const F4 long_a = dot4(a, a), on = dot4(a, d);
        a = {a.x - d.x * on, a.y - d.y * on, a.z - d.z * on};
        const F4 left = dot4(a, a), ka = 1.0f / __builtin_elementwise_sqrt(left + 1e-30f);
        a = {a.x * ka, a.y * ka, a.z * ka};
        F4x3 o{(d.y * a.z - d.z * a.y) * -hand, (d.z * a.x - d.x * a.z) * -hand, (d.x * a.y - d.y * a.x) * -hand};
        const int n = std::min(4, kNodes - i);
        M4* const to = &out[static_cast<std::size_t>(i)];
        turn4(turned(a), &M4::x, to, n), turn4(turned(d), &M4::y, to, n), turn4(turned(o), &M4::z, to, n), turn4(turned(four(at)), &M4::at, to, n);
        for (int k = 0; k < n; k++) {  // (a fold with no way of its own, all in one place: as `ways` settles it)
            if (da[k] > 1e-10f && long_a[k] > 1e-10f && left[k] > 1e-10f * long_a[k]) continue;
            const Ways w = ways(unit({across[0][i + k], across[1][i + k], across[2][i + k]}, {1, 0, 0}), unit({down[0][i + k], down[1][i + k], down[2][i + k]}, {0, 0, -1}), hand);
            const auto back = [&](V p) { return F4{m[0] * p.x + m[1] * p.y + m[2] * p.z, m[3] * p.x + m[4] * p.y + m[5] * p.z, m[6] * p.x + m[7] * p.y + m[8] * p.z, 0}; };
            to[k].x = back(w.a), to[k].y = back(w.d), to[k].z = back(w.o);
        }
    }
}
// `Arms::clear` of four places at a time (and of nothing where the share is none).
inline F4 pick(I4 when, F4 a, F4 b) { return reinterpret_cast<F4>((when & reinterpret_cast<I4>(a)) | (~when & reinterpret_cast<I4>(b))); }
inline F4 least4(F4 a, F4 b) { return pick(a < b, a, b); }
inline F4 most4(F4 a, F4 b) { return pick(a > b, a, b); }
inline void clear4(const Arms& arms, const std::vector<F4>& share, F4* at) {
    if (arms.how[0] <= 0 && arms.how[1] <= 0) return;
    constexpr float kSkin = Arms::kSkin;
    for (std::size_t i = 0; i < share.size(); i++, at += 4) {
        if (share[i][0] + share[i][1] + share[i][2] + share[i][3] <= 0) continue;
        const F4 ab = __builtin_shufflevector(at[0], at[1], 0, 4, 1, 5), cd = __builtin_shufflevector(at[2], at[3], 0, 4, 1, 5), abz = __builtin_shufflevector(at[0], at[1], 2, 6, 2, 6), cdz = __builtin_shufflevector(at[2], at[3], 2, 6, 2, 6);
        F4x3 p{__builtin_shufflevector(ab, cd, 0, 1, 4, 5), __builtin_shufflevector(ab, cd, 2, 3, 6, 7), __builtin_shufflevector(abz, cdz, 0, 1, 4, 5)};
        for (int h = 0; h < 2; h++) {
            if (arms.how[h] <= 0) continue;
            const V &a = arms.a[h], &arm = arms.arm[h], &to = arms.to[h];
            const F4x3 way{all4(arm.x), all4(arm.y), all4(arm.z)}, off{all4(to.x), all4(to.y), all4(to.z)};
            const F4x3 q{p.x - a.x, p.y - a.y, p.z - a.z};
            const F4 k = least4(most4(dot4(q, way) * (1 / arms.along[h]), all4(0)), all4(1)), need = kSkin - 2.5f * (1.0f - least4(all4(1), k * (1 / 0.3f)));
            const F4x3 d{q.x - way.x * k, q.y - way.y * k, q.z - way.z * k};
            const F4 is = dot4(d, off), beside = __builtin_elementwise_sqrt(most4(all4(0), dot4(d, d) - is * is));
            const F4 least = pick(beside < need, __builtin_elementwise_sqrt(most4(all4(0), need * need - beside * beside)), 2.5f * (need - beside));
            const F4 by = most4(all4(0), least4(all4(12), least - is)) * share[i] * arms.how[h];
            p.x += off.x * by, p.y += off.y * by, p.z += off.z * by;
        }
        const F4 xy = __builtin_shufflevector(p.x, p.y, 0, 4, 1, 5), zw = __builtin_shufflevector(p.x, p.y, 2, 6, 3, 7);
        at[0] = __builtin_shufflevector(xy, p.z, 0, 1, 4, 4), at[1] = __builtin_shufflevector(xy, p.z, 2, 3, 5, 5), at[2] = __builtin_shufflevector(zw, p.z, 0, 1, 6, 6), at[3] = __builtin_shufflevector(zw, p.z, 2, 3, 7, 7);
    }
}
}  // namespace detail

// The points of a level's plan as they are now, in the bind of his hips' joint, into `out` (as long as `rest`; what the level has not stays).
inline void build(const Plan& plan, std::size_t all, const Cloth& c, const Body& b, std::vector<Moving>& out) {
    if (out.size() != all) out.assign(all, Moving{});
    if (plan.put.empty()) return;
    // all of it is worked out in that bind (a turn alone, the scale is out: its way back is its transpose)
    const float* m = b.m[kPelvis];
    const V o{m[9], m[10], m[11]};
    const auto turned = [&](V p) { return V{m[0] * p.x + m[1] * p.y + m[2] * p.z, m[3] * p.x + m[4] * p.y + m[5] * p.z, m[6] * p.x + m[7] * p.y + m[8] * p.z}; };
    struct Work {
        std::vector<F4> at, normal, sheet;
        std::vector<I4> byte;
    };
    static thread_local Work w;
    const std::size_t places = plan.puts_to.size(), normals = plan.of_skin.size();
    w.at.resize(places + 3), w.sheet.resize(plan.between), w.normal.resize(normals), w.byte.resize(normals / 2);
    const float flat = 1 - 0.6f * c.open;
    // ---- the lattice's places and ways
    std::array<M4, kNodes> node;
    if (!plan.sheet.empty()) detail::nodes(c.x, m, b.hand, node);
    // ---- his joints, and his arms, in that bind
    std::array<M4, roster::kSlots> joint;
    for (const std::uint8_t s : plan.slots) {
        const float* q = b.m[s];
        joint[s] = {f4(turned({q[0], q[1], q[2]})), f4(turned({q[3], q[4], q[5]})), f4(turned({q[6], q[7], q[8]})), f4(turned(V{q[9], q[10], q[11]} - o))};
    }
    Arms arms(b, 1 - c.open);
    for (int h = 0; h < 2; h++) arms.a[h] = turned(arms.a[h] - o), arms.arm[h] = turned(arms.arm[h]), arms.to[h] = turned(arms.to[h]);
    const auto on = [](const M4& r, F4 p) { return r.x * __builtin_shufflevector(p, p, 0, 0, 0, 0) + r.y * __builtin_shufflevector(p, p, 1, 1, 1, 1) + r.z * __builtin_shufflevector(p, p, 2, 2, 2, 2); };
    const auto skinned = [&](const Plan::Skin& s) {
        const M4& j = joint[s.slot[0]];
        F4 k = all4(s.weight[0]);
        M4 r{j.x * k, j.y * k, j.z * k, j.at * k};
        for (int e = 1; e < s.joints; e++) {
            const M4& q = joint[s.slot[e]];
            k = all4(s.weight[e]);
            r.x += q.x * k, r.y += q.y * k, r.z += q.z * k, r.at += q.at * k;
        }
        return r;
    };
    const auto spread = [&](const Plan::Sheet& s) {
        const M4 *a = &node[static_cast<std::size_t>(s.node)], *d = a + kCols;
        const F4 k0 = all4(s.weight[0]), k1 = all4(s.weight[1]), k2 = all4(s.weight[2]), k3 = all4(s.weight[3]);
        return M4{a[0].x * k0 + a[1].x * k1 + d[0].x * k2 + d[1].x * k3, a[0].y * k0 + a[1].y * k1 + d[0].y * k2 + d[1].y * k3, a[0].z * k0 + a[1].z * k1 + d[0].z * k2 + d[1].z * k3,
                  a[0].at * k0 + a[1].at * k1 + d[0].at * k2 + d[1].at * k3};
    };
    const Plan::Skin* const skin = plan.skin.data();
    const Plan::Sheet* const sheet = plan.sheet.data();
    const std::uint32_t* const normals_to = plan.normals_to.data();
    const F4 *const of_skin = plan.of_skin.data(), *const of_sheet = plan.of_sheet.data();
    F4 *const at = w.at.data(), *const normal = w.normal.data(), *const between = w.sheet.data();
    const F4 flatter{flat, flat, 1, 0};
    std::size_t place = 0, n = 0;
    for (; place < plan.alone; place++) {
        const Plan::Skin& s = skin[place];
        const M4 r = skinned(s);
        at[place] = on(r, s.at) + r.at;
        for (const std::size_t to = normals_to[place]; n < to; n++) normal[n] = on(r, of_skin[n]);
    }
    for (std::size_t i = 0; i < plan.between; i++, place++) {
        const Plan::Skin& s = skin[place];
        const Plan::Sheet& t = sheet[i];
        const M4 r = skinned(s), q = spread(t);
        at[place] = on(r, s.at) + r.at, between[i] = on(q, t.off * F4{1, 1, flat, 0}) + q.at;
        for (const std::size_t to = normals_to[place]; n < to; n++) normal[n] = on(r, of_skin[n]) * (1 - t.free) + on(q, of_sheet[n] * flatter) * t.free;
    }
    for (std::size_t i = plan.between; place < places; i++, place++) {
        const Plan::Sheet& t = sheet[i];
        const M4 q = spread(t);
        at[place] = on(q, t.off * F4{1, 1, flat, 0}) + q.at;
        for (const std::size_t to = normals_to[place]; n < to; n++) normal[n] = on(q, of_sheet[n] * flatter);
    }
    for (; n < normals; n++) w.normal[n] = F4{0, 0, 1, 0};
    // ---- what his skin carries lies behind his arms (the last four may reach into the cloth's own: their share is nothing)
    detail::clear4(arms, plan.arms, w.at.data());
    for (std::size_t i = 0; i < plan.between; i++) {
        const F4 its = all4(plan.sheet[i].free);
        F4& p = w.at[plan.alone + i];
        p = p * (1.0f - its) + w.sheet[i] * its;
    }
    // ---- each normal as long as one, in bytes, and the other way round
    for (std::size_t i = 0; i < normals; i += 4) {
        const F4 a = w.normal[i], d = w.normal[i + 1], e = w.normal[i + 2], g = w.normal[i + 3];
        const F4 ad = __builtin_shufflevector(a, d, 0, 4, 1, 5), eg = __builtin_shufflevector(e, g, 0, 4, 1, 5), zz = __builtin_shufflevector(a, d, 2, 6, 2, 6), zw = __builtin_shufflevector(e, g, 2, 6, 2, 6);
        const F4 x = __builtin_shufflevector(ad, eg, 0, 1, 4, 5), y = __builtin_shufflevector(ad, eg, 2, 3, 6, 7), z = __builtin_shufflevector(zz, zw, 0, 1, 4, 5);
        const F4 k = 127.0f / __builtin_elementwise_sqrt(x * x + y * y + z * z + 1e-12f);
        const I4 bx = __builtin_convertvector(x * k + 200.5f, I4) - 200, by = __builtin_convertvector(y * k + 200.5f, I4) - 200, bz = __builtin_convertvector(z * k + 200.5f, I4) - 200;
        const I4 one = (bx & 255) | ((by & 255) << 8) | ((bz & 255) << 16), other = (-bx & 255) | ((-by & 255) << 8) | ((-bz & 255) << 16);
        w.byte[i / 2] = __builtin_shufflevector(one, other, 0, 4, 1, 5), w.byte[i / 2 + 1] = __builtin_shufflevector(one, other, 2, 6, 3, 7);
    }
    const std::int32_t* const byte = reinterpret_cast<const std::int32_t*>(w.byte.data());
    Moving* const to = out.data();
    std::size_t k = 0;
    for (std::size_t i = 0; i < places; i++) {
        const F4 p = w.at[i];
        for (const std::size_t end = plan.puts_to[i]; k < end; k++) {
            I4 q = reinterpret_cast<I4>(p);
            q[3] = byte[plan.put[k].normal];
            std::memcpy(&to[plan.put[k].point], &q, sizeof q);
        }
    }
}

// The four sides of a picture: a place p of the world lies beyond one of them where n * p + d is over nothing.
struct Side {
    V n;
    float d = 0;
};
// ... of the picture this matrix makes of the world (column-major, to clip space), a seventh further out than it is.
inline void sides_of(const float m[16], Side out[4]) {
    for (int i = 0; i < 4; i++) {
        const int row = i / 2;
        const float s = i % 2 == 0 ? 1.0f : -1.0f;
        const auto at = [&](int c) { return s * m[4 * c + row] - 1.15f * m[4 * c + 3]; };
        out[i] = {{at(0), at(1), at(2)}, at(3)};
    }
}
// Can nothing of it be seen in that picture? Told by what holds all of it whatever it does: the lattice with room for the folds, the boxes of
// what his joints carry with room for what his arms push: none only if all of that lies beyond one and the same side. Never the other way wrong.
inline bool out_of_view(const Plans& s, const Cloth& c, const Body& b, const Side side[4]) {
    if (!c.live || !b.ok || s.rest.empty()) return false;
    const Arms arms(b, 1 - c.open);
    for (int i = 0; i < 4; i++) {
        const V n = side[i].n * b.scale;  // (about his hips, in cm)
        const double from = static_cast<double>(side[i].n.x) * b.hips.x + static_cast<double>(side[i].n.y) * b.hips.y + static_cast<double>(side[i].n.z) * b.hips.z + side[i].d;
        const float at = static_cast<float>(from), room = len(n) * 1.001f;
        if (!std::isfinite(at) || !(room > 0)) return false;
        float push = 0;  // (his arms push it 12 cm at most, their own way: Arms::clear)
        for (int h = 0; h < 2; h++) push += std::min(0.0f, 12 * arms.how[h] * dot(arms.to[h], n));
        bool beyond = true;
        for (std::size_t k = 0; k < c.x.size() && beyond; k++) beyond = at + dot(c.x[k], n) > (s.folds + 0.1f) * room;
        for (std::size_t q = 0; q < s.box.size() && beyond; q++) {
            const Plans::Box& x = s.box[q];
            for (int k = 0; k < 8 && beyond; k++) beyond = at + push + dot(b.at(x.slot, {(k & 1 ? x.high : x.low).x, (k & 2 ? x.high : x.low).y, (k & 4 ? x.high : x.low).z}), n) > 0.1f * room;
        }
        if (beyond) return true;
    }
    return false;
}

}  // namespace tvr::glx::cape
