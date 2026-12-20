// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.5: the hit-stop (src/native/vr/hit_stop.h, option hit_stop), on the PC, against a stand-in for the game's slow
// motion written from its code (SetSlowMotion 0x330f70, the frame-counted one 0x33103c, EndSlowMotion 0x3310e0, the
// update 0x331168): which punches ask for one; that it never begins over, cuts or stretches another slow motion; that the
// world is always back at its own speed after it (play stops, a cutscene begins, the option is turned off, the game stood
// still); and with the option off nothing at all. tools/test_hit_stop.py builds and runs it.
#include "vr/hit_stop.h"

#include <algorithm>
#include <cstdio>
#include <random>

using namespace tvr;

namespace {

int g_run = 0, g_failed = 0;
void check(bool ok, const char* what) {
    g_run++;
    if (!ok) {
        g_failed++;
        std::printf("FAIL: %s\n", what);
    }
}

// The game's slow motion, as its functions have it.
struct Game {
    int frames = 0, ms = 0, factor = 100;  // (its file's first value)
    float clock = 1;
    int sets = 0, ends = 0;
    void set(int percent, int timer) {  // 0x330f70
        sets++;
        if (frames > 0) return;
        ms = timer;
        factor = percent;
        if (timer != 0) clock = percent == 1 ? 0.04f : percent * 0.01f;
    }
    void set_frames(int percent, int count) {  // 0x33103c
        if (ms > 0) return;
        frames = count;
        factor = percent;
        if (count != 0) clock = percent * 0.01f;
    }
    void end() {  // 0x3310e0
        ends++;
        factor = ms = frames = 0;
        clock = 1;
    }
    void update(int dt) {  // 0x331168
        if (ms > 0) {
            ms -= dt;
            if (ms <= 0) end();
        }
        if (frames > 0 && --frames == 0) factor = ms = 0, clock = 1;
    }
    SlowNow now() const { return {ms, frames, factor, clock}; }
};

// One game step with the port's hook before the update (spidey_sense.cpp hit_stop_step).
struct Port {
    HitStop stop;
    double asked_at = -1;
    bool can_call = true;
    int froze = 0, ended = 0;
    void hook(Game& g, bool allowed, double now) {
        const double ask = asked_at;
        asked_at = -1;
        if (ask < 0 && !stop.on()) return;
        const HitStopDo what = stop.step(g.now(), allowed, can_call, ask, now);
        if (what == HitStopDo::kFreeze) {
            g.set(kHitStopFactor, kHitStopMs);
            stop.began(g.now(), now);
            froze++;
        } else if (what == HitStopDo::kEnd) {
            g.end();
            ended++;
        }
    }
};

constexpr int kDt = 14;
constexpr double kStep = 0.014;

void the_punch() {
    const auto one = [](bool on, bool landed, int hand, double ago, float peak) {
        HitStopPunches p;
        PunchNow n;
        n.on = on, n.landed = landed, n.hand = hand, n.thrown = 10 - ago, n.peak = peak;
        return p.frame(n, 10);
    };
    check(one(true, true, 1, 0.1, 3.2f) && one(true, true, 0, 0, 6), "a hard punch landing asks");
    check(!one(false, true, 1, 0.1, 6), "not with the option off, or out of play");
    check(!one(true, true, 1, 0.1, 3.19f), "not a softer one");
    check(!one(true, false, 1, 0.1, 6), "not before it lands");
    check(!one(true, true, -1, 0.1, 6), "not a blow from the buttons");
    check(!one(true, true, 1, 0.81, 6), "not a blow long after the throw");
    check(!one(true, true, 1, 0.1, 0), "not a web shot");
    check(!one(true, true, 1, 0.1, std::nanf("")), "not a peak that is no number");

    // One a punch, however many blows land of it; the next punch asks again.
    HitStopPunches p;
    PunchNow n;
    n.on = true, n.hand = 1, n.thrown = 10, n.peak = 4, n.landed = true;
    int asks = 0;
    for (int i = 0; i < 50; i++) asks += p.frame(n, 10 + i * kStep);
    check(asks == 1, "one a punch");
    n.thrown = 10.8;
    check(p.frame(n, 10.9), "the next punch asks again");
    // It lands while the fist still speeds up (punch_early): hard within 0.15 s, else not.
    n.thrown = 20, n.peak = 2.1f, n.landed = true;
    check(!p.frame(n, 20.02), "landed, not hard yet");
    n.landed = false, n.peak = 2.9f;
    check(!p.frame(n, 20.06), "nor now");
    n.peak = 3.6f;
    check(p.frame(n, 20.10) && !p.frame(n, 20.11), "hard now: once");
    n.thrown = 30, n.peak = 2.1f, n.landed = true;
    check(!p.frame(n, 30.02), "landed soft");
    n.landed = false, n.peak = 3.6f;
    check(!p.frame(n, 30.18), "hard too late after it landed");
    // A soft blow of one punch does not make the next punch's throw ask before it lands.
    n.thrown = 30.2, n.peak = 5;
    check(!p.frame(n, 30.1 + 0.11), "another throw's landing is not this one's");
    // The option turned off in between
    n.thrown = 40, n.peak = 2.1f, n.landed = true;
    (void)p.frame(n, 40.02);
    n.landed = false, n.peak = 4, n.on = false;
    (void)p.frame(n, 40.04);
    n.on = true;
    check(!p.frame(n, 40.06), "turned off in between: forgotten");
}

void one_freeze() {
    for (int dt : {8, 11, 14, 28, 45}) {
        Game g;
        Port p;
        double now = 100;
        p.asked_at = now;
        int total = 0;
        for (int i = 0; i < 100; i++, now += dt * 0.001) {
            p.hook(g, true, now);
            g.update(dt);
            if (g.clock != 1) total += dt;
        }
        check(p.froze == 1 && p.ended == 0 && g.ends == 1, "one freeze, ended by the game's own timer");
        check(total > 0 && total <= kHitStopMs && total + dt >= kHitStopMs, "as long as asked, to the frame");
        check(g.clock == 1 && g.ms == 0 && g.frames == 0 && !p.stop.on(), "then the world's own speed");
    }
}

void never_over_another() {
    const auto try_over = [](void (*begin)(Game&)) {
        Game g;
        Port p;
        begin(g);
        const Game was = g;
        p.asked_at = 5;
        p.hook(g, true, 5);
        return p.froze == 0 && p.ended == 0 && g.ms == was.ms && g.factor == was.factor && g.clock == was.clock &&
               g.frames == was.frames && p.stop.count.busy == 1;
    };
    check(try_over([](Game& g) { g.set(30, 300); }), "not over the game's own");
    check(try_over([](Game& g) { g.set(25, 3000); }), "not over the Spider-Sense's");
    check(try_over([](Game& g) { g.set(55, 450); }), "nor over its last part");
    check(try_over([](Game& g) { g.set(20, -1); }), "not over one that lasts until the game ends it, at the freeze's own speed");
    check(try_over([](Game& g) { g.set(10, -1); }), "nor at another");
    check(try_over([](Game& g) { g.set_frames(30, 3); }), "not over a frame-counted one");
    check(try_over([](Game& g) { g.clock = 0.5f; }), "not over a clock that something else slowed");
    {
        Game g;  // the state as the game's file has it, before any slow motion
        Port p;
        p.asked_at = 5;
        p.hook(g, true, 5);
        check(p.froze == 1, "but over none, the very first time too");
    }
    // The game (or the Spider-Sense) begins its own in the middle of a freeze: it has it, whole.
    {
        Game g;  // even one just like the freeze, in the very step it began
        Port p;
        p.asked_at = 1;
        p.hook(g, true, 1), g.update(kDt);
        g.set(kHitStopFactor, kHitStopMs);
        p.hook(g, false, 1 + kStep);
        check(p.ended == 0 && g.ms == kHitStopMs && g.clock < 1 && !p.stop.on(), "the game's own of the same speed and length");
    }
    for (int factor : {30, 25, 20}) {
        Game g;
        Port p;
        double now = 1;
        p.asked_at = now;
        p.hook(g, true, now), g.update(kDt), now += kStep;
        check(g.clock < 1, "frozen");
        g.set(factor, 300);
        int slow = 0;
        for (int i = 0; i < 100; i++, now += kStep) {
            p.hook(g, i < 3, now);  // (and the option off a little later: that one is not the port's to end)
            g.update(kDt);
            if (g.clock != 1) slow++;
        }
        check(p.ended == 0 && slow == 300 / kDt && g.clock == 1, "the game's own, begun in the freeze, runs its whole length");
    }
    {
        Game g;
        Port p;
        p.asked_at = 1;
        p.hook(g, true, 1), g.update(kDt);
        check(p.stop.running(g.now()), "a freeze is known as the port's (the Spider-Sense may take over from it)");
        g.set(25, 3000);
        check(!p.stop.running(g.now()), "and another is not");
        p.hook(g, true, 1 + kStep);
        check(!p.stop.on(), "nor kept for one");
        p.asked_at = 2;
        p.hook(g, true, 2);
        check(p.froze == 1 && g.ms > 0 && g.factor == 25, "a hard punch in the Spider-Sense leaves it alone");
    }
}

void always_back() {
    // In the middle of a freeze: the option off, a cutscene, a menu (allowed false): ended in the game's next step.
    {
        Game g;
        Port p;
        p.asked_at = 1;
        p.hook(g, true, 1), g.update(kDt);
        check(g.clock < 1, "frozen");
        p.hook(g, false, 1 + kStep), g.update(kDt);
        check(g.clock == 1 && g.ms == 0 && p.ended == 1 && !p.stop.on(), "no longer allowed: ended at once");
        for (int i = 2; i < 20; i++) p.hook(g, false, 1 + i * kStep), g.update(kDt);
        check(p.ended == 1 && g.ends == 1, "once");
    }
    // The game stood still (a pause: its update did not run) in the middle of one: ended as it goes on.
    {
        Game g;
        Port p;
        p.asked_at = 1;
        p.hook(g, true, 1), g.update(kDt);
        p.hook(g, true, 60), g.update(kDt);
        check(g.clock == 1 && p.ended == 1, "after a pause: ended in its first step");
    }
    // An ask from before a pause is no freeze after it.
    {
        Game g;
        Port p;
        p.asked_at = 1;
        p.hook(g, true, 1.5);
        check(p.froze == 0 && p.stop.count.late == 1 && g.sets == 0, "an old ask is dropped");
    }
    // No calls possible (the last run crashed in one): nothing.
    {
        Game g;
        Port p;
        p.can_call = false;
        p.asked_at = 1;
        p.hook(g, true, 1);
        check(p.froze == 0 && p.stop.count.blocked == 1 && g.sets == 0, "no calls: none made");
    }
    // The option off: an ask that should never come is dropped all the same.
    {
        Game g;
        Port p;
        p.asked_at = 1;
        p.hook(g, false, 1);
        check(p.froze == 0 && g.sets == 0 && g.ends == 0, "not allowed: nothing");
    }
}

void rest() {
    Game g;
    Port p;
    double now = 0;
    int hits = 0;
    double next = 0;
    while (now < 1.99) {
        if (now >= next) p.asked_at = now, next += 0.2, hits++;
        p.hook(g, true, now);
        g.update(kDt);
        now += kStep;
    }
    check(hits == 10 && p.froze == 5, "a hit every 0.2 s for 2 s: every other one");
    check(p.stop.count.frozen == 5 && p.stop.count.rest == 5 && p.stop.count.asked == 10, "and counted so");
}

// Anything at any time, beside the same game without the port: no slow motion of the game's is ever cut, stretched or
// begun over, none of the port's outlives its 60 ms, two are never closer than 0.35 s, and all ends at normal speed.
void anything() {
    std::mt19937 rng(65);
    const auto chance = [&](double c) { return std::uniform_real_distribution<double>(0, 1)(rng) < c; };
    bool whole = true, brief = true, apart = true, back = true, off_quiet = true;
    long froze = 0, ended = 0, busy = 0;
    for (int run = 0; run < 400; run++) {
        Game with, without;
        Port p;
        const bool option = run % 5 != 0;
        bool play = true;
        double now = 10, last = -1;
        int ours_ms = 0;
        for (int i = 0; i < 2000; i++) {
            const int dt = 7 + static_cast<int>(rng() % 30);
            now += dt * 0.001;
            if (chance(0.01)) now += 3;  // the game stood still
            if (chance(0.02)) play = !play;
            if (chance(0.15) && option) p.asked_at = now;
            const int froze_before = p.froze;
            p.hook(with, option && play, now);
            if (p.froze != froze_before) {
                whole = whole && without.ms == 0 && without.frames == 0;
                apart = apart && (last < 0 || now - last >= kHitStopRest - 1e-9);
                last = now;
                ours_ms = 0;
            }
            with.update(dt), without.update(dt);
            // the game's own calls, in the step: the same in both
            const int what = static_cast<int>(rng() % 400);
            const int factors[4] = {5, 20, 30, 70}, timers[4] = {60, 300, 2000, -1};
            if (what < 4) {
                const int timer = timers[rng() % 4];
                with.set(factors[what], timer), without.set(factors[what], timer);
            } else if (what < 7) {
                with.end(), without.end();
            } else if (what == 7 && !p.stop.running(with.now())) {
                with.set_frames(30, 3), without.set_frames(30, 3);
            }
            if (without.ms != 0 || without.frames != 0) {
                whole = whole && with.ms == without.ms && with.frames == without.frames && with.factor == without.factor &&
                        with.clock == without.clock;
            } else if (with.clock != 1) {
                ours_ms += dt;
                brief = brief && ours_ms <= kHitStopMs && with.factor == kHitStopFactor;
            }
        }
        for (int i = 0; i < 300; i++) {
            now += 0.014;
            if (i == 0) with.end(), without.end();
            p.hook(with, false, now);
            with.update(kDt), without.update(kDt);
        }
        back = back && with.clock == 1 && with.ms == 0 && with.frames == 0;
        if (!option) off_quiet = off_quiet && p.froze == 0 && p.ended == 0 && with.sets == without.sets && with.ends == without.ends;
        froze += p.froze, ended += p.ended, busy += p.stop.count.busy;
    }
    check(whole, "no slow motion of the game's is begun over, cut or stretched");
    check(brief, "none of the port's is longer than its 60 ms");
    check(apart, "two are 0.35 s apart at least");
    check(back, "and the world is always back at its own speed");
    check(off_quiet, "with the option off the game is left as it is");
    check(froze > 2000 && ended > 50 && busy > 2000, "(and the run met all of it)");
    std::printf("  any order: %ld frozen, %ld ended early, %ld left alone for another slow motion\n", froze, ended, busy);
}

}  // namespace

int main() {
    the_punch();
    one_freeze();
    never_over_another();
    always_back();
    rest();
    anything();
    std::printf("hit_stop_test: %d checks, %d failed\n", g_run, g_failed);
    return g_failed == 0 ? 0 : 1;
}
