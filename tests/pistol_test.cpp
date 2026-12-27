// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 78): vr/pistol.h: drawn, fired, loaded, holstered; what a shot meets; the holster and the phone's hip never the same.
#include <cstdio>
#include <random>

#include "vr/claims.h"
#include "vr/pistol.h"
#include "vr/pistol_model.h"
using namespace tvr;
using namespace tvr::pistol;
static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what, double v = 0) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s (%g)\n", what, v);
}
static Vec3 unit(Vec3 v) { return v * (1.0f / quest::length(v)); }
static quest::Quat turned(Vec3 a, float deg) {
    const float h = deg * 0.00872665f;
    return {a.x * std::sin(h), a.y * std::sin(h), a.z * std::sin(h), std::cos(h)};
}
struct Run {
    Pistol p;
    In in;
    int drawn = 0, fired = 0, clicks = 0, loaded = 0, holstered = 0, let_go = 0, home = 0;
    explicit Run(float hz = 72) {
        in.dt = 1.0f / hz, in.carries = in.may = in.holster_known = true;
        in.holster.position = {0.2f, 0.85f, -0.15f}, in.holster.orientation = turned({1, 0, 0}, -90);
        for (auto& h : in.hand) h.valid = true, h.grip.position = {0, 1.3f, -0.4f}, h.grip.orientation = h.aim.orientation = {0, 0, 0, 1};
        in.hand[0].grip.position.x = -0.4f;
    }
    Out go(int n = 1) {
        Out o;
        for (int i = 0; i < n; i++) {
            in.now += in.dt;
            o = p.step(in);
            drawn += o.drawn, fired += o.fired, clicks += o.click, loaded += o.loaded, holstered += o.holstered, let_go += o.let_go, home += o.home;
            in.hand[0].draws = in.hand[1].draws = false;
        }
        return o;
    }
    void draw(int h = 1) { in.hand[h].squeeze = 1, in.hand[h].draws = true, go(); }
    void pull(int h = 1, int down = 5, int up = 5) { in.hand[h].trigger = 1, go(down), in.hand[h].trigger = 0, go(up); }
};
int main() {
    for (const float hz : {72.0f, 90.0f, 120.0f}) {
        Run r(hz);
        r.go(10);
        check(r.p.where == kHolstered && !r.p.held_by(1), "on the thigh at first");
        r.in.hand[1].trigger = 1;
        r.draw();
        check(r.p.held_by(1) && r.drawn == 1, "drawn into the hand that closed there");
        r.go(20);
        check(r.fired == 0, "a trigger down as it is drawn fires nothing");
        r.in.hand[1].trigger = 0, r.go(3);
        r.in.hand[1].trigger = 1, r.go(40);
        check(r.fired == 1, "one pull, one shot, however long it is held", r.fired);
        r.in.hand[1].trigger = 0, r.go(3);
        for (int i = 0; i < 20; i++) r.pull(1, static_cast<int>(hz / 9), static_cast<int>(hz / 9));
        check(r.fired == kShots && r.clicks >= 1 && r.p.shots == 0, "fifteen, then clicks", r.fired);
        check(r.p.slide(r.in.now) == 1.0f, "... and the slide stays back");
        r.go(static_cast<int>(hz * 2.2f));
        check(r.p.shots == kShots && r.loaded == 1 && r.p.slide(r.in.now) == 0, "loaded by itself after a while", r.p.shots);
    }
    {  // a flick loads at once
        Run r;
        r.draw();
        r.go(3);
        for (int i = 0; i < kShots; i++) r.pull(1, 6, 6);
        check(r.p.shots == 0 && !r.p.loading(), "empty");
        for (int i = 0; i < 14; i++) r.in.hand[1].aim.orientation = turned({0, 0, 1}, static_cast<float>(i) * 9.0f), r.go();
        check(r.p.loading() || r.loaded == 1, "a flick of the wrist begins to load it");
        r.go(40);
        check(r.p.shots == kShots && r.loaded == 1, "... within half a second");
        // the slow turning of aiming never does
        r.in.hand[1].aim.orientation = turned({0, 1, 0}, 0), r.go(40);
        for (int i = 0; i < kShots; i++) r.pull(1, 6, 6);
        for (int i = 0; i < 40; i++) r.in.hand[1].aim.orientation = turned({0, 1, 0}, static_cast<float>(i) * 1.5f), r.go();
        check(!r.p.loading() && r.p.shots == 0, "turning to aim is no flick");
    }
    {  // let go
        Run r;
        r.draw();
        r.go(5), r.in.hand[1].squeeze = 0, r.go();
        check(r.p.where == kGoingHome && r.let_go == 1, "let go anywhere: on its way home");
        const Pose first = r.p.drawn(r.in);
        r.go(static_cast<int>(kHomeFor * 72) + 2);
        check(r.p.where == kHolstered && r.home == 1 && quest::length(r.p.drawn(r.in).position - r.in.holster.position) < 1e-5f, "... and there");
        check(quest::length(first.position - r.in.hand[1].grip.position) < 0.02f, "it leaves from the hand, never jumps");
        r.draw(0), r.go(5);
        check(r.p.held_by(0), "the other hand may draw it across");
        r.in.hand[0].grip.position = r.in.holster.position + Vec3{0.05f, 0.1f, 0.05f}, r.go(), r.in.hand[0].squeeze = 0, r.go();
        check(r.p.where == kHolstered && r.holstered == 1, "let go at the thigh: holstered at once");
        r.draw(), r.in.hand[1].valid = false, r.go(30);
        check(r.p.held_by(1), "a hand out of sight a moment keeps it");
        r.go(60);
        check(!r.p.held_by(1), "... a second and more: home");
        r.go(60), r.in.hand[1].valid = true, r.draw(), r.in.may = false, r.go();
        check(!r.p.held_by(1), "a menu or a scene: home");
        r.go(60), r.in.hand[1].squeeze = 1, r.in.hand[1].draws = true, r.go();
        check(!r.p.held_by(1), "... and not drawn there");
        r.in.may = true, r.draw(), r.in.carries = false, r.go();
        check(r.p.where == kNone && r.p.hand == -1, "another character: none");
    }
    {  // the kick is a picture: the next shot goes where the hand points
        Run r;
        r.draw(), r.go(3);
        r.in.hand[1].trigger = 1, r.go();
        const Vec3 a = r.p.shot.way;
        float up = 0, back = 0, most = 0;
        for (int i = 0; i < 20; i++) r.go(), r.p.kick(r.in.now, up, back), most = std::max(most, up);
        check(most > 0.08f && most < 0.13f && up == 0, "it kicks and is home within a fifth of a second", most);
        r.in.hand[1].trigger = 0, r.go(1), r.in.hand[1].trigger = 1, r.go(), r.in.hand[1].trigger = 0, r.go(4), r.in.hand[1].trigger = 1, r.go(1);
        check(quest::length(r.p.shot.way - a) < 1e-6f, "... and never moves a shot");
        check(std::fabs(r.p.shot.from.y - (1.3f + pistol_model::kBarrelY)) < 1e-4f && std::fabs(r.p.shot.from.z - (-0.4f + pistol_model::kMuzzleZ)) < 1e-4f, "the shot leaves the muzzle");
        r.in.hand[0].squeeze = 1, r.in.hand[0].grip.position = r.in.hand[1].grip.position + Vec3{-0.05f, -0.03f, 0.0f};
        r.in.hand[1].trigger = 0, r.go(20), r.in.hand[1].trigger = 1, r.go();
        check(r.p.shot.kick == 0.5f, "two hands on it: half the kick");
    }
    {  // what a shot meets
        const Vec3 o{0, 1.4f, 0};
        Target t[3];
        t[0] = {1, {0, 0, -10}, {0, 1.8f, -10}, 0.27f, false}, t[1] = {2, {0.1f, 0, -6}, {0.1f, 1.8f, -6}, 0.27f, false}, t[2] = {3, {3, 0, -6}, {3, 1.8f, -6}, 0.27f, true};
        Hit h = hit(o, {0, 0, -1}, t, 3, kConeMost, kReach);
        check(h.target == 1 && !h.helped && std::fabs(h.at - 5.75f) < 0.05f && std::fabs(h.up - 0.777f) < 0.02f, "the nearer of two in the line", h.at);
        check(hit(o, {0, 0, -1}, t, 3, kConeMost, 3.0f).target == -1, "a wall before them: nobody");
        const Vec3 past = unit(Vec3{-0.42f, 0, -10});  // 15 cm beside the far one (1.5 deg off his edge ... )
        check(hit(o, past, t, 1, 0, kReach).target == -1 && hit(o, past, t, 1, kConeMost, kReach).target == 0 && hit(o, past, t, 1, kConeMost, kReach).helped, "the help takes one just beside, and only with the option");
        check(hit(o, unit(Vec3{-1.2f, 0, -10}), t, 1, kConeMost, kReach).target == -1, "... never one further off");
        const Vec3 near_civ = unit(Vec3{2.65f, 0, -6});
        check(hit(o, near_civ, t, 3, kConeMost, kReach).target == -1, "the help never pulls a shot onto somebody who is no enemy");
        check(hit(o, {0, 0, 1}, t, 3, kConeMost, kReach).target == -1, "nobody behind");
        check(worth(0.95f) > worth(0.7f) && worth(0.7f) > worth(0.1f), "the head, the body, the legs");
        std::mt19937 g(7);
        std::uniform_real_distribution<float> u(-1, 1);
        int odd = 0;
        for (int i = 0; i < 200000; i++) {
            const Vec3 d = unit(Vec3{u(g), u(g), u(g)});
            const Hit q = hit({u(g) * 5, u(g) * 5, u(g) * 5}, d, t, 3, kConeMost, 20 * (1 + u(g)));
            odd += !(std::isfinite(q.at) && q.at >= 0 && q.up >= 0 && q.up <= 1) ? 1 : 0;
        }
        check(odd == 0, "any line: a whole answer", odd);
    }
    {  // the thigh and the phone's hip are never one place (outside a fight; the port's own answer for the hip is behind_hip)
        std::mt19937 g(5);
        std::uniform_real_distribution<float> s(-0.6f, 0.6f), y(-1.0f, 0.1f), z(-0.5f, 0.6f);
        int both = 0, holster = 0;
        for (int i = 0; i < 400000; i++) {
            claims::HandNow h;
            h.valid = h.free = true, h.at = {s(g), y(g), z(g)};
            const bool hip = h.at.ahead < 0.10f && h.at.up < -0.3f;  // (tasm2vr.cpp's plane: 5 cm behind the eyes)
            const bool draws = claims::HolsterGrip::starts(h, true, 1.0f, hip);
            holster += draws, both += draws && hip;
        }
        check(both == 0 && holster > 1000, "the pistol's thigh and the phone's hip never the same", both);
    }
    std::printf("pistol_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
