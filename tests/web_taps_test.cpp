// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (inputs O): webs from the triggers in a fight, on the PC: the real motion.cpp with made-up triggers, the
// real web_taps.h, and a model of the game's own fight (its graph MCCombat and its clips as read: session 57's report): idle,
// the start of a shot, the web balls' clip (266.7 ms, balls at 100 and 233), a punch (C1: 933 ms, blow 167, window 333-900).
// Build and run: python -I tools/test_web_taps.py. Exit 0 when every case holds.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <vector>

#include "vr/combat_speed.h"
#include "vr/motion.h"
#include "vr/web_taps.h"

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using namespace web_taps;
using quest::Vec3;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* fmt, ...) {
    g_checks++;
    if (!ok) g_failed++;
    va_list ap;
    va_start(ap, fmt);
    std::printf(ok ? "ok   " : "FAIL ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}

constexpr double kFrame = 1.0 / 72.0, kStep = 1.0 / 36.0;  // the headset's frames, the game's steps

// The game's fight. `taps` null: 0.6.8's way (the pad's B alone, its press asked at the moment it is down)
struct Game {
    enum State { kIdle, kStart, kBalls, kPunch, kCombo, kHurt } s = kIdle;
    Taps* taps = nullptr;
    int mode = 2;           // combat_speed: 2 instant
    bool combo_bought = true, enemy = true;
    bool b_was = false;
    double pos = 0, speed = 1, since = 0;
    bool landed = false;
    int out = 0;
    int shots = 0, combos = 0, refused_press = 0;
    std::vector<std::pair<double, int>> balls;  // when, the player's hand (-1: the clip's own)
    void begin(State to, int skill, double now) {
        s = to;
        pos = since = 0;
        speed = 1;
        out = 0;
        landed = false;
        if (taps != nullptr) taps->begin(skill, now);
        if (to == kBalls) shots++;
        if (to == kCombo) combos++;
    }
    void idle() {
        s = kIdle;
        if (taps != nullptr) taps->end();
    }
    bool ask(double now, bool press) {  // the web button as the checker asks it
        if (taps == nullptr) return press;
        taps->tick(now);
        return taps->waiting();
    }
    void step(double now, bool b, bool punch) {
        const double dt = kStep * 1000.0;
        const bool press = b && !b_was;
        b_was = b;
        // the animation advances first: its events
        const double was = pos;
        pos += dt * speed;
        since += dt;
        if (s == kBalls) {
            for (double at : {100.0, 233.0})
                if (was < at && pos >= at) {
                    out++;
                    balls.push_back({now, taps != nullptr ? taps->ball(now) : -1});
                }
        }
        if (s == kPunch && was < 167 && pos >= 167) landed = enemy;
        // then the target is picked (the hand whose ball is next)
        if (taps != nullptr) {
            taps->set_busy(now, s != kIdle && s != kStart);
            if (taps->aim_hand() >= 0) taps->aimed(taps->aim_hand());
            if (s == kBalls) speed = ball_speed(mode, static_cast<float>(pos), static_cast<float>(dt), static_cast<float>(since), 1.0f);
            if (s == kPunch) {
                combat_speed::Now n;
                n.pos = static_cast<float>(pos);
                n.dt = static_cast<float>(dt);
                n.landed = landed;
                n.since = static_cast<float>(since);
                n.web = taps->waiting();
                speed = combat_speed::plan(mode, combat_speed::kClips[0], n);
            }
        }
        // then the state machine, one move a step
        switch (s) {
            case kIdle:
                if (punch) begin(kPunch, 61, now);
                else if (enemy && ask(now, press)) s = kStart;
                break;
            case kStart: begin(kBalls, kBallSkill, now); break;
            case kBalls:
                if (press && taps == nullptr) refused_press++;
                if (pos >= 266.7) idle();
                break;
            case kPunch:
                if (landed && pos >= 333 && pos < 900 && combo_bought && ask(now, press)) begin(kCombo, 68, now);
                else if (pos >= 933) idle();
                else if (press && taps == nullptr) refused_press++;
                break;
            case kCombo:
                if (pos >= 1200) idle();
                break;
            case kHurt:
                if (pos >= 900) idle();
                break;
        }
    }
};

struct Pull {
    double at, up;  // pulled, let go
    int hand;
    float top = 1.0f, rest = 0.0f;
};

struct Play {
    Game game;
    Taps taps;
    int web_taps = 0, held = 0, no[kWhys] = {}, swings = 0, r2 = 0, thwips = 0, b_frames = 0, punches = 0;
    double last_ball = 0;
};

// The motion and the game together: `pulls` on the triggers; `fist` the hands' grips; `fighting(t)`
Play play(const std::vector<Pull>& pulls, double seconds, bool option, const std::function<bool(double)>& fighting,
          const std::function<float(double, int)>& grip = {}, const std::function<void(Play&, double)>& tweak = {},
          const std::function<void(MotionInput&, double)>& in_tweak = {}, bool lose_right = false) {
    Play p;
    Motion m;
    MotionSettings st;
    st.web_taps = option;
    m.configure(st);
    if (option) p.game.taps = &p.taps;
    double next = 0;
    bool b = false, was = false;
    for (int f = 0; f * kFrame < seconds; f++) {
        const double now = 100.0 + f * kFrame, t = f * kFrame;
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};
        float trig[2] = {0, 0}, g[2] = {0, 0};
        for (const Pull& q : pulls) {
            if (t >= q.at && t < q.up) trig[q.hand] = std::max(trig[q.hand], q.top);
            else trig[q.hand] = std::max(trig[q.hand], t >= q.at - 0.5 && t < q.up + 0.1 ? q.rest : 0.0f);
        }
        for (int h = 0; h < 2; h++) {
            g[h] = grip ? grip(t, h) : 0.0f;
            fi.hand_valid[h] = !(lose_right && h == 1 && t >= 0.15 && t < 0.35);
            fi.hand_grip[h] = fi.hand_aim[h] = quest::Pose{Vec3{h == 0 ? -0.2f : 0.2f, 1.3f, -0.3f}, quest::Quat{0, 0, 0, 1}};
        }
        fi.controls.left_trigger = trig[0];
        fi.controls.right_trigger = trig[1];
        fi.controls.left_grip = g[0];
        fi.controls.right_grip = g[1];
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = static_cast<float>(kFrame);
        in.play = true;
        in.fighting = in.combat = fighting(t);
        for (int h = 0; h < 2; h++) in.web_wait[h] = p.taps.ask[h].on;
        if (in_tweak) in_tweak(in, t);
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        if (tweak) tweak(p, t);
        for (int h = 0; h < 2; h++) {
            p.thwips += ev.thwipped[h] ? 1 : 0;
            p.punches += ev.punched[h] ? 1 : 0;
            p.swings += ev.web_shot[h] ? 1 : 0;
            if (ev.web_no[h] != 0) p.no[ev.web_no[h]]++;
            if (ev.web_tap[h]) {
                p.web_taps++;
                p.taps.tap(h, now);
            }
            if (ev.tap_held[h]) {
                p.held++;
                p.taps.held(h, now);
            }
        }
        if (was && !in.fighting) p.taps.over(now);
        was = in.fighting;
        p.r2 += out.value[2] != 0 ? 1 : 0;
        b = out.value[16] != 0;
        p.b_frames += b ? 1 : 0;
        if (t >= next) {
            p.game.step(now, b, false);
            next += kStep;
        }
    }
    if (!p.game.balls.empty()) p.last_ball = p.game.balls.back().first - 100.0;
    return p;
}
const auto kAlways = [](double) { return true; };

int lost(const Taps& t) {
    long n = 0;
    for (int w = kOne; w <= kEnded; w++) n += t.refused[w];
    return static_cast<int>(n);
}
int took(const Taps& t) { return static_cast<int>(t.shots + t.seconds + t.combos); }

void taps_in_a_fight() {
    const Play lost_hand = play({{0.2,0.5,1},{0.7,0.8,1}}, 1.2, true, kAlways, {}, {}, {}, true);
    check(lost_hand.web_taps == 1 && lost_hand.b_frames > 0, "tracking returns held: only the later fresh pull fires");
    const Play stale = play({{0.2,0.5,1}}, 0.6, true, kAlways, {}, {}, {}, true);
    check(stale.web_taps == 0 && stale.b_frames == 0, "no web or B while untracked or on reconnection");
    std::printf("-- quick taps\n");
    // 8 taps in 2 s, the hands in turn, each 90 ms down
    std::vector<Pull> eight;
    for (int i = 0; i < 8; i++) eight.push_back({0.2 + i * 0.25, 0.2 + i * 0.25 + 0.09, i % 2});
    const Play old = play(eight, 4.0, false, kAlways);
    const Play now = play(eight, 4.0, true, kAlways);
    const double last_tap = 0.2 + 7 * 0.25;
    check(now.web_taps == 8 && now.taps.taps[0] == 4 && now.taps.taps[1] == 4, "8 taps in 2 s, the hands in turn: 8 web taps (4 left, 4 right): %d", now.web_taps);
    check(took(now.taps) == 8 && lost(now.taps) == 0, "... each one a web: %ld shots begun + %ld second balls, %d lost", now.taps.shots, now.taps.seconds, lost(now.taps));
    check(static_cast<int>(now.game.balls.size()) == 2 * now.game.shots, "... the game's own two balls a shot: %d balls, %d shots", static_cast<int>(now.game.balls.size()), now.game.shots);
    check(now.last_ball < last_tap + 0.65, "... and none flies after he stops: the last tap at %.2f s, the last ball at %.2f", last_tap, now.last_ball);
    check(old.game.shots < 8 && old.game.shots + old.game.refused_press >= 1, "(0.6.8's B: %d shots begun of the 8 taps, %d presses nobody asked for)", old.game.shots, old.game.refused_press);
    int right_hand = 0, n = 0;
    for (const auto& b : now.game.balls) {
        // the hand that tapped last before the ball, or the one before it (kept)
        int a = -1, c = -1;
        for (const Pull& q : eight)
            if (q.at <= b.first - 100.0 + 1e-6) c = a, a = q.hand;
        n++;
        right_hand += b.second == a || b.second == c ? 1 : 0;
    }
    check(n == right_hand, "... every ball from a hand that tapped for it (%d of %d)", right_hand, n);
    check(now.swings == 0 && now.r2 == 0, "... never a swing, a rope or a zip (swing webs %d, R2 frames %d)", now.swings, now.r2);

    // as fast as a finger goes: 7 a second, one hand, the trigger not let all the way out (1.0 down to 0.45)
    std::vector<Pull> fast;
    for (int i = 0; i < 14; i++) fast.push_back({0.2 + i / 7.0, 0.2 + i / 7.0 + 0.07, 1, 1.0f, 0.45f});
    const Play f = play(fast, 4.0, true, kAlways), f_old = play(fast, 4.0, false, kAlways);
    check(f.web_taps == 14, "14 taps in 2 s of one finger that never lets the trigger right out: %d taps seen (0.6.8: %d)", f.web_taps, f_old.thwips);
    check(f_old.thwips <= 2, "(0.6.8 saw %d of them)", f_old.thwips);
    check(took(f.taps) + lost(f.taps) == 14, "... each a web or told why not: %d webs, %ld one waited already, %ld others", took(f.taps), f.taps.refused[kOne], lost(f.taps) - f.taps.refused[kOne]);
    // 7.2 taps a second are more than the game's pace (two balls a clip of 267 ms and the steps between): the most it can do is
    // a fight with a tap always waiting; no ball of the clips may go to waste
    int most = 0;
    {
        Game g;
        Taps always;
        g.taps = &always;
        for (int i = 0; i * kStep < 13 / 7.0; i++) {
            const double at = 50 + i * kStep;
            for (int h = 0; h < 2; h++)
                if (!always.ask[h].on) always.tap(h, at);
            g.step(at, false, false);
        }
        most = g.shots;
    }
    // (one shot fewer at most: one tap a hand waits, so one finger's next tap may come a moment after the game is free)
    check(f.game.shots >= most - 1 && took(f.taps) == static_cast<int>(f.game.balls.size()),
          "... about as many as the game can take in that time (%d shots, with a tap always waiting %d), every ball a tap's own (%d of %d)",
          f.game.shots, most, took(f.taps), static_cast<int>(f.game.balls.size()));
    check(f.last_ball < 0.2 + 13 / 7.0 + 0.65, "... none after he stops (the last tap %.2f, the last ball %.2f)", 0.2 + 13 / 7.0, f.last_ball);

    // one tap: one shot, at once
    const Play one = play({{0.5, 0.6, 0}}, 2.0, true, kAlways);
    check(one.game.shots == 1 && one.game.balls.size() == 2 && one.game.balls[0].second == 0 && one.game.balls[1].second == 0,
          "one tap of the left: one shot, its two balls from the left hand (the game's clip: right, then left)");
    check(one.game.balls[0].first - 100.0 - 0.5 < 0.17, "... the first %.0f ms after the tap", (one.game.balls[0].first - 100.5) * 1000.0);

    // both at once
    const Play both = play({{0.5, 0.6, 0}, {0.5, 0.6, 1}}, 2.0, true, kAlways);
    check(both.game.shots == 1 && both.taps.seconds == 1 && both.game.balls[0].second != both.game.balls[1].second,
          "both triggers at once: one shot, a ball from each hand");
}

void holds() {
    std::printf("-- a hold is not a tap\n");
    const Play h = play({{0.5, 2.5, 1}}, 3.5, true, kAlways), old = play({{0.5, 2.5, 1}}, 3.5, false, kAlways);
    check(h.web_taps == 1 && h.held == 1 && h.game.shots == 1 && old.game.shots == 1, "held 2 s: its press is one shot as it was (%d; 0.6.8 %d), then no more", h.game.shots, old.game.shots);
    check(std::abs(h.b_frames - old.b_frames) <= 1 && h.b_frames > 140, "... B held for the game all the while, the seal (%d frames, 0.6.8 %d)", h.b_frames, old.b_frames);
    // held while a punch of his runs: no web comes of it later
    const Play busy = play({{0.5, 2.5, 1}}, 3.5, true, kAlways, {}, [](Play& p, double t) {
        if (std::fabs(t - 0.4) < 0.5 * kFrame) p.game.begin(Game::kHurt, 0, 100.4);
    });
    check(busy.game.shots == 0 && busy.taps.refused[kHeld] == 1, "held while a hit he took runs: the hold's alone, no web later (%d shots, held %ld)", busy.game.shots, busy.taps.refused[kHeld]);
}

void kept() {
    std::printf("-- kept, and not for long\n");
    // a tap during a hit of 0.9 s: at 0.15 s left of it taken, at 0.8 left not
    for (const double before : {0.2, 0.8}) {
        const Play p = play({{0.4 + 0.9 - before, 0.4 + 0.9 - before + 0.08, 0}}, 3.0, true, kAlways, {}, [](Play& q, double t) {
            if (std::fabs(t - 0.4) < 0.5 * kFrame) q.game.begin(Game::kHurt, 0, 100.4);
        });
        if (before < 0.5) check(p.game.shots == 1 && p.taps.kept == 1, "a tap %.1f s before a hit he took is over: a web as it ends (%d)", before, p.game.shots);
        else check(p.game.shots == 0 && p.taps.refused[kBusy] == 1, "a tap %.1f s before: none, 0.6 s is the most (told: busy %ld)", before, p.taps.refused[kBusy]);
    }
    // no enemy the game would take
    const Play none = play({{0.5, 0.6, 1}, {1.5, 1.6, 0}}, 3.0, true, kAlways, {}, [](Play& p, double) { p.game.enemy = false; });
    check(none.game.shots == 0 && none.taps.refused[kUnasked] == 2, "no enemy: no web, both told why (%ld)", none.taps.refused[kUnasked]);
    // the fight ends with a tap waiting, and he goes on tapping
    std::vector<Pull> on;
    for (int i = 0; i < 10; i++) on.push_back({0.2 + i * 0.2, 0.28 + i * 0.2, i % 2});
    const Play end = play(on, 4.0, true, [](double t) { return t < 1.0; });
    check(end.swings == 0 && end.r2 == 0, "the last enemy falls while he taps: none of the taps after it is a swing web (%d, R2 %d frames)", end.swings, end.r2);
    const Play after = play({{0.2, 0.28, 0}, {1.6, 2.2, 0}}, 3.0, true, [](double t) { return t < 0.8; });
    check(after.swings == 1, "... and a pull a moment later is his swing web again (%d)", after.swings);
    const Play jump = play({{0.7, 0.78, 0}, {0.95, 1.5, 0}}, 3.0, true, [](double t) { return t < 0.8; }, {}, {},
                           [](MotionInput& in, double t) { in.in_air = t >= 0.8; });
    check(jump.swings == 1, "... and in the air (he jumped out of it) at once (%d)", jump.swings);
}

void punches() {
    std::printf("-- with his punches\n");
    const auto punch_at = [](Play& p, double t, double at) {
        if (std::fabs(t - at) < 0.5 * kFrame) p.game.begin(Game::kPunch, 61, 100.0 + at);
    };
    const Play combo = play({{0.55, 0.63, 0}}, 3.0, true, kAlways, {}, [&](Play& p, double t) { punch_at(p, t, 0.5); });
    check(combo.game.combos == 1 && combo.game.shots == 0 && combo.taps.combos == 1, "a tap as a punch lands: the web combo he has bought (%d)", combo.game.combos);
    const Play plain = play({{0.55, 0.63, 0}}, 3.0, true, kAlways, {}, [&](Play& p, double t) {
        p.game.combo_bought = false;
        punch_at(p, t, 0.5);
    });
    check(plain.game.combos == 0 && plain.game.shots == 1, "... not bought: a web shot right after the punch (%d)", plain.game.shots);
    // a fist's trigger is nothing; the other hand's taps go on
    const auto right_fist = [](double, int h) { return h == 1 ? 1.0f : 0.0f; };
    const Play fist = play({{0.5, 0.6, 1}, {0.8, 0.9, 1}, {1.2, 1.3, 0}}, 3.0, true, kAlways, right_fist);
    check(fist.web_taps == 1 && fist.no[kFist] == 2 && fist.game.shots == 1, "a fist's trigger is no web (%d told), the open hand's is (%d)", fist.no[kFist], fist.game.shots);
    // the motion's punches do not change with the taps between them: the same blows with the option on and off, and with no taps
    const auto blows = [](bool option, bool with_taps) {
        Motion m;
        MotionSettings st;
        st.web_taps = option;
        m.configure(st);
        int punched = 0, tapped = 0;
        for (int f = 0; f < 72 * 4; f++) {
            const double t = f * kFrame;
            quest::FrameInfo fi;
            fi.views_valid = true;
            fi.head = quest::Pose{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};
            const double c = std::fmod(t, 0.8);  // the right fist: out in 0.15 s, held, back
            const float ext = static_cast<float>(c < 0.15 ? c / 0.15 : c < 0.3 ? 1.0 : c < 0.6 ? 1.0 - (c - 0.3) / 0.3 : 0.0);
            fi.hand_valid[0] = fi.hand_valid[1] = true;
            fi.hand_grip[1] = fi.hand_aim[1] = quest::Pose{Vec3{0.15f, 1.35f, -0.2f - 0.45f * ext}, quest::Quat{0, 0, 0, 1}};
            fi.hand_grip[0] = fi.hand_aim[0] = quest::Pose{Vec3{-0.2f, 1.3f, -0.3f}, quest::Quat{0, 0, 0, 1}};
            fi.controls.right_grip = 1;
            fi.controls.right_trigger = 1;  // (the whole hand squeezed)
            fi.controls.left_trigger = with_taps && std::fmod(t, 0.22) < 0.09 ? 1.0f : 0.0f;
            MotionInput in;
            in.fi = &fi;
            in.now = 100 + t;
            in.dt = static_cast<float>(kFrame);
            in.play = in.fighting = in.combat = true;
            PadOut out;
            const MotionEvents ev = m.update(in, out);
            punched += ev.punched[1] ? 1 : 0;
            tapped += ev.web_tap[0] ? 1 : 0;
        }
        return std::pair<int, int>(punched, tapped);
    };
    const auto with = blows(true, true), without = blows(true, false), off = blows(false, true);
    check(with.first == without.first && with.first == off.first && with.first >= 4, "the right fist's blows the same with the left hand tapping between them (%d, %d, %d)", with.first, without.first, off.first);
    check(with.second >= 17, "... and every tap of the left a web (%d)", with.second);
}

void elsewhere() {
    std::printf("-- outside a fight, and what else the triggers are\n");
    const auto never = [](double) { return false; };
    const Play out = play({{0.5, 1.2, 0}, {2.0, 2.08, 1}}, 3.0, true, never), out_old = play({{0.5, 1.2, 0}, {2.0, 2.08, 1}}, 3.0, false, never);
    check(out.web_taps == 0 && out.swings == out_old.swings && out.swings == 2 && out.b_frames == 0, "no fight: a pull and a tap are his swing webs, as ever (%d, %d)", out.swings, out_old.swings);
    const Play ptr = play({{0.5, 0.6, 0}}, 2.0, true, kAlways, {}, {}, [](MotionInput& in, double) { in.pointer_trigger = true; });
    check(ptr.web_taps == 0 && ptr.no[kScreen] == 1 && ptr.b_frames == 0, "the trigger at the pointer's screen: the screen's (%d)", ptr.no[kScreen]);
    const Play circles = play({{0.5, 0.6, 0}}, 2.0, true, kAlways, {}, {}, [](MotionInput& in, double) { in.taps.kind = kTapBoth; });
    check(circles.web_taps == 0 && circles.b_frames == 0, "the game's tap circles up: theirs");
    const Play held_in = play({{0.2, 1.6, 0}}, 2.5, true, [](double t) { return t > 0.8; });
    check(held_in.web_taps == 0 && held_in.b_frames == 0 && held_in.game.shots == 0, "a trigger held as the fight begins (his swing's) is no web until let go (%d)", held_in.web_taps);
    const Play tut = play({{0.5, 0.7, 0}}, 2.0, true, kAlways, {}, {}, [](MotionInput& in, double) { in.asks.tutorial = kTutWeb; });
    check(tut.web_taps == 0 && tut.b_frames > 5, "a tutorial step that waits for B gets B itself (%d frames)", tut.b_frames);
    const Play landed = play({{0.5, 0.6, 1}}, 2.0, true, kAlways, {}, {}, [](MotionInput& in, double t) { in.in_air = in.swinging = t < 0.45; });
    check(landed.web_taps == 1 && landed.game.shots == 1, "a tap the moment he lands from a swing into them counts (%d)", landed.web_taps);
}

void fights() {
    std::printf("-- when he is in a fight\n");
    FightLatch f;
    double t = 10;
    const auto run = [&](int type, int flag, double s, bool play_on = true) {
        bool all = true, any = false;
        for (double e = t + s; t < e; t += kStep) {
            const bool on = f.step(FightNow{play_on, flag, type}, t);
            all = all && on;
            any = any || on;
        }
        return all ? 1 : any ? 2 : 0;
    };
    check(run(0x0f, 0, 1) == 0 && run(0x13, 0, 2) == 0, "running, swinging: none");
    check(run(0x0d, 1, 0.5) == 0, "the game's word alone does not begin it (he flies past them)");
    check(run(0x29, 1, 0.5) == 1 && f.begins == 1, "his combat idle: it begins at once");
    check(run(0x01, 1, 3.0) == 1, "the idle's 3 s trick, a plain state, the game's word on: still it");
    check(run(0x2d, 1, 0.7) == 1 && run(0x01, 1, 0.07) == 1 && run(0x27, 1, 0.3) == 1 && run(0x3d, 1, 1.2) == 1 && run(0x32, 1, 0.9) == 1 && f.begins == 1,
          "a punch, a shot's start, a shot, an air attack's fall, a hit: one fight (%ld begun)", f.begins);
    check(run(0x01, 0, 1.0) == 2 && !f.on && f.ends == 1 && f.why == FightLatch::kOver, "they are down (the game's word off): it ends within half a second");
    run(0x29, 1, 0.5);
    const double at = t;
    while (f.step(FightNow{true, 1, 0x20}, t)) t += kStep;
    check(t - at < 0.22 && f.why == FightLatch::kLeft, "he jumps out of it: over in %.2f s, his triggers are webs to swing on again", t - at);
    run(0x29, 1, 0.5);
    check(run(0x01, 1, 2, false) == 0 && f.on && run(0x29, 1, 0.1) == 1, "a menu in the middle: the fight waits for him");
    check(run(0x01, -1, 1.0) == 2 && !f.on, "the game's word not readable: 0.4 s of grace, no more");
    run(0x29, 1, 0.5);
    check(run(0x01, 1, 6.0) == 2 && !f.on && f.why == FightLatch::kLong, "stuck in a plain state: not for ever");
}

void speeds() {
    std::printf("-- the clip and the nearest ahead\n");
    for (const float dt : {13.9f, 27.8f, 33.3f, 41.0f}) {
        float pos = dt, since = dt, speed = 1, b1 = -1, b2 = -1, end = -1;  // (the first step at the game's speed)
        for (int i = 0; i < 60 && end < 0; i++) {
            speed = ball_speed(2, pos, dt, since, 1.0f);
            const float was = pos;
            pos += dt * speed;
            since += dt;
            if (was < kBall1 && pos >= kBall1) b1 = since;
            if (was < kBall2 && pos >= kBall2) b2 = since;
            if (pos >= kBallLength) end = since;
        }
        check(b1 > 0 && b1 <= 2 * dt + 0.1f && std::fabs(b2 - 233.0f) <= dt + 6 && end >= kBallLength - dt && end <= kBallLength + dt + 1,
              "steps of %.0f ms: the first ball at %.0f (the game's 100), the second at %.0f (233), the clip's end at %.0f (267): its pace is the game's", dt, b1, b2, end);
    }
    check(ball_speed(1, 50, 30, 50, 1.0f) == 1.0f && ball_speed(0, 50, 30, 50, 1.2f) == 1.2f, "not instant: the game's own speed");
    check(ball_speed(2, NAN, 30, 50, 1.0f) == 1.0f && ball_speed(2, 50, 0, 50, 1.0f) == 1.0f, "nothing from numbers that are none");
    const float from[3] = {0, 0, 100}, dir[3] = {1, 0, 0.4f};
    const float pts[5][3] = {{900, 0, 100}, {400, 300, 100}, {-150, 0, 100}, {100, 400, 100}, {5000, 0, 100}};
    check(nearest_ahead(from, dir, pts, 5, 1.05f, 3000) == 1, "the nearest ahead within 60 degrees: not the one behind, not the one beside");
    check(nearest_ahead(from, dir, pts + 2, 2, 1.05f, 3000) == -1, "none ahead: none");
    check(web_combo(68) && web_combo(76) && !web_combo(72) && !web_combo(61) && !web_combo(kBallSkill) && !web_combo(78), "the web combos: D4 D5 D6, E7 F6 F7");
    // his punch's clip with a web tap waiting: on to the window, some steps there for the combo, then the end
    combat_speed::Now n;
    n.dt = 30;
    n.landed = n.web = true;
    n.pos = 200;
    const float to_window = combat_speed::plan(2, combat_speed::kClips[0], n);
    n.pos = 340;
    const float in_window = combat_speed::plan(2, combat_speed::kClips[0], n);
    n.pos = 420;
    const float past = combat_speed::plan(2, combat_speed::kClips[0], n);
    check(std::fabs(n.dt * to_window + 200 - 335) < 1 && in_window == 1.0f && std::fabs(n.dt * past + 420 - 935) < 1, "a punch that landed, a tap waiting: to its window, there at the game's speed, then its end (%.1f, %.1f, %.1f)", to_window, in_window, past);
}

// 0.6.10 (regress64): item O with the punch fix (one throw, one attack: combat_speed.h button_answer). In a landed blow's window
// the game asks the attack button BEFORE the web button (the graph MCCombat, C1: "-> 24 if IsCombatMeleeComboTriggered(63)", then
// "-> 35 if IsCombatRangeComboTriggered(68)"; 0x3080a0 button 12, 0x308074 button 13); in his idle the same (IsCombatMeleeTriggered,
// then IsCombatRangeTriggered). A throw also taps the pad's X (90 ms, motion.cpp), a web tap the pad's B (90 ms), and the game
// remembers a tap after it is up (0x3452c8, combat_speed::tap_remembered). `old`: 0.6.9's answers (the game's own reading once the
// gesture's X or B was up). The clips: C1 and C3 as combat_speed.h has them, the balls 266.7 ms, D4 taken as 1 s.
struct Duel {
    std::vector<int> skills;  // the attacks begun, in order
    int none = 0;             // blows begun with no throw of his
    int web_none = 0;         // web attacks (a shot, a web combo) begun with no tap of his
};
Duel duel(const std::vector<float>& throws, const std::vector<float>& taps_at, float dt, float memory, bool old, bool lands = true) {
    using namespace combat_speed;
    static const int kChain[] = {61, 63, 64, 65, 66, 67};  // C1 -> C3 -> C4 ... (the graph)
    Duel d;
    Waiting q;
    Taps taps;
    const double t0 = 100;
    int skill = -1, chain = -1;  // his attack (-1: free), its place in the chain (-1: none)
    float pos = 0, speed = 1, since = 0, taken = -1e9f;
    bool landed = false;
    float x_at = -1e9f, x_up = -1e9f, b_at = -1e9f, b_up = -1e9f;
    std::size_t nt = 0, nw = 0;
    const float end = std::max(throws.empty() ? 0.0f : throws.back(), taps_at.empty() ? 0.0f : taps_at.back()) + 3000;
    for (float t = dt; t < end; t += dt) {
        const double now = t0 + t / 1000.0;
        // the frames since the last step: his throws (each a tap of X) and his web taps (each a tap of B)
        while (nt < throws.size() && throws[nt] <= t) {
            q.push(t0 + throws[nt] / 1000.0, kFromRight);
            if (throws[nt] > x_up) x_at = throws[nt];
            x_up = throws[nt] + 90;
            nt++;
        }
        while (nw < taps_at.size() && taps_at[nw] <= t) {
            taps.tap(0, t0 + taps_at[nw] / 1000.0);
            if (taps_at[nw] > b_up) b_at = taps_at[nw];
            b_up = taps_at[nw] + 90;
            nw++;
        }
        const bool x_down = t >= x_at && t < x_up, b_down = t >= b_at && t < b_up;
        // the anim advances: its blow
        const Clip* c = clip_of(skill);
        const float length = c != nullptr ? c->length : skill == kBallSkill ? kBallLength : 1000.0f;
        if (skill > 0) {
            const float to = pos + speed * dt;
            if (c != nullptr && c->attack > pos && c->attack <= to) landed = lands;
            pos = std::min(to, length + 40.0f);
            since += dt;
        }
        const bool window = c != nullptr && landed && pos >= c->sw && (c->sw_end < 0 || pos < c->sw_end);
        // SelectTarget (game_events.cpp combat_step): whether the game can take them now; his clip's speed
        q.set_busy(now, skill > 0 && !window);
        q.drop_old(now);
        taps.set_busy(now, skill > 0);
        speed = 1;
        if (c != nullptr) {
            Now n;
            n.pos = pos;
            n.dt = dt;
            n.landed = landed;
            n.since = since;
            n.waiting = q.n > 0;
            n.web = taps.waiting();
            speed = plan(2, *c, n);
        } else if (skill == kBallSkill) {
            speed = ball_speed(2, pos, dt, since, 1.0f);
        }
        // the state machine: the buttons as the hooks answer them (game_events.cpp combat_button_hook, web_button)
        const auto attack_button = [&]() {
            const bool game = !x_down && tap_remembered(x_up - x_at, t - x_up, 500, memory);
            if (old) {
                if (q.n > 0) return true;
                if (x_down && t - taken < 350) return false;
                return game;
            }
            const int a = button_answer(q.n > 0, false);
            return a == kAnswerYes || (a == kAnswerGame && game);
        };
        const auto web_button = [&]() {
            taps.tick(now);
            if (taps.waiting()) return true;
            if (b_down || !old) return false;  // (0.6.10: the gesture's B, up, is still the gesture's)
            return tap_remembered(b_up - b_at, t - b_up, 500, memory);
        };
        int next = -1;  // the chain's next, or a web skill
        if (skill < 0) {
            if (attack_button()) next = 0;
            else if (web_button()) next = kBallSkill;
        } else if (c != nullptr && window) {
            if (chain + 1 < 6 && attack_button()) next = chain + 1;
            else if (web_button()) next = 68;
        }
        if (next < 0 && skill > 0 && pos >= length) skill = chain = -1;
        if (next < 0) continue;
        const int s = next == kBallSkill || next == 68 ? next : kChain[next];
        d.skills.push_back(s);
        const bool had = taps.waiting();
        taps.begin(s, now);  // (game_events.cpp combat_enter_hook: a shot or a web combo takes the waiting tap)
        if (s == kBallSkill || s == 68) {
            if (!had) d.web_none++;
            chain = -1;
        } else {
            if (q.take(now) < 0) d.none++;
            else taken = t;
            chain = next;
        }
        skill = s;
        pos = since = 0;
        landed = false;
        speed = 1;
    }
    return d;
}

void after_a_punch() {
    std::printf("-- a web tap after a punch, with one throw = one attack (0.6.10)\n");
    const auto text = [](const std::vector<int>& v) {
        static char buf[96];
        int n = 0;
        buf[0] = 0;
        for (std::size_t i = 0; i < v.size() && n < 80; i++) n += std::snprintf(buf + n, sizeof buf - n, "%s%d", i ? " " : "", v[i]);
        return buf;
    };
    int cases = 0, combo = 0, shot = 0, chain = 0, old_cases = 0, old_bad = 0;
    for (const float dt : {13.9f, 27.8f, 33.3f}) {
        for (const float memory : {150.0f, 300.0f, 500.0f}) {
            for (const float after : {0.0f, 40.0f, 100.0f, 200.0f, 300.0f, 450.0f}) {
                // one punch that lands, a tap of the web trigger `after` ms later: the punch, then his web combo
                const Duel a = duel({500}, {500 + after}, dt, memory, false);
                cases++;
                if (a.skills == std::vector<int>{61, 68} && a.none == 0 && a.web_none == 0) combo++;
                else std::printf("     the punch then a tap %.0f ms later (steps %.1f, memory %.0f): %s\n", after, dt, memory, text(a.skills));
                // a miss: the punch, then a web shot as soon as he is free
                const Duel m = duel({500}, {500 + after}, dt, memory, false, false);
                if (m.skills == std::vector<int>{61, kBallSkill} && m.none == 0 && m.web_none == 0) shot++;
                else std::printf("     a miss then a tap %.0f ms later (steps %.1f, memory %.0f): %s\n", after, dt, memory, text(m.skills));
                // a jab and a cross, the tap after: both blows, then the web combo
                const Duel j = duel({500, 650}, {650 + after}, dt, memory, false);
                if (j.skills == std::vector<int>{61, 63, 68} && j.none == 0 && j.web_none == 0) chain++;
                else std::printf("     a jab, a cross, a tap %.0f ms later (steps %.1f, memory %.0f): %s\n", after, dt, memory, text(j.skills));
                // 0.6.9's answers in the same cases: a blow or a web from no throw or tap of his
                for (const Duel& o : {duel({500}, {500 + after}, dt, memory, true), duel({500}, {500 + after}, dt, memory, true, false),
                                      duel({500, 650}, {650 + after}, dt, memory, true)}) {
                    old_cases++;
                    old_bad += o.none > 0 || o.web_none > 0 ? 1 : 0;
                }
            }
        }
    }
    check(combo == cases, "a punch that lands, then a web tap (at once to 0.45 s later): the punch, then his web combo D4, %d of %d", combo, cases);
    check(shot == cases, "a punch that misses, then a web tap: the punch, then a web shot as soon as he is free, %d of %d", shot, cases);
    check(chain == cases, "a jab, a cross, then a tap: C1, C3, then the web combo, %d of %d", chain, cases);
    check(old_bad > 0, "0.6.9's answers in the same cases: a blow or a web with no throw or tap of his in %d of %d (the remembered X or B)", old_bad, old_cases);
    // the web combo is asked only after the punch's combo: a throw waiting in the window is the punch's (the graph's order)
    const Duel both = duel({500, 560}, {560}, 27.8f, 300, false);
    check(both.skills == std::vector<int>{61, 63, 68} && both.none == 0 && both.web_none == 0,
          "a second punch and a tap together: the punch's combo first (the game asks it first), then the web combo (%s)", text(both.skills));
}

}  // namespace

// 1.0.1 (item 99): the moment a web shot would be a web combo, for the sign that shows it
void combo_window() {
    ComboWindow w;
    const double t = 50;
    w.step(63, false, t);
    check(!w.open(t), "his blow on its way: no");
    w.step(63, true, t + 0.02);
    check(!w.open(t + 0.02), "landed, that clip never asked for one: not known yet");
    w.asked(63, t + 0.10), w.step(63, true, t + 0.10);
    check(w.open(t + 0.12), "the game asks its web button: open");
    w.step(63, false, t + 0.14);
    check(w.open(t + 0.14) && !w.open(t + 0.17), "it asks no more: shut 60 ms after");
    w.step(63, false, t + 1), w.step(63, true, t + 1.02);
    check(w.open(t + 1.02), "the same blow lands again: open from the landing on");
    w.step(64, true, t + 1.1);
    check(!w.open(t + 1.1), "another blow, never asked: no");
    w.step(63, true, t + 2);
    check(!w.open(t + 2.4), "the game stands still: no");
    w.step(-1, true, t + 3), w.asked(-1, t + 3);
    check(!w.open(t + 3), "no attack runs: no");
}

int main() {
    combo_window();
    taps_in_a_fight();
    holds();
    kept();
    punches();
    elsewhere();
    fights();
    speeds();
    after_a_punch();
    std::printf("web_taps_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
