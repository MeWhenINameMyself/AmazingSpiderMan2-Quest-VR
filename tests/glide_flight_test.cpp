// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 67, vr/glide_flight.h): the glide's flight, by numbers, and by random hands. Run by tools/test_glide.py.
#include <cstdio>
#include <random>

#include "vr/glide_flight.h"

using namespace tvr::glide;
static int g_bad = 0;
static void check(bool ok, const char* what, double n = 0) {
    std::printf("%s  %s (%g)\n", ok ? "ok  " : "FAIL", what, n);
    g_bad += !ok;
}
struct Fly {
    State s;
    In in;
    float h = 500, gone = 0;
    void go(float seconds, float dt = 1 / 60.0f) {
        for (float t = 0; t < seconds; t += dt) {
            in.height = h;
            step(s, in, dt);
            h += dot3(s.v, in.up) * dt;
            gone += quest::length(s.v - in.up * dot3(s.v, in.up)) * dt;
        }
    }
    float speed() const { return quest::length(s.v); }
    float heading() const { return std::atan2(s.v.x, s.v.y); }  // (to the right of +y, z up)
};
static Fly from(Vec3 v) {
    Fly f;
    begin(f.s, v, f.in);
    return f;
}
int main() {
    {   // the move stick, on top of his hands
        float b = 0, p = 0;
        stick_steer(0.1f, -0.1f, b, p);
        check(b == 0 && p == 0, "a stick at rest steers nothing", b);
        stick_steer(1, 1, b, p);
        check(b > 0.99f && p < -0.99f, "right turns right, forward dives", b);
        b = -0.4f, p = 0.2f, stick_steer(0.6f, NAN, b, p);
        check(b > 0.05f && b < 0.2f && p == 0.2f, "it adds to his hands; nonsense adds nothing", b);
    }
    {   // the view's lean
        float l = 0, most = 0, jump = 0;
        for (int i = 0; i < 400; i++) { const float was = l; l = lean(l, i < 200 ? 1.5f : -1.5f, true, 1 / 72.0f), most = std::max(most, std::fabs(l)), jump = std::max(jump, std::fabs(l - was)); }
        check(most <= 0.211f && most > 0.2f && l < -0.2f, "the lean: to the turn's side, 12 degrees at most", most);
        check(jump < 0.04f, "... never a jerk", jump);
        for (int i = 0; i < 144; i++) l = lean(l, NAN, i % 2 == 0 && i < 20, 1 / 72.0f);
        check(l == 0, "... level again two seconds after it, for good", l);
    }
    {   // the wind he hears
        float g = -1, r = 1, was = 0, was_r = 0;
        bool up = true, in = true;
        for (float v = 0; v < 120; v += 0.5f) {
            wind_sound(v, 0, g, r);
            up = up && g >= was && r >= was_r, in = in && g > 0 && g <= 1 && r >= 0.5f && r <= 1.8f, was = g, was_r = r;
        }
        check(up && in, "the wind: louder and higher with the speed, within its bounds", g);
        wind_sound(20, 0, g, r);
        check(g > 0.2f && g < 0.6f, "... heard at his easy glide, not loud", g);
        wind_sound(-1, 3, g, r);
        check(g == 0, "... none when he does not glide", g);
        wind_sound(NAN, NAN, g, r);
        check(g == 0, "... none from nonsense", g);
    }
    {
        Fly f = from({0, 16, -3});
        f.go(20);
        check(std::fabs(f.speed() - kTrim) < 0.5f, "left alone he settles to the easy glide", f.speed());
        check(f.gone / (500 - f.h) > 4.5f && f.gone / (500 - f.h) < 6, "five metres on for one down", f.gone / (500 - f.h));
        check(std::fabs(f.heading()) < 0.01f, "straight on", f.heading());
    }
    {
        Fly f = from({0, 40, 0});
        const float v0 = f.speed();
        f.go(0.02f);
        check(std::fabs(f.speed() - v0) < 0.3f, "a zip's speed is his as the glide begins", f.speed());
        f.go(2);
        check(f.speed() > 31, "... and most of it two seconds on", f.speed());
    }
    {
        Fly f = from({0, 0, -28});
        float last = f.s.down;
        bool soft = true;
        for (int i = 0; i < 200; i++) {
            f.go(1 / 60.0f);
            soft = soft && std::fabs(f.s.down - last) < 0.045f;
            last = f.s.down;
        }
        check(soft && f.s.down < 0.3f && f.s.v.y > 20, "a fall straight down is taken into a glide where he looks, without a jerk", f.s.v.y);
        check(500 - f.h < 45, "... within 45 m", 500 - f.h);
    }
    {
        Fly f = from({0, 16, -3});
        f.in.pitch = -1;
        f.go(4);
        const float dived = f.speed(), low = f.h;
        check(dived > 32, "a dive makes speed", dived);
        f.in.pitch = 1;
        f.go(3);
        check(f.h > low + 15 && f.h < 497, "pulled up he spends it, and stays under where he began", f.h - low);
        f.go(6);
        check(f.speed() > 5 && f.s.v.z < -0.5f, "held up too long: no speed left, he sinks", f.s.v.z);
    }
    {
        Fly r = from({0, 16, -3}), l = from({0, 16, -3});
        r.in.bank = 1, l.in.bank = -1;
        r.in.look = l.in.look = {0, 0, 0};
        r.go(1), l.go(1);
        check(r.heading() > 0.7f && r.heading() < 1.4f && std::fabs(r.heading() + l.heading()) < 1e-3f, "the lower hand turns him to its side, both alike", r.heading());
        Fly m = from({0, 16, -3});
        m.in.right = -1, m.in.bank = 1, m.in.look = {0, 0, 0};
        m.go(1);
        check(std::fabs(m.heading() + r.heading()) < 1e-3f, "a left-handed world is turned the other way", m.heading());
        Fly g = from({0, 16, -3});
        g.in.look = {1, 0, 0};
        g.go(2);
        check(g.heading() > 0.5f && g.heading() < 1.3f, "his look alone turns him gently", g.heading());
        g.go(6);
        check(std::fabs(g.heading() - 1.5708f) < 0.12f, "... to where he looks, and stops there", g.heading());
        g.in.look = {-0.02f, -1, 0};
        g.go(9);
        check(std::fabs(std::fabs(g.heading()) - 3.14f) < 0.2f, "... and all the way round when he looks behind", g.heading());
    }
    {
        float bank = 0, pitch = 0;
        hands_steer(-0.05f, -0.08f, 0.05f, 0.03f, 0.7f, bank, pitch);
        check(bank == 0 && pitch == 0, "arms out as arms are: straight on", bank);
        hands_steer(0.15f, -0.30f, 0.05f, 0.05f, 0.7f, bank, pitch);
        check(bank > 0.6f, "the right hand lower: to the right", bank);
        hands_steer(-0.05f, -0.05f, 0.35f, 0.35f, 0.7f, bank, pitch);
        check(pitch < -0.6f && bank == 0, "both forward: a dive", pitch);
        hands_steer(-0.05f, -0.05f, -0.28f, -0.28f, 0.7f, bank, pitch);
        check(pitch > 0.6f, "both back: slower", pitch);
        hands_steer(0.22f, 0.22f, 0.05f, 0.05f, 0.7f, bank, pitch);
        check(pitch > 0.5f, "both raised: slower", pitch);
    }
    {
        Fly f = from({0, 16, -6});
        f.h = 14;
        float worst = 0;
        while (f.h > 0) {
            f.go(1 / 60.0f);
            if (f.h < 1) worst = std::max(worst, -f.s.v.z);
        }
        check(worst < 3.5f, "over the street he comes in flat", worst);
    }
    {   // 1.0.1 (item 104): on a cape: another easy glide, a steeper dive, the same laws
        Fly f = from({0, 14, -3}), d = from({0, 14, -3}), arms = from({0, 14, -3});
        f.in.wing = d.in.wing = kCape;
        f.go(20);
        check(std::fabs(f.speed() - kCape.trim) < 0.5f, "a cape: left alone he settles to its own easy glide", f.speed());
        check(f.gone / (500 - f.h) > 3.6f && f.gone / (500 - f.h) < 4.6f, "... four metres on for one down", f.gone / (500 - f.h));
        d.in.pitch = arms.in.pitch = -1, d.go(3), arms.go(3);
        check(d.speed() > arms.speed() && d.h < arms.h, "... it dives steeper than his arms' net", d.speed() - arms.speed());
        const float low = d.h;
        d.in.pitch = 1, d.go(2.5f);
        check(d.h > low + 10 && d.h < 497, "... and lifts him out of the dive, never higher than he began", d.h - low);
        float was = 0, most = 0;
        for (int i = 0; i < 72; i++) { const float now = soft(was, i < 36 ? 1.0f : -1.0f, 1 / 72.0f); most = std::max(most, std::fabs(now - was)), was = now; }
        check(most < 0.30f && was < -0.95f, "what his fists ask is there in half a second, never at once", most);
        check(soft(NAN, 1, 0.01f) >= 0 && soft(0.5f, NAN, 0.01f) == 0.5f, "... nonsense asks nothing", 0);
        float feel = 0;
        for (int i = 0; i < 4000; i++) { const float x = cape_feel(static_cast<float>(i) * 0.01f, i * 0.01, i % 2, 1); feel = x >= 0 && x <= 0.6f ? std::max(feel, x) : 99; }
        check(feel > 0.3f && feel < 0.61f, "what he feels of it stays within its bounds", feel);
    }
    // any hands, any look, any frame time: always a number, never a jump, never more than he had
    std::mt19937 rng(67);
    const auto r = [&](float a, float b) { return a + (b - a) * static_cast<float>(rng() % 10001) / 10000.0f; };
    long bad = 0, jumps = 0, gains = 0, steps = 0;
    for (int k = 0; k < 3000; k++) {
        Fly f = from({r(-40, 40), r(-40, 40), r(-45, 20)});
        if (k % 2 == 1) f.in.wing = kCape;
        float has = worth(f.s.v, f.h);
        for (int i = 0; i < 300; i++) {
            if (i % 20 == 0) {
                f.in.bank = r(-1, 1), f.in.pitch = r(-1, 1), f.in.look = {r(-1, 1), r(-1, 1), r(-1, 1)};
                f.in.stick[0] = r(-1, 1), f.in.stick[1] = r(-1, 1);
            }
            const Vec3 was = f.s.v;
            const float dt = r(0.004f, 0.034f);
            f.go(dt * 0.5f, dt);
            const float now = worth(f.s.v, f.h);
            bad += !sound(f.s.v) || quest::length(f.s.v) > kFastest + 0.01f;
            jumps += quest::length(f.s.v - was) > 2.0f + 3.2f * quest::length(was) * dt + 20 * dt;
            gains += now > has + 0.6f;
            has = std::min(has, now) + 0.02f;
            steps++;
        }
    }
    check(bad == 0, "random hands: always a speed", static_cast<double>(bad));
    check(jumps == 0, "... never a jerk", static_cast<double>(jumps));
    check(gains == 0, "... never more than he had", static_cast<double>(gains));
    std::printf("%ld steps, %d wrong\n", steps, g_bad);
    return g_bad != 0;
}
