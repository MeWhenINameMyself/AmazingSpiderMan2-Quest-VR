// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.0 (hud74): the HUD's sheet settles centred before him (vr/hud_follow.h) and the cutscene's Skip button
// comes and goes (vr/skip_button.h, with input_guard.h's CineSkip). Built and run by tools/test_hud_look.py.
#include <cmath>
#include <cstdio>

#include "vr/hud_follow.h"
#include "vr/input_guard.h"
#include "vr/skip_button.h"

using namespace tvr;
static int g_bad = 0;
#define CHECK(x, ...) do { if (!(x)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static constexpr float kDeg = 3.14159265f / 180.0f, kDt = 1.0f / 72.0f;

static void follow() {
    HudFollow h;
    h.centre(0);
    for (int i = 0; i < 300; i++) h.update(14 * kDeg * std::sin(i * 0.05f), 12 * kDeg * std::sin(i * 0.03f), kDt, HudFollow::kPlay);
    CHECK(h.yaw == 0 && h.pitch == 0, "small looks moved it: %.1f %.1f deg", h.yaw / kDeg, h.pitch / kDeg);
    // a turn of 60 degrees and a look 30 down, then he stands: centred (0.6.11: 20 and 17 degrees to one side for good)
    float moved = 0;
    for (int i = 0; i < 72 * 2; i++) {
        const float y0 = h.yaw;
        h.update(60 * kDeg, -30 * kDeg, kDt, HudFollow::kPlay);
        if (i == 0) moved = std::fabs(h.yaw - y0);
    }
    CHECK(std::fabs(h.yaw - 60 * kDeg) < 2 * kDeg, "after a turn it hangs %.1f deg off", (h.yaw - 60 * kDeg) / kDeg);
    CHECK(std::fabs(h.pitch + 30 * kDeg) < 2 * kDeg, "after a look down it hangs %.1f deg off", (h.pitch + 30 * kDeg) / kDeg);
    (void)moved;
    const float rest = h.yaw;
    for (int i = 0; i < 72; i++) h.update(60 * kDeg + 10 * kDeg, -30 * kDeg, kDt, HudFollow::kPlay);
    CHECK(h.yaw == rest, "at rest it crept %.2f deg", (h.yaw - rest) / kDeg);
    // turning at 150 degrees a second for 3 s (through the wrap): never out of his view, its edges (22.6) within 46 degrees
    float head = h.yaw, worst = 0;
    for (int i = 0; i < 72 * 3; i++) {
        head += 150 * kDeg * kDt;
        h.update(std::remainder(head, 2 * 3.14159265f), 0, kDt, HudFollow::kPlay);
        worst = std::fmax(worst, std::fabs(std::remainder(head - h.yaw, 2 * 3.14159265f)));
    }
    CHECK(worst <= 0.30f * 1.35f + 0.001f, "turning fast it fell %.1f deg behind", worst / kDeg);
    // looking straight up: it rests where a neck stays, and keeps still there
    for (int i = 0; i < 72 * 3; i++) h.update(std::remainder(head, 2 * 3.14159265f), 80 * kDeg, kDt, HudFollow::kPlay);
    const float up = h.pitch;
    for (int i = 0; i < 72; i++) h.update(std::remainder(head, 2 * 3.14159265f), 80 * kDeg, kDt, HudFollow::kPlay);
    CHECK(h.pitch == up && up > HudFollow::kUp - 2 * kDeg && up <= HudFollow::kUp, "looking up: %.1f deg", up / kDeg);
    // its way there is smooth: no step over 4 degrees in a frame for a 40 degree turn at once... past the reach it is brought in
    HudFollow s;
    s.centre(0);
    float top = 0;
    for (int i = 0; i < 72; i++) {
        const float y0 = s.yaw;
        s.update(22 * kDeg, 0, kDt, HudFollow::kPlay);
        top = std::fmax(top, s.yaw - y0);
    }
    CHECK(top < 1.6f * kDeg && std::fabs(s.yaw - 22 * kDeg) < 2 * kDeg, "a jerk of %.2f deg a frame, ends at %.1f", top / kDeg, s.yaw / kDeg);
    // a cutscene: centred and level as it begins, whatever it was; one place for looks of 20 degrees
    s.update(-100 * kDeg, 40 * kDeg, kDt, HudFollow::kPlay);
    s.update(-100 * kDeg, 10 * kDeg, kDt, HudFollow::kCutscene);
    CHECK(std::fabs(s.yaw + 100 * kDeg) < 0.01f && s.pitch == 0, "the cutscene's place: %.1f %.1f", s.yaw / kDeg, s.pitch / kDeg);
    const float y = s.yaw;
    for (int i = 0; i < 400; i++) s.update(-100 * kDeg + 20 * kDeg * std::sin(i * 0.04f), 15 * kDeg * std::sin(i * 0.03f), kDt, HudFollow::kCutscene);
    CHECK(s.yaw == y && s.pitch == 0, "it wandered in the cutscene: %.1f %.1f", (s.yaw - y) / kDeg, s.pitch / kDeg);
}

struct Film {
    SkipButton b;
    CineSkip skip;
    SkipButtonIn in;
    double t = 0;
    int ticks = 0, starts = 0, backs = 0;
    SkipButtonOut out;
    Film() { in.cutscene = in.offered = in.picture = true; }
    void frame(bool pull = false, int hand = 1) {
        t += kDt;
        in.now = t;
        in.dt = kDt;
        out = b.update(in);
        if (out.tick >= 0) ticks++;
        if (out.event == SkipButtonOut::kBack) backs++;
        SkipIn si;
        si.now = t;
        si.cutscene = in.cutscene;
        si.press = pull;
        si.on_panel = b.takes(hand, in);
        if (skip.update(si).start) starts++;
    }
    void run(double s, bool pull = false) { for (double e = t + s; t < e;) frame(pull); }
    void aim(float deg, int hand = 1) { in.off[hand] = deg * kDeg; }
};

static void button() {
    Film f;
    f.in.picture = false;  // the film opens black: 5 s
    for (int i = 0; i < 360; i++) { f.frame(); CHECK(f.out.alpha == 0, "shown over the film's black"); if (g_bad > 5) return; }
    f.in.picture = true;
    f.run(1.0);
    CHECK(f.out.alpha == 1 && f.backs == 0, "not shown as the film begins: %.2f", f.out.alpha);
    f.run(2.3);
    CHECK(f.out.alpha == 0, "it did not go by itself: %.2f", f.out.alpha);
    f.run(20);
    CHECK(f.out.alpha == 0, "it came back by itself");
    f.aim(25);
    f.run(0.5);
    f.run(0.5, true);  // a trigger pulled elsewhere, hidden
    f.frame();
    CHECK(f.out.alpha == 0 && f.starts == 0, "25 degrees away: alpha %.2f, %d skips", f.out.alpha, f.starts);
    f.aim(12);  // near its place
    f.frame();
    CHECK(f.ticks == 1 && f.backs == 1, "no tick as it came back");
    f.run(0.25);
    CHECK(f.out.alpha == 1, "not back in a quarter of a second: %.2f", f.out.alpha);
    f.run(6);
    CHECK(f.out.alpha == 1, "gone while pointed at");
    f.aim(2);  // on it
    f.frame();
    CHECK(f.ticks == 2, "no tick as the pointer landed (%d)", f.ticks);
    f.run(0.3);
    CHECK(f.ticks == 2, "ticks over and over (%d)", f.ticks);
    f.aim(40);
    f.run(0.8);
    CHECK(f.out.alpha == 1, "gone at once after the pointer left");
    f.run(0.1, true);  // still seen, but the pull is elsewhere
    CHECK(f.starts == 0, "a pull elsewhere skipped");
    f.run(1.2);
    CHECK(f.out.alpha == 0, "still there 2 s after the pointer left: %.2f", f.out.alpha);
    f.in.off[0] = 6 * kDeg;  // the other hand brings it back too; the right hand's pull elsewhere is not a skip
    f.run(0.3);
    CHECK(f.out.near_hand == 0 && f.out.alpha == 1, "the left hand did not bring it back");
    f.frame(true, 1);
    f.frame(false, 1);
    CHECK(f.starts == 0, "the other hand's pull skipped");
    f.frame(true, 0);
    CHECK(f.starts == 1, "pointing at it and pulling did not skip");
    f.in.picture = false;  // a cut to black
    f.frame();
    CHECK(f.out.alpha == 0, "over a cut to black");
    Film g;  // one that cannot be skipped
    g.in.offered = false;
    g.aim(1);
    g.run(3, true);
    CHECK(g.out.alpha == 0 && g.starts == 0 && g.ticks == 0, "a Skip where the game has none");
}

int main() {
    follow();
    button();
    {  // 1.0.1 (item 4, review75's LOW): the game's Skip offered where the port sees no cutscene: drawn after 1 s, never at once;
       // in any cutscene state, or not offered: SkipOutside gives nothing (the button above rules there)
        SkipOutside o;
        double t = 50;
        bool early = false;
        for (int f = 0; f < 60; f++, t += 1.0 / 72) early = early || o.alpha(false, true, t) > 0.0f;  // 0.82 s
        CHECK(!early, "outside a cutscene: the Skip drawn in its first moment (a flash over a cutscene's opening black)");
        t += 0.2;
        CHECK(o.alpha(false, true, t) == 1.0f, "outside a cutscene: the Skip still invisible after 1 s");
        CHECK(o.alpha(true, true, t) == 0.0f, "a cutscene: the outside rule drew the Skip");
        CHECK(o.alpha(false, true, t + 0.1) == 0.0f, "after a cutscene: the Skip drawn at once");
        CHECK(o.alpha(false, false, t + 5) == 0.0f, "not offered: drawn");
    }
    std::printf("hud_look_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad != 0;
}
