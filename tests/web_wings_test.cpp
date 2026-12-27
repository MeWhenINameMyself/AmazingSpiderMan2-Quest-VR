// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 67): the web wings' net (gl/web_wings.h). Its threads start on his arm and end on his side; every corner hangs on
// joints that are his, all its weight; it grows out of the arm; the wind makes ripples that travel, more of them and quicker in
// faster air, none in still air; a hanging arm's net bellies out, a spread one's is tight; a quick arm drags it; it never leaves
// its bounds, whatever comes in. Run by tools/test_glide.py.
#include <cstdio>
#include <cstring>
#include <random>
#include <set>

#include "gl/web_wings.h"

using namespace tvr::glx;
using namespace tvr::glx::wings;
static int g_failed = 0, g_n = 0;
static void check(bool ok, const char* what) {
    g_n++;
    if (!ok) g_failed++;
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}
static float size_of(const Net& n) {
    float s = 0;
    for (const auto& r : n.out) for (const float x : r) s += x * x;
    return std::sqrt(s / (kN * kN));
}
static Look at(float wind, float spread) {
    Look l;
    l.grown = 1, l.wind = wind, l.spread[0] = l.spread[1] = spread, l.dt = 1.0f / 72;
    return l;
}
static float moved(float wind, float spread, float* mean = nullptr, int* turns = nullptr) {  // how much the net moves over two seconds
    Net n;
    const Look l = at(wind, spread);
    for (int i = 0; i < 144; i++) step(n, l, 0);
    double s = 0, m = 0, last = 0;
    int c = 0;
    for (int i = 0; i < 288; i++) {
        step(n, l, 0);
        const double x = n.out[7][4];
        m += x / 288, s += x * x / 288;
        const double v = n.v[7][4];
        c += i > 0 && v * last < 0, last = v;
    }
    if (mean != nullptr) *mean = static_cast<float>(m);
    if (turns != nullptr) *turns = c;
    return static_cast<float>(std::sqrt(std::max(0.0, s - m * m)));
}
int main() {
    Net rest[2];
    std::vector<Point> p;
    build(rest, at(0, 1), p);
    const std::vector<std::uint16_t> c = corners();
    check(static_cast<int>(p.size()) == kPoints && static_cast<int>(c.size()) == kCorners && kPoints < 65536, "as many points and corners as the buffers are made for");
    bool in = true, whole = true, his = true, mirror = true;
    for (const std::uint16_t k : c) in = in && k < p.size();
    const std::set<int> slots{24, 19, 20, 50, 45, 46, 53, 52, 51, 26};
    for (std::size_t i = 0; i < p.size(); i++) {
        whole = whole && p[i].weight[0] + p[i].weight[1] + p[i].weight[2] + p[i].weight[3] == 255;
        for (int e = 0; e < 4; e++) his = his && slots.count(p[i].slot[e]) == 1;
        const bool left = i < p.size() / 2;
        for (int e = 0; e < 4; e++) his = his && !(left ? p[i].slot[e] == 50 || p[i].slot[e] == 45 || p[i].slot[e] == 46 : p[i].slot[e] == 24 || p[i].slot[e] == 19 || p[i].slot[e] == 20);
        mirror = mirror && (left ? p[i].p[0] > 10 : p[i].p[0] < -10);
    }
    check(in, "every corner is a point"), check(whole, "every point's weights are one whole"), check(his, "its joints are his: that arm's and the trunk's"), check(mirror, "one net a side");
    const Node a = node(rest[0], 0, 8, 0, 1), b = node(rest[0], 0, 8, 8, 1), a4 = node(rest[0], 0, 4, 0, 1);
    check(std::hypot(a.p[0] - 47.9f, a.p[2] - 107.8f) < 4 && a.weight[2] + a.weight[3] == 0, "its corner is at his cuff, on the arm alone");
    check(std::fabs(b.p[2] - 100) < 1 && b.weight[0] + b.weight[1] == 0, "... and at his hip, on the trunk alone");
    check(a4.slot[1] == 19 && a4.weight[1] > 40, "at the elbow it goes with both parts of the arm");
    float gap = 0;
    for (int i = 0; i + 1 < kN; i++) {
        for (int j = 0; j < kN; j++) {
            const Node u = node(rest[0], 0, i, j, 1), v = node(rest[0], 0, i + 1, j, 1);
            gap = std::max(gap, std::hypot(u.p[0] - v.p[0], u.p[1] - v.p[1], u.p[2] - v.p[2]));
        }
    }
    check(gap < 9, "no jump between two places of it");
    const Node half = node(rest[0], 0, 8, 8, 0.5f), none = node(rest[0], 0, 8, 8, 0);
    check(std::hypot(none.p[0] - a.p[0], none.p[2] - a.p[2]) < 0.01f && half.weight[0] + half.weight[1] > 100, "it grows out of the arm");
    check(moved(0, 1) < 0.02f && moved(0, 0.3f) < 0.05f, "still air: it hangs still");
    int slow = 0, fast = 0;
    const float m10 = moved(10, 1, nullptr, &slow), m40 = moved(40, 1, nullptr, &fast), loose = moved(25, 0.3f), tight = moved(25, 1);
    std::printf("      ripples at 10 m/s %.2f cm (%d turns in 4 s), at 40 m/s %.2f cm (%d), at 25 m/s loose %.2f, tight %.2f\n", m10, slow, m40, fast, loose, tight);
    check(m10 > 0.1f && m40 > 1.6f * m10 && m40 < 4.0f && fast > slow, "the wind ripples it, faster air more and quicker");
    check(loose > tight, "a loose net flaps more than a tight one");
    float hang = 0, taut = 0;
    moved(20, 0.1f, &hang), moved(20, 1, &taut);
    std::printf("      behind the flat: hanging %.2f cm, taut %.2f\n", hang, taut);
    check(hang > 2 && hang > 3 * taut && taut > -0.2f, "it bellies out behind a hanging arm, and is tight on a spread one");
    {   // a wave travels: a knock at the outer edge comes to the inner places later
        Net n;
        const Look l = at(0, 1);
        n.v[8][4] = 300;
        int first[kN] = {};
        for (int i = 1; i < 60; i++) {
            step(n, l, 0);
            for (int k = 0; k < kN; k++) if (first[k] == 0 && std::fabs(n.out[k][4]) > 0.15f) first[k] = i;
        }
        check(first[8] > 0 && first[5] > first[8] && size_of(n) < 1.0f, "a knock runs along it, and dies down");
    }
    {
        Net n;
        Look l = at(0, 1);
        l.push[0] = 3;
        for (int i = 0; i < 20; i++) step(n, l, 0);
        check(n.out[6][2] < -0.3f, "an arm swept back leaves the net behind it");
    }
    std::mt19937 r(5);
    std::uniform_real_distribution<float> u(-1, 1);
    Net n[2];
    bool fine = true;
    for (int i = 0; i < 40000; i++) {
        Look l = at(40 + 60 * u(r), u(r));
        l.dt = 0.03f + 0.05f * u(r), l.push[0] = 12 * u(r), l.push[1] = 12 * u(r), l.grown = u(r);
        if (i % 997 == 0) l.wind = NAN, l.push[0] = INFINITY, l.spread[1] = NAN, l.dt = NAN, l.grown = NAN;
        for (int s = 0; s < 2; s++) step(n[s], l, s);
        for (const Net& q : n) for (const auto& e : q.out) for (const float x : e) fine = fine && std::isfinite(x) && std::fabs(x) <= kMostOut;
        if (i % 50 == 0) {
            build(n, l, p);
            for (const Point& q : p) fine = fine && std::isfinite(q.p[0] + q.p[1] + q.p[2]) && std::fabs(q.p[0]) < 70 && q.p[2] > 80 && q.p[2] < 150 && q.weight[0] + q.weight[1] + q.weight[2] + q.weight[3] == 255;
        }
    }
    check(fine, "40000 random frames, some with nonsense in them: always in its bounds");
    std::printf("web_wings_test: %d checks, %d failed\n", g_n, g_failed);
    return g_failed != 0;
}
