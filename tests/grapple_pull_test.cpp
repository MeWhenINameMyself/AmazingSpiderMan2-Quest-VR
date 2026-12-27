// SPDX-License-Identifier: GPL-3.0-or-later
// vr/grapple_pull.h (item 104): when both triggers are a pull and when they are a swing's hand over hand; the pull itself: the same at every
// step rate, never slower while it lasts, never past the hooks, along a wall and not into it, over an edge onto its top. tools/test_grapple_pull.py.
#include <cstdio>
#include "vr/grapple_pull.h"
#include "vr/swing_physics.h"

using namespace tvr;
using namespace tvr::grapple;
static int g_n = 0, g_bad = 0;
#define CHECK(c, ...) do { g_n++; if (!(c)) { g_bad++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const Vec3 kUp{0, 0, 1};

struct Run { float t = 0, fastest = 0, slip = 0; Vec3 at, v; bool there = false; };
static Run pull(float hz, Vec3 v, Vec3 hook, float big, float until = 9) {
    Run r;
    r.v = v;
    float last = -1;
    while (r.t < until) {
        const Hauled h = haul(r.v, hook - r.at, kUp, 1 / hz, big, false, {});
        if (h.left <= pull_near(quest::length(r.v))) { r.there = true; break; }
        const float along = (h.v.x * (hook - r.at).x + h.v.y * (hook - r.at).y + h.v.z * (hook - r.at).z) / h.left;
        if (last >= 0) r.slip = std::max(r.slip, last - along);
        last = along;
        r.at = r.at + h.move * (1 / hz), r.v = h.v, r.t += 1 / hz, r.fastest = std::max(r.fastest, along);
    }
    return r;
}

int main() {
    {  // when
        const auto play = [](double a, double b, double bite0, double bite1, double end, double let0 = 99) {
            Puller p;
            double from = -1;
            for (double t = 0; t < end; t += 1 / 72.0) {
                Puller::In in;
                in.now = t, in.may = true, in.held[0] = t >= a && t < let0, in.held[1] = t >= b, in.bites[0] = in.held[0] && t >= bite0, in.bites[1] = in.held[1] && t >= bite1;
                const int s = p.step(in);
                if (s > 0 && from < 0) from = t;
                CHECK(!p.hauls(t) || t - p.at >= kPullTaut, "taut first");
            }
            return from;
        };
        CHECK(play(0.1, 0.2, 0.3, 0.4, 2) >= 0.29 && play(0.1, 0.2, 0.3, 0.4, 2) < 0.33, "both within 0.3 s: from the first hook that holds");
        CHECK(play(0.1, 0.2, 0.3, 99, 2) > 0, "one hook that holds is enough");
        CHECK(play(0.1, 0.2, 99, 99, 2) < 0, "none holds: no pull");
        CHECK(play(0.1, 1.0, 0.3, 1.1, 1.65, 1.5) < 0, "hand over hand on a swing: no pull");
        CHECK(play(0.1, 1.0, 0.3, 1.1, 3) > 1.68, "both held on: a pull after all");
        Puller p;
        Puller::In in;
        in.may = in.held[0] = in.held[1] = in.bites[0] = in.bites[1] = true;
        CHECK(p.step(in) == 1 && p.on, "on");
        p.done(), in.now = 5;
        CHECK(p.step(in) == 0 && !p.on, "over at the hooks: not again while both are held");
        in.held[0] = false, in.now = 5.1, p.step(in), in.held[0] = true, in.now = 5.2;
        CHECK(p.step(in) == 0, "one trigger again, the other long held: a swing's way");
        in.now = 5.9;
        CHECK(p.step(in) == 1, "... and held on: a pull");
        in.may = false, in.now = 6;
        CHECK(p.step(in) == -1 && !p.on, "a menu, a fight: over");
        in.may = true, in.held[1] = false;
        CHECK(p.step(in) == 0, "none by one trigger");
    }
    const Vec3 hook{0, 24, 32};  // 40 m
    const Run a = pull(60, {0, 0, 0}, hook, 1);
    std::printf("40 m from rest: %.2f s, %.1f m/s at most\n", static_cast<double>(a.t), static_cast<double>(a.fastest));
    CHECK(a.there && a.t > 1.2f && a.t < 2.0f && a.fastest > 33.9f && a.fastest < 34.1f, "a strong pull: %g s, %g m/s", a.t, a.fastest);
    CHECK(a.fastest > 26, "faster than a web's zip");
    for (const float hz : {30.0f, 72.0f, 90.0f, 120.0f}) {
        const Run b = pull(hz, {9, -4, -6}, hook, 1), c = pull(60, {9, -4, -6}, hook, 1);
        CHECK(b.there && std::fabs(b.t - c.t) < 0.05f && b.slip < 0.15f, "at %g steps a second the same: %g and %g s, slower by %g", hz, b.t, c.t, b.slip);
    }
    CHECK(pull(60, {0, 0, 0}, hook, 1.8f).t < 0.8f * a.t, "the zip strength is his");
    {  // hardly any of his weight: a level pull does not sag into the street
        const Run l = pull(60, {0, 0, 0}, {0, 40, 0}, 1);
        CHECK(l.there && l.at.z < 0 && l.at.z > -1.6f, "level over 40 m he sags %g m", l.at.z);
        const Run s = pull(60, {14, 0, 0}, {0, 40, 0}, 1);
        CHECK(s.there && std::fabs(s.v.x) < 9, "his way across it fades: %g", s.v.x);
    }
    {  // never past the hooks, whatever the step
        const Hauled h = haul({0, 60, 0}, {0, 3, 0}, kUp, 0.05f, 1, false, {});
        CHECK(h.move.y * 0.05f < 2.3f, "not past them: %g m", h.move.y * 0.05f);
        const Hauled w = haul({0, 10, 0}, {0, 4, 20}, kUp, 1 / 60.0f, 1, true, {0, -1, 0});
        CHECK(w.v.y <= 1e-4f && w.move.y <= 1e-4f && w.v.z > 0.4f, "a wall before him: up it");
        const Hauled n = haul({1, 2, 3}, {0, 0, 0}, kUp, 1 / 60.0f, 1, false, {});
        CHECK(n.v.x == 1 && n.move.z == 3, "nothing to go to: as he was");
    }
    for (const float rise : {-1.0f, 0.5f, 2.0f, 4.0f}) {  // over the edge and down onto its top
        const float g = swing_tuning(true).fall;
        Vec3 at, v = over(rise, {0, 1, 0}, kUp, 30, g);
        float t = 0, clear = -1;
        while (t < 4 && !(v.z < 0 && at.z <= rise)) {
            v.z -= g / 240, at = at + v * (1 / 240.0f), t += 1 / 240.0f;
            if (clear < 0 && at.z > rise) clear = at.y;
        }
        CHECK(at.y > 2.0f && at.y < 26 && at.z > rise - 0.2f, "an edge %g m over his feet: he comes down %g m past it", rise, at.y);
    }
    std::printf("grapple_pull_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
