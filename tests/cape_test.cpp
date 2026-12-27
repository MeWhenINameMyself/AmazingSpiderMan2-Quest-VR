// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 104): a character's own cape as cloth (gl/cape.h). It is found in a model by what it is and nothing else of him goes with it;
// standing still it hangs as it was made; the air lays it out behind him; it never comes before his eyes, through his back or his legs; his
// fists hold its edges to the millimetre, frame by frame at 40 m/s, and let go it falls back; nothing that comes in breaks it.
// Usage: cape_test [cNN.bin with a cape]. Run by tools/test_cape.py.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "gl/cape_points.h"
#include "cape_plain.h"

using namespace tvr::glx;
using namespace tvr::glx::cape;
static int g_failed = 0, g_n = 0;
static bool check(bool ok, const char* what) {
    g_n++;
    if (!ok) g_failed++;
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    return ok;
}
// ---- a model: a trunk, two legs, a cape with folds and a collar that is the trunk's
struct Made {
    std::vector<Point> p;
    std::vector<std::uint16_t> c;
    std::uint32_t first[3] = {}, count[3] = {};
    std::size_t cape_from = 0;
};
static Point point(float x, float y, float z, V n, int s0, int w0, int s1) {
    Point q{};
    n = unit(n);
    q.p[0] = x, q.p[1] = y, q.p[2] = z;
    q.n[0] = static_cast<std::int8_t>(n.x * 127), q.n[1] = static_cast<std::int8_t>(n.y * 127), q.n[2] = static_cast<std::int8_t>(n.z * 127);
    q.slot[0] = static_cast<std::uint8_t>(s0), q.slot[1] = static_cast<std::uint8_t>(s1), q.weight[0] = static_cast<std::uint8_t>(w0), q.weight[1] = static_cast<std::uint8_t>(255 - w0);
    return q;
}
static void tube(Made& m, V a, V b, float r, int slot) {
    const std::size_t from = m.p.size();
    for (int i = 0; i < 6; i++) {
        for (int k = 0; k < 8; k++) {
            const float t = static_cast<float>(i) / 5, w = 6.2832f * static_cast<float>(k) / 8;
            const V c = a + (b - a) * t, o{std::cos(w), std::sin(w), 0};
            m.p.push_back(point(c.x + o.x * r, c.y + o.y * r, c.z, o, slot, 255, slot));
        }
    }
    for (int i = 0; i < 5; i++) {
        for (int k = 0; k < 8; k++) {
            const auto n = [&](int ii, int kk) { return static_cast<std::uint16_t>(from + static_cast<std::size_t>(ii * 8 + kk % 8)); };
            for (const std::uint16_t c : {n(i, k), n(i, k + 1), n(i + 1, k), n(i + 1, k), n(i, k + 1), n(i + 1, k + 1)}) m.c.push_back(c);
        }
    }
}
static Made model(bool with_cape = true) {
    Made m;
    tube(m, {0, 2, 95}, {0, 2, 150}, 14, kSpine2);
    for (int h = 0; h < 2; h++) tube(m, side_of(kThighAt, h), side_of(kCalfAt, h), 8, kThigh[h]), tube(m, side_of(kCalfAt, h), side_of(kFootAt, h), 6, kCalf[h]);
    m.cape_from = m.p.size();
    if (with_cape) {
        const int A = 41, B = 45;
        for (int back = 0; back < 2; back++) {
            for (int r = 0; r < B; r++) {
                for (int a = 0; a < A; a++) {
                    const float z = 146 - 145.0f * static_cast<float>(r) / (B - 1), u = 2.0f * static_cast<float>(a) / (A - 1) - 1, low = (146 - z) / 145;
                    const float y = 14 + 18 * low + 9 * low * std::sin(14 * u), dy = 9 * low * 14 * std::cos(14 * u) / (26 + 34 * low);
                    const int hips = static_cast<int>(std::clamp(1 - (z - 85) / 25, 0.0f, 1.0f) * 255);
                    m.p.push_back(point(u * (26 + 34 * low), y, z, V{-dy, 1, 0} * (back ? 1.0f : -1.0f), kPelvis, hips, kSpine2));
                }
            }
        }
        for (int back = 0; back < 2; back++) {
            for (int r = 0; r + 1 < B; r++) {
                for (int a = 0; a + 1 < A; a++) {
                    const auto n = [&](int rr, int aa) { return static_cast<std::uint16_t>(m.cape_from + static_cast<std::size_t>((back * B + rr) * A + aa)); };
                    const std::uint16_t q[6] = {n(r, a), n(r, a + 1), n(r + 1, a), n(r + 1, a), n(r, a + 1), n(r + 1, a + 1)};
                    for (int k = 0; k < 6; k++) m.c.push_back(q[back ? k : 5 - k]);
                }
            }
        }
    }
    const std::vector<std::uint16_t> near = m.c;
    for (int l = 0; l < 3; l++) {
        m.first[l] = l == 0 ? 0 : static_cast<std::uint32_t>(m.c.size());
        if (l > 0) for (std::size_t k = 0; k + 2 < near.size(); k += 3 * static_cast<std::size_t>(4 * l)) m.c.insert(m.c.end(), near.begin() + static_cast<std::ptrdiff_t>(k), near.begin() + static_cast<std::ptrdiff_t>(k) + 3);
        m.count[l] = static_cast<std::uint32_t>(m.c.size()) - m.first[l];
    }
    return m;
}
// ---- his palette: the bind, his arms turned at the shoulder (out: 0 hanging .. ), his legs swung, all of him turned and put somewhere
struct M34 {
    float r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    V t;
};
static V mul(const M34& m, V v) { return {m.r[0] * v.x + m.r[1] * v.y + m.r[2] * v.z + m.t.x, m.r[3] * v.x + m.r[4] * v.y + m.r[5] * v.z + m.t.y, m.r[6] * v.x + m.r[7] * v.y + m.r[8] * v.z + m.t.z}; }
static M34 about(V axis, float a, V at) {
    axis = unit(axis);
    const float c = std::cos(a), s = std::sin(a), d = 1 - c, x = axis.x, y = axis.y, z = axis.z;
    M34 m;
    const float r[9] = {c + x * x * d, x * y * d - z * s, x * z * d + y * s, y * x * d + z * s, c + y * y * d, y * z * d - x * s, z * x * d - y * s, z * y * d + x * s, c + z * z * d};
    std::copy(r, r + 9, m.r);
    m.t = at - mul(m, at);
    return m;
}
static M34 then(const M34& a, const M34& b) {  // b after a
    M34 m;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m.r[3 * i + j] = b.r[3 * i] * a.r[j] + b.r[3 * i + 1] * a.r[3 + j] + b.r[3 * i + 2] * a.r[6 + j];
    m.t = mul(b, a.t);
    return m;
}
struct Pose {
    float arm_out = 0, arm_ahead = 0, leg_back[2] = {0, 0}, knee[2] = {0, 0}, turn = 0, pitch = 0, scale = 1;
    V at;                             // world, his hips' place
    bool mirror = false;
};
static void palette(const Pose& p, float* out) {
    M34 all = then(about({1, 0, 0}, p.pitch, kPelvisAt), about({0, 0, 1}, p.turn, kPelvisAt));
    std::array<M34, roster::kSlots> m;
    m.fill(all);
    for (int h = 0; h < 2; h++) {
        const float s = h == 0 ? 1.0f : -1.0f;
        const M34 arm = then(then(about({0, 1, 0}, -s * (0.77f + p.arm_out - 1.57f), side_of(kUpperAt, h)), about({0, 0, 1}, -s * p.arm_ahead, side_of(kUpperAt, h))), all);
        for (int q = 0; q < roster::kSlots; q++) {
            const bool his = h == 0 ? (q >= 3 && q <= 17) || q == 19 || q == 20 || q == 21 || q == 24 : (q >= 29 && q <= 43) || q == 45 || q == 46 || q == 47 || q == 50;
            if (his) m[static_cast<std::size_t>(q)] = arm;
        }
        const M34 leg = then(about({1, 0, 0}, -p.leg_back[h], side_of(kThighAt, h)), all);
        m[static_cast<std::size_t>(kThigh[h])] = leg;
        const M34 shin = then(about({1, 0, 0}, p.knee[h], side_of(kCalfAt, h)), leg);  // (a knee bends one way: the shin goes back, +y)
        for (const int q : {kCalf[h], kFoot[h], kToe[h]}) m[static_cast<std::size_t>(q)] = shin;
    }
    for (int q = 0; q < roster::kSlots; q++) {
        const M34& a = m[static_cast<std::size_t>(q)];
        float* o = out + 16 * q;
        for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) o[4 * c + r] = a.r[3 * r + c] * p.scale * (p.mirror && r == 0 ? -1.0f : 1.0f);
        const V t = a.t - kPelvisAt;
        for (int r = 0; r < 3; r++) o[12 + r] = (&t.x)[r] * p.scale * (p.mirror && r == 0 ? -1.0f : 1.0f) + (&p.at.x)[r];
        o[3] = o[7] = o[11] = 0, o[15] = 1;
    }
}
static V drawn(const std::vector<Point>& pts, std::size_t i, const float* pal) {
    const float *m = pal + kPelvis * 16, *q = pts[i].p;
    return {m[0] * q[0] + m[4] * q[1] + m[8] * q[2] + m[12], m[1] * q[0] + m[5] * q[1] + m[9] * q[2] + m[13], m[2] * q[0] + m[6] * q[1] + m[10] * q[2] + m[14]};
}
struct Run {
    const Cape& cape;
    Cloth cloth;
    Pose pose;
    Look look;
    float pal[roster::kSlots * 16];
    Body body;
    explicit Run(const Cape& c) : cape(c) { look.on = true, look.dt = 1.0f / 72, look.own_eyes = true; }
    void go(V way, int frames, const char* = "") {  // m/s
        for (int i = 0; i < frames; i++) {
            pose.at = pose.at + way * (100 * pose.scale * look.dt);
            palette(pose, pal);
            body = body_of(pal);
            step(cape, cloth, body, look);
        }
    }
    V node(int r, int c) const { return cloth.x[static_cast<std::size_t>(r * kCols + c)]; }
    V hem() const { return node(kRows - 1, kCols / 2); }
};
// How far a place is from the skin of his legs and boots (below 0: in them).
static float from_legs(const Run& r, V p) {
    float least = 1e9f;
    for (int h = 0; h < 2; h++) {
        const V at[4] = {r.body.at(kThigh[h], side_of(kThighAt, h)), r.body.at(kCalf[h], side_of(kCalfAt, h)), r.body.at(kFoot[h], side_of(kFootAt, h)), r.body.at(kToe[h], side_of(kToeAt, h))};
        const float thick[3] = {9.5f, 7.0f, 6.0f};
        for (int k = 0; k < 3; k++) {
            const V ab = at[k + 1] - at[k];
            least = std::min(least, len(p - (at[k] + ab * std::clamp(dot(p - at[k], ab) / dot(ab, ab), 0.0f, 1.0f))) - thick[k]);
        }
    }
    return least;
}
// The points as the port works them out (gl/cape_points.h), held each time against the plain way, one by one.
static Plans g_plans;
static float g_off_mm = 0, g_off_normal = 0;
static long g_built = 0;
static void build(const Cape& cape, const Cloth& c, const Body& b, std::vector<Point>& out) {
    std::vector<Point> plainly;
    plain::build(cape, c, b, plainly);
    for (const int l : {static_cast<int>(roster::kShadow), static_cast<int>(roster::kFar), static_cast<int>(roster::kNear)}) {
        std::vector<Moving> now;
        cape::build(g_plans.level[l], g_plans.rest.size(), c, b, now);
        std::vector<std::uint8_t> asked(now.size(), 0);  // of the triangles it is drawn with at this level
        for (std::uint32_t k = 0; k < cape.count[l]; k++) asked[cape.corners[cape.first[l] + k]] = 1;
        for (std::size_t i = 0; i < now.size(); i++) {
            if (!asked[i]) continue;
            const Point& q = plainly[i];
            const float off = len(V{now[i].p[0] - q.p[0], now[i].p[1] - q.p[1], now[i].p[2] - q.p[2]}) * 10;
            g_off_mm = std::isfinite(off) ? std::max(g_off_mm, off) : 1e9f, g_built++;
            for (int e = 0; e < 3; e++) g_off_normal = std::max(g_off_normal, std::fabs(static_cast<float>(now[i].n[e] - q.n[e])));
        }
        if (l != roster::kNear) continue;
        out = g_plans.rest;
        for (std::size_t i = 0; i < out.size(); i++) std::copy(now[i].p, now[i].p + 3, out[i].p), std::copy(now[i].n, now[i].n + 3, out[i].n);
    }
}
// A picture from `eye` (the world's), so far to a side and up at one ahead, as the port's matrices are: world to clip space.
static bool none_of_it(const Run& r, V eye, V ahead, V up, float wide, float high) {
    const V side = cross(ahead, up);
    const V row[4] = {side * (1 / wide), up * (1 / high), ahead, ahead};
    float m[16];
    for (int i = 0; i < 4; i++) m[i] = row[i].x, m[4 + i] = row[i].y, m[8 + i] = row[i].z, m[12 + i] = -dot(row[i], eye) - (i == 2 ? 2.0f : 0.0f);
    Side s[4];
    sides_of(m, s);
    return out_of_view(g_plans, r.cloth, r.body, s);
}
static int g_who = 0;
static float jump(const Run& a, const std::array<V, kNodes>& was) {
    float m = 0;
    for (std::size_t i = 0; i < kNodes; i++) if (const float j = len(a.cloth.x[i] - was[i]); j > m) m = j, g_who = static_cast<int>(i);
    return m;
}

static void all(const char* name, const std::uint8_t* pts, std::uint32_t n, const std::uint8_t* cor, const std::uint32_t first[3], const std::uint32_t count[3]) {
    std::printf("---- %s\n", name);
    Cape cape;
    const char* why = "";
    if (!check(make(pts, n, cor, first, count, cape, why), "the cape is found")) return void(std::printf("      %s\n", why));
    // the model's own triangles: none half in it (it is cut out of the body whole), and it is drawn at each distance
    long half = 0;
    for (int l = 0; l < 3; l++) {
        for (std::uint32_t k = 0; k < count[l]; k += 3) {
            int in = 0;
            for (std::uint32_t e = 0; e < 3; e++) {
                std::uint16_t c;
                std::memcpy(&c, cor + (first[l] + k + e) * std::size_t{2}, 2);
                in += cape.is[c];
            }
            half += in == 1 || in == 2;
        }
    }
    check(half == 0 && cape.count[0] > 300 && cape.count[1] > 30 && cape.count[2] > 30, "no triangle is half the cape's, and all three levels have it");
    std::printf("      %zu points, %u / %u / %u triangles; margins %.1f .. %.1f cm\n", cape.own.size(), cape.count[0] / 3, cape.count[1] / 3, cape.count[2] / 3, static_cast<double>(cape.margin[0]), static_cast<double>(cape.margin[kRows - 1]));

    g_plans = plans_of(cape);
    std::vector<Point> out;
    {  // each level has the points of its own triangles, the lighter ones' first; what stays of a point is the model's
        long outside = 0, changed = 0;
        for (int l = 0; l < roster::kLevels; l++) for (std::uint32_t k = 0; k < cape.count[l]; k++) outside += cape.corners[cape.first[l] + k] >= cape.upto[l];
        for (std::size_t i = 0; i < cape.own.size(); i++) changed += std::memcmp(g_plans.rest[i].uv, cape.own[i].uv, 8) != 0;
        std::printf("      worked out: %u points near, %u far, %u in the sun's map\n", cape.upto[roster::kNear], cape.upto[roster::kFar], cape.upto[roster::kShadow]);
        check(outside == 0 && changed == 0 && cape.upto[roster::kShadow] <= cape.upto[roster::kFar] && cape.upto[roster::kFar] <= cape.upto[roster::kNear] && cape.upto[roster::kNear] == cape.own.size(), "each level has the points its triangles need");
    }
    {  // any pose, any cloth: the quick points are the plain ones; and the view that is said not to have the cape has none of it
        std::mt19937 dice(112);
        const auto roll = [&](float a, float b) { return a + (b - a) * static_cast<float>(dice() % 10001) / 10000; };
        g_off_mm = g_off_normal = 0, g_built = 0;
        long seen = 0, hidden = 0, wrong = 0, behind_told = 0;
        for (int t = 0; t < 60; t++) {
            Run r(cape);
            r.pose.arm_out = roll(0, 1.57f), r.pose.arm_ahead = roll(-0.6f, 1.2f), r.pose.turn = roll(-3, 3), r.pose.pitch = roll(-1.2f, 1.2f), r.pose.scale = t % 3 == 0 ? 0.4f : 1, r.pose.mirror = t % 5 == 0;
            for (int h = 0; h < 2; h++) r.pose.leg_back[h] = roll(-0.8f, 0.8f), r.pose.knee[h] = roll(0, 1.5f);
            r.look.held = t % 2 == 1, r.look.own_eyes = t % 4 < 2;
            const V way{roll(-8, 8), roll(-40, 4), roll(-30, 10)};
            for (int k = 0; k < 4; k++) {
                r.go(way, k == 0 ? 1 : 9);
                build(cape, r.cloth, r.body, out);
                // from his own eyes (12 cm before the neck's middle, his head this way and that) and from anywhere about him
                for (int q = 0; q < 12; q++) {
                    const bool his = q < 6;
                    const V eye = his ? r.body.at(kSpine2, {0, -11, 168}) : r.body.at(kSpine2, {roll(-200, 200), roll(-200, 200), roll(0, 250)});
                    const float yaw = roll(-1.2f, 1.2f), pitch = q == 0 ? 0 : roll(-1.4f, 0.6f), spin = q == 0 ? 0 : his ? yaw : roll(-3.1f, 3.1f);
                    const V ahead = unit(r.body.turn(kSpine2, {std::sin(spin) * std::cos(pitch), -std::cos(spin) * std::cos(pitch), std::sin(pitch)}));
                    const V any = std::fabs(ahead.z) < 0.9f ? V{0, 0, 1} : V{0, 1, 0}, up = unit(any - ahead * dot(any, ahead)), side = cross(ahead, up);
                    const bool away = none_of_it(r, eye * r.body.scale + r.body.hips, ahead, up, 1.3f, 1.2f);
                    long in = 0;
                    for (std::size_t i = 0; i < out.size(); i++) {
                        const V d = r.body.at(kPelvis, {out[i].p[0], out[i].p[1], out[i].p[2]}) - eye;
                        const float z = dot(d, ahead);
                        in += z > 0 && std::fabs(dot(d, side)) < 1.3f * z && std::fabs(dot(d, up)) < 1.2f * z;
                    }
                    wrong += away && in > 0, hidden += away, seen += in > 0;
                }
            }
        }
        for (const float fast : {0.0f, 8.0f, 25.0f}) for (const float arm : {0.1f, 0.3f, 0.6f}) for (const float pitch : {0.15f, 0.0f, -0.2f}) {  // he stands, runs, swings, and looks where he goes
            Run r(cape);
            r.pose.arm_out = arm, r.go({0, -fast, 0}, 40);
            const V eye = r.body.at(kSpine2, {0, -11, 168}) * r.body.scale + r.body.hips, ahead{0, -std::cos(pitch), std::sin(pitch)};
            behind_told += none_of_it(r, eye, ahead, {0, std::sin(pitch), std::cos(pitch)}, 1.3f, 1.2f);
        }
        std::printf("      %ld points held against the plain way: %.5f mm off at most, a normal's number by %.0f of 127; of 2880 looks %ld have some of it, %ld are told to have none; upright and looking where he goes he is told of none in %ld of 27\n",
                    g_built, static_cast<double>(g_off_mm), static_cast<double>(g_off_normal), seen, hidden, behind_told);
        check(g_built > 100000 && g_off_mm < 0.1f && g_off_normal <= 1, "the quick points are the plain ones to a tenth of a mm, at each level");
        check(wrong == 0 && seen > 300, "a view that is told to have none of it has none");
        check(hidden > 300 && behind_told == 27, "... and whenever he stands, runs or swings and looks where he goes, it is told to have none");
    }
    {  // laid as it was made, not moved yet: it is the model's own to the millimetre
        Run r(cape);
        r.pose.arm_out = 0.80f;
        palette(r.pose, r.pal), r.body = body_of(r.pal);
        lay(cape, r.cloth, r.body);
        build(cape, r.cloth, r.body, out);
        float most = 0, turned = 1;
        for (std::size_t i = 0; i < out.size(); i++) {
            const Point &a = out[i], &b = cape.own[i];
            most = std::max(most, len(V{a.p[0] - b.p[0], a.p[1] - b.p[1], a.p[2] - b.p[2]}));
            turned = std::min(turned, (static_cast<float>(a.n[0]) * b.n[0] + static_cast<float>(a.n[1]) * b.n[1] + static_cast<float>(a.n[2]) * b.n[2]) / (127.0f * 127.0f));
        }
        std::printf("      most off %.4f cm, the worst normal %.3f\n", static_cast<double>(most), static_cast<double>(turned));
        check(most < 0.01f && turned > 0.95f, "in the pose it was made in it is the model's own cape, its folds and its normals");
        for (const Point& p : out) if (p.slot[0] != kPelvis || p.weight[0] != 255) most = 9;
        check(most < 1, "every point hangs on his hips' joint alone");
    }
    {  // standing still
        Run r(cape);
        r.look.feet = true, r.pose.arm_out = 0.35f;
        r.go({}, 216);
        const std::array<V, kNodes> was = r.cloth.x;
        const V hem = r.hem();
        float low = 1e9f, sway = 0;
        for (int i = 0; i < 144; i++) {
            r.go({}, 1);
            sway = std::max(sway, len(r.hem() - hem));
            for (const V& v : r.cloth.x) low = std::min(low, v.z);
        }
        const float ground = -94.31f;
        std::printf("      standing: hem %.1f cm behind his hips, %.1f above the ground; it sways %.2f cm in two seconds; stretch %.2f\n", static_cast<double>(hem.y), static_cast<double>(hem.z - ground), static_cast<double>(sway), static_cast<double>(r.cloth.told.stretch));
        check(hem.y > 8 && hem.y < 50 && hem.z - ground < 22 && low - ground > -1.5f, "standing it hangs down behind him, to the ground and not into it");
        check(sway < 6 && jump(r, was) < 9, "at rest it only breathes");
        check(r.cloth.told.stretch < 1.10f, "its threads do not stretch");
    }
    {  // his arms down or drawn back: what lies on his shoulders goes with them, no upper arm comes through it from behind (its skin is 8 cm from its middle)
        float least = 1e9f;
        int seen = 0;
        for (const float down : {0.05f, 0.20f, 0.35f}) for (const V way : {V{}, V{0, -8, 0}}) {
            Run r(cape);
            r.look.own_eyes = false, r.pose.arm_out = down;
            r.go(way, 90);
            build(cape, r.cloth, r.body, out);
            const V back = unit(r.body.turn(kSpine2, {0, 1, 0}));
            for (int h = 0; h < 2; h++) {
                const V sh = r.body.at(kUpper[h], side_of(kUpperAt, h)), arm = r.body.at(kFore[h], side_of(kForeAt, h)) - sh, along = unit(arm), off = unit(back - along * dot(along, back));
                for (std::size_t i = 0; i < out.size(); i++) {
                    if (cape.own[i].p[1] < kUpperAt.y + 6) continue;
                    const V d = r.body.at(kPelvis, {out[i].p[0], out[i].p[1], out[i].p[2]}) - sh;
                    const float k = dot(d, along) / len(arm), is = dot(d, off), beside = len(d - along * dot(d, along) - off * is);
                    if (k > 0.35f && k < 0.95f && beside < 3) seen++, least = std::min(least, is);
                }
            }
        }
        std::printf("      behind his upper arms it lies %.1f cm from their middle at the least (%d places)\n", static_cast<double>(least), seen);
        check(seen > 20 && least > 9.5f, "his arms down, no upper arm comes through what lies on his shoulders");
    }
    {  // running and falling: laid out behind him, above him
        Run r(cape);
        r.go({}, 72), r.go({0, -9, 0}, 144);  // (his front is -y)
        const V run = r.hem();
        Run f(cape);
        f.go({}, 72), f.go({0, 0, -30}, 144);
        const V fall = f.hem();
        std::printf("      running at 9 m/s the hem is %.0f cm behind and %.0f under his hips; falling at 30 m/s %.0f behind, %.0f over them\n", static_cast<double>(run.y), static_cast<double>(-run.z), static_cast<double>(fall.y), static_cast<double>(fall.z));
        check(run.y > 45 && run.z < 20, "running it streams behind him");
        check(fall.z > 40 && fall.y > 10, "falling fast it stands over and behind him");
    }
    {  // it never comes before his eyes nor through his back or legs, whatever he does
        float seat = 1e9f, front = 1e9f, chest = 1e9f, leg = 1e9f, most_jump = 0;
        long bad = 0;
        std::mt19937 rnd(7);
        std::uniform_real_distribution<float> u(-1, 1);
        for (int run = 0; run < 24; run++) {
            Run r(cape);
            r.pose.scale = run % 3 == 0 ? 0.93f : 1.0f, r.pose.mirror = run % 5 == 4;
            V way{}, to{};
            float turn = 0;
            for (int i = 0; i < 700; i++) {
                if (i % 60 == 0) to = V{u(rnd) * 35, u(rnd) * 35, u(rnd) * 45}, turn = u(rnd) * 3;
                way = way + (to - way) * 0.02f;
                r.pose.turn += turn * r.look.dt, r.pose.pitch = 0.5f * std::sin(static_cast<float>(i) * 0.02f);
                for (int h = 0; h < 2; h++) r.pose.leg_back[h] = 0.9f * std::sin(static_cast<float>(i) * 0.09f + 3.1f * static_cast<float>(h));
                r.look.held = (i / 150) % 2 == 1;
                r.pose.arm_out += std::clamp((r.look.held ? 1.5f : 0.4f) - r.pose.arm_out, -0.07f, 0.07f), r.pose.arm_ahead = r.look.held ? 0.3f * std::sin(static_cast<float>(i) * 0.07f) : 0.0f;
                const std::array<V, kNodes> was = r.cloth.x;
                r.go(way, 1);
                if (const float j = jump(r, was); i > 0 && j > most_jump) {
                    most_jump = j;
                    if (j > 50) std::printf("      (a step of %.0f cm: row %d, place %d, frame %d, the air %.0f m/s, held %.2f)\n", static_cast<double>(j), g_who / kCols, g_who % kCols, i, static_cast<double>(r.cloth.told.wind), static_cast<double>(r.cloth.hold));
                }
                bad += r.cloth.told.bad;
                const Stays s = stays_of(r.body, r.look, r.look.held);
                for (int n = kCols; n < kNodes; n++) {
                    const V p = r.cloth.x[static_cast<std::size_t>(n)], q = p - s.spine;
                    const float high = dot(q, s.up), lat = std::fabs(dot(q, s.side)), behind = dot(q, s.back);
                    if (high > 22 && high < 90 && lat < 22) front = std::min(front, behind);
                    const bool his_edge = r.cloth.hold > 0 && n / kCols <= kGrab && n % kCols % (kCols - 1) == 0;  // (where his arm is)
                    if (high > -15 && high < 20 && lat < 12 && !his_edge) chest = std::min(chest, behind);
                    if (high > -35 && high <= -15 && lat < 12) seat = std::min(seat, behind);  // (a thigh swung back carries it here)
                    if (r.cloth.hold > 0 && n / kCols <= kGrab && n % kCols % (kCols - 1) == 0) continue;  // (what his fist holds is where his fist is)
                    leg = std::min(leg, from_legs(r, p));
                }
            }
        }
        std::printf("      24 wild flights: before his face at the nearest %.1f cm behind his neck's line, at his chest %.1f; %.1f cm outside his legs at the least; the greatest step of a point %.0f cm a frame\n",
                    static_cast<double>(front), static_cast<double>(chest), static_cast<double>(leg), static_cast<double>(most_jump));
        check(front > 6, "first person: nothing of it beside or before his face");
        check(chest > 13 && seat > 8, "it never comes through his back");
        check(leg > -1.0f, "it never cuts through his legs");
        check(bad == 0, "it never broke");
        check(most_jump < 85, "it never leaps, blown about as no play does it");
    }
    {  // a run as the game's: a shin thrown back till it lies level, three strides a second; the cape goes over it, never through (the lead, session 110)
        Run r(cape);
        r.go({}, 72);
        float least = 1e9f, before = 1e9f, most = 0, thrown = 0;
        for (int i = 0; i < 432; i++) {
            const float t = static_cast<float>(i) / 72;
            for (int h = 0; h < 2; h++) {
                const float w = 6.2832f * 1.5f * t + 3.1416f * static_cast<float>(h), in = std::min(1.0f, t);
                r.pose.leg_back[h] = -in * 0.65f * std::sin(w), r.pose.knee[h] = in * (0.25f + 1.45f * std::max(0.0f, std::sin(w - 0.9f)));  // (bent most as the thigh comes forward again)
            }
            const std::array<V, kNodes> was = r.cloth.x;
            r.go({0, -8, 0}, 1);
            if (i > 0) most = std::max(most, jump(r, was));
            const Stays s = stays_of(r.body, r.look, false);
            // the cloth itself, not only the lattice's places: the middles of its squares too
            for (int n = kCols; n + kCols < kNodes; n++) {
                if (n % kCols == kCols - 1) continue;
                const auto at = [&](int k) { return r.cloth.x[static_cast<std::size_t>(k)]; };
                for (const V p : {at(n), (at(n) + at(n + 1)) * 0.5f, (at(n) + at(n + kCols)) * 0.5f, (at(n) + at(n + 1) + at(n + kCols) + at(n + kCols + 1)) * 0.25f}) {
                    const float d = from_legs(r, p);
                    least = std::min(least, d);
                }
            }
            thrown = std::max(thrown, dot(r.body.at(kFoot[0], side_of(kFootAt, 0)) - s.spine, s.back));
            // his boot is before the cloth that hangs there, seen from the side
            for (int h = 0; h < 2; h++) {
                const V foot = r.body.at(kFoot[h], side_of(kFootAt, h));
                float near = 1e9f, behind = 0;
                for (int n = kCols; n < kNodes; n++) {
                    const V q = r.cloth.x[static_cast<std::size_t>(n)] - foot;
                    const float beside = std::hypot(dot(q, s.side), dot(q, s.up));
                    if (beside < near) near = beside, behind = dot(q, s.back);
                }
                if (near < 9) before = std::min(before, behind);
            }
        }
        std::printf("      in a run: the cloth is %.1f cm off his legs and boots at the least, %.1f cm behind his boot; the greatest step of a point %.0f cm a frame\n", static_cast<double>(least), static_cast<double>(before), static_cast<double>(most));
        check(thrown > 45, "(his shin is really thrown back)");
        check(least > -1.0f, "running, no leg and no boot comes through it");
        check(before > 6, "... his boot is before it, thrown back or not");
        check(most < 40, "... and it does not leap over them");
    }
    {  // on a cable: 28 m/s through the bottom, 12 at the ends, his body along it, legs trailing; then a run and a jump
        Run r(cape);
        float most = 0, front = 1e9f;
        for (int i = 0; i < 1440; i++) {
            const float t = static_cast<float>(i) / 72, a = 0.95f * std::sin(1.5f * t);
            const V way = i < 1000 ? V{0, -28 * std::cos(a * 1.1f), -28 * std::sin(a) * std::cos(1.5f * t) * 0.6f} : V{0, -8, 6 * std::cos(3 * t)};
            r.pose.pitch += ((i < 1000 ? 0.5f * a : 0.1f) - r.pose.pitch) * 0.1f;
            for (int h = 0; h < 2; h++) r.pose.leg_back[h] = i < 1000 ? 0.5f : 0.7f * std::sin(9 * t + 3.14f * static_cast<float>(h));
            r.pose.arm_out = 0.6f;
            const std::array<V, kNodes> was = r.cloth.x;
            r.go(way, 1);
            if (i > 20) most = std::max(most, jump(r, was));
            const Stays s = stays_of(r.body, r.look, false);
            for (int n = kCols; n < kNodes; n++) {
                const V q = r.cloth.x[static_cast<std::size_t>(n)] - s.spine;
                if (dot(q, s.up) > 22 && std::fabs(dot(q, s.side)) < 40) front = std::min(front, dot(q, s.back));
            }
        }
        std::printf("      on a cable and running: the greatest step of a point %.0f cm a frame; beside his head at the nearest %.0f cm behind his neck's line\n", static_cast<double>(most), static_cast<double>(front));
        check(most < 40, "swinging and running it flows, no leap");
        check(front > -21, "and stays out of his view");
    }
    {  // gliding: his fists hold the edges
        Run r(cape);
        r.go({0, -10, -10}, 72);
        r.look.held = true;
        float first_off = 0, off = 0;
        for (int i = 0; i < 360; i++) {
            r.pose.arm_out = std::min(1.5f, 0.4f + 0.06f * static_cast<float>(i)), r.pose.arm_ahead = 0.3f * std::sin(static_cast<float>(i) * 0.11f);
            r.pose.turn += 0.8f * r.look.dt;
            r.go(V{std::sin(r.pose.turn) * 40, -std::cos(r.pose.turn) * 40, -4}, 1);
            float& o = i < 20 ? first_off : off;
            for (const float d : r.cloth.told.fist) o = std::max(o, d);
        }
        const float wide = len(r.node(kGrab, 0) - r.node(kGrab, kCols - 1));
        float area = 0;
        for (int q = 0; q + 1 < kCols; q++) area += len(r.node(kGrab, q + 1) - r.node(kGrab, q));
        std::printf("      gliding at 40 m/s in a turn: %.4f cm from his fists at most (as he takes it %.1f); %.0f cm from fist to fist, %.0f of cloth between; the hem %.0f cm behind him; stretch %.2f\n", static_cast<double>(off), static_cast<double>(first_off),
                    static_cast<double>(wide), static_cast<double>(area), static_cast<double>(r.hem().y * std::cos(r.pose.turn) - r.hem().x * std::sin(r.pose.turn)), static_cast<double>(r.cloth.told.stretch));
        check(off < 0.05f, "his fists hold it exactly, at 40 m/s too");
        {  // its edge from his shoulder to his fist lies along his arm, row after row (worked out here, not by the cloth's own way)
            float beside = 0, back_step = 1e9f, end = 0;
            for (int h = 0; h < 2; h++) {
                const V at[3] = {r.body.at(kUpper[h], side_of(kUpperAt, h)), r.body.at(kFore[h], side_of(kForeAt, h)), r.body.at(kHand[h], side_of(kPalmAt, h))};
                const float one = len(at[1] - at[0]), two = len(at[2] - at[1]);
                float was_along = 0;
                for (int row = 1; row <= kGrab; row++) {
                    const V p = r.node(row, h == 0 ? kCols - 1 : 0);
                    float near = 1e9f, along = 0;
                    for (int k = 0; k <= 400; k++) {
                        const float way = (one + two) * static_cast<float>(k) / 400;
                        const V q = way < one ? at[0] + (at[1] - at[0]) * (way / one) : at[1] + (at[2] - at[1]) * ((way - one) / two);
                        if (const float d = len(p - q); d < near) near = d, along = way;
                    }
                    beside = std::max(beside, near), back_step = std::min(back_step, along - was_along), was_along = along;
                }
                end = std::max(end, one + two - was_along);
            }
            std::printf("      its edges lie %.1f cm from the middle of his arms at most, each row %.1f cm further out at the least, the last %.1f from his fist's middle\n", static_cast<double>(beside), static_cast<double>(back_step), static_cast<double>(end));
            check(beside < 11 && back_step > 5 && end < 1, "its edges lie along his arms from his shoulders to his fists");
        }
        {  // put elsewhere with his fists shut: laid anew it knows nothing of where it was
            Run was(cape), anew(cape);
            was.look.held = anew.look.held = true, was.pose.arm_out = anew.pose.arm_out = 1.5f;
            was.pose.at = {-700, 300, 100};
            was.go({0, -30, -20}, 72);
            was.pose.at = anew.pose.at = {500, -400, 200};
            was.cloth.live = false, anew.cloth.clock = was.cloth.clock;
            float apart = 0, off_arm = 0;
            for (int i = 0; i < 3; i++) {
                was.go({}, 1), anew.go({}, 1);
                for (std::size_t n = 0; n < kNodes; n++) apart = std::max(apart, len(was.cloth.x[n] - anew.cloth.x[n]));
                if (i == 0) for (std::size_t n = 0; n < kNodes; n++) off_arm = std::max(off_arm, len(anew.cloth.x[n] - hangs(cape, anew.body, static_cast<int>(n))));
            }
            std::printf("      laid anew with his fists shut: %.2f cm from one that was never elsewhere, its first step %.1f cm\n", static_cast<double>(apart), static_cast<double>(off_arm));
            check(apart < 0.01f, "laid anew it has nothing of where it was");
            check(off_arm < 45, "... and it does not leap to his fists");
            Cloth c;
            lay(cape, c, anew.body);
            float from_palm = 0;
            for (int h = 0; h < 2; h++) from_palm = std::max(from_palm, len(c.fist[h][kGrab] - anew.body.at(kHand[h], side_of(kPalmAt, h))));
            check(from_palm < 0.01f && len(c.fist[0][1] - c.fist[0][kGrab]) > 15, "... its edges start from where his arms are");
        }
        Run slow(cape);
        slow.pose.arm_out = 1.45f, slow.look.held = true, slow.go({0, -14, -3}, 200);
        const V mid = slow.node(kGrab, kCols / 2), sag = (slow.node(kGrab, 0) + slow.node(kGrab, kCols - 1)) * 0.5f - mid;
        std::printf("      its middle hangs %.0f cm under the line from fist to fist\n", static_cast<double>(sag.z));
        Run fall(cape);  // (falling into it, the air comes from below)
        fall.pose.arm_out = 1.45f, fall.look.held = true, fall.go({0, -8, -14}, 200);
        float over = -1e9f;
        for (int n = kCols; n < kNodes; n++) over = std::max(over, fall.node(n / kCols, n % kCols).z - std::max(fall.node(kGrab, 0).z, fall.node(kGrab, kCols - 1).z));
        std::printf("      falling into it, its highest place is %.0f cm over his fists\n", static_cast<double>(over));
        check(over < 22, "the air from below makes no kite of it");
        check(wide > 120 && area < 1.75f * wide && sag.z > 5 && sag.z < 50, "it is a wing spread between them, its middle down his back, no kite over his head");
        // drawn: a point near the held place is at the fist as it is drawn
        build(cape, r.cloth, r.body, out);
        float near_fist = 1e9f;
        const V fist = r.body.at(kHand[0], side_of(kPalmAt, 0)) * r.body.scale + r.body.hips;
        for (std::size_t i = 0; i < out.size(); i++) near_fist = std::min(near_fist, len(drawn(out, i, r.pal) - fist));
        std::printf("      the nearest drawn point is %.1f cm from the middle of his fist\n", static_cast<double>(near_fist));
        check(near_fist < 9, "and so it is drawn");
        r.look.held = false;
        r.pose.arm_out = 0.4f;
        r.go({0, 0, 0}, 1);
        r.go({0, 0, 0}, 28);
        const float open = r.cloth.open;
        r.go({0, 0, 0}, 160);
        check(open < 0.25f && r.hem().z < -60 && len(r.node(kGrab, 0) - r.node(kGrab, kCols - 1)) < 110, "let go it falls back and hangs");
    }
    {  // what may come in
        Run r(cape);
        r.go({}, 10);
        r.look.dt = NAN, r.go({}, 0), step(cape, r.cloth, r.body, r.look);
        r.look.dt = 5, step(cape, r.cloth, r.body, r.look);
        r.look.dt = 1.0f / 72;
        float broken[roster::kSlots * 16];
        std::copy(r.pal, r.pal + roster::kSlots * 16, broken);
        broken[53 * 16 + 5] = NAN;
        const Body b = body_of(broken);
        step(cape, r.cloth, b, r.look);
        check(!b.ok && !r.cloth.live, "a palette that is none leaves it as his skin has it");
        std::fill(broken, broken + roster::kSlots * 16, 0.0f);
        check(!body_of(broken).ok, "nor one of nothing");
        r.pose.at = V{90000, -40000, 3000};
        r.go({}, 1);
        const std::array<V, kNodes> was = r.cloth.x;
        r.pose.at = V{};
        r.go({}, 1);
        check(jump(r, was) < 8, "put somewhere else in the world he has it as it was");
        r.look.dt = 0;
        const std::array<V, kNodes> still = r.cloth.x;
        r.go({}, 5);
        check(jump(r, still) == 0, "a world that stands still holds it still");
    }
    {
        Run r(cape);
        r.look.held = true, r.pose.arm_out = 1.5f;
        r.go({0, -20, 0}, 20);
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 300; i++) r.go({0, -20, 0}, 1);
        const auto t1 = std::chrono::steady_clock::now();
        double best[roster::kLevels + 1] = {1e9, 1e9, 1e9, 1e9};  // us, the best of many: a busy PC does not make it dearer
        {
            std::vector<Moving> now;
            using C = std::chrono::steady_clock;
            for (int i = 0; i < 1500; i++) {
                for (int l = 0; l <= roster::kLevels; l++) {
                    const auto a = C::now();
                    if (l < roster::kLevels) cape::build(g_plans.level[l], g_plans.rest.size(), r.cloth, r.body, now);
                    else plain::build(cape, r.cloth, r.body, out);
                    best[l] = std::min(best[l], std::chrono::duration<double, std::micro>(C::now() - a).count());
                }
            }
        }
        Run s(cape);
        s.go({}, 144);
        const auto t3 = std::chrono::steady_clock::now();
        int easy = 0;
        for (int i = 0; i < 300; i++) s.go({}, 1), easy += s.cloth.told.easy;
        const auto t4 = std::chrono::steady_clock::now();
        std::printf("      hanging still: %.3f ms a frame for the cloth, %d of 300 frames at ease, a place moves %.2f cm a frame\n", std::chrono::duration<double, std::milli>(t4 - t3).count() / 300, easy, static_cast<double>(s.cloth.moved));
        check(easy > 290, "hanging still it costs little");
        {  // no place of it shakes: how far each goes in a frame, in the mean of two seconds
            Run q(cape);
            float worst = 0;
            q.look.feet = true;
            for (int fine = 0; fine < 2; fine++) {
                std::array<float, kNodes> sum{};
                q.go({}, 200);
                for (int i = 0; i < 144; i++) {
                    if (fine) q.cloth.quiet = 0;
                    const std::array<V, kNodes> was = q.cloth.x;
                    q.go({}, 1);
                    for (std::size_t k = 0; k < kNodes; k++) sum[k] += len(q.cloth.x[k] - was[k]) / 144;
                }
                worst = std::max(worst, *std::max_element(sum.begin(), sum.end()));
            }
            std::printf("      standing, its liveliest place goes %.2f cm a frame in the mean\n", static_cast<double>(worst));
            check(worst < 0.3f, "standing, no place of it shakes");
        }
        // it wakes with him, and nothing of it leaps when it does; out of his view it is as sound as in it
        float most = 0, longer = 0;
        long bad = 0;
        int awake = 0;
        for (int i = 0; i < 600; i++) {
            const std::array<V, kNodes> was = s.cloth.x;
            s.look.unseen = i >= 300;
            s.pose.turn += (i % 100 < 50 ? 1.5f : -1.5f) * s.look.dt;
            s.go(V{0, i % 200 < 100 ? -8.0f : -25.0f, 0} * std::min(1.0f, static_cast<float>(i) / 40), 1);
            most = std::max(most, jump(s, was)), longer = std::max(longer, s.cloth.told.stretch), bad += s.cloth.told.bad;
            awake += i >= 5 && i < 300 && !s.cloth.told.easy, easy += i >= 300 && s.cloth.told.easy;
        }
        std::printf("      waking, then behind his own eyes at 25 m/s: the greatest step of a point %.0f cm a frame, stretch %.2f\n", static_cast<double>(most), static_cast<double>(longer));
        check(awake > 290 && easy > 590, "it wakes as he moves, and rests while his eyes are elsewhere");
        check(most < 45 && longer < 1.25f && bad == 0, "... and leaps in neither");
        {  // metres off it takes one coarse step a frame: the same cape to the eye there, as sound
            Run n(cape), f(cape), o(cape);  // (o: as finely stepped as n, the wind a moment on: how far two of the same cape are from each other)
            n.look.own_eyes = f.look.own_eyes = o.look.own_eyes = false, f.look.far = true, o.cloth.clock = 0.4f, o.cloth.live = false;
            double apart = 0, same = 0, hangs_off = 0;
            std::array<V, kNodes> mean{};  // (of 80 frames of a run at 8 m/s: where it hangs, its play in the wind left out)
            float worst = 0, fine = 0;
            int rests = 0;
            V go;
            for (int i = 0; i < 432; i++) {
                const V to{0, i < 60 ? 0.0f : i < 220 ? -8.0f : i < 320 ? -25.0f : -4.0f, i >= 260 && i < 320 ? -12.0f : 0.0f};
                go = go + (to - go) * 0.06f;
                for (Run* r : {&n, &f, &o}) r->pose.turn = 0.8f * std::sin(static_cast<float>(i) / 50), r->pose.leg_back[0] = 0.5f * std::sin(static_cast<float>(i) / 6), r->pose.leg_back[1] = -r->pose.leg_back[0];
                const std::array<V, kNodes> was = f.cloth.x, was_n = n.cloth.x;
                n.go(go, 1), f.go(go, 1), o.go(go, 1);
                if (i > 0) worst = std::max(worst, jump(f, was)), fine = std::max(fine, jump(n, was_n));
                rests += f.cloth.told.far || f.cloth.told.easy;
                for (std::size_t k = 0; k < kNodes; k++) apart += len(n.cloth.x[k] - f.cloth.x[k]) / (432.0 * kNodes), same += len(n.cloth.x[k] - o.cloth.x[k]) / (432.0 * kNodes);
                if (i >= 140 && i < 220) for (std::size_t k = 0; k < kNodes; k++) mean[k] = mean[k] + (n.cloth.x[k] - f.cloth.x[k]) * (1.0f / 80);
            }
            for (const V& v : mean) hangs_off += len(v) / kNodes;
            std::printf("      metres off, standing, running, swinging, falling: %.1f cm from the finely stepped one in the mean (two finely stepped ones, the wind a moment on: %.1f); in a run it hangs %.1f cm from where that one does; the greatest step of a point %.0f cm a frame (finely %.0f)\n", apart, same, hangs_off, static_cast<double>(worst), static_cast<double>(fine));
            check(rests == 432 && hangs_off < 7 && apart < 1.3 * same && worst < 1.3f * fine, "metres off it takes fewer rounds, and is the same cape to the eye");
            f.look.held = true, f.go({0, -10, 0}, 3);
            check(!f.cloth.told.easy && !f.cloth.told.far, "... but never in his fists");
        }
        s.look.held = true;
        s.go({0, -10, 0}, 10);
        check(!s.cloth.told.easy, "in his fists it never rests");
        check(out_of_sight(0, 1) && out_of_sight(0.4f, 0.9f) && !out_of_sight(-0.6f, 0.8f) && !out_of_sight(0, 0.6f) && !out_of_sight(0, -1), "looking ahead he does not see it; down, aside and back he does");
        std::printf("      on this PC %.3f ms a frame for the cloth; its points %.1f us near, %.1f far, %.1f in the sun's map (one by one %.1f)\n", std::chrono::duration<double, std::milli>(t1 - t0).count() / 300, best[roster::kNear], best[roster::kFar], best[roster::kShadow], best[roster::kLevels]);
        check(best[roster::kNear] * 2.5 < best[roster::kLevels] && best[roster::kFar] < best[roster::kNear], "its points cost a fraction of what they did one by one, and far away less still");
    }
}

int main(int argc, char** a) {
    const Made m = model();
    all("a cape made here", reinterpret_cast<const std::uint8_t*>(m.p.data()), static_cast<std::uint32_t>(m.p.size()), reinterpret_cast<const std::uint8_t*>(m.c.data()), m.first, m.count);
    {
        Cape cape;
        const char* why = "";
        make(reinterpret_cast<const std::uint8_t*>(m.p.data()), static_cast<std::uint32_t>(m.p.size()), reinterpret_cast<const std::uint8_t*>(m.c.data()), m.first, m.count, cape, why);
        std::size_t wrong = 0;
        for (std::size_t i = 0; i < m.p.size(); i++) wrong += (cape.is[i] != 0) != (i >= m.cape_from);
        check(wrong == 0, "exactly its points, none of his trunk or legs");
        const Made none = model(false);
        check(!make(reinterpret_cast<const std::uint8_t*>(none.p.data()), static_cast<std::uint32_t>(none.p.size()), reinterpret_cast<const std::uint8_t*>(none.c.data()), none.first, none.count, cape, why) && !cape.ok(), "who has none has none");
    }
    for (int i = 1; i < argc; i++) {
        std::ifstream f(a[i], std::ios::binary);
        const std::vector<std::uint8_t> d{std::istreambuf_iterator<char>(f), {}};
        roster::Model q;
        if (!check(roster::read_model(d.data(), d.size(), q), a[i])) continue;
        all(a[i], d.data() + q.points_at, q.points, d.data() + q.corners_at, q.level_first, q.level_corners);
    }
    std::printf("cape_test: %d checks, %d failed\n", g_n, g_failed);
    return g_failed == 0 ? 0 : 1;
}
