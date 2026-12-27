// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 104): the grapple gun's state (vr/grapple.h): when it comes and goes, the hook's way out and home, its cable. Pure.
#include <cstdio>

#include "vr/grapple_parts.h"

using namespace tvr;
using namespace tvr::grapple;
namespace {
int g_bad = 0, g_checks = 0;
void check(bool ok, const char* what, double v = 0) {
    g_checks++;
    if (!ok) g_bad++, std::printf("FAIL %s (%g)\n", what, v);
}
struct Run {
    Gun g;
    In in;
    Told sum;
    int outs = 0, shots = 0, bites = 0, homes = 0, aways = 0, frees = 0, misses = 0;
    Run() { in.now = 10, in.dt = 1 / 90.0f, in.may = true; }
    void go(double s) {
        for (double e = in.now + s; in.now < e;) {
            in.now += in.dt;
            const Told t = g.step(in);
            outs += t.out, shots += t.shot, bites += t.bit, homes += t.home, aways += t.away, frees += t.let_go, misses += t.missed;
        }
    }
};
}  // namespace
int main() {
    {  // the trigger half way: it comes in 0.08 s; let go of without a shot: gone, nothing flew
        Run r;
        r.go(0.1);
        check(!r.g.here(), "no gun without a trigger");
        r.in.wants = true;
        r.go(0.085);
        check(r.g.out > 0.99f && r.outs == 1, "in the hand within 0.08 s", r.g.out);
        r.in.wants = false;
        r.go(0.25);
        check(!r.g.here() && r.aways == 1 && r.shots == 0, "a trigger let go of again: gone");
    }
    {  // a shot, a bite, the swing, let go: the hook home, then the gun gone 0.4 s after the line
        Run r;
        r.in.line = kFlies, r.in.tip = Vec3{0, 0, -5};
        r.go(0.012);
        check(r.g.out == 1 && r.shots == 1, "a shot without a wait is never without its gun", r.g.out);
        r.go(0.10);
        check(r.g.claws > 0.99f, "the claws are spread in flight", r.g.claws);
        r.in.line = kBites, r.in.tip = Vec3{0, 0, -30};
        r.go(1.0);
        check(r.bites == 1 && r.shots == 1 && std::fabs(r.g.claws - kGripped) < 0.01f, "it bites once, its claws closing on it", r.g.claws);
        check(quest::length(r.g.hook(Vec3{}) - r.in.tip) < 1e-4f, "the hook is where the line holds");
        r.in.line = kNoLine;
        r.go(0.05);
        check(r.frees == 1 && r.misses == 0 && r.g.flown() && r.homes == 0, "let go: it runs home, seen");
        const float far = quest::length(r.g.hook(Vec3{}));
        check(far > 1 && far < 30, "on its way", far);
        r.go(0.20);
        check(r.homes == 1 && !r.g.flown() && r.g.here(), "home in its muzzle, the gun still there");
        r.go(0.45 + kGoes);
        check(!r.g.here() && r.aways == 1, "then gone");
    }
    {  // it met nothing; a menu or the phone in that hand: gone at once, no hook left behind
        Run r;
        r.in.line = kFlies, r.in.tip = Vec3{0, 0, -90};
        r.go(0.3);
        r.in.line = kNoLine;
        r.go(0.02);
        check(r.misses == 1, "a hook that met nothing is said so");
        r.in.may = false;
        r.go(0.02);
        check(!r.g.flown(), "the hand taken: no hook flies on");
        r.go(kGoes + 0.02);
        check(!r.g.here(), "... and no gun stays");
    }
    {  // the cable: from the muzzle, thin, no twirl or splat, taut soon after the bite, never off its ends
        Run r;
        r.in.line = kFlies, r.in.tip = Vec3{0, 0, -20};
        r.go(0.2);
        WebStrand s = cable(r.g, Vec3{}, r.in.tip, 0, r.in.now);
        check(s.on && s.half < 0.003f && s.bow == 0 && s.splat == 0 && s.slack > 0.1f, "paying out it hangs a little", s.slack);
        r.in.line = kBites;
        r.go(0.3);
        s = cable(r.g, Vec3{}, r.in.tip, 0, r.in.now);
        check(s.slack < 0.005f && s.ripple == 0, "taut after the bite", s.slack);
        check(cable(r.g, Vec3{}, r.in.tip, 1.0f, r.in.now).slack > 0.3f, "a slack line hangs");
        Gun none;
        check(!cable(none, Vec3{}, Vec3{0, 0, -3}, 0, 1).on, "no cable without a hook out");
    }
    {  // the parts: the hook's eye in the muzzle at rest, at the line's end once it holds; every way finite
        const Pose hand{Vec3{0.2f, 1.2f, -0.4f}, {}};
        for (int k = 0; k < 400; k++) {
            Gun g;
            g.out = 1, g.line = kBites, g.claws = 1, g.shot_at = 1, g.bit_at = 1.1;
            const float a = 0.37f * static_cast<float>(k), b = 0.11f * static_cast<float>(k);
            g.tip = hand.position + Vec3{std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)} * (0.3f + 0.2f * static_cast<float>(k));
            Part p[kMostParts];
            const Pose at = in_hand(hand, hand, 1, 5);
            const int n = parts(g, at, 1, 1, 2, p);
            check(n == kMostParts, "all its parts", n);
            const Vec3 muzzle = muzzle_of(at, 1);
            const float off = quest::length(eye_of(p, n) - g.tip), len = quest::length(g.tip - muzzle);
            check(off < 0.075f * Gun::size(len) + 1e-3f, "the hook is at the line's end", off);
            for (int i = 0; i < n; i++) {
                const quest::Quat& q = p[i].at.orientation;
                check(std::fabs(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1) < 1e-3f, "a true turn", i);
            }
            const Vec3 z = quest::rotate(p[3].at.orientation, Vec3{0, 0, -1}), way = (g.tip - muzzle) * (1 / len);
            if (len > 0.2f) check(z.x * way.x + z.y * way.y + z.z * way.z > 0.999f, "it points along its cable");
        }
    }
    std::printf("grapple_test: %d checks, %d failed\n", g_checks, g_bad);
    return g_bad ? 1 : 0;
}
