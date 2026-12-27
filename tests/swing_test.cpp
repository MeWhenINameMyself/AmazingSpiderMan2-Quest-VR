// SPDX-License-Identifier: GPL-3.0-or-later
// swing_physics.h on the PC: python -I tools/test_swing.py
#include <cstdio>

#include "vr/swing_physics.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Run {
    SwingState s;
    Vec3 at;
    SwingIn in;
    SwingTuning t;
    float ground = NAN;
    float top = -1e9f, low = 1e9f, fast = 0, far = 0;
    void step(float dt) {
        in.height = std::isfinite(ground) ? at.z - ground : NAN;
        swing_step(s, at, in, t, dt);
        at = at + s.move * dt;
        if (std::isfinite(ground) && at.z < ground) at.z = ground;
        top = std::max(top, at.z), low = std::min(low, at.z);
        fast = std::max(fast, quest::length(s.v));
        for (int h = 0; h < 2; h++) if (in.hold[h].on) far = std::max(far, quest::length(in.hold[h].anchor - at - in.hold[h].hand) - s.length[h]);
    }
    void run(float sec, float dt = 1.0f / 72) { for (float u = 0; u < sec; u += dt) step(dt); }
};

int main() {
    const Vec3 hand{0.2f, 0, 1.8f};
    // Real: let go of from level with the anchor, he rises as high on the other side
    for (float dt : {1.0f / 120, 1.0f / 72, 1.0f / 30}) {
        Run r;
        r.t = swing_tuning(false);
        r.at = {-20, 0, 0};
        r.in.hold[0] = {true, 1, Vec3{0.2f, 0, 1.8f}, hand};
        float over = -1e9f;
        bool past = false;
        for (float u = 0; u < 12 && !(past && r.s.v.z < 0 && r.at.x > 5); u += dt) {
            r.step(dt);
            if (r.at.x > 0) past = true, over = std::max(over, r.at.z);
        }
        CHECK(past && over > -1.2f && over < 0.8f, "Real, dt %.4f: as high as he came from, got %.2f (of 0)", dt, over);
        CHECK(std::fabs(r.low + 20) < 0.4f, "the arc's bottom a rope under, got %.2f", r.low);
        CHECK(r.far < 0.15f, "never past the rope, %.3f", r.far);
        CHECK(std::fabs(r.s.length[0] - 20) < 0.6f, "holding on reels nothing in: the rope is %.2f of 20", r.s.length[0]);
        const float v = std::sqrt(2 * 13.0f * 20);
        CHECK(std::fabs(r.fast - v) < 0.6f, "the speed of the fall at the bottom: %.1f of %.1f", r.fast, v);
    }
    // Boosted: momentum carries him higher than he came from
    {
        Run r;
        r.at = {-18, 0, -8};
        r.in.hold[1] = {true, 1, Vec3{0.2f, 0, 1.8f}, hand};
        const float from = r.at.z;
        bool past = false;
        float over = -1e9f;
        for (float u = 0; u < 8 && !(past && r.s.v.z < 0 && r.at.x > 3); u += 1.0f / 72) {
            r.step(1.0f / 72);
            if (r.at.x > 0) past = true, over = std::max(over, r.at.z);
        }
        CHECK(over > from + 1.0f, "Boosted: higher on the far side, from %.1f to %.1f", from, over);
    }
    // a fall into a web turns into the swing: the speed along the arc is all kept
    {
        Run r;
        r.at = {0, 0, 0};
        r.s.v = {12, 0, -9};
        r.in.hold[0] = {true, 1, Vec3{18, 0, 20}, hand};
        const float before = quest::length(r.s.v);
        r.run(1.2f);
        CHECK(r.fast > before, "down into the swing he gains, %.1f from %.1f", r.fast, before);
        CHECK(r.s.v.x > 8, "and goes on forward, %.1f", r.s.v.x);
    }
    // no web: a plain throw
    {
        Run r;
        r.at = {0, 0, 50};
        r.s.v = {10, 0, 10};
        r.run(1.0f);
        CHECK(std::fabs(r.s.v.x - 10) < 0.01f && std::fabs(r.s.v.z - (10 - 17)) < 0.3f, "free: %.2f %.2f", r.s.v.x, r.s.v.z);
    }
    // the hand: hanging still, 0.5 m drawn down lifts him 0.5 m; put back up, he sinks back; nothing is won
    {
        Run r;
        r.t = swing_tuning(false);
        r.at = {0, 0, 0};
        r.in.hold[0] = {true, 1, Vec3{0.2f, 0, 12}, hand};
        r.run(1.0f);
        const float hang = r.at.z;
        for (int i = 0; i < 36; i++) r.in.hold[0].hand.z -= 0.5f / 36, r.step(1.0f / 72);
        float top = r.at.z;
        CHECK(top > hang + 0.42f && top < hang + 0.75f, "drawn 0.5 m: he rises %.2f", top - hang);
        r.run(1.0f);
        CHECK(std::fabs(r.at.z - hang - 0.5f) < 0.16f, "and hangs there, %.2f", r.at.z - hang);
        for (int i = 0; i < 36; i++) r.in.hold[0].hand.z += 0.5f / 36, r.step(1.0f / 72);
        r.run(1.0f);
        CHECK(std::fabs(r.at.z - hang) < 0.25f, "the hand back up: he is back, %.2f", r.at.z - hang);
    }
    // hand over hand: five pulls, each hand taking the rope higher than the last, climb him
    {
        Run r;
        r.t = swing_tuning(false);
        const Vec3 anchor{0, 0, 14};
        r.at = {0, 0, 0};
        Vec3 low{0.05f, 0, 1.2f}, high{-0.05f, 0, 1.75f};
        r.in.hold[0] = {true, 1, anchor, high};
        r.run(0.6f);
        const float from = r.at.z;
        int id = 2;
        for (int k = 0; k < 6; k++) {
            const int h = k % 2, o = 1 - h;
            for (int i = 0; i < 24; i++) {
                r.in.hold[h].hand = r.in.hold[h].hand + (low - high) * (1.0f / 24);
                r.step(1.0f / 72);
            }
            r.in.hold[o] = {true, id++, anchor, high};
            r.step(1.0f / 72);
            r.in.hold[h].on = false;
            r.run(0.1f);
        }
        CHECK(r.at.z - from > 2.2f, "six pulls of 0.55 m climb him, %.2f m", r.at.z - from);
        CHECK(r.at.z < 13.0f, "never past where it sticks, %.2f", r.at.z);
    }
    // the street: a long web from low down skims, keeps its speed, never lands him
    {
        Run r;
        r.ground = 0;
        r.at = {0, 0, 14};
        r.s.v = {14, 0, -4};
        r.in.hold[0] = {true, 1, Vec3{26, 0, 30}, hand};
        float lowest = 1e9f, slow = 1e9f;
        for (int i = 0; i < 72 * 2; i++) {
            r.step(1.0f / 72);
            lowest = std::min(lowest, r.at.z);
            if (i > 20) slow = std::min(slow, quest::length(r.s.v));
        }
        CHECK(lowest > 0.55f, "his feet stay off the street, %.2f", lowest);
        CHECK(slow > 13.0f, "and the speed is kept, %.1f", slow);
    }
    // two webs at once bear him between them, and one let go leaves the other
    {
        Run r;
        r.t = swing_tuning(false);
        r.at = {0, 0, 0};
        r.in.hold[0] = {true, 1, Vec3{-8, 0, 12}, hand};
        r.in.hold[1] = {true, 2, Vec3{8, 0, 12}, hand};
        r.run(3.0f);
        CHECK(quest::length(r.s.v) < 4.5f && std::fabs(r.at.x) < 2.5f, "hung between two: %.2f m/s at %.2f", quest::length(r.s.v), r.at.x);
        r.in.hold[0].on = false;
        r.run(0.6f);
        CHECK(r.at.x > 0.3f, "one let go: he swings under the other, %.2f", r.at.x);
        CHECK(r.far < 0.2f, "never past a rope, %.3f", r.far);
    }
    // the speed's limit, bad numbers, a wall
    {
        Run r;
        r.at = {0, 0, 900};
        r.s.v = {30, 0, -40};
        r.run(3.0f);
        CHECK(r.fast <= r.t.most + 0.01f || quest::length(r.s.v) <= r.t.most + 0.3f, "the fastest: %.1f", quest::length(r.s.v));
        SwingState s;
        s.v = {NAN, 0, 0};
        swing_step(s, {0, 0, 0}, SwingIn{}, SwingTuning{}, 0.01f);
        CHECK(s.move.x == 0, "not a number moves nobody");
        s = SwingState{};
        s.v = {10, 5, 0};
        SwingIn in;
        in.wall = true;
        in.wall_out = {-1, 0, 0};
        swing_step(s, {0, 0, 0}, in, SwingTuning{}, 0.01f);
        CHECK(std::fabs(s.v.x) < 0.01f && s.v.y > 4.9f, "along a wall, not into it: %.2f %.2f", s.v.x, s.v.y);
        SwingBlock b;
        Vec3 v{10, 5, 0};
        for (int i = 0; i < 2; i++) CHECK(!b.step(v, {10, 5, 0}, {0, 5, 0}), "two steps are no wall");
        CHECK(b.step(v, {10, 5, 0}, {0, 5, 0}) && std::fabs(v.x) < 0.01f && v.y > 4.9f, "three are: %.1f %.1f", v.x, v.y);
        Vec3 w{10, 5, 0};
        SwingBlock c;
        for (int i = 0; i < 9; i++) c.step(w, {10, 5, 0}, {5, 2.5f, 0});
        CHECK(w.x == 10, "half as fast the same way (slow motion) is no wall");
    }
    // the yank
    {
        Yank y;
        float got = 0;
        double now = 1;
        for (int i = 0; i < 30; i++, now += 1.0 / 72) got = std::max(got, y.step(YankMove{1.1f, 1.1f, 1.1f}, now, 1.0f / 72));
        CHECK(got == 0, "a steady haul is no yank");
        now += 1;
        y.step(YankMove{}, now, 1.0f / 72);
        int at = -1;
        for (int i = 0; i < 30; i++, now += 1.0 / 72) {
            const float p = y.step(YankMove{4.0f, 4.0f, 4.0f}, now, 1.0f / 72);
            if (p > 0 && at < 0) at = i, got = p;
            else CHECK(p == 0, "one yank, one zip");
        }
        CHECK(at >= 2 && at <= 6 && got == 4.0f, "a hard yank zips at once (frame %d)", at);
        CHECK(zip_speed(3) > 11 && zip_speed(1.7f) == kZipLeast && zip_speed(20) == kZipMost, "stronger is faster");
    }
    // 0.6.8 the yank is a strong, deliberate one only (the owner: "it's too sensitive ... I should be able to just like shoot
    // a web and swing and like move my arm, gently with the web ... Only if I do like a strong yank"). A stroke: the hand's
    // speed back along the web, a bell over `sec` seconds peaking at `peak` m/s (`across` m/s more of it sideways, `head`
    // of it the head's rather than the hand's), on web `web`, frames of `dt`. Returns the zip's peak, 0 none.
    {
        auto stroke = [](Yank& y, double& now, float peak, float sec, float across = 0, float head = 0, double web = 1,
                         float dt = 1.0f / 72) {
            float got = 0;
            const int n = std::max(1, static_cast<int>(sec / dt));
            for (int i = 0; i <= n; i++, now += dt) {
                const float u = static_cast<float>(i) / n;
                const float back = peak * std::sin(3.14159265f * u);
                YankMove m{back, std::sqrt(back * back + across * across), back * (1 - head)};
                got = std::max(got, y.step(m, now, dt, web));
            }
            for (int i = 0; i < 20; i++, now += dt) y.step(YankMove{}, now, dt, web);  // (the hand rests)
            now += 1;  // (past the rest between zips)
            return got;
        };
        YankBefore before;
        auto before_fires = [&](float peak, float sec, double& t) {
            bool fired = false;
            const float dt = 1.0f / 72;
            const int n = std::max(1, static_cast<int>(sec / dt));
            for (int i = 0; i <= n; i++, t += dt) fired = before.step(peak * std::sin(3.14159265f * i / n), t, dt) || fired;
            t += 1;
            return fired;
        };
        double t0 = 100;
        // the logs' (0.6.7): a hand that hauled 2.1 m/s at most zipped; gentle pulls and arm moves with the web zip no more
        struct Pull { float peak, sec; const char* what; };
        const Pull gentle[] = {{2.1f, 0.25f, "a gentle pull down, 2.1 m/s at its peak (logs_14 82.7 s: it zipped twice)"},
                               {2.5f, 0.3f, "a firmer pull, 2.5 m/s, 0.24 m"},
                               {1.6f, 0.6f, "a slow long pull down the swing, 0.6 m"},
                               {2.8f, 0.12f, "a short tug, 2.8 m/s but 0.1 m"},
                               {3.5f, 0.08f, "a jerk of the wrist, 3.5 m/s but 0.18 m"}};
        for (const Pull& p : gentle) {
            Yank y;
            double now = 10;
            CHECK(stroke(y, now, p.peak, p.sec) == 0, "no zip: %s", p.what);
        }
        double tb = t0;
        CHECK(before_fires(2.1f, 0.25f, tb), "(the 0.6.7 yank zipped on that gentle pull: the test sees the old fault)");
        {
            Yank y;
            double now = 10;
            CHECK(stroke(y, now, 4.5f, 0.15f, 7.0f) == 0, "no zip: an arm swung across the web (4.5 m/s along it, 7 across)");
            CHECK(stroke(y, now, 4.5f, 0.15f, 0, 0.8f) == 0, "no zip: the head rising off a still hand");
        }
        // a real yank: a hand's length and more, in a blink, 3.5..6 m/s at its peak, straight back along the web
        const Pull hard[] = {{3.5f, 0.15f, "a hard yank, 3.5 m/s, 0.33 m in 0.15 s"},
                             {5.0f, 0.12f, "a sharp one, 5 m/s, 0.38 m in 0.12 s"},
                             {6.0f, 0.2f, "a big one, 6 m/s"}};
        for (const Pull& p : hard) {
            Yank y;
            double now = 10;
            const float got = stroke(y, now, p.peak, p.sec);
            CHECK(got >= kYankSpeed && got <= p.peak + 0.01f, "a zip: %s (%.2f)", p.what, got);
            // at 30 frames a second too (the logs: the game's frames at 21-36 a second)
            Yank z;
            double later = 50;
            CHECK(stroke(z, later, p.peak, p.sec, 0, 0, 1, 1.0f / 30) > 0, "a zip at 30 frames a second: %s", p.what);
        }
        {
            Yank y;
            double now = 10;
            CHECK(stroke(y, now, 4.5f, 0.15f, 1.5f) > 0, "a hard yank with a little sideways in it still zips");
            CHECK(stroke(y, now, 4.5f, 0.15f, 0, 0, 1) == 0, "one zip a web: the same web again zips no more");
            CHECK(stroke(y, now, 4.5f, 0.15f, 0, 0, 2) > 0, "the next web zips again");
            CHECK(stroke(y, now, 4.5f, 0.15f, 0, 0, 0) > 0 && stroke(y, now, 4.5f, 0.15f, 0, 0, 0) > 0,
                  "(no web named: no once-a-web rule)");
        }
        CHECK(kYankBrace >= 0.1f, "a web's first moment (the brace as it catches) is no yank: %.2f s", kYankBrace);
    }
    // 0.6.10 (point 1, the owner: the web zip in the air "not as responsive, say, as like off the floor"). A frame-by-frame
    // model of the SAME pull on the ground and in the air, at the game's 36 frames a second (log 18: 34.7-35.9), the port's
    // way: phys_web_hands measures the hand and asks Yank once a frame while the web holds (from yank_from(its catch));
    // off the floor the zip is given whole in the next step (swing_drive take_zip), in the air it is begun on the swing
    // (zip_begin) and swing_step gives it.
    {
        const float dt = 1.0f / 36;
        // a pull: the hand's speed back along the web, a bell over `sec` peaking at `peak`, begun `begin` s after the web
        // caught (at 0) on web `web` (or `across` m/s of sideways arm swing in it). Returns the frame time of the zip (-1).
        auto pull_at = [&](Yank& y, float begin, float peak, float sec, double web = 1, float across = 0, double* got = nullptr) {
            const double held = 0;
            for (int f = 0; f < 72; f++) {
                const double now = f * dt;
                const float u = (static_cast<float>(now) - begin) / sec;
                const float back = u >= 0 && u <= 1 ? peak * std::sin(3.14159265f * u) : 0.0f;
                const float p = y.step(YankMove{back, std::sqrt(back * back + across * across), back}, now, dt, web,
                                       yank_from(held));
                if (p > 0) {
                    if (got) *got = p;
                    return static_cast<float>(now);
                }
            }
            return -1.0f;
        };
        // (1) the air's shoot-and-yank: a hard pull begun 0.15 s after the catch zips as soon as the same pull does on a web
        // held long (0.6.9: nothing counted before 0.25 s: this one zipped late or never)
        {
            Yank a, b;
            const float early = pull_at(a, 0.15f, 4.0f, 0.15f);
            const float settled = pull_at(b, 1.0f, 4.0f, 0.15f);
            CHECK(early > 0 && settled > 0 && std::fabs((early - 0.15f) - (settled - 1.0f)) < dt + 1e-4f,
                  "0.6.10: a yank just after the catch zips as fast as on a web held long (%.3f s into the pull, %.3f)",
                  early - 0.15f, settled - 1.0f);
            Yank c;
            const float mid = pull_at(c, 0.13f, 3.5f, 0.15f);
            CHECK(mid > 0 && mid < 0.25f + 1e-4f, "0.6.10: a 3.5 m/s yank begun at 0.13 s zips before 0.6.9's gate opened (%.3f s)",
                  mid);
        }
        // (2) the brace as it catches is still no yank: a pull already going at the catch, or begun in its first kYankBrace
        {
            for (float begin : {-0.05f, 0.0f, 0.04f, 0.08f}) {
                Yank y;
                CHECK(pull_at(y, begin, 4.5f, 0.15f) < 0, "0.6.10: a jerk at the catch (begun %.2f s) is the brace, no zip",
                      begin);
            }
        }
        // (3) never by accident from a normal swing's arm motion, even right after the catch
        {
            struct Pull { float begin, peak, sec, across; const char* what; };
            const Pull gentle[] = {{0.13f, 2.5f, 0.3f, 0, "a firm pull with the swing, 2.5 m/s"},
                                   {0.15f, 2.1f, 0.25f, 0, "a gentle pull down"},
                                   {0.20f, 1.6f, 0.6f, 0, "a slow long pull"},
                                   {0.15f, 3.5f, 0.08f, 0, "a jerk of the wrist, 0.18 m"},
                                   {0.15f, 2.8f, 0.12f, 0, "a short tug"},
                                   {0.15f, 4.5f, 0.15f, 7.0f, "an arm swung across the web"}};
            for (const Pull& g : gentle) {
                Yank y;
                CHECK(pull_at(y, g.begin, g.peak, g.sec, 1, g.across) < 0, "0.6.10: no zip: %s just after the catch", g.what);
            }
        }
        // (4) a chain in the air: a zip, let go, a NEW web 0.5 s later zips at once (0.6.9's 0.8 s rest refused it); the same
        // web never twice
        {
            Yank y;
            double t = 10;
            float got = 0;
            for (int f = 0; f < 12; f++, t += dt) {
                const float u = static_cast<float>(f) / 6;
                const float back = u <= 1 ? 4.5f * std::sin(3.14159265f * u) : 0.0f;
                got = std::max(got, y.step(YankMove{back, back, back}, t, dt, 1));
            }
            CHECK(got > 0, "(the first zip)");
            float next = 0, again = 0;
            const double web2 = t + 0.2;  // (shot 0.2 s later, caught at t + 0.25)
            double t2 = t + 0.4;  // (a yank begun 0.15 s after it caught, 0.5 s after the first zip began)
            for (int f = 0; f < 12; f++, t2 += dt) {
                const float u = static_cast<float>(f) / 6;
                const float back = u <= 1 ? 4.5f * std::sin(3.14159265f * u) : 0.0f;
                next = std::max(next, y.step(YankMove{back, back, back}, t2, dt, web2, yank_from(t + 0.25)));
            }
            CHECK(next > 0, "0.6.10: a new web zips at once in a chain (0.6.9: refused within 0.8 s)");
            t2 += 0.1;
            for (int f = 0; f < 12; f++, t2 += dt) {
                const float u = static_cast<float>(f) / 6;
                const float back = u <= 1 ? 4.5f * std::sin(3.14159265f * u) : 0.0f;
                again = std::max(again, y.step(YankMove{back, back, back}, t2, dt, web2, yank_from(t + 0.25)));
            }
            CHECK(again == 0, "0.6.10: that web never zips twice");
        }
        // (5) the start: the same 4 m/s yank. Off the floor its zip is given whole in the next step; in the air (on a 20 m
        // web through the bottom at 25 m/s, his speeds in log 18 16-41 m/s) most of its boost is in the first game frame
        // (0.6.9: ~18%, the whole over 0.15 s), and all of it as before after kZipBurst; the size (boost_speed, the owner's J
        // curve "good as is") unchanged
        {
            const float yank = 4.0f;
            const float ground = zip_speed(yank, 1);
            const float air = boost_speed(yank, 1);
            auto ride = [&](bool zip, float secs) {
                Run r;
                r.at = {0, 0, 0};
                r.s.v = {25, 0, 0};
                r.in.hold[0] = {true, 1, Vec3{0, 0, 20}, Vec3{0, 0, 0}};
                r.step(dt);
                if (zip) zip_begin(r.s, zip_boost(r.s.v, r.at, r.in.hold[0].anchor, Vec3{0, 0, 1}, Vec3{1, 0, 0}, air));
                for (float u = 0; u < secs - 1e-4f; u += dt) r.step(dt);
                return quest::length(r.s.v);
            };
            const float first = ride(true, dt) - ride(false, dt);
            const float whole = ride(true, kZipBurst + dt) - ride(false, kZipBurst + dt);
            CHECK(first >= 0.55f * air, "0.6.10: the air zip's first frame gives most of it: %.1f of %.1f m/s (the ground's: %.1f "
                  "at once)", first, air, ground);
            CHECK(whole > 0.9f * air && whole < 1.1f * air, "0.6.10: and all of it after its burst, as 0.6.9: %.1f of %.1f",
                  whole, air);
            CHECK(std::fabs(air - 8.0f) < 1e-4f, "0.6.10: the air zip's size for a 4 m/s yank as 0.6.9 (8 m/s): %.1f", air);
            printf("0.6.10 the same 4 m/s yank: off the floor %.1f m/s at once; in the air %.1f m/s in the first frame, %.1f "
                   "after %.2f s (0.6.9: ~%.1f in the first frame)\n", ground, first, whole, kZipBurst,
                   air * dt / kZipBurst);
        }
        // (6) both hands, a grown zip, nonsense: the kick within the zip, never more than what is left
        {
            SwingState s;
            zip_begin(s, Vec3{6, 0, 0});
            zip_begin(s, Vec3{4, 0, 0});
            CHECK(s.kick <= quest::length(s.zip) + 1e-4f && std::fabs(s.kick - kZipKick * 10) < 1e-3f,
                  "0.6.10: a grown zip's kick: %.2f of %.2f", s.kick, quest::length(s.zip));
            zip_begin(s, Vec3{NAN, 0, 0});
            CHECK(std::isfinite(s.kick), "0.6.10: nonsense in: the kick kept");
        }
    }
    // 0.6.8 the zip in the air: a burst of speed ALONG HIS SWING, the web still held (the owner: "you web zip, it just gives
    // you an extra little boost in speed and then you stick on the web momentum ... This is not a grapple shot")
    {
        const Vec3 up{0, 0, 1}, anchor{0, 0, 20}, ahead{1, 0, 0};
        // the way: round where it sticks, the way he goes; never toward it (no reel), never away (the rope would eat it)
        struct Case { Vec3 at, v; const char* what; };
        const Case cases[] = {{{0, 0, 0}, {15, 0, 0}, "the bottom of the arc, 15 m/s"},
                              {{-10, 0, 3}, {10, 0, -8}, "on the way down"},
                              {{10, 0, 3}, {9, 0, 8}, "on the way up"},
                              {{0, 0, 0}, {14, 6, 0}, "turning"}};
        for (const Case& c : cases) {
            const Vec3 b = zip_boost(c.v, c.at, anchor, up, ahead, 8);
            const Vec3 r = (anchor - c.at) * (1.0f / quest::length(anchor - c.at));
            const float toward = swing_detail::dot(b, r), along = swing_detail::dot(b, c.v) / quest::length(c.v);
            CHECK(std::fabs(quest::length(b) - 8) < 0.01f, "%s: its size, %.2f", c.what, quest::length(b));
            CHECK(std::fabs(toward) < 0.05f, "%s: not toward where it sticks (%.2f m/s of 8)", c.what, toward);
            CHECK(along > 7.0f, "%s: along his swing (%.2f of 8)", c.what, along);
        }
        // hardly swinging: the way he looks, along the swing (level at the bottom); a little: the two blended
        const Vec3 still = zip_boost({0.2f, 0, 0}, {0, 0, 0}, anchor, up, Vec3{0, 1, -0.3f}, 6);
        CHECK(still.y > 5.9f && std::fabs(still.z) < 0.05f, "hanging still: ahead, level (%.2f %.2f %.2f)", still.x, still.y, still.z);
        const Vec3 some = zip_boost({1.5f, 0, 0}, {0, 0, 0}, anchor, up, Vec3{0, 1, 0}, 6);
        CHECK(some.x > 1 && some.y > 1, "swinging slowly: his way and his look, %.2f %.2f", some.x, some.y);
        CHECK(quest::length(zip_boost({0, 0, 0}, {0, 0, 0}, anchor, up, Vec3{0, 0, 1}, 6)) == 0,
              "still and looking straight up the web: no way, no zip");
        CHECK(quest::length(zip_boost({NAN, 0, 0}, {0, 0, 0}, anchor, up, ahead, 6)) == 0, "nonsense in: nothing");
        CHECK(boost_speed(kYankSpeed, 1) >= kBoostLeast && boost_speed(5, 1) > boost_speed(3.5f, 1) &&
              boost_speed(20, 1) == kBoostHard && boost_speed(4, 1.5f) > boost_speed(4, 1),
              "a harder yank, a bigger zip; times Web zip strength (%.1f %.1f %.1f)", boost_speed(3, 1), boost_speed(4, 1), boost_speed(5, 1));
        CHECK(kBoostHard < kZipMost && kBoostMost <= 10.0f, "a little boost, not the 0.6.7 throw (%.1f at the most, was %.0f..38)",
              kBoostHard, kZipMost);
        // 0.6.9 (inputs J; the owner: "web zip strength/speed should be determined by how strong you pull ... its good as is
        // really, so dont break it"): every yank up to 5 m/s exactly as 0.6.8; harder ones more, smoothly, up to 1.35 times
        // 0.6.8's most at 8 m/s; never less as the pull is harder; Web zip strength scales it all
        {
            int same = 0, rising = 0, steps = 0;
            float was = 0, jump = 0;
            int firm = 0;
            for (int i = 0; i <= 180; i++, steps++) {
                const float y = kYankSpeed + 0.05f * static_cast<float>(i);
                const float b = boost_speed(y, 1);
                if (y <= 5.0f) firm++;
                if (y <= 5.0f && std::fabs(b - std::clamp(y * kBoostPerYank, kBoostLeast, kBoostMost)) < 1e-4f) same++;
                if (b >= was - 1e-5f) rising++;
                if (was > 0) jump = std::max(jump, b - was);
                was = b;
            }
            CHECK(same == firm && firm >= 40 && rising == steps && jump < 0.15f,
                  "0.6.9 J: the zip's curve: %d as 0.6.8 to 5 m/s, %d of %d rising, its biggest step %.2f m/s", same, rising, steps, jump);
            CHECK(std::fabs(boost_speed(kYankHard, 1) - 1.35f * kBoostMost) < 0.01f && boost_speed(6.5f, 1) > 11.0f &&
                      std::fabs(boost_speed(kYankSpeed, 1) - 6.0f) < 0.01f,
                  "0.6.9 J: a soft tug %.1f m/s, a firm 5 m/s yank %.1f, a hard 6.5 m/s one %.1f, the hardest %.1f",
                  boost_speed(kYankSpeed, 1), boost_speed(5, 1), boost_speed(6.5f, 1), boost_speed(kYankHard, 1));
            CHECK(std::fabs(boost_speed(7, 1.5f) - 1.5f * boost_speed(7, 1)) < 1e-3f, "0.6.9 J: times Web zip strength");
            // the zip grows with the pull: a hard yank caught at 3.4 m/s as it began, the hand going on to 7.5 m/s over the
            // next 0.08 s: the zip in all is the 7.5 m/s yank's; a soft one that eases off adds nothing; nothing after
            // kZipGrow; never more than the hardest
            ZipGrow g;
            g.begin(10.0, 3.4f, boost_speed(3.4f, 1), 1);
            float added = 0;
            const float pull[] = {4.5f, 6.0f, 7.0f, 7.5f, 7.2f, 6.0f};
            for (int i = 0; i < 6; i++) added += g.step(10.0 + (i + 1) / 72.0, pull[i]);
            CHECK(std::fabs(boost_speed(3.4f, 1) + added - boost_speed(7.5f, 1)) < 0.01f,
                  "0.6.9 J: a hard yank caught early: %.1f + %.1f, should be %.1f", boost_speed(3.4f, 1), added, boost_speed(7.5f, 1));
            CHECK(g.step(10.0 + kZipGrow + 0.01, 9.0f) == 0, "0.6.9 J: the pull's growth after kZipGrow: none");
            ZipGrow soft;
            soft.begin(10.0, 3.2f, boost_speed(3.2f, 1), 1);
            float soft_added = 0;
            for (int i = 0; i < 6; i++) soft_added += soft.step(10.0 + (i + 1) / 72.0, 3.2f - 0.3f * i);
            CHECK(soft_added == 0, "0.6.9 J: a soft tug easing off: %.2f added", soft_added);
            ZipGrow most;
            most.begin(10.0, 3.0f, boost_speed(3.0f, 1), 1);
            float most_added = 0;
            for (int i = 0; i < 8; i++) most_added += most.step(10.0 + (i + 1) / 72.0, 4.0f + 3.0f * i);
            CHECK(boost_speed(3.0f, 1) + most_added <= kBoostHard + 1e-3f, "0.6.9 J: never past the hardest: %.1f",
                  boost_speed(3.0f, 1) + most_added);
            // given on the web as one zip: a zip of 6 then 4 more as the pull goes on is as far over the top speed as one of 10
            SwingState a, b;
            zip_begin(a, Vec3{6, 0, 0});
            zip_begin(a, Vec3{4, 0, 0});
            zip_begin(b, Vec3{10, 0, 0});
            CHECK(std::fabs(a.over - b.over) < 1e-4f && std::fabs(quest::length(a.zip) - 10.0f) < 1e-4f,
                  "0.6.9 J: a grown zip, its allowance over the top: %.1f (one of 10: %.1f)", a.over, b.over);
        }

        // on the web: swinging through the bottom at 15 m/s, a zip of 8. It takes ~kZipBurst; the rope is as long after
        // (no reel); he is on the web all the while; he swings on faster and higher than without it
        struct Ride { float rope = 0, rope_after = 0, far = 0, top = -1e9f, v_burst = 0, span_after = 0; };
        auto ride = [&](float zip) {
            Ride o;
            Run r;
            r.at = {0, 0, 0};
            r.s.v = {15, 0, 0};
            r.in.hold[0] = {true, 1, Vec3{0, 0, 20}, Vec3{0, 0, 0}};
            r.step(1.0f / 72);
            o.rope = r.s.length[0];
            if (zip > 0) zip_begin(r.s, zip_boost(r.s.v, r.at + r.in.hold[0].hand, r.in.hold[0].anchor, up, ahead, zip));
            r.run(kZipBurst + 0.02f);
            o.v_burst = quest::length(r.s.v);
            o.rope_after = r.s.length[0];
            o.span_after = quest::length(r.in.hold[0].anchor - r.at);
            for (int i = 0; i < 72 * 5 && r.s.v.z >= -0.01f; i++) r.step(1.0f / 72), o.top = std::max(o.top, r.at.z);
            o.far = r.far;
            return o;
        };
        const Ride a = ride(0), b = ride(8);
        CHECK(b.v_burst > a.v_burst + 6.5f && b.v_burst < a.v_burst + 8.5f, "the zip comes on in its burst: %.1f m/s from %.1f",
              b.v_burst, a.v_burst);
        CHECK(std::fabs(b.rope_after - b.rope) < 0.3f && std::fabs(b.span_after - b.rope) < 0.3f,
              "no reel: the rope as long after the zip (%.2f of %.2f), he as far from where it sticks (%.2f)", b.rope_after, b.rope,
              b.span_after);
        CHECK(b.far < 0.15f, "on the web all the while, never past the rope (%.3f)", b.far);
        CHECK(b.top > a.top + 3.0f, "he swings on, higher for it: %.1f m from %.1f", b.top, a.top);
        printf("zip of 8 m/s at the bottom of a 20 m web at 15 m/s: %.1f m/s after its burst (%.1f without), the rope %.2f m "
               "(%.2f before), up to %.1f m (%.1f without)\n", b.v_burst, a.v_burst, b.rope_after, b.rope, b.top, a.top);
        // the 0.6.7 zip (12 m/s toward where it sticks) for comparison: the rope reeled in by metres (the grapple)
        {
            Run r;
            r.at = {0, 0, 0};
            r.s.v = {15, 0, 0};
            r.in.hold[0] = {true, 1, Vec3{0, 0, 20}, Vec3{0, 0, 0}};
            r.step(1.0f / 72);
            const float was = r.s.length[0];
            r.s.v = r.s.v + Vec3{0, 0, 12};
            r.run(0.4f);
            CHECK(r.s.length[0] < was - 1.5f, "(the 0.6.7 zip toward it reeled the rope in: %.1f m from %.1f)", r.s.length[0], was);
        }
        // at his top speed a zip still gives its burst, then eases back to the top speed
        {
            Run r;
            r.at = {0, 0, 0};
            r.s.v = {r.t.most, 0, 0};
            r.in.hold[0] = {true, 1, Vec3{0, 0, 40}, Vec3{0, 0, 0}};
            r.step(1.0f / 72);
            zip_begin(r.s, zip_boost(r.s.v, r.at, r.in.hold[0].anchor, up, ahead, 8));
            float most = 0;
            for (int i = 0; i < 20; i++) r.step(1.0f / 72), most = std::max(most, quest::length(r.s.v));
            CHECK(most > r.t.most + 6.0f, "at the top speed (%.0f) the zip is felt: %.1f m/s", r.t.most, most);
            r.in.hold[0].on = false;  // (let go: a plain throw on, the gravity only)
            r.s.v = Vec3{quest::length(r.s.v), 0, 0};
            r.at = {0, 0, 1000};
            r.run(4.0f);
            CHECK(r.s.over == 0, "and the extra fades away in a few seconds");
        }
        // both hands at once, or a zip on a zip: never past kZipOverMost over the top, never a jump of speed in one step
        {
            SwingState s;
            zip_begin(s, Vec3{10, 0, 0});
            zip_begin(s, Vec3{10, 0, 0});
            zip_begin(s, Vec3{30, 0, 0});
            CHECK(quest::length(s.zip) <= 2 * kZipOverMost + 0.01f && s.over <= kZipOverMost, "kept within bounds: %.1f, %.1f",
                  quest::length(s.zip), s.over);
            zip_begin(s, Vec3{NAN, 0, 0});
            CHECK(swing_detail::finite(s.zip), "nonsense in: ignored");
        }
        // felt: a crack as the line snaps taut, the speed rushing on, then gone into the swing's own pull
        CHECK(zip_feel(0.01f, 0.5f) == 1.0f, "the crack");
        CHECK(zip_feel(kZipCrack + 0.01f, 0.5f) < zip_feel(kZipCrack + kZipBurst - 0.01f, 0.5f), "the rush swells");
        CHECK(zip_feel(kZipCrack + kZipBurst - 0.01f, 1) > zip_feel(kZipCrack + kZipBurst - 0.01f, 0), "a bigger zip, felt more");
        CHECK(zip_feel(kZipFeelSeconds, 1) == 0 && zip_feel(-0.1f, 1) == 0 && zip_feel(NAN, 1) == 0, "and over");
        float most_felt = 0;
        for (float t = 0; t < 1; t += 0.005f) most_felt = std::max(most_felt, zip_feel(t, 1));
        CHECK(most_felt <= 1.0f, "never past full");
    }
    // the hand at the rope
    CHECK(rope_at_hand({0.1f, 0.4f, 0}, {0, 0, 0}, {0, 20, 0}) > 0.39f, "at it");
    CHECK(rope_at_hand({0.3f, 0.4f, 0}, {0, 0, 0}, {0, 20, 0}) < 0, "beside it");
    CHECK(rope_at_hand({0, -0.2f, 0}, {0, 0, 0}, {0, 20, 0}) < 0, "under the hand that holds it");
    CHECK(rope_at_hand({0, 2.5f, 0}, {0, 0, 0}, {0, 20, 0}) < 0, "out of reach");
    {  // the grip that takes it: a fresh press, never one left over from a wall or the phone
        WebGrip w;
        w.step(0, false);
        w.step(0.5f, false);
        CHECK(!w.pressed && !w.closed, "half closed");
        w.step(0.6f, false);
        CHECK(w.pressed && w.closed, "closed: the press");
        w.step(0.4f, false);
        CHECK(!w.pressed && w.closed, "held");
        w.step(0.3f, false);
        CHECK(!w.closed, "open");
        for (int i = 0; i < 5; i++) {
            w.step(1, true);
            CHECK(!w.pressed && !w.closed, "on a wall: for no web");
        }
        for (int i = 0; i < 5; i++) {
            w.step(1, false);
            CHECK(!w.pressed, "off the wall with the grip still closed: no press of his");
        }
        w.step(0.2f, false), w.step(1, false);
        CHECK(w.pressed, "opened and closed again: the press");
    }
    // 0.6.5 the options: weight and speed (1, 1 the 0.6.4 swing exactly)
    {
        for (bool boosted : {true, false}) {
            const SwingTuning a = swing_tuning(boosted), b = swing_tuning(boosted, 1, 1);
            CHECK(a.fall == b.fall && a.rise == b.rise && a.most == b.most && a.steer == b.steer && a.ground_turn == b.ground_turn,
                  "weight 1, speed 1: the 0.6.4 swing (%s)", boosted ? "Boosted" : "Real");
        }
        const SwingTuning heavy = swing_tuning(true, 1.5f, 1), light = swing_tuning(true, 0.7f, 1);
        CHECK(heavy.fall > 17 * 1.4f && light.fall < 17 * 0.8f, "weight: he falls harder %.1f, softer %.1f", heavy.fall, light.fall);
        const SwingTuning fast = swing_tuning(true, 1, 1.5f), slow = swing_tuning(true, 1, 0.7f);
        CHECK(fast.most > swing_tuning(true).most * 1.4f && fast.fall - fast.rise > 4 * 1.4f && slow.fall - slow.rise < 4 * 0.8f,
              "speed: a higher top speed, more gain each swing (%.1f, %.1f)", fast.most, fast.fall - fast.rise);
        const SwingTuning real = swing_tuning(false, 1.3f, 1.5f);
        CHECK(real.fall == real.rise, "Real stays real: no gain whatever the speed");
        const SwingTuning odd = swing_tuning(true, NAN, 99);
        CHECK(std::isfinite(odd.fall + odd.rise + odd.most) && odd.rise > 0, "nonsense in: a sane swing out");
        // a swing: heavier is faster through the bottom; speed: higher on the far side
        auto through = [&](float weight, float speed, float& over) {
            Run r;
            r.t = swing_tuning(true, weight, speed);
            r.at = {-18, 0, -8};
            r.in.hold[0] = {true, 1, Vec3{0.2f, 0, 1.8f}, hand};
            bool past = false;
            over = -1e9f;
            for (float u = 0; u < 8 && !(past && r.s.v.z < 0 && r.at.x > 3); u += 1.0f / 72) {
                r.step(1.0f / 72);
                if (r.at.x > 0) past = true, over = std::max(over, r.at.z);
            }
            return r.fast;
        };
        float o1, o2, o3;
        const float f1 = through(1, 1, o1), f2 = through(1.5f, 1, o2);
        through(1, 1.5f, o3);
        CHECK(f2 > f1 * 1.15f, "heavier: faster through the bottom, %.1f from %.1f m/s", f2, f1);
        CHECK(o3 > o1 + 0.5f, "more speed: higher on the far side, %.1f from %.1f", o3, o1);
    }
    // 0.6.5 web-zip strength
    CHECK(zip_speed(3, 1) == zip_speed(3), "zip strength 1: the 0.6.4 zip");
    CHECK(std::fabs(zip_speed(3, 1.5f) - 1.5f * zip_speed(3)) < 1e-4f && zip_speed(3, 0.5f) < zip_speed(3), "the zip times it");
    // 0.6.5 the launch off a web stuck to a wall: up past where it sticks, and on, far ("good and far")
    {
        const Vec3 up{0, 0, 1};
        struct Wall { Vec3 hand, anchor; const char* what; };
        const Wall walls[] = {{{0, 0, 1.2f}, {12, 0, 10}, "a wall 12 m off, stuck 10 m up"},
                              {{0, 0, 1.2f}, {2, 0, 24}, "straight up a tall wall"},
                              {{0, 0, 15}, {40, 5, 20}, "across the street from a roof"},
                              {{0, 0, 30}, {25, 0, 18}, "down to a lower roof"}};
        for (const Wall& w : walls) {
            const LaunchThrow t = launch_throw(w.hand, w.anchor, up, 2.0f, 1, 1);
            CHECK(std::fabs(quest::length(t.way) - 1) < 1e-4f && t.speed >= kLaunchLeast && t.speed <= kLaunchCap,
                  "%s: %.1f m/s", w.what, t.speed);
            // thrown, against kLaunchGravity: he rises over where it sticks, is over it as he comes to it, and goes on
            const float level = quest::length(Vec3{w.anchor.x - w.hand.x, w.anchor.y - w.hand.y, 0});
            Vec3 at = w.hand, v = t.way * t.speed;
            float top = at.z, there = -1e9f, flown = 0;
            for (int i = 0; i < 72 * 4; i++) {
                const float dt = 1.0f / 72;
                v.z -= kLaunchGravity * dt;
                at = at + v * dt;
                top = std::max(top, at.z);
                const float f = quest::length(Vec3{at.x - w.hand.x, at.y - w.hand.y, 0});
                if (f >= level && there < -1e8f) there = at.z;
                if (at.z < w.anchor.z - 2 && v.z < 0) break;
                flown = f;
            }
            CHECK(top > w.anchor.z + 2.0f, "%s: up over it, %.1f m over", w.what, top - w.anchor.z);
            CHECK(level < 3.0f || there > w.anchor.z + 1.0f, "%s: over it as he comes to it, %.1f m", w.what, there - w.anchor.z);
            CHECK(level < 3.0f || flown > level + 3.0f, "%s: and on past it, %.1f m of %.1f", w.what, flown, level);
        }
        const LaunchThrow a = launch_throw({0, 0, 1}, {12, 0, 10}, up, 2, 1, 1);
        const LaunchThrow b = launch_throw({0, 0, 1}, {12, 0, 10}, up, 2, 1.5f, 1);
        const LaunchThrow c = launch_throw({0, 0, 1}, {12, 0, 10}, up, 4.6f, 1, 1);
        const LaunchThrow d = launch_throw({0, 0, 1}, {12, 0, 10}, up, 2, 1, 1.5f);
        CHECK(b.speed > a.speed * 1.4f && c.speed > a.speed && d.speed > a.speed,
              "stronger zip, a harder pull, more weight: a harder launch (%.1f, %.1f, %.1f of %.1f)", b.speed, c.speed, d.speed, a.speed);
        CHECK(a.speed > zip_speed(10), "a launch is more than any zip: %.1f", a.speed);
        const LaunchThrow e = launch_throw({0, 0, 0}, {0, 0, 0}, up, 2, 1, 1);
        CHECK(e.speed > 0 && e.way.z == 1, "at it already: straight up");
        // its let-go: not while the pull itself draws him back, then as he passes it
        Launch l;
        l.begin(0);
        CHECK(!l.step(14.0f, 0.02) && !l.step(14.2f, 0.05) && !l.step(14.6f, 0.08), "the pull's first moment: held");
        bool let = false;
        double t = 0.1;
        float span = 14;
        for (; t < 1.5 && !(let = l.step(span, t)); t += 1.0 / 72) span = std::fabs(14.0f - 18.0f * static_cast<float>(t)) + 3.5f;
        CHECK(let && std::fabs(t - 14.0 / 18.0) < 0.12, "let go as he passes it: %.2f s (span %.1f)", t, span);
        Launch near;
        near.begin(0);
        CHECK(near.step(2.5f, 0.01), "within 3 m of it: let go");
        Launch late;
        late.begin(0);
        CHECK(!late.step(20, 0.5) && late.step(20, kLaunchSeconds + 0.01), "and never held past kLaunchSeconds");
    }
    // 0.6.11 the zip where he looks: the throw is his look (several looks), at a proper zip's speed at least, faster than he went
    {
        const Vec3 up{0, 0, 1};
        const float most = swing_tuning(true, 1, 1).most;
        const Vec3 went[] = {{0, 0, 0}, {18, 0, -6}, {0, 22, 4}, {30, 0, 0}, {-20, 5, -8}};
        for (const Vec3& v : went) {
            for (float yaw = 0; yaw < 6.28f; yaw += 0.7854f) {
                for (float pitch : {-35.0f, 0.0f, 25.0f, 60.0f, 89.0f}) {
                    const float e = pitch / 57.29578f;
                    const Vec3 look{std::cos(e) * std::cos(yaw), std::cos(e) * std::sin(yaw), std::sin(e)};
                    const Vec3 to = look_throw(v, look, up, 3.4f, 1, most, NAN, false, {});
                    const float l = quest::length(to), along = swing_detail::dot(to, look);
                    CHECK(l > 1 && along > 0.9999f * l, "thrown the way he looks (yaw %.1f, %.0f up): %.3f of %.3f", yaw, pitch, along, l);
                    CHECK(along >= kLookLeast - 0.01f && along >= zip_speed(3.4f, 1), "at a zip's speed at least: %.1f", along);
                    CHECK(along > swing_detail::dot(v, look) + 5, "faster that way than he went: %.1f of %.1f", along, swing_detail::dot(v, look));
                    if (swing_detail::dot(v, look) >= 0) CHECK(l > quest::length(v) + 2, "and faster in all: %.1f of %.1f", l, quest::length(v));
                }
            }
        }
        const Vec3 ahead{1, 0, 0};
        const float soft = look_throw({15, 0, 0}, ahead, up, 3, 1, most, NAN, false, {}).x;
        const float hard = look_throw({15, 0, 0}, ahead, up, 7, 1, most, NAN, false, {}).x;
        const float strong = look_throw({15, 0, 0}, ahead, up, 3, 1.5f, most, NAN, false, {}).x;
        CHECK(hard > soft + 2 && strong > soft + 2, "a harder yank, a stronger option: faster (%.1f, %.1f of %.1f)", hard, strong, soft);
        CHECK(quest::length(look_throw({most, 0, 0}, ahead, up, 12, 1, most, NAN, false, {})) <= most + kZipOverMost + 0.01f, "capped as the zips");
        CHECK(quest::length(look_throw({most, 0, 0}, ahead, up, 12, 2, most, NAN, false, {})) <= most + 2 * kZipOverMost + 0.01f, "1.0.1 (item 64): the cap grows with the option");
        // never into the street, nor into the wall he is at
        for (float h : {0.5f, 2.0f, 6.0f, 12.0f}) {
            const Vec3 to = look_throw({10, 0, -5}, {0, 0, -1}, up, 4, 1, most, h, false, {});
            CHECK(-to.z * kLookFallSeconds <= std::max(0.0f, h - kLookClear) + 0.01f && to.x > 3,
                  "looking straight down %.1f m over the street: along it, %.1f down, %.1f on", h, -to.z, to.x);
        }
        const Vec3 level = look_throw({10, 0, -5}, {0.94f, 0, 0.342f}, up, 4, 1, most, 0.6f, false, {});
        CHECK(level.z > 5, "looking up near the street is up: %.1f", level.z);
        const Vec3 out{-1, 0, 0};
        CHECK(quest::length(look_throw({0, 0, 5}, {1, 0, 0}, up, 4, 1, most, NAN, true, out)) == 0, "into the wall he is at: none");
        const Vec3 slide = look_throw({0, 0, 5}, {0.7071f, 0.7071f, 0}, up, 4, 1, most, NAN, true, out);
        CHECK(slide.x > -0.01f && slide.x < 0.01f && slide.y > kLookLeast - 0.01f, "along it: %.1f, %.1f", slide.x, slide.y);
        CHECK(quest::length(look_throw({0, 0, 5}, {-1, 0, 0}, up, 4, 1, most, NAN, true, out)) > 15, "away from it: thrown");
        CHECK(quest::length(look_throw({NAN, 0, 0}, ahead, up, 4, 1, most, NAN, false, {})) == 0, "not a number: none");
    }
    // ... trigger, then the grip of the same hand
    {
        LookGrip g;
        double t = 0;
        bool with = false;
        const auto run = [&](float grip, bool other, bool web, double shot, float sec) {
            for (float u = 0; u < sec; u += 1.0f / 72) t += 1.0 / 72, with = g.step(grip, other, web, shot, t);
        };
        run(0, false, true, 0, 0.5f);
        CHECK(!with, "the trigger alone: the present zip");
        run(0.9f, false, true, 0, 0.03f);
        CHECK(with, "then the grip: where he looks");
        run(0, false, true, 0, 0.05f);
        CHECK(with, "let go a few frames before the yank is one: still");
        run(0, false, true, 0, 0.2f);
        CHECK(!with, "let go: the present zip again");
        LookGrip f;
        g = f;
        t = 10;
        run(0.9f, false, false, 0, 0.5f);
        const double shot = t;
        run(0.9f, false, true, shot, 1.0f);
        CHECK(!with, "a fist closed before the trigger does not count");
        run(0.1f, false, true, shot, 0.1f), run(0.9f, false, true, shot, 0.1f);
        CHECK(with, "opened and squeezed again it does");
        run(0.9f, false, false, shot, 0.1f);
        CHECK(!with, "no web of that hand's own: none");
        g = f;
        run(0.9f, false, false, 0, 0.05f);
        run(0.9f, false, true, t, 0.1f);
        CHECK(with, "both pressed as one (a few frames apart) count");
        g = f;
        run(0.9f, true, true, 0, 0.3f);
        CHECK(!with, "a hand that holds the phone or a wall: none");
    }
    // ... the yank: as strong as the zip's, of a hand with both (or both hands as one); none of the near misses
    {
        // `speed` each hand's peak pull, over `sec` (half a sine), `own` its own share of it; hands by `with`
        const auto yank = [](float l, float r, float sec, bool wl, bool wr, bool shared, float straight = 1, float own = 1,
                             double from = -1e30, float late = 0, float dt = 1.0f / 72) {
            LookYank y;
            int n = 0;
            for (float u = 0; u < 0.8f; u += dt) {
                YankMove m[2];
                for (int h = 0; h < 2; h++) {
                    const float w = u - 0.1f - (h == 1 ? late : 0.0f);
                    const float v = w > 0 && w < sec ? (h == 0 ? l : r) * std::sin(3.14159f * w / sec) : 0.0f;
                    m[h] = YankMove{v, std::fabs(v) / straight, v * own};
                }
                const bool with[2] = {wl && n == 0, wr && n == 0};  // (look_zip lets every web go with it: one a web)
                const double f[2] = {from, from};
                n += y.step(m, with, shared, f, 5.0 + u, dt) > 0;
            }
            return n;
        };
        for (float dt : {1.0f / 72, 1.0f / 36}) {
            CHECK(yank(4.5f, 0, 0.18f, true, false, false, 1, 1, -1e30, 0, dt) == 1, "a yank of the hand with trigger and grip: once (dt %.3f)", dt);
            CHECK(yank(3.0f, 3.0f, 0.2f, true, true, false, 1, 1, -1e30, 0.03f, dt) == 1, "both hands as one: once (dt %.3f)", dt);
        }
        CHECK(yank(4.5f, 4.5f, 0.18f, true, true, true) == 1, "both hands on one web, yanked as one: once");
        // 1.0.1 (the owner: "if u zip using just one hand, then just one web zips"): the hands its lines fly from
        const auto by = [](float l, float r, float sec, bool wl, bool wr, float late = 0) {
            LookYank y;
            int n = 0, got = 0;
            for (float u = 0; u < 0.8f; u += 1.0f / 72) {
                YankMove m[2];
                for (int h = 0; h < 2; h++) {
                    const float w = u - 0.1f - (h == 1 ? late : 0.0f);
                    const float v = w > 0 && w < sec ? (h == 0 ? l : r) * std::sin(3.14159f * w / sec) : 0.0f;
                    m[h] = YankMove{v, std::fabs(v), v};
                }
                const bool with[2] = {wl && n == 0, wr && n == 0};
                const double f[2] = {-1e30, -1e30};
                if (y.step(m, with, false, f, 5.0 + u, 1.0f / 72) > 0) {
                    n++;
                    got = (y.by[0] ? 1 : 0) | (y.by[1] ? 2 : 0);
                }
            }
            return n == 1 ? got : -1;
        };
        CHECK(by(4.5f, 0, 0.18f, true, false) == 1, "a zip by the left hand alone: its line alone (%d)", by(4.5f, 0, 0.18f, true, false));
        CHECK(by(0, 4.5f, 0.18f, false, true) == 2, "a zip by the right hand alone: its line alone (%d)", by(0, 4.5f, 0.18f, false, true));
        CHECK(by(4.5f, 1.0f, 0.18f, true, true) == 1, "both with trigger and grip, the left yanked: the left's line (%d)",
              by(4.5f, 1.0f, 0.18f, true, true));
        CHECK(by(3.0f, 3.0f, 0.2f, true, true, 0.03f) == 3, "both hands as one: both lines (%d)", by(3.0f, 3.0f, 0.2f, true, true, 0.03f));
        CHECK(yank(0, 5, 0.18f, true, false, false) == 0, "the other hand's, with no grip and trigger of its own: none");
        CHECK(yank(5, 5, 0.18f, false, false, false) == 0, "no hand with both: none");
        CHECK(yank(2.2f, 2.2f, 0.5f, true, true, false) == 0, "arms moved gently: none");
        CHECK(yank(2.9f, 0, 0.3f, true, false, false) == 0, "one hand under a yank: none");
        CHECK(yank(5, 0, 0.18f, true, false, true) == 0, "one hand of two on one web (a climb): none");
        CHECK(yank(2.5f, 2.5f, 0.4f, true, false, true) == 0, "a heave with both on one web: none");
        CHECK(yank(-5, -5, 0.18f, true, true, false) == 0, "a punch, arms thrown out: none");
        CHECK(yank(4, 0, 0.18f, true, false, false, 0.5f) == 0, "a hand moved across: none");
        CHECK(yank(4, 0, 0.18f, true, false, false, 1, 0.3f) == 0, "the head's move, not the hand's: none");
        CHECK(yank(4.5f, 0, 0.18f, true, false, false, 1, 1, 5.2) == 0, "a pull begun as the web catches: none");
        const Vec3 chest{0, 1.3f, 0}, look{0, 0, -1};
        CHECK(swing_detail::dot(look_pull_way({0.2f, 1.3f, -0.5f}, chest, look), {0, 0, 1}) > 0.9f, "in to him, against his look");
        CHECK(look_pull_way({0.2f, 1.9f, -0.3f}, chest, look).y < -0.3f, "from over his head: down and in");
        CHECK(quest::length(look_pull_way({0, 1.3f, 0.3f}, chest, look)) < 0.01f, "a hand behind him: no pull");
    }
    // 1.0.1 (item 56, the owner: "if you are using two hands, you actually get a bigger speed boost than just one hand ... right
    // now ... it'll be the exact same boost"): a web in each hand, a hard yank (boost_speed(8): 13.5 m/s) by one hand, by both
    // together (zip_begin `together`, the two summed as take_boost gives them, or the second a few frames after the first),
    // and by the second hand 0.3 s later (not together: as 1.0.0). One hand: 1.0.0's numbers exactly (j82/tree_joined).
    {
        const Vec3 up{0, 0, 1}, ahead{1, 0, 0};
        auto two_webs = [&](float v0) {
            Run r;
            r.at = {0, 0, 0};
            r.s.v = {v0, 0, 0};
            r.in.hold[0] = {true, 1, Vec3{0.5f, 3, 20}, Vec3{0.3f, 0.2f, 1.2f}};
            r.in.hold[1] = {true, 2, Vec3{0.5f, -3, 20}, Vec3{0.3f, -0.2f, 1.2f}};
            r.step(1.0f / 72);
            r.fast = 0;
            return r;
        };
        auto zip_of = [&](const Run& r, int h, float size) {
            return zip_boost(r.s.v, r.at + r.in.hold[h].hand, r.in.hold[h].anchor, up, ahead, size);
        };
        auto same = [](float a, float b) { return std::fabs(a - b) <= 1e-4f * std::max(1.0f, std::fabs(b)); };
        const float hard = boost_speed(8.0f, 1);
        const float speeds[3] = {10, 30, 45};
        // 1.0.0 (tree_joined, the same build): first step, fastest, after 0.4 s, the extra past the top, the rope; and a second
        // hand 0.3 s after the first: fastest, after, the extra
        const float gold[3][5] = {{18.599890f, 23.335852f, 22.214018f, 10.944412f, 19.008419f},
                                  {38.589203f, 43.097336f, 40.970413f, 10.944412f, 19.008419f},
                                  {53.573547f, 56.996777f, 54.213760f, 10.944412f, 19.008419f}};
        const float late[3][3] = {{35.353901f, 32.870075f, 10.999969f},
                                  {53.903862f, 50.290085f, 10.999969f},
                                  {56.996803f, 52.978245f, 10.999969f}};
        for (int i = 0; i < 3; i++) {
            const float v0 = speeds[i];
            Run none = two_webs(v0);
            none.run(0.4f);
            // one hand: exactly as 1.0.0
            Run one = two_webs(v0);
            zip_begin(one.s, zip_of(one, 0, hard));
            one.step(1.0f / 72);
            const float first = quest::length(one.s.v);
            one.run(0.4f);
            CHECK(same(first, gold[i][0]) && same(one.fast, gold[i][1]) && same(quest::length(one.s.v), gold[i][2]) &&
                  same(one.s.over, gold[i][3]) && same(one.s.length[0], gold[i][4]),
                  "one hand at %.0f m/s: as 1.0.0 (%.6f %.6f %.6f %.6f %.6f)", v0, first, one.fast, quest::length(one.s.v),
                  one.s.over, one.s.length[0]);
            // the second hand 0.3 s later: not together, exactly as 1.0.0
            Run slow = two_webs(v0);
            zip_begin(slow.s, zip_of(slow, 0, hard));
            slow.run(0.3f);
            zip_begin(slow.s, zip_of(slow, 1, hard));
            slow.run(0.4f);
            CHECK(same(slow.fast, late[i][0]) && same(quest::length(slow.s.v), late[i][1]) && same(slow.s.over, late[i][2]),
                  "a second hand 0.3 s later at %.0f m/s: as 1.0.0 (%.6f %.6f %.6f)", v0, slow.fast, quest::length(slow.s.v),
                  slow.s.over);
            // the biggest one-step jump a one-hand zip has (its hardest: zip_strength 2, 27 m/s, at 10 m/s: no cap clips it)
            float jump_one = 0;
            {
                Run h = two_webs(10);
                zip_begin(h.s, zip_of(h, 0, 2 * hard));
                float was = quest::length(h.s.v);
                for (int k = 0; k < 29; k++) {
                    h.step(1.0f / 72);
                    jump_one = std::max(jump_one, quest::length(h.s.v) - was), was = quest::length(h.s.v);
                }
            }
            // both hands together: summed (one game step) and a few frames apart; each step watched
            for (int apart : {0, 5}) {
                Run two = two_webs(v0);
                const float rope[2] = {two.s.length[0], two.s.length[1]};
                if (apart == 0) zip_begin(two.s, zip_of(two, 0, hard) + zip_of(two, 1, hard), true);
                else zip_begin(two.s, zip_of(two, 0, hard));
                float was = quest::length(two.s.v), jump = 0, top = 0;
                for (int k = 0; k < 29; k++) {  // (0.4 s)
                    if (apart > 0 && k == apart) zip_begin(two.s, zip_of(two, 1, hard), true);
                    two.step(1.0f / 72);
                    const float now_v = quest::length(two.s.v);
                    jump = std::max(jump, now_v - was), top = std::max(top, now_v), was = now_v;
                }
                const float extra_one = one.fast - none.fast, extra_two = top - none.fast;
                CHECK(extra_two >= 1.5f * extra_one, "both hands together at %.0f m/s (%s): clearly bigger: +%.1f m/s, one hand +%.1f",
                      v0, apart ? "5 frames apart" : "at once", extra_two, extra_one);
                CHECK(top <= two.t.most + kZipOverTogether + 0.01f, "... and bounded: %.1f m/s (most %.0f + %.0f)", top, two.t.most,
                      kZipOverTogether);
                CHECK(jump <= std::max(jump_one, 1.0f) + 0.5f, "... never a jump in one step: %.1f m/s (one hand's hardest %.1f)", jump,
                      jump_one);
                CHECK(std::fabs(two.s.length[0] - rope[0]) < 0.3f && std::fabs(two.s.length[1] - rope[1]) < 0.3f && two.far < 0.15f,
                      "... and no reel: the ropes %.2f/%.2f m (from %.2f/%.2f), never past them (%.3f)", two.s.length[0],
                      two.s.length[1], rope[0], rope[1], two.far);
                if (apart == 0) {
                    printf("item 56 at %.0f m/s: one hand +%.1f m/s, both hands together +%.1f (top %.1f), the second 0.3 s later "
                           "+%.1f (as 1.0.0)\n", v0, extra_one, extra_two, top, slow.fast - none.fast);
                }
            }
        }
        // the caps: two-hand zips piled up stay within kZipOverTogether past the top, twice that in all; nonsense ignored
        {
            SwingState s;
            zip_begin(s, Vec3{30, 0, 0}, true);
            zip_begin(s, Vec3{30, 0, 0}, true);
            zip_begin(s, Vec3{0, 30, 0}, true);
            CHECK(quest::length(s.zip) <= 2 * kZipOverTogether + 0.01f && s.over <= kZipOverTogether && s.kick <= quest::length(s.zip),
                  "two hands kept within bounds: %.1f, %.1f", quest::length(s.zip), s.over);
            zip_begin(s, Vec3{NAN, 0, 0}, true);
            CHECK(swing_detail::finite(s.zip), "two hands: nonsense in: ignored");
            // zip_strength 2: one hand's zip is the one-hand cap already (24); both together still clearly more, kick bounded
            SwingState a, b;
            zip_begin(a, Vec3{27, 0, 0});
            zip_begin(b, Vec3{54, 0, 0}, true);
            CHECK(quest::length(b.zip) >= 1.5f * quest::length(a.zip) && b.kick <= kZipKick * kZipKickTogether + 1e-3f,
                  "zip_strength 2: both %.1f m/s (kick %.1f), one %.1f (kick %.1f)", quest::length(b.zip), b.kick,
                  quest::length(a.zip), a.kick);
        }
        // same-hand growth (ZipGrow: zip_begin without `together`) is never a second hand: one hand's bounds, as 1.0.0 ...
        {
            SwingState s;
            zip_begin(s, Vec3{13.5f, 0, 0});
            zip_begin(s, Vec3{6.75f, 0, 0});
            zip_begin(s, Vec3{6.75f, 0, 0});
            CHECK(same(quest::length(s.zip), 24.0f) && same(s.over, 12.0f), "a zip growing with its pull: one hand's bounds (%.1f, %.1f)",
                  quest::length(s.zip), s.over);
            // ... and growing on a two-hand zip never cuts it back
            SwingState t;
            zip_begin(t, Vec3{13.5f, 0, 0});
            zip_begin(t, Vec3{13.5f, 0, 0}, true);
            const float had = quest::length(t.zip), over = t.over;
            zip_begin(t, Vec3{3, 0, 0});
            CHECK(t.over >= over && quest::length(t.zip) >= had && quest::length(t.zip) <= 2 * kZipOverTogether + 0.01f,
                  "growth on a two-hand zip: kept (%.1f >= %.1f, %.1f >= %.1f)", t.over, over, quest::length(t.zip), had);
        }
        // the second hand's yank: the two-hand thresholds catch a slightly softer arm; its own never do; a gentle one neither
        {
            auto pull = [](float back, float least_travel, float least_peak) {
                Yank y;
                double now = 5;
                float got = 0;
                for (int i = 0; i < 12; i++, now += 1.0 / 72) {
                    got = std::max(got, y.step(YankMove{back, back, back}, now, 1.0f / 72, 1, -1e30, least_travel, least_peak));
                }
                return got;
            };
            CHECK(pull(2.6f, kYankTravel, kYankSpeed) == 0 && pull(2.6f, kYankTogetherTravel, kYankTogetherSpeed) > 0,
                  "a second arm at 2.6 m/s: caught with the other's zip, not alone");
            CHECK(pull(2.0f, kYankTogetherTravel, kYankTogetherSpeed) == 0, "a gentle second arm (2.0 m/s): none");
            CHECK(kYankTogetherSpeed == kLookBothSpeed && kYankTogetherTravel == kLookBothTravel,
                  "the two-hand thresholds are the zip-where-he-looks' both-hands-as-one");
        }
        // the zip where he looks: one hand as 1.0.0; both hands as one bigger, bounded (and under swing_drive_look's 100 m/s)
        {
            const float had_of[3] = {0, 20, 45}, gold_look[3] = {18.0f, 31.069445f, 56.069443f}, gold_hard[3] = {36.0f, 47.0f, 72.0f};
            for (int i = 0; i < 3; i++) {
                const Vec3 v{had_of[i], 0, 0}, look{1, 0, 0};
                const float one = quest::length(look_throw(v, look, up, 4.0f, 1, 45, 30, false, Vec3{0, 0, 0}));
                const float one_hard = quest::length(look_throw(v, look, up, 8.0f, 2, 72, 30, false, Vec3{0, 0, 0}));
                const float both = quest::length(look_throw(v, look, up, 4.0f, 1, 45, 30, false, Vec3{0, 0, 0}, true));
                CHECK(same(one, gold_look[i]) && same(one_hard, gold_hard[i]), "the look zip by one hand at %.0f m/s: as 1.0.0 "
                      "(%.6f, %.6f)", had_of[i], one, one_hard);
                CHECK(both - had_of[i] >= 1.4f * (one - had_of[i]) && both <= 45 + kZipOverTogether + 0.01f,
                      "the look zip by both hands at %.0f m/s: %.1f m/s, one hand %.1f", had_of[i], both, one);
            }
            const float top = quest::length(look_throw(Vec3{72, 0, 0}, Vec3{1, 0, 0}, up, 8.0f, 2, 72, 30, false, Vec3{0, 0, 0}, true));
            CHECK(top <= kKeepMost + 0.01f, "both hands at the fastest swing speed, twice the yank: %.1f m/s, held to what the city bears", top);
        }
    }
    {  // 1.0.1 (move87): the stick that steers a swing: the move stick, the right one for the left-handed, none of the phone's hand
        quest::Controls c;
        c.left_x = 0.6f, c.left_y = 0.8f, c.right_x = -1.0f, c.right_y = 0.1f;
        float x = 9, y = 9;
        swing_stick(c, false, -1, x, y);
        CHECK(x == 0.6f && y == 0.8f, "right-handed: the left stick steers (%.1f %.1f)", x, y);
        swing_stick(c, true, -1, x, y);
        CHECK(x == -1.0f && y == 0.1f, "left-handed: the right stick steers (%.1f %.1f)", x, y);
        swing_stick(c, false, 0, x, y);
        CHECK(x == 0 && y == 0, "the phone in the hand of the move stick: none");
        swing_stick(c, false, 1, x, y);
        CHECK(x == 0.6f && y == 0.8f, "the phone in the other hand: as ever");
        swing_stick(c, true, 1, x, y);
        CHECK(x == 0 && y == 0, "left-handed, the phone in the right hand: none");
    }
    {  // 1.0.1 (rev_move, item 59): a snap turn or a flip on a web carries the hand round his head: no pull of his arm on the web
        const auto about = [](const Vec3& v, float a) {
            return Vec3{v.x * std::cos(a) - v.y * std::sin(a), v.x * std::sin(a) + v.y * std::cos(a), v.z};
        };
        const SwingTuning t = swing_tuning(true, 1, 1);
        const float dt = 1.0f / 36.0f;
        float arm = 0;  // how far the arm itself moves him, the most of these
        for (const float deg : {30.0f, 45.0f, 90.0f, -45.0f, -90.0f}) {
            for (const float off : {-24.0f, -14.0f, 0.0f, 18.0f, 28.0f}) {  // (a web ahead, off to the left and to the right)
                Vec3 v[3], p[3];
                for (int k = 0; k < 3; k++) {  // 0 no turn, 1 a turn told as one, 2 the same by the arm itself (his own pull stays)
                    SwingState s;
                    s.v = {0, 26, -6};
                    p[k] = {0, 0, 30};
                    SwingIn in;
                    in.hold[0].on = true, in.hold[0].id = 1, in.hold[0].anchor = {off, 22, 40};
                    const Vec3 was{0.25f, 0.42f, 1.55f}, is = about(was, deg / 57.29578f);
                    for (int i = 0; i < 24; i++) {
                        in.hold[0].hand = k > 0 && i >= 15 ? is : was;
                        if (k == 1 && i >= 15) in.hold[0].turned = is - was;
                        swing_step(s, p[k], in, t, dt);
                        p[k] = p[k] + s.move * dt;
                    }
                    v[k] = s.v;
                }
                CHECK(quest::length(v[1] - v[0]) < 0.01f && quest::length(p[1] - p[0]) < 0.01f,
                      "a %.0f degree snap turn on a web %.0f m aside: his speed off by %.2f m/s, his place by %.2f m", deg, off,
                      quest::length(v[1] - v[0]), quest::length(p[1] - p[0]));
                arm = std::max(arm, quest::length(p[2] - p[0]));
            }
        }
        CHECK(arm > 0.25f, "the same way by the arm itself still pulls him: %.2f m at most", arm);
    }
    printf("swing_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
