// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (session 93): in a fight a tap is a web shot and a hold past the enemies the long web of a swing: the real
// motion.cpp and vr/web_hold.h with made-up hands, enemies and triggers. Build and run: python -I tools/test_web_hold.py.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

#include "vr/motion.h"
#include "vr/web_hold.h"
#include "vr/web_sound.h"
#include "vr/web_taps.h"

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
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
constexpr double kFrame = 1.0 / 72.0;
constexpr float kDeg = 0.01745329f;

quest::Quat look(float yaw, float pitch) {  // yaw to the left, pitch up
    const float cy = std::cos(yaw / 2), sy = std::sin(yaw / 2), cp = std::cos(pitch / 2), sp = std::sin(pitch / 2);
    return quest::Quat{cy * sp, sy * cp, -sy * sp, cy * cp};
}
Vec3 along(float yaw, float pitch) { return quest::rotate(look(yaw, pitch), Vec3{0, 0, -1}); }

struct Hand {
    Vec3 at{0, 1.3f, -0.3f};
    float yaw = 0, pitch = 0, trig = 0, grip = 0;
    bool there = true;
};
struct World {
    Motion m;
    MotionSettings st;
    std::vector<Vec3> foes{Vec3{0, 1.2f, -4}};
    int foe_n = -2;  // (-2: as many as `foes`)
    Hand h[2];
    bool fighting = true, exit = true, a = false, air = false, a_prompt = false;
    bool held[2] = {false, false};
    double now = 100;
    // counted
    int taps[2] = {}, shots[2] = {}, lets[2] = {}, longs[3] = {}, late = 0, leaves = 0, r2 = 0, b = 0, pulled = 0, punches = 0, told = 0;
    bool auto_hold = true;
    MotionEvents ev;
    PadOut out;
    World() {
        h[0].at.x = -0.2f, h[1].at.x = 0.2f;
        m.configure(st);
    }
    void set() { m.configure(st); }
    void frame() {
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};
        for (int i = 0; i < 2; i++) {
            fi.hand_valid[i] = true;
            fi.hand_grip[i] = fi.hand_aim[i] = quest::Pose{h[i].at, look(h[i].yaw, h[i].pitch)};
        }
        fi.controls.left_trigger = h[0].trig, fi.controls.right_trigger = h[1].trig;
        fi.controls.left_grip = h[0].grip, fi.controls.right_grip = h[1].grip;
        fi.controls.a = a;
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = static_cast<float>(kFrame);
        in.play = true;
        in.fighting = in.combat = fighting;
        in.in_air = air;
        in.a_prompt = a_prompt;
        in.foes = foes.data();
        in.foe_n = foe_n == -2 ? static_cast<int>(foes.size()) : foe_n;
        in.fight_exit = exit;
        for (int i = 0; i < 2; i++) {
            in.web_there[i] = h[i].there;
            in.web_held[i] = held[i];
            in.web_dir[i] = along(h[i].yaw, h[i].pitch);
        }
        out = PadOut{};
        ev = m.update(in, out);
        for (int i = 0; i < 2; i++) {
            taps[i] += ev.web_tap[i], shots[i] += ev.web_shot[i], lets[i] += ev.web_let_go[i];
            longs[ev.web_long[i]]++;
            late += ev.tap_late[i], pulled += ev.web_pulled[i], punches += ev.punched[i], told += ev.tap_held[i];
        }
        leaves += ev.fight_leave, r2 += out.value[2] != 0, b += out.value[16] != 0;
        now += kFrame;
    }
    void run(double s) {
        for (int n = static_cast<int>(s / kFrame + 0.5); n > 0; n--) frame();
    }
    void pull(int i, double s) {
        h[i].trig = 1;
        run(s);
        h[i].trig = 0;
    }
};

void aims() {
    std::printf("-- where a hand points\n");
    const Vec3 hand{0, 1.3f, 0};
    const Vec3 one[1] = {Vec3{0, 1.2f, -5}};
    using namespace web_hold;
    check(aim_of(hand, along(0, 0), one, 1, false) == kAtEnemy, "at him: at him");
    check(aim_of(hand, along(0, 30 * kDeg), one, 1, false) == kAtEnemy, "30 degrees over him: still at him");
    check(aim_of(hand, along(0, 38 * kDeg), one, 1, false) == kPast, "38 over him: past him (a hold is a long web)");
    check(aim_of(hand, along(0, 50 * kDeg), one, 1, false) == kClear, "50 over him: clear of him");
    check(aim_of(hand, along(0, 50 * kDeg), one, 1, true) == kPast, "... not while he taps or punches");
    check(aim_of(hand, along(0, 70 * kDeg), one, 1, true) == kClear, "... 70 is, even then");
    check(aim_of(hand, along(100 * kDeg, 5 * kDeg), one, 1, false) == kClear, "beside and level: clear");
    check(aim_of(hand, along(180 * kDeg, -30 * kDeg), one, 1, false) == kAtEnemy, "down at the street: nothing");
    check(aim_of(hand, along(180 * kDeg, 5 * kDeg), one, -1, false) == kUnknown, "enemies not read: not known");
    check(aim_of(hand, along(0, 5 * kDeg), one, 0, false) == kClear, "none there: clear");
    const Vec3 bad[2] = {Vec3{0, 1.2f, 5}, Vec3{std::nanf(""), 0, 0}};
    check(aim_of(hand, along(0, 50 * kDeg), bad, 2, false) == kUnknown, "one with no place: not known");
    const Vec3 high[1] = {Vec3{0, 6, -2}};
    check(aim_of(hand, along(90 * kDeg, 85 * kDeg), high, 1, false) == kAtEnemy, "one up over him, the hand near straight up: at him, whatever the yaw");
    const Vec3 close[1] = {Vec3{0, 1.2f, -0.5f}};
    check(aim_of(hand, along(120 * kDeg, 0), close, 1, false) == kAtEnemy, "one right by him: level is at him");
    check(!holds(3, 5) && !holds(20, 0) && holds(20, 3) && holds(25, -9) && !holds(25, -2), "a wall holds; the street and what is near do not");
    Seen s;
    check(!s.ask(1, Vec3{0, 0, -1}), "nothing asked: no");
    s.heard(1, Vec3{0, 0, -1}, true);
    check(s.ask(1.2, Vec3{0, 0, -1}) && !s.ask(1.3, Vec3{0, 0, -1}) && !s.ask(1.1, along(20 * kDeg, 0)), "kept a quarter of a second, that way alone");
}

void random_taps() {
    std::printf("-- taps meant for enemies are never ropes\n");
    std::mt19937 rng(93);
    const auto u = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    long taps = 0, ropes = 0, seen = 0, first = 0;
    for (int fight = 0; fight < 3000; fight++) {
        World w;
        w.foes.clear();
        for (int n = 1 + static_cast<int>(rng() % 6); n > 0; n--) {
            const float a = u(-3.1f, 3.1f), d = u(1.2f, 14);
            w.foes.push_back(Vec3{std::sin(a) * d, 1.2f + (rng() % 5 == 0 ? u(0, 3) : 0.0f), -std::cos(a) * d});
        }
        w.run(0.7);
        const int hand = static_cast<int>(rng() % 2);
        for (int t = 0; t < 6; t++) {
            const int i = rng() % 3 == 0 ? 1 - hand : hand;
            const Vec3& e = w.foes[rng() % w.foes.size()];
            const float dx = e.x - w.h[i].at.x, dy = e.y - w.h[i].at.y, dz = e.z - w.h[i].at.z;
            // sloppy: 40 degrees beside him, 28 above, 35 below at most
            w.h[i].yaw = std::atan2(-dx, -dz) + u(-40, 40) * kDeg;
            w.h[i].pitch = std::atan2(dy, std::sqrt(dx * dx + dz * dz)) + u(-35, 28) * kDeg;
            const int was = w.taps[0] + w.taps[1];
            w.frame();
            w.h[i].trig = 1;
            w.frame();
            first += w.taps[0] + w.taps[1] - was;  // (its tap in the very frame of the pull)
            w.run(u(0.04f, 0.26f));
            w.h[i].trig = 0;
            w.run(u(0.05f, 0.2f));
            taps++;
        }
        ropes += w.shots[0] + w.shots[1];
        seen += w.taps[0] + w.taps[1];
    }
    check(ropes == 0, "%ld taps in 3000 fights, up to 40 degrees off the one meant: %ld ropes", taps, ropes);
    check(seen == taps && first == taps, "... each one web shot, in the frame of its pull (%ld, %ld)", seen, first);
}

void the_hold(int i, bool lefty) {
    std::printf("-- the hold, the %s hand%s\n", i == 0 ? "left" : "right", lefty ? ", left-handed" : "");
    World w;
    w.st.left_handed = lefty;
    w.set();
    w.run(0.7);
    w.h[i].pitch = 50 * kDeg;
    w.frame();
    w.h[i].trig = 1;
    w.frame();
    check(w.shots[i] == 1 && w.taps[i] == 0 && w.longs[1] == 1 && w.b == 0, "clear of them, something there: the long web in the frame of the pull, no web shot, no B");
    w.run(0.5);
    check(w.lets[i] == 0 && w.m.web_out(i) && w.r2 == 0 && w.leaves == 0, "... it stays out in the fight, he stays in the fight");
    // the other hand still taps
    w.pull(1 - i, 0.1);
    w.run(0.1);
    check(w.taps[1 - i] == 1, "... the other hand's tap is a web shot");
    w.held[i] = true;
    w.run(0.2);
    for (int k = 0; k < 10; k++) w.h[i].at.z += 0.03f, w.h[i].at.y -= 0.025f, w.frame();
    check(w.pulled == 1 && w.out.value[2] != 0 && w.ev.fight_leave, "the hand pulled back: he leaves the fight, R2 down for the jump");
    w.fighting = false;
    w.air = true;
    w.run(0.3);
    check(w.out.value[2] != 0 && !w.ev.fight_leave && w.m.web_out(i), "out of it and up: he swings on it");
    w.h[i].trig = 0;
    w.run(0.1);
    check(w.lets[i] == 1 && w.out.value[2] == 0 && !w.m.web_out(i), "let go: the web and R2 are");
    // held past them, not clear: a shot, then the web
    World v;
    v.st.left_handed = lefty;
    v.set();
    v.run(0.7);
    v.h[i].pitch = 38 * kDeg;
    v.h[i].trig = 1;
    v.run(0.25);
    check(v.taps[i] == 1 && v.shots[i] == 0, "past them but not clear: a web shot at the pull");
    v.run(0.15);
    check(v.shots[i] == 1 && v.told == 1 && v.longs[2] == 1 && v.out.value[16] == 0, "... held on: the long web, B up");
    v.h[i].trig = 0;
    v.run(0.1);
    check(v.lets[i] == 1 && v.taps[i] == 1, "... let go: gone, no more shots");
    // held at him: the seal
    World s;
    s.run(0.7);
    s.h[i].trig = 1;
    s.run(1.0);
    check(s.taps[i] == 1 && s.told == 1 && s.shots[i] == 0 && s.out.value[16] != 0 && s.r2 == 0, "held at an enemy: a shot, then B held (the wrap), no rope");
}

void early() {
    std::printf("-- a clear pull let go at once\n");
    for (int i = 0; i < 2; i++) {
        World w;
        w.run(0.7);
        w.h[i].pitch = 50 * kDeg;
        w.frame();
        w.pull(i, 0.09);
        w.frame();
        check(w.shots[i] == 1 && w.lets[i] == 1 && w.taps[i] == 1 && w.late == 1 && !w.m.web_out(i), "the web let go, the shot given in that frame");
        w.run(0.05);
        w.h[i].trig = 1;
        w.frame();
        check(w.taps[i] == 2 && w.shots[i] == 1, "... a second tap 60 ms later is a web shot at once");
        w.h[i].trig = 0;
        w.run(0.05);
        check(!w.m.web_out(i), "... nothing left in the hand");
    }
    // the trigger only let back half way: tap after tap
    World w;
    w.run(0.7);
    w.h[1].pitch = 50 * kDeg;
    for (int k = 0; k < 8; k++) {
        w.h[1].trig = 1;
        w.run(0.07);
        w.h[1].trig = 0.42f;
        w.run(0.07);
    }
    check(w.taps[1] == 8 && w.shots[1] == w.lets[1] && !w.m.web_out(1), "8 quick taps, the trigger never let right out: 8 web shots (%d), no web left (%d shot, %d let go)", w.taps[1], w.shots[1], w.lets[1]);
}

void stuck() {
    std::printf("-- a fight that keeps him\n");
    World w;
    w.exit = false;
    w.run(0.7);
    w.h[1].pitch = 50 * kDeg;
    w.pull(1, 0.8);
    w.run(0.1);
    check(w.shots[1] == 0 && w.taps[1] == 1 && w.told == 1 && w.b > 20, "he may not leave it: a shot, then B held, as it was");
    World v;
    v.held[1] = true;
    v.run(0.7);
    v.h[1].pitch = 50 * kDeg;
    v.h[1].trig = 1;
    v.run(0.2);
    for (int k = 0; k < 10; k++) v.h[1].at.z += 0.03f, v.h[1].at.y -= 0.025f, v.frame();
    v.run(1.0);
    check(v.pulled == 1 && v.out.value[2] != 0, "pulled, the fight still on: R2 and the asking go on for a while");
    v.run(0.5);
    check(v.lets[1] == 1 && v.out.value[2] == 0 && !v.ev.fight_leave && !v.m.web_out(1), "... then the web is let go, R2 up");
    v.h[1].trig = 0;
    v.run(0.3);
    v.h[1].pitch = 0;
    const int was = v.taps[1];
    v.pull(1, 0.1);
    v.run(0.1);
    check(v.taps[1] == was + 1, "... and the next tap is a web shot");
    World x;
    x.held[1] = true;
    x.run(0.7);
    x.h[1].pitch = 50 * kDeg;
    x.h[1].trig = 1;
    x.run(0.3);
    x.exit = false;
    x.frame();
    check(x.lets[1] == 1 && !x.m.web_out(1), "the fight closes on him with the web out: let go at once");
}

void own_style() {
    std::printf("-- the game's own swing style\n");
    World w;
    w.st.swing_style = 1;
    w.set();
    w.run(0.7);
    w.h[1].pitch = 50 * kDeg;
    w.pull(1, 0.12);
    w.run(0.1);
    check(w.taps[1] == 1 && w.r2 == 0, "clear, let go at once: a web shot, no jump");
    w.run(0.8);
    w.h[1].trig = 1;
    w.run(0.15);
    check(w.r2 == 0 && w.taps[1] == 1, "held: nothing yet");
    w.run(0.15);
    check(w.out.value[2] != 0 && w.ev.fight_leave && w.shots[1] == 0, "... then R2 and out of the fight");
    w.fighting = false;
    w.air = true;
    w.run(0.3);
    check(w.out.value[2] != 0, "... the swing goes on while it is held");
    w.h[1].trig = 0;
    w.run(0.1);
    check(w.out.value[2] == 0, "... and ends with it");
}

void a_jump() {
    std::printf("-- A out of a fight\n");
    World w;
    w.run(0.7);
    w.a = true;
    w.run(0.1);
    w.a = false;
    check(w.leaves > 0 && w.out.value[2] != 0, "A: he leaves it, R2 down");
    w.run(0.3);
    check(w.out.value[2] != 0, "... R2 stays down till he is off, A let go or not");
    w.fighting = false;
    w.air = true;
    w.run(0.05);
    check(w.out.value[2] == 0, "... and up once he is in the air");
    World p;
    p.a_prompt = true;
    p.run(0.7);
    p.a_prompt = false;
    p.run(0.2);
    p.a = true;
    p.run(0.3);
    check(p.leaves == 0, "just after the finisher's prompt: no leaving");
    World e;
    e.exit = false;
    e.run(0.7);
    e.a = true;
    e.run(0.5);
    check(e.leaves == 0, "a fight he may not leave: none");
}

// The option off, or nothing known: the pad and the events bit for bit what they are without any of it
void golden() {
    std::printf("-- off, or not known: as it was\n");
    for (const int kind : {0, 1, 2}) {
        std::mt19937 rng(7 + kind);
        World a, b;
        a.foe_n = -1, a.exit = false, a.h[0].there = a.h[1].there = false;  // (1.0.0: none of the new fields)
        if (kind == 0) b.st.fight_long_web = false, b.set();
        if (kind == 1) b.foe_n = -1;
        if (kind == 2) b.h[0].there = b.h[1].there = false, b.exit = true;
        long diff = 0, frames = 0;
        for (int k = 0; k < 200000; k++) {
            if (rng() % 9 == 0) {
                const int i = static_cast<int>(rng() % 2);
                const float t = rng() % 2 ? 1.0f : rng() % 3 ? 0.0f : 0.45f, g = rng() % 5 == 0 ? 1.0f : 0.0f;
                const float y = static_cast<float>(rng() % 628) * 0.01f, p = static_cast<float>(rng() % 200) * 0.01f - 0.8f;
                const Vec3 at{(i ? 0.2f : -0.2f) + static_cast<float>(rng() % 20) * 0.01f, 1.1f + static_cast<float>(rng() % 40) * 0.01f, -0.2f - static_cast<float>(rng() % 40) * 0.01f};
                for (World* w : {&a, &b}) w->h[i].trig = t, w->h[i].grip = g, w->h[i].yaw = y, w->h[i].pitch = p, w->h[i].at = at;
            }
            if (rng() % 400 == 0) a.fighting = b.fighting = rng() % 4 != 0;
            if (rng() % 500 == 0) a.air = b.air = rng() % 3 == 0;
            if (kind == 0 && rng() % 200 == 0) a.a = b.a = !a.a;  // (the others: he may leave, so A leaves; everything else the same)
            a.frame(), b.frame();
            frames++;
            bool same = true;
            for (std::size_t i = 0; i < sizeof a.out.value / sizeof a.out.value[0]; i++) same = same && a.out.value[i] == b.out.value[i];
            for (int i = 0; i < 2; i++) same = same && a.ev.web_tap[i] == b.ev.web_tap[i] && a.ev.web_shot[i] == b.ev.web_shot[i] && a.ev.punched[i] == b.ev.punched[i] && a.ev.tap_held[i] == b.ev.tap_held[i] && a.ev.web_let_go[i] == b.ev.web_let_go[i];
            diff += same ? 0 : 1;
        }
        check(diff == 0, "%s: %ld frames, %ld differ", kind == 0 ? "the option off" : kind == 1 ? "the enemies not read" : "nothing there for a web", frames, diff);
    }
}

// 1.0.1 (item 77; the lead's review): one pull is heard once. The real motion, the real taps (web_taps.h) and the real web sounds
// (web_sound.h) with the game's web balls: a clip of 266.7 ms, a ball and its sound at 100 and 233 ms, begun `lag` s after the tap.
struct Heard {
    int port = 0, game = 0, out = 0;
};
Heard listen(int hand, float yaw, float pitch, double held, bool sounds, double lag, double other, bool the_wrap = false) {
    World w;
    w.st.fight_long_web = true;
    w.set();
    w.fighting = w.exit = true;
    w.h[0].there = w.h[1].there = !the_wrap;
    w.h[hand].yaw = yaw, w.h[hand].pitch = pitch;
    Heard n;
    web_taps::Taps taps;
    web_sound::ShotSound snd[2];
    bool sounded[2] = {false, false};
    double clip = -1;
    int ball = 0;
    for (int k = 0; k < 30; k++) w.frame();
    const double t0 = w.now;
    while (w.now - t0 < 1.6) {
        const double t = w.now - t0;
        w.h[hand].trig = t < held ? 1.0f : 0.0f;
        w.h[1 - hand].yaw = w.h[1 - hand].pitch = 0;
        w.h[1 - hand].trig = other >= 0 && t >= other && t < other + 0.08 ? 1.0f : 0.0f;
        w.frame();
        for (int h = 0; h < 2; h++) {
            const bool heard = w.ev.tap_late[h] && snd[h].let_go_as_tap(w.now, false, sounded[h]);
            if (w.ev.web_tap[h]) taps.tap(h, w.now, heard), taps.aimed(h);
            if (w.ev.tap_held[h]) taps.held(h, w.now);
            if (w.ev.web_shot[h]) {
                snd[h].trigger(w.now, sounds);
                sounded[h] = snd[h].leaves(w.now, 0.35);
                snd[h].left(w.now, sounded[h]);
                n.port += sounded[h] ? 1 : 0;
            }
        }
        taps.tick(w.now);
        if (clip < 0 && taps.waiting() && w.now - taps.ask[taps.oldest()].at >= lag) clip = w.now, ball = 0, taps.begin(web_taps::kBallSkill, w.now);
        if (clip >= 0) {
            for (; ball < 2 && w.now - clip >= (ball == 0 ? 0.100 : 0.233); ball++) {
                taps.ball(w.now);
                (taps.hush(w.now) ? n.out : n.game)++;
            }
            if (w.now - clip >= 0.2667) clip = -1, taps.end();
        }
    }
    return n;
}

void one_sound() {
    for (int h = 0; h < 2; h++) {
        for (double lag : {0.0, 0.05, 0.2}) {
            for (double held : {0.03, 0.10, 0.20, 0.27}) {
                const Heard a = listen(h, 3.1f, 0.3f, held, true, lag, -1);
                check(a.port == 1 && a.game == 0 && a.out == 2, "hand %d, let go after %.0f ms: heard once (its long web %d, the game's shot %d, left out %d)", h, held * 1000, a.port, a.game, a.out);
                const Heard b = listen(h, 3.1f, 0.3f, held, false, lag, -1);
                check(b.port == 0 && b.game == 2 && b.out == 0, "hand %d: its long web could not sound: the game's shot does (%d, %d)", h, b.port, b.game);
            }
        }
        const Heard held = listen(h, 3.1f, 0.3f, 0.9, true, 0.0, -1);
        check(held.port == 1 && held.game == 0 && held.out == 0, "hand %d, held: heard once, at the pull (%d, %d)", h, held.port, held.game);
        const Heard tap = listen(h, 0.0f, 0.0f, 0.08, true, 0.0, -1), wrap = listen(h, 0.0f, 0.0f, 0.9, true, 0.0, -1, true);
        check(tap.port == 0 && tap.game == 2 && tap.out == 0, "hand %d, a tap at an enemy: the game's own sounds (%d, %d)", h, tap.port, tap.game);
        check(wrap.port == 0 && wrap.game == 2 && wrap.out == 0, "hand %d, the wrap: as it was (%d, %d)", h, wrap.port, wrap.game);
        const Heard margin = listen(h, 0.0f, 0.66f, 0.9, true, 0.0, -1);
        check(margin.port == 1 && margin.game == 2 && margin.out == 0, "hand %d, held from beside him: the shot, then the long web, each heard as it leaves (%d, %d)", h, margin.port, margin.game);
        const Heard two = listen(h, 3.1f, 0.3f, 0.10, true, 0.0, 0.13);
        check(two.port == 1 && two.game >= 1, "hand %d, the other hand's tap on its second ball is heard (%d)", h, two.game);
    }
    web_taps::Taps t;  // a web combo: its first web is the pull's (the game sounds it twice within 33 ms), the rest its own
    t.tap(0, 1.0, true);
    t.begin(76, 1.05);
    check(t.hush(1.35) && t.hush(1.383) && !t.hush(1.60), "a web combo of such a pull: its first web alone is left out");
    t.tap(1, 2.0, false);
    t.begin(76, 2.05);
    check(!t.hush(2.35), "a web combo of a plain tap keeps every sound");
    t.tap(0, 3.0, true);
    t.begin(web_taps::kBallSkill, 3.02);
    t.begin(1, 3.05);
    check(!t.hush(3.1), "a blow after it: nothing of it is left out");
}

}  // namespace

int main() {
    aims();
    random_taps();
    for (int i = 0; i < 2; i++) the_hold(i, false), the_hold(i, true);
    early();
    stuck();
    own_style();
    a_jump();
    golden();
    one_sound();
    std::printf("web_hold_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
