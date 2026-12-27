// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 101): vr/ability.h and the toss of vr/glider_arms.h on a PC. The left stick's click, right and left handed (the
// buttons are swapped before they come here), what refuses one, what ends a thing that is on; a bomb from the open hand hits whom it is
// thrown at. tools/test_ability.py builds it, whole and broken.
#include <cstdarg>
#include <cstdio>

#include "vr/ability.h"
#include "vr/glider_arms.h"

using namespace tvr;
using quest::Quat;
using quest::Vec3;
static int g_bad = 0;
static void check(bool ok, const char* f, ...) {
    char s[300];
    va_list a;
    va_start(a, f), std::vsnprintf(s, sizeof s, f, a), va_end(a);
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", s);
    if (!ok) g_bad++;
}
static bool in(double t, double a, double b) { return a >= 0 && t >= a && t < b; }

struct Way {
    int hand = 0;
    double down = -1, up = -1, other = -1, face = -1, push = -1, block = -1, stop = -1;  // s; each lasts 0.1 s (push: from then on, over 0.06 s; block, stop: from then on)
    float moves = 0;
    bool runs = false;
};
struct Got {
    int n = 0, no = 0;
    double when = 0;
};
static Got play(const Way& w) {
    ability::Press p;
    Got g;
    for (int i = 0; i < 72 * 4; i++) {
        const double t = i / 72.0;
        SenseButtons b;
        b.hand = w.hand, b.click = w.down >= 0 && t >= w.down && t < w.up, b.other_click = in(t, w.other, w.other + 0.1), b.face = in(t, w.face, w.face + 0.1);
        b.move = w.push >= 0 && t >= w.push ? std::min(1.0f, static_cast<float>((t - w.push) / 0.06)) : w.moves;
        b.blocked = w.block >= 0 && t >= w.block;
        const ability::Press::Now o = p.step(b, !(w.stop >= 0 && t >= w.stop), t, w.runs);
        if (o.made) g.n++, g.when = t;
        if (o.no) g.no = o.no;
    }
    return g;
}
static void presses() {
    using namespace ability;
    for (int hand = 0; hand < 2; hand++) {
        const char* who = hand ? "left-handed" : "right-handed";
        Way c;
        c.hand = hand, c.down = 1, c.up = 1.12;
        const Got a = play(c);
        check(a.n == 1 && a.when >= 1.12 && a.when < 1.32, "%s: a short click, once, as it is let go (%d, %.2f s)", who, a.n, a.when);
    }
    Way w;
    w = Way{}, w.down = 1, w.up = 1.35;
    check(play(w).n == 1, "0.35 s still counts");
    w.up = 1.6;
    check(play(w).n == 0 && play(w).no == kHeldLong, "0.6 s is the game's quick items, and it says so");
    for (const double other : {0.88, 1.02, 1.10, 1.16}) {
        w = Way{}, w.down = 1, w.up = 1.12, w.other = other;
        check(play(w).n == 0, "the other stick's click at %.2f s: the recentre's, none of his", other);
        w.runs = true;
        check(play(w).n == 0, "... nor does it end one");
    }
    w = Way{}, w.down = 1, w.up = 1.12, w.face = 1.03;
    check(play(w).n == 0 && play(w).no == kWithButton, "with a face button it is a serum or the photo");
    w = Way{}, w.down = 1, w.up = 1.12, w.push = 0.97;
    check(play(w).n == 1, "clicked as he sets off: it STARTS");
    w.runs = true;
    check(play(w).n == 0 && play(w).no == kDrivenOut, "a hard push that clicks the stick never ENDS one");
    w = Way{}, w.down = 1, w.up = 1.12, w.moves = 1, w.runs = true;
    check(play(w).n == 1, "a click with the stick held steady at its rim ends it: he runs, he rides");
    w = Way{}, w.down = 1, w.up = 1.12, w.block = 0.9;
    check(play(w).n == 0 && play(w).no == kBlocked, "the game's circles up: none");
    w = Way{}, w.down = 1, w.up = 1.12, w.stop = 0.9;
    check(play(w).n == 0, "no play: none");
    // twice, one after the other: no rest between
    Press p;
    int n = 0;
    for (int i = 0; i < 72 * 3; i++) {
        const double t = i / 72.0;
        SenseButtons b;
        b.click = in(t, 1, 1.1) || in(t, 1.5, 1.6);
        n += p.step(b, true, t, n % 2 == 1).made;
    }
    check(n == 2, "on, and half a second later off: %d", n);
    check(of("speed") == kSpeed && of("glider") == kGlider && of("") == kNone && of("nonsense") == kNone, "the words of characters.txt");
}
static void lasting() {
    using namespace ability;
    World w;
    w.his = w.option = w.play = true, w.player = 7;
    const auto after = [&](auto change, double for_s, bool first = true) {
        Lasting l;
        World v = w;
        if (first) l.begin(0, 7);
        End e = kStill;
        int said = 0;
        for (int i = 1; i < 72 * 3; i++) {
            const double t = i / 72.0;
            v = w;
            if (t >= 1 && t < 1 + for_s) change(v);
            const End k = l.step(v, t);
            if (k != kStill) e = k, said++;
        }
        return said > 1 ? -1 : l.on() && e != kStill ? -2 : static_cast<int>(e);
    };
    check(after([](World&) {}, 9) == kStill, "it goes on as long as he wants");
    check(after([](World& v) { v.play = false; }, 0.1) == kStill && after([](World& v) { v.play = false; }, 1) == kFilm, "a few frames without play are nothing, a scene ends it");
    check(after([](World& v) { v.play = false, v.menu = true; }, 1.5) == kStill, "a menu: it waits");
    check(after([](World& v) { v.player = 8; }, 9) == kLoad && after([](World& v) { v.player = 0; }, 0.2) == kStill, "a load");
    check(after([](World& v) { v.dead = true; }, 9) == kBeaten && after([](World& v) { v.his = false; }, 9) == kSomebodyElse && after([](World& v) { v.his = v.option = false; }, 9) == kOption, "beaten; another character; the option: each says its own why, once");
    for (int e = kHe; e <= kTime; e++) check(said(static_cast<End>(e))[0] != 0, "end %d has its words: %s", e, said(static_cast<End>(e)));
}
static void toss() {
    using namespace glider_arms;
    using glide::dot3;
    const Vec3 up{0, 1, 0};
    int hit = 0, all = 0;
    float worst = 0;
    for (const float ride : {0.0f, 14.0f, 30.0f}) {
        for (const float far : {3.0f, 8.0f, 15.0f, 25.0f, 34.0f}) {
            for (const float high : {-6.0f, 0.0f, 3.0f}) {
                const Vec3 from{0, 1.4f, 0}, to{0.2f * far, 1.0f + high, -far}, his = Vec3{0, 0, -1} * ride;
                Bomb b;
                b.fly(from, toss_speed(from, to, his, up), 0);
                float least = 99;
                Vec3 was = from;
                for (int i = 1; i < 72 * 4; i++) {
                    b.step(up, false, Vec3{0, 0, 0}, up, nullptr, 0, i / 72.0, 1 / 72.0f);
                    const Vec3 at = b.at;
                    const Vec3 way = at - was, m = to - was;
                    const float l2 = dot3(way, way), k = l2 > 0 ? std::clamp(dot3(m, way) / l2, 0.0f, 1.0f) : 0.0f;
                    least = std::min(least, quest::length(was + way * k - to));
                    was = at;
                }
                all++, hit += least < 0.35f, worst = std::max(worst, least);
            }
        }
    }
    check(hit == all, "a bomb by the trigger comes down on him: %d of %d, %.2f m off at the worst", hit, all, static_cast<double>(worst));
    const Vec3 s = toss_speed(Vec3{0, 0, 0}, Vec3{0, 0, -10}, Vec3{0, 0, -30}, up);
    check(-s.z > 30, "never slower than he flies (%.0f m/s at 30)", static_cast<double>(-s.z));
    const Vec3 lost = toss_speed(Vec3{0, 0, 0}, Vec3{0, 0, -400}, Vec3{0, 0, 0}, up);
    check(std::isfinite(lost.x + lost.y + lost.z) && quest::length(lost) > 19 && std::isfinite(quest::length(toss_speed(Vec3{0, 0, 0}, Vec3{0, 5, 0}, Vec3{0, 0, 0}, up))), "out of reach, straight up: still a throw");
    Body who[3];
    who[0].foot = Vec3{0.8f, 0, -10}, who[1].foot = Vec3{-0.2f, 0, -9}, who[2].foot = Vec3{0, 0, -5}, who[2].civilian = true;
    const Vec3 hand{0, 1.2f, 0}, way{0, 0, -1};
    check(toss_at(hand, way, up, who, 3, true, 40) == 1, "the enemy nearest the hand's line, never a passer-by");
    check(toss_at(hand, way, up, who, 3, true, 5) == -1, "nobody behind the wall it points at");
    who[1].foot = Vec3{-3, 0, -9}, who[0].foot = Vec3{9, 0, -9};
    check(toss_at(hand, way, up, who, 3, true, 40) == -1, "nobody beside: it goes where he points");
    who[0].foot = Vec3{1.9f, 0, -10};
    check(toss_at(hand, way, up, who, 1, true, 40) == 0 && toss_at(hand, way, up, who, 1, false, 40) == -1, "the aim's help, and without it only what he points at");
}
int main() {
    presses(), lasting(), toss();
    std::printf("ability_test: %s\n", g_bad ? "FAILED" : "every case holds");
    return g_bad != 0;
}
