// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (COVERAGE M3, M6): a web held by the wrist (vr/wrist_web.h) and the straight, fast web (vr/web_swing.h). Run by tools/test_glide.py.
#include <cstdio>
#include <random>
#include <string>

#include "vr/web_swing.h"
#include "vr/wrist_web.h"
using namespace tvr;
static int g_failed = 0, g_n = 0;
static void check(bool ok, const char* what) { g_n++, g_failed += !ok, std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); }
struct Play {
    WristWeb w;
    claims::HandNow h;
    double t = 10;
    bool alive = true, fight = false, may = true;
    int began = 0, last = 0;
    float pull = 0;
    std::string why;
    Play() { h.valid = h.free = true; }
    void frame() {
        const float dt = 1.0f / 72;
        t += dt, pull = 0;
        if (w.kind != 0) {
            const char* y = "";
            pull = w.hold(h, may, alive, t, dt, &y);
            if (w.kind == 0) why = y;
            return;
        }
        if (const int k = w.begins(h, may, fight, t); k != 0) began++, last = k, w.take(k, h, t), pull = 1;
    }
    void to(float up, double s, float speed = 0.2f) {
        const float from = h.point_up;
        const int n = std::max(1, static_cast<int>(s * 72));
        for (int i = 1; i <= n; i++) h.point_up = from + (up - from) * static_cast<float>(i) / static_cast<float>(n), h.speed = speed, frame();
        h.speed = 0.1f;
    }
    void rest(double s) { to(h.point_up, s); }
};
int main() {
    { Play p; p.rest(0.3); p.to(0.8f, 0.12); check(p.began == 1 && p.pull == 1 && p.last == 1, "a flick from level up: a web, held"); p.rest(3); check(p.pull == 1, "... held on for as long as he likes"); p.to(0.0f, 0.10); check(p.w.kind == 0 && p.why == "the wrist snapped down", "a snap down lets it go"); p.rest(1); check(p.began == 1, "... and shoots no other"); }
    { Play p; p.rest(0.3); p.to(0.8f, 0.7); check(p.began == 0, "a hand turned up slowly shoots nothing"); }
    { Play p; p.rest(0.3); p.to(0.8f, 0.12, 1.6f); check(p.began == 0, "an arm thrown up shoots nothing"); }
    { Play p; p.rest(0.3); p.to(0.8f, 0.12); p.rest(0.5); p.to(0.1f, 0.25, 2.2f); p.rest(1); check(p.pull == 1, "the arm's pull toward him keeps the web: that is the swing's"); }
    { Play p; p.rest(0.3); p.to(0.8f, 0.12); p.rest(0.5); p.h.trigger = 1; p.rest(0.4); check(p.pull == 1, "that trigger pulled: it still holds"); p.h.trigger = 0; p.rest(0.1); check(p.w.kind == 0 && p.why == "the trigger", "... let go: the web is let go"); }
    { Play p; p.rest(0.3); p.to(0.8f, 0.12); p.alive = false; p.rest(1); check(p.w.kind == 0 && p.why == "the web is gone", "a web that met nothing: over"); }
    { Play p; p.rest(0.3); p.to(0.8f, 0.12); p.may = false; p.rest(0.1); check(p.w.kind == 0, "a menu: over"); }
    { Play p; p.fight = true; p.h.point_up = -0.8f; p.rest(0.3); p.to(0.05f, 0.12); check(p.began == 1 && p.last == 2, "in a fight, from hanging to level: a web at an enemy"); p.rest(0.3); check(p.w.kind == 0 && p.why == "the tap is done", "... one short pull"); p.to(0.8f, 0.12); check(p.began == 1, "in a fight a flick up shoots nothing"); }
    { Play p; p.h.free = false; p.rest(0.3); p.to(0.8f, 0.12); check(p.began == 0, "a full hand shoots nothing"); p.h.free = true; p.h.grip = 1; p.to(0, 0.5); p.to(0.8f, 0.12); check(p.began == 0, "nor a fist"); }
    {   // nonsense
        std::mt19937 r(3);
        std::uniform_real_distribution<float> u(-1, 1);
        Play p;
        bool fine = true;
        for (int i = 0; i < 200000; i++) {
            p.h.point_up = i % 91 == 0 ? NAN : u(r), p.h.speed = 2 * u(r), p.h.trigger = u(r), p.h.valid = u(r) > -0.9f, p.alive = u(r) > -0.5f, p.fight = i / 500 % 2 == 1;
            p.frame();
            fine = fine && (p.pull == 0 || p.pull == 1);
        }
        check(fine, "200000 random frames: a trigger or none");
    }
    {   // M6
        WebRope a, b;
        a.shoot({0, 0, 0}, {0, 0.5f, -1}, 0, 5), b.shoot({0, 0, 0}, {0, 0.5f, -1}, 0, 5), b.quick = kWebQuick;
        check(std::fabs(b.flown(5.1) / a.flown(5.1) - kWebQuick) < 1e-3f, "a fast web is that much farther out");
        check(std::fabs(b.heard_by(5.04, 100) - a.flown(5.04)) < 1e-3f, "... the aim's help is given as long as ever");
        check(b.heard_by(7, 100) >= 100, "... and at its reach it is decided");
        a.shoot({0, 0, 0}, {0, 0, -1}, 0, 6);
        check(a.quick == 1, "the next shot is a plain one again");
        WebLook l = web_look(7, 20, 0.5f, 0.3f, 0);
        web_straighten(l);
        WebStrand s;
        s.from = {0, 0, 0}, s.to = {0, 0, -20};
        web_twirl(s, 0.5f, 20, 1, l);
        check(s.bow == 0, "straight: no bow on its way");
    }
    std::printf("wrist_web_test: %d checks, %d failed\n", g_n, g_failed);
    return g_failed != 0;
}
