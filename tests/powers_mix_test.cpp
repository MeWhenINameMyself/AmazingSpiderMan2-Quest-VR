// SPDX-License-Identifier: GPL-3.0-or-later
// vr/powers_mix.h (item 89b): who has which power by the mix, what a hand's trigger sends out, what flies, burns and freezes.
#include <cstdio>
#include <cstring>

#include "vr/characters.h"
#include "vr/powers_mix.h"

using namespace tvr::powers;
namespace glider_arms = tvr::glider_arms;
static int g_all = 0, g_bad = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) g_bad++, std::printf("FAIL %d: ", __LINE__), std::printf(__VA_ARGS__), std::printf("\n"); } while (0)
constexpr double kDt = 1 / 72.0;

struct Run {
    HandAttack a;
    double now = 10;
    int shots = 0, bites = 0;
    double streamed = 0;
    float charge = 0;
    bool cool = false, too_hot = false, in_hand = false;
    HandSends step(Attack k, bool can, bool pull, bool away = false, bool endless = false) {
        const HandSends o = a.step(k, can, pull, away, endless, now, static_cast<float>(kDt));
        now += kDt, shots += o.shoots, bites += o.bites, streamed += o.streams ? kDt : 0, cool = cool || o.cool, too_hot = too_hot || o.too_hot, in_hand = o.in_hand;
        if (o.shoots) charge = o.charge;
        return o;
    }
    void hold(Attack k, double s, bool can = true, bool pull = true, bool endless = false) { for (double t = 0; t < s; t += kDt) step(k, can, pull, false, endless); }
};

static void the_mix() {
    int own[kMixN];
    std::fill(own, own + kMixN, -1);
    const std::vector<std::string> miles = {"shock", "camouflage", "comic"};
    CHECK(mixed(miles, own) == miles, "nothing chosen: his own");
    own[mix_index("shock")] = 0, own[mix_index("fire")] = 1, own[mix_index("camouflage")] = 1;
    const std::vector<std::string> now = mixed(miles, own);
    CHECK((now == std::vector<std::string>{"camouflage", "comic", "fire"}), "Off takes, On gives, once each (%zu)", now.size());
    for (const MixRow& r : kMix) CHECK(tvr::chars::known(tvr::chars::kPowers, r.word), "%s: a word of characters.txt", r.word);
    for (const std::string_view w : tvr::chars::kPowers) CHECK(w == "comic" || mix_index(w) >= 0, "%.*s: in the mix (comic has an option of its own)", static_cast<int>(w.size()), w.data());
}

static void whose_hand() {
    const int automatic[2] = {-1, -1};
    Attack h[2];
    hands_have({"heavy"}, automatic, false, h);
    CHECK(h[0] == kNoAttack && h[1] == kNoAttack, "none of them: his fists are fists");
    hands_have({"ki"}, automatic, false, h);
    CHECK(h[0] == kKi && h[1] == kKi, "one: both hands");
    hands_have({"disc", "flight", "repulsor"}, automatic, false, h);
    CHECK(h[1] == kRepulsor && h[0] == kDisc, "two: the first in the better hand");
    hands_have({"disc", "repulsor"}, automatic, true, h);
    CHECK(h[0] == kRepulsor && h[1] == kDisc, "left-handed: the other way round");
    const int pick[2] = {-2, kFire};
    hands_have({"disc", "repulsor"}, pick, false, h);
    CHECK(h[0] == kNoAttack && h[1] == kFire, "picked: that, or none");
}

static void a_trigger() {
    {  // a trigger that was down as the hand closed is no pull; a hand that is not closed sends nothing
        Run r;
        r.hold(kRepulsor, 0.5, false, true), r.hold(kRepulsor, 0.5, true, true);
        CHECK(r.shots == 0, "held from before: nothing (%d)", r.shots);
        r.step(kRepulsor, true, false), r.step(kRepulsor, true, true);
        CHECK(r.shots == 1, "pulled anew: one at once");
        r.hold(kRepulsor, 0.41);
        CHECK(r.shots == 1, "not two in its rest");
        r.hold(kRepulsor, 0.90);
        CHECK(r.shots == 4 || r.shots == 3, "held: on and on (%d)", r.shots);
    }
    {  // tapping faster than its rest is no way round it
        Run r;
        for (int i = 0; i < 72 * 4; i++) r.step(kRepulsor, true, i % 8 < 4);
        CHECK(r.shots <= 10 && r.shots >= 7, "4 s of fast taps: %d", r.shots);
    }
    {  // a stream: bites by its rest, hot after 3 s, none before it is cool enough, told both times
        Run r;
        r.step(kBeam, true, false), r.hold(kBeam, 5);
        CHECK(r.streamed > 2.9 && r.streamed < 3.1 && r.bites >= 14 && r.bites <= 16, "%.2f s of it, %d bites", r.streamed, r.bites);
        r.step(kBeam, true, false), r.step(kBeam, true, true);
        CHECK(r.too_hot && !r.cool, "too hot: told");
        r.hold(kBeam, 2.7, true, false);
        CHECK(r.cool, "cool again: told");
        const double was = r.streamed;
        r.hold(kBeam, 0.5);
        CHECK(r.streamed > was + 0.4, "... and it goes on");
        Run e;
        e.step(kBeam, true, false), e.hold(kBeam, 8, true, true, true);
        CHECK(e.streamed > 7.9, "Infinite Spidey: never hot");
    }
    {  // a ball grows, and flies as he lets go; the hand opened first: it is gone
        Run r;
        r.step(kKi, true, false), r.hold(kKi, 1.5);
        CHECK(r.in_hand && r.shots == 0, "it grows in the hand");
        r.step(kKi, true, false);
        CHECK(r.shots == 1 && r.charge > 0.99f, "let go: whole (%g)", static_cast<double>(r.charge));
        r.hold(kKi, 0.5, true, false), r.hold(kKi, 0.05), r.step(kKi, true, false);
        CHECK(r.shots == 2 && r.charge < 0.01f, "a tap: a small one");
        r.hold(kKi, 0.6), r.step(kKi, false, true), r.step(kKi, false, false);
        CHECK(r.shots == 2, "the hand opened: none");
    }
    {  // a disc on its way is not in the hand
        Run r;
        r.step(kDisc, true, false), r.step(kDisc, true, true, true);
        CHECK(!r.in_hand, "it is out there still");
        r.step(kDisc, true, false, false), r.step(kDisc, true, true, false);
        CHECK(r.in_hand, "back: in the hand");
    }
    {  // another power in that hand: nothing of the one before goes off
        Run r;
        r.step(kKi, true, false), r.hold(kKi, 1.0), r.step(kRepulsor, true, true), r.step(kRepulsor, true, false);
        CHECK(r.shots == 0, "changed with the trigger down: nothing");
    }
}

static void it_flies() {
    const Vec3 up{0, 0, 1};
    Body who[3] = {{7, false, {0, 20, 0}, 1.8f}, {8, false, {3, 22, 0}, 1.8f}, {9, true, {0, 10, 0}, 1.8f}};
    for (const Attack a : {kRepulsor, kRockets, kKi, kMagic}) {  // each finds a man 20 m off from a line some degrees beside him, past a passer-by
        const float off = kAttack[a].help * 0.8f;
        Flier f = launched(a, 1, 0.5f, {0, 0, 1.3f}, {std::sin(off), std::cos(off), 0}, {}, 7, 0);
        int met = -1;
        for (int i = 0; i < 400 && met < 0; i++) {
            const Vec3 to = next(f, true, glider_arms::middle(who[0], up), 1 / 72.0f);
            met = touches(f, f.at, to, up, who, 3, 0.05f, nullptr);
            f.at = to;
        }
        CHECK(met == 0, "%s gets to him (%d)", kAttack[a].word, met);
    }
    {  // fast things do not pass through him between two frames
        Flier f = launched(kRepulsor, 1, 0, {0, 0, 1.3f}, {0, 1, 0}, {}, 0, 0);
        CHECK(touches(f, {0, 19.0f, 1.3f}, {0, 21.0f, 1.3f}, up, who, 3, 0.05f, nullptr) == 0, "a step of 2 m through him meets him");
    }
    {  // the disc: thrown by the arm; one after another, never the same twice; home at last, into a hand that moved
        Flier f = launched(kDisc, 1, 0, {0, 0, 1.3f}, {1, 0, 0}, {0, 6, 0}, 7, 0);
        CHECK(f.v.y > 13 && std::fabs(f.v.x) < 0.1f, "the way of the arm, not of the finger");
        const Flier slow = launched(kDisc, 1, 0, {0, 0, 1.3f}, {1, 0, 0}, {0, 0.5f, 0}, 7, 0);
        CHECK(slow.v.x > 20, "only let go: where the hand points");
        Vec3 hand{1, 0, 1.4f};
        bool home = false;
        double t = 0;
        for (; t < 6 && !home; t += kDt) {
            const int goal = f.met_n == 0 ? 0 : 1;
            f.back = f.back || f.met_n == 2;
            const Vec3 to = next(f, true, f.back ? hand : glider_arms::middle(who[goal], up), static_cast<float>(kDt));
            const int m = f.back ? -1 : touches(f, f.at, to, up, who, 3, 0.1f, nullptr);
            if (m >= 0) f.met[f.met_n++] = who[m].id;
            f.at = to, home = f.back && quest::length(f.at - hand) < 0.4f;
        }
        CHECK(f.met_n == 2 && f.met[0] == 7 && f.met[1] == 8 && home && t < 3.5, "two of them, then home after %.1f s (%d met)", t, f.met_n);
    }
    {  // a burst: all of it in its middle, less outside, nothing past it; a whole ball reaches farther and strikes harder
        Flier small = launched(kKi, 0, 0, {}, {1, 0, 0}, {}, 0, 0), whole = launched(kKi, 0, 1, {}, {1, 0, 0}, {}, 0, 0);
        CHECK(burst_round(whole) > 3 * burst_round(small) && burst_punches(whole, 0) > 2.5f * burst_punches(small, 0), "whole: %g m, %g punches", static_cast<double>(burst_round(whole)), static_cast<double>(burst_punches(whole, 0)));
        CHECK(burst_punches(whole, 9) == 0 && burst_punches(whole, 1.5f) < burst_punches(whole, 0) && burst_punches(whole, 1.5f) > 0, "less and less with the way");
        CHECK(burst_punches(whole, 0) <= 4, "never more than a combo's worth");
    }
    {  // garbage in: finite out
        Flier f = launched(kRockets, 0, 0, {}, {0, 0, 0}, {}, 0, 0);
        next(f, true, f.at, 1 / 72.0f);
        CHECK(std::isfinite(f.v.x + f.v.y + f.v.z) && quest::length(f.v) > 1, "no way given: some way");
        const Vec3 b = bent({1, 0, 0}, {-1, 0, 0}, 0.1f);
        CHECK(std::isfinite(b.x) && std::fabs(quest::length(b) - 1) < 1e-3f && b.x > 0.9f, "right behind it: it turns round, some side");
    }
}

static void ice_and_fire() {
    Weather w;
    double now = 5;
    int frozen = 0, bites = 0;
    for (; frozen == 0 && bites < 20; now += 0.25) bites++, frozen += w.freeze(3, 0.25, now);
    CHECK(frozen == 1 && bites == 4, "frozen after %d bites", bites);
    for (int i = 0; i < 8; i++, now += 0.25) frozen += w.freeze(3, 0.25, now);
    CHECK(frozen == 1, "not again at once");
    Weather slow;
    frozen = 0;
    for (int i = 0; i < 30; i++) frozen += slow.freeze(4, 0.25, 5 + 2.0 * i);
    CHECK(frozen == 0, "a breath every two seconds freezes nobody");
    int burns = 0;
    w.light(6, 100);
    for (double t = 100; t < 110; t += kDt) for (Weather::One& o : w.one) burns += w.burns(o, t);
    CHECK(burns == 3 || burns == 2, "lit once: it burns %d times, then it is out", burns);
    for (int i = 0; i < 60; i++) w.light(1000 + i, 200 + i * 0.1);
    CHECK(w.of(1059, 206).id == 1059, "more people than places: the oldest go");
}

static void he_heals() {
    Healing h;
    float given = 0;
    double now = 0.1;
    h.step(40, 0, 0.01f), h.step(30, now, 0.01f);
    for (; now < 3.0; now += kDt) given += h.step(30, now, static_cast<float>(kDt));
    CHECK(given == 0, "struck just now: nothing");
    float life = 30;
    for (const double end = now + 20; now < end; now += kDt) life = std::min(100.0f, life + 100 * h.step(life, now, static_cast<float>(kDt)));
    CHECK(life > 99.9f, "whole again: %g", static_cast<double>(life));
    CHECK(h.step(0, now, 1) == 0 && h.step(NAN, now + 1, 1) == 0, "the dead stay dead");
}

static void his_shield() {
    const auto hold = [](ShieldArm& a, int h, float s, float up = -0.12f, float ahead = 0.32f, float across = 0.95f, float speed = 0.2f, bool can = true) {
        bool on = false;
        static double now = 50;
        for (const double end = now + s; now < end; now += kDt) on = a.step(h, can, h == 0 ? -0.1f : 0.1f, up, ahead, h == 0 ? across : -across, speed, now);
        return on;
    };
    for (const int h : {0, 1}) {
        ShieldArm a;
        CHECK(!hold(a, h, 0.08f) && hold(a, h, 0.10f), "up after %g s", ShieldArm::kFor);
        CHECK(hold(a, h, 0.10f, -0.12f, 0.32f, 0.2f) && !hold(a, h, 0.15f, -0.12f, 0.32f, 0.2f), "down %g s after the arm turned away", ShieldArm::kGoes);
        CHECK(!hold(a, h, 0.5f, -0.12f, 0.32f, -0.9f), "the arm the other way (a swing of his arm outwards): none");
        CHECK(!hold(a, h, 0.5f, 0.30f), "over his head: none");
        CHECK(!hold(a, h, 0.5f, -0.60f), "at his belt: none");
        CHECK(!hold(a, h, 0.5f, -0.12f, 0.05f), "on his chest: none");
        CHECK(!hold(a, h, 0.5f, -0.12f, 0.32f, 0.95f, 4), "a blow sideways: none");
        CHECK(!hold(a, h, 0.5f, -0.12f, 0.32f, 0.95f, 0.2f, false), "not allowed: none");
        CHECK(hold(a, h, 0.5f, -0.12f, 0.32f, 0.95f) && hold(a, h, 0.5f, -0.12f, 0.32f, 0.45f, 4), "up, it stays up through a push");
        CHECK(!hold(a, h, 0.03f, -0.12f, 0.32f, 0.95f, 0.2f, false), "a menu: down at once");
        CHECK(!hold(a, h, 0.5f, NAN), "a broken number: none");
    }
}

int main() {
    the_mix(), whose_hand(), a_trigger(), it_flies(), ice_and_fire(), he_heals(), his_shield();
    std::printf("powers_mix_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
