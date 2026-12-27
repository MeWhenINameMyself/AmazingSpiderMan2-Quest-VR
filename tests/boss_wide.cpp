// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 60): random players against the boss fights of boss_test.cpp (work of a review; no part of the suite). Build as tools/test_boss.py does, with
// -O2, this file in boss_test.cpp's place; then boss_wide.exe electro|aleksei <players> [first seed] [v: tell]
#define main boss_main
#include "boss_test.cpp"
#undef main
#include <random>
#include <string>
#include <vector>
struct Rnd { std::mt19937 g; explicit Rnd(unsigned s) : g(s * 7919u + 13u) {} double u(double a, double b) { return std::uniform_real_distribution<double>(a, b)(g); }
    int i(int a, int b) { return std::uniform_int_distribution<int>(a, b)(g); } bool p(double q) { return u(0, 1) < q; } };
struct HandPlay {  // one hand's trigger and fist, a state machine on the play's own clock
    bool down = false; double until = 0; double punch_at = -1; bool fresh = false; double down_at = -1, up_at = -10; int webs_at = 0;
};
static const char* ks(bool b) { return b ? "yes" : "no"; }
int electro_wide(int n, int from, bool talk) {
    int won = 0, r1_wrong = 0, not_his = 0; long pulls = 0, webs = 0, missed = 0; double most_rest = 0;
    for (int seed = from; seed < from + n; seed++) {
        Rnd r(static_cast<unsigned>(seed));
        const int fpss[] = {36, 45, 60, 72, 90, 120};
        Way w{r.p(0.7), r.p(0.3), r.p(0.93), fpss[r.i(0, 5)], r.p(0.25) ? r.i(0, 1) : -1, 0};
        Session s(w);
        const Vec3 home[2] = {s.at[0], s.at[1]};
        s.mem.w(kPlayer + 0x4ac, 1);
        Electro& e = s.e;
        e.to_bind = r.i(3, 10), e.bind_s = r.u(3.0, 9), e.stop_s = r.u(0.2, 0.7), e.shoot_s = r.u(0.2, 0.6), e.run_shoot_s = r.u(0.25, 0.6), e.blow_s = r.u(1.0, 2.0), e.most_b = r.u(0.15, 0.5);
        const double dmin = r.u(0.05, 0.12), dmax = dmin + r.u(0.05, 0.8), gmin = r.u(0.07, 0.15), gmax = gmin + r.u(0.05, 0.6), react = r.u(0.1, 1.0);
        const double tap = r.u(0.05, 0.09), rest = r.u(0.05, 0.09);
        const int how = r.i(0, 2);  // at the sign: pulls, blows, either
        const double p_event = r.u(0.0, 0.10);  // ... a second
        double asleep[2] = {-1, -1}, still = -1, pause = -1, sign_at = -1; int losses = 0;
        HandPlay h[2]; int f2 = 0; double sign_seen = 0, rest_sum = 0; int r1_was = 0; bool sign_ever = false;
        const double t0 = s.now;
        std::vector<std::string> log;
        double quiet_from = s.now;  // nothing but the fight since (no sign, gauge, pause, sleep)
        while (s.now - s.lag - t0 < 240 && e.stage < 3) {
            const double t = s.now;
            const double sec = 1.0 / w.fps;
            const bool attack = e.st == Electro::kAttack;
            if (e.sign && sign_at < 0) sign_at = t;
            if (!e.sign) sign_at = -1;
            sign_ever = e.sign || (sign_ever && t - quiet_from < 0.5);
            if (e.sign || attack || s.paused || e.widget != 0) quiet_from = t;
            // what happens to him
            if (r.p(p_event * sec)) { const int x = r.i(0, 1); asleep[x] = t + r.u(0.5, 6); if (talk) std::printf("  %.2f hand %d asleep\n", t - t0, x); }
            if (r.p(p_event * sec)) { s.hitch = r.u(0.05, 0.6); if (talk) std::printf("  %.2f hitch %.2f\n", t - t0, s.hitch); }
            if (r.p(p_event * 0.5 * sec) && pause < 0) { pause = t + r.u(0.5, 15); s.paused = true; if (talk) std::printf("  %.2f pause\n", t - t0); }
            if (r.p(p_event * 0.3 * sec)) { const double d = r.u(1, 60); s.now += d, s.lag += d; if (pause > 0) pause += d; for (int k = 0; k < 2; k++) if (asleep[k] > 0) asleep[k] += d, h[k].until += d; quiet_from = s.now; if (talk) std::printf("  %.2f Quest menu %.0f s\n", t - t0, d); }
            if (r.p(0.05 * sec)) still = t + r.u(0.3, 3);
            if (r.p(p_event * 0.2 * sec) && losses < 2 && !s.paused) {  // lost: as it is, all of it left standing; the retry screen; again
                losses++;
                if (talk) std::printf("  %.2f lost (sign %d, gauge %d)\n", t - t0, e.sign, e.widget);
                s.mem.w(kPlayer + 0x30c, 0), e.sign = false, e.stuck = true;
                s.trig(0) = s.trig(1) = 0, s.paused = true, s.run(4), s.paused = false;
                e.stage = 0, e.balls = 0, e.bound_until = -1, e.go(Electro::kIdle, s.now - s.lag), quiet_from = s.now;
                continue;
            }
            if (pause > 0 && t > pause) pause = -1, s.paused = false, quiet_from = t;
            for (int k = 0; k < 2; k++) { s.seen[k] = !(asleep[k] > t); if (!s.seen[k]) s.trig(k) = 0, h[k].down = false, h[k].fresh = false, h[k].until = std::max(h[k].until, t + 0.3), h[k].punch_at = -1, s.at[k] = home[k]; }
            if (t < still) s.stick(0, 0); else s.stick(static_cast<float>(0.9 * std::cos(t)), static_cast<float>(0.9 * std::sin(t)));
            const bool at_sign = e.sign && t - sign_at > react;
            const bool blows = s.w.gestures && (attack || at_sign) && (how == 1 || (how == 2 && f2 % 400 < 200));
            f2++;
            if (!w.gestures) {  // the buttons alone: B, the turn stick's click, X, on the first hand's beat
                bool& click = w.left ? s.c.left_click : s.c.right_click; bool& bb = w.left ? s.c.y : s.c.b; bool& bx = w.left ? s.c.a : s.c.x;
                if (t >= h[0].until) h[0].down = !h[0].down, h[0].until = t + (attack ? (h[0].down ? tap : rest) : at_sign ? (h[0].down ? r.u(0.08, 2.5) : 0.2) : h[0].down ? r.u(dmin, std::min(dmax, 0.3)) : r.u(gmin, gmax));
                click = bb = bx = false;
                if (attack) bx = h[0].down; else if (at_sign) click = h[0].down; else bb = h[0].down;
            }
            for (int k = 0; k < 2 && w.gestures; k++) {
                if ((w.hand >= 0 && w.hand != k) || !s.seen[k]) continue;
                float& grip = k == 0 ? s.c.left_grip : s.c.right_grip;
                if (blows) {
                    s.trig(k) = 0, h[k].down = false, h[k].fresh = false, h[k].until = t + 0.15, grip = 1;
                    if (h[k].punch_at < 0) h[k].punch_at = t + (k ? 0.15 : 0.0);
                    const double q = t - h[k].punch_at, out = 0.10, back = 0.18;
                    const double a = q < 0 ? 0 : q < out ? q / out : q < out + back ? 1 - (q - out) / back : 0;
                    s.at[k] = home[k] + Vec3{0, 0.04f, -0.32f} * static_cast<float>(a);
                    if (q > 0.32) h[k].punch_at = t;
                    continue;
                }
                grip = 0, h[k].punch_at = -1, s.at[k] = home[k];
                if (t >= h[k].until) {
                    if (h[k].down) {  // let go: did it do its web?
                        const bool counts = h[k].fresh && t - h[k].down_at >= 0.05 && s.now - quiet_from > (t - h[k].down_at) + 0.4;
                        if (counts) { pulls++; if (s.web_of[k] > h[k].webs_at) webs++; else { missed++; if (talk) std::printf("  %.2f hand %d: a pull of %.3f s, up %.3f before: no web\n", t - t0, k, t - h[k].down_at, h[k].down_at - h[k].up_at); } }
                        h[k].up_at = t;
                    }
                    h[k].down = !h[k].down;
                    if (h[k].down) h[k].down_at = t, h[k].webs_at = s.web_of[k], h[k].fresh = !s.paused && w.gestures;
                    h[k].until = t + (h[k].down ? (attack ? tap : r.u(dmin, dmax)) : (attack ? rest : r.u(gmin, gmax)));
                }
                s.trig(k) = h[k].down ? 1.0f : 0.0f;
            }
            const int r1 = s.r1;
            const bool any_sign = s.mem.read().boss_target;
            s.frame();
            if (s.r1 > r1 && !any_sign && !sign_ever && t - quiet_from > 2.0) r1_wrong++;
            const bool rests = t >= still && !s.paused && std::hypot(s.v[3], s.v[4]) < 0.3;
            if (e.sign) rest_sum += rests ? sec : 0; else rest_sum = 0;
            most_rest = std::max(most_rest, rest_sum);
        }
        s.seen[0] = s.seen[1] = true, s.paused = false, s.trig(0) = s.trig(1) = 0, s.c.left_grip = s.c.right_grip = 0, s.at[0] = home[0], s.at[1] = home[1];
        const bool ok = e.stage == 3;
        won += ok;
        char why[120] = "";
        e.go(Electro::kOff, s.now - s.lag), e.balls = -100000, s.mem.sign(false), s.mem.w(kPlayer + 0x30c, 0), e.widget = 0;
        s.run(1);
        const bool his = w.gestures ? all_his(s, why) : true;
        not_his += !his;
        if (!ok || !his)
            std::printf("%s seed %d: %s %s gestures %s %d fps hand %d; bind %d for %.1f s, tap<=%.2f, blow %.2f, pulls %.2f-%.2f up %.2f-%.2f, reacts %.2f, tap %.3f/%.3f, how %d, events %.3f; stage %d attacks %d binds %d losses %d x %d%s%s\n",
                ok ? "NOT HIS" : "LOST", seed, w.first ? "1st" : "3rd", w.left ? "left-handed" : "right-handed", ks(w.gestures), w.fps, w.hand, e.to_bind, e.bind_s, e.most_b, e.blow_s, dmin, dmax, gmin,
                gmax, react, tap, rest, how, p_event, e.stage, e.attacks, e.binds, losses, e.x_presses, his ? "" : " not his:", why);
    }
    std::printf("== electro: %d of %d won; %ld of %ld pulls are webs (%ld not); R1 with no sign %d; not all his after it %d; the stick rested %.2f s at most for one sign\n", won, n, webs, pulls, missed, r1_wrong, not_his, most_rest);
    return n - won + r1_wrong + not_his;
}
int aleksei_wide(int n, int from, bool talk) {
    long at_him = 0, held = 0, at_men = 0, webs = 0, wrong = 0, both = 0, none = 0, edge = 0, edge_none = 0, edge_both = 0;
    for (int seed = from; seed < from + n; seed++) {
        Rnd r(static_cast<unsigned>(seed));
        const int fpss[] = {36, 45, 60, 72, 90, 120};
        Way w{true, r.p(0.3), true, fpss[r.i(0, 5)], -1, 0};
        Session s(w);
        s.e.balls = -100000, s.e.go(Electro::kOff, s.now);
        s.mem.sign(true), s.mem.w(kSign + 0x98, 130087), s.mem.w(kQuests + 0x15c, 536);
        int taken = 0; double until = -1; bool was12 = false;
        const double fly = r.u(0.3, 1.5);
        s.act = [&] {  // the graph's node 35: the sign's button let go with control type 0
            const bool on = s.v[12] > 0.5;
            if (!on && was12 && s.now > until && !s.paused) taken++, until = s.now + fly;
            was12 = on;
            s.mem.w(kPlayer + 0x228, s.now < until ? 18 : 0);
        };
        const Vec3 him[2] = {Vec3{0, 0, -9}, Vec3{0, 0, -9}}, men{-7, 0, -8};
        for (int k = 0; k < 60; k++) {
            const int h = r.i(0, 1), other = 1 - h;
            const int what = r.i(0, 9);  // 0-3 at him, 4-7 at his men, 8-9 a hand crossing the edge as it pulls
            const double down = r.u(0.05, 0.6), ramp = r.u(0.0, 0.08);
            s.way[h] = what < 4 ? him[h] : men, s.way[other] = r.p(0.3) ? him[other] : men;
            if (r.p(0.05)) s.hitch = r.u(0.05, 0.5);
            if (r.p(0.04)) s.paused = true, s.run(r.u(0.3, 3)), s.paused = false, s.run(0.1);
            if (r.p(0.04)) s.seen[h] = false, s.run(r.u(0.3, 3)), s.seen[h] = true, s.run(0.35);
            const bool busy = s.now < until + 0.05;  // (his web is on its way to him: the game takes no sign now)
            const int t0 = taken, w0 = s.web_of[h];
            const int steps = std::max(1, static_cast<int>(ramp * w.fps));
            const int cross = r.i(0, steps + 2);
            for (int i = 1; i <= steps; i++) { if (what >= 8 && i == cross) s.way[h] = him[h]; s.trig(h) = static_cast<float>(i) / steps; s.frame(); }
            if (what >= 8) s.way[h] = him[h];
            s.run(down), s.trig(h) = 0;
            s.run(0.35);
            const bool sign = taken > t0, web = s.web_of[h] > w0;
            if (what < 4) { if (!busy) at_him++, held += sign, none += !sign && !web, both += sign && web; if (talk && !busy && !sign) std::printf("  seed %d pull %d at him: no press taken (down %.2f ramp %.2f web %d)\n", seed, k, down, ramp, web); }
            else if (what < 8) { at_men++, webs += web, wrong += sign && !busy; if (talk && !web) std::printf("  seed %d pull %d at his men: no web (down %.2f ramp %.2f, %d fps)\n", seed, k, down, ramp, w.fps); }
            else if (!busy) edge++, edge_none += !sign && !web, edge_both += sign && web;
            s.run(r.u(0.05, 1.8));
        }
        s.act = nullptr;
    }
    std::printf("== aleksei: %ld of %ld pulls at him hold him off (%ld nothing, %ld both); %ld of %ld at his men are webs (%ld his sign's as well); over the edge %ld: %ld nothing, %ld both\n",
        held, at_him, none, both, webs, at_men, wrong, edge, edge_none, edge_both);
    return static_cast<int>(at_him - held + at_men - webs + wrong + edge_none + edge_both);
}
int main(int argc, char** argv) {
    const int n = argc > 2 ? std::atoi(argv[2]) : 100, from = argc > 3 ? std::atoi(argv[3]) : 1;
    const bool talk = argc > 4;
    return (!std::strcmp(argc > 1 ? argv[1] : "electro", "electro") ? electro_wide(n, from, talk) : aleksei_wide(n, from, talk)) != 0;
}
