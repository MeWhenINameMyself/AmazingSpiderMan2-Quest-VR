// SPDX-License-Identifier: GPL-3.0-or-later
// vr/body_calib.h (0.6.9, the owner's item F: body calibration in the VR setup) on the PC: the T pose is seen and held
// for 1 s, the medians are the answer, jumps and wobbles are left out, the pose left starts it again; the calibrated arm
// reaches the T's wrists from his shoulders; the eye height shift. Built by tools/test_body_calib.py.
#include <cmath>
#include <cstdio>

#include "vr/body_calib.h"

using namespace tvr::calib;

namespace {

int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

// a player of eye height `eye` (floor at y 0) in a T, wrists `span` apart, facing -z (his right +x), a small tremble
struct Player {
    float eye = 1.65f, span = 1.42f;
    unsigned seed = 1;
    float noise(float a) {
        seed = seed * 1664525u + 1013904223u;
        return a * ((seed >> 8) / 16777216.0f * 2.0f - 1.0f);
    }
};

State run(Calibrator& c, Player& p, double seconds, double dt, float tremble, int* frames = nullptr) {
    State s = c.state();
    const V3 right{1, 0, 0};
    int n = 0;
    for (double t = 0; t < seconds; t += dt) {
        const V3 head{p.noise(tremble), p.eye + p.noise(tremble), p.noise(tremble)};
        const float y = p.eye - 0.17f;
        const V3 lw{-p.span / 2 + p.noise(tremble), y + p.noise(tremble), -0.05f + p.noise(tremble)};
        const V3 rw{p.span / 2 + p.noise(tremble), y + p.noise(tremble), -0.05f + p.noise(tremble)};
        s = c.feed(dt, true, head, right, head.y, lw, rw);
        n++;
        if (s == kDone) break;
    }
    if (frames != nullptr) *frames = n;
    return s;
}

}  // namespace

int main() {
    const double dt = 1.0 / 72.0;
    {
        Calibrator c;
        c.reset();
        Player p;
        int frames = 0;
        const State s = run(c, p, 3.0, dt, 0.001f, &frames);
        check(s == kDone, "a still T for a second: measured");
        check(frames >= 72 && frames <= 76, "it takes about 1 s (72 frames at 72 Hz)");
        check(std::fabs(c.eye() - 1.65f) < 0.005f, "the eye height is the player's (within 5 mm)");
        check(std::fabs(c.span() - 1.42f) < 0.005f, "the span is the player's (within 5 mm)");
        check(c.progress() == 1.0f, "progress 1 when done");
    }
    {
        // jumps: every 9th frame a wild reading (a tracking glitch): left out, the medians unmoved
        Calibrator c;
        c.reset();
        Player p;
        const V3 right{1, 0, 0};
        int k = 0;
        State s = kWaiting;
        for (int f = 0; f < 400 && s != kDone; f++) {
            const bool wild = (++k % 9) == 0 && f > 10;
            const float sp = wild ? p.span + 0.12f : p.span;
            const V3 head{0, p.eye, 0};
            const V3 lw{-sp / 2, p.eye - 0.17f, 0}, rw{sp / 2, p.eye - 0.17f, 0};
            // (a wild frame jumps back the next: stillness is checked against the frame before, so it is a wobble too)
            s = c.feed(dt, true, head, right, p.eye, lw, rw);
        }
        check(s == kDone, "glitches now and then: still measured");
        check(std::fabs(c.span() - p.span) < 0.002f, "a glitch never moves the span");
        // a reading 8 cm off after a slow frame (still enough by the clock): left out by the median, counted
        Calibrator d;
        d.reset();
        for (int f = 0; f < 20; f++) d.feed(dt, true, V3{0, 1.65f, 0}, right, 1.65f, V3{-0.71f, 1.48f, 0}, V3{0.71f, 1.48f, 0});
        const float before = d.progress();
        d.feed(0.45, true, V3{0, 1.65f, 0}, right, 1.65f, V3{-0.75f, 1.48f, 0}, V3{0.75f, 1.48f, 0});
        check(d.rejected() == 1 && d.progress() == before, "a sample 8 cm off the median: left out and counted");
    }
    {
        // arms not out: never measured; hands low (by the sides): never
        Calibrator c;
        c.reset();
        const V3 right{1, 0, 0};
        State s = kWaiting;
        for (int f = 0; f < 200; f++) {
            s = c.feed(dt, true, V3{0, 1.65f, 0}, right, 1.65f, V3{-0.25f, 0.9f, 0}, V3{0.25f, 0.9f, 0});
        }
        check(s == kWaiting && c.progress() == 0.0f, "hands by the sides: nothing measured");
        const char* why = nullptr;
        in_pose(V3{0, 1.65f, 0}, right, V3{-0.25f, 0.9f, 0}, V3{0.25f, 0.9f, 0}, &why);
        check(why != nullptr && why[0] != 0, "and the panel can say why");
        for (int f = 0; f < 200; f++) {
            s = c.feed(dt, true, V3{0, 1.65f, 0}, right, 1.65f, V3{0.7f, 1.48f, 0}, V3{-0.7f, 1.48f, 0});
        }
        check(s == kWaiting, "hands crossed over (left on the right): nothing measured");
        for (int f = 0; f < 200; f++) {
            s = c.feed(dt, false, V3{0, 1.65f, 0}, right, 1.65f, V3{-0.7f, 1.48f, 0}, V3{0.7f, 1.48f, 0});
        }
        check(s == kWaiting, "a hand not tracked: nothing measured");
        for (int f = 0; f < 200; f++) {
            s = c.feed(dt, true, V3{0, 1.1f, 0}, right, 0.6f, V3{-0.7f, 0.93f, 0}, V3{0.7f, 0.93f, 0});
        }
        check(s == kWaiting, "eyes 60 cm over the floor (lying down): nothing measured");
    }
    {
        // the pose left half way: starts again (a short slip within a quarter second does not)
        Calibrator c;
        c.reset();
        Player p;
        run(c, p, 0.5, dt, 0.0f);
        check(c.state() == kMeasuring && c.progress() > 0.4f && c.progress() < 0.6f, "half a second in: half way");
        const V3 right{1, 0, 0};
        for (int f = 0; f < 8; f++) c.feed(dt, true, V3{0, 1.65f, 0}, right, 1.65f, V3{-0.2f, 1.0f, 0}, V3{0.2f, 1.0f, 0});
        check(c.progress() > 0.4f, "a slip of 0.11 s: kept");
        for (int f = 0; f < 30; f++) c.feed(dt, true, V3{0, 1.65f, 0}, right, 1.65f, V3{-0.2f, 1.0f, 0}, V3{0.2f, 1.0f, 0});
        check(c.state() == kWaiting && c.progress() == 0.0f, "the arms down for 0.4 s: starts again");
        int frames = 0;
        run(c, p, 3.0, dt, 0.0f, &frames);
        check(c.state() == kDone && frames >= 72, "then a whole second again");
    }
    {
        // moving: not still enough
        Calibrator c;
        c.reset();
        const V3 right{1, 0, 0};
        State s = kWaiting;
        for (int f = 0; f < 300; f++) {
            const float x = 0.02f * static_cast<float>(f);  // walking 1.4 m/s
            s = c.feed(dt, true, V3{x, 1.65f, 0}, right, 1.65f, V3{x - 0.7f, 1.48f, 0}, V3{x + 0.7f, 1.48f, 0});
        }
        check(s == kWaiting, "walking in a T: nothing measured (hold still)");
    }
    {
        // the floor unknown: the span measured, no eye height
        Calibrator c;
        c.reset();
        const V3 right{1, 0, 0};
        State s = kWaiting;
        for (int f = 0; f < 200 && s != kDone; f++) {
            s = c.feed(dt, true, V3{0, 0.1f, 0}, right, -1.0f, V3{-0.71f, -0.07f, 0}, V3{0.71f, -0.07f, 0});
        }
        check(s == kDone && c.eye() == 0.0f && std::fabs(c.span() - 1.42f) < 0.001f, "no floor: the span only");
    }
    {
        // the arm: his shoulders 34 cm apart, his arm 44.08 cm, the world 100 units a metre, kStraight 0.98
        const float k = calibrated_reach_k(1.42f, 100.0f, 17.0f, 44.08f, 0.98f);
        const float reach = 44.08f * k * 0.98f;
        check(std::fabs(17.0f + reach - 71.0f) < 0.01f, "the calibrated arm reaches the T's wrist from his shoulder");
        check(k > 1.25f && k < 1.45f, "an average man's span: within the old learned range");
        check(calibrated_reach_k(0.0f, 100, 17, 44.08f, 0.98f) == 0.0f, "no span: not calibrated (0)");
        check(calibrated_reach_k(2.3f, 100, 17, 44.08f, 0.98f) == kReachMost, "a giant's span: held at the most");
        check(calibrated_reach_k(1.0f, 100, 17, 44.08f, 0.98f) == kReachLeast, "a child's span: never shorter than his arm");
        const float k2 = calibrated_reach_k(1.42f, 50.0f, 8.5f, 22.04f, 0.98f);
        check(std::fabs(k2 - k) < 1e-4f, "the same at another world scale (only units)");
        check(kSoftReach >= 1.05f && kSoftReach <= 1.10f, "the soft extra reach is 5 to 10%");
    }
    {
        check(std::fabs(eye_height_shift(1.40f, 1.65f) + 0.25f) < 1e-5f, "recentred crouching: the view rises 25 cm standing");
        check(eye_height_shift(1.65f, 1.65f) == 0.0f, "recentred standing tall: no change");
        check(eye_height_shift(-1.0f, 1.65f) == 0.0f, "no floor: no change");
        check(eye_height_shift(1.40f, 0.0f) == 0.0f, "not calibrated: no change");
        check(eye_height_shift(0.2f, 1.65f) == -0.6f, "a floor 1.4 m off: held at 0.6 m");
    }
    std::printf("%s: %d failed\n", g_fail == 0 ? "ALL PASS" : "FAILURES", g_fail);
    return g_fail == 0 ? 0 : 1;
}
