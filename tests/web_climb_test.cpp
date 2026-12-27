// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 11): climbing a web by the web trigger (src/native/vr/web_climb.h) with the real motion.cpp, on the PC.
// Build and run: python -I tools/test_web_climb.py. Exit 0 when every case holds.
#include <cstdarg>
#include <cstdio>
#include <random>

#include "vr/motion.h"
#include "vr/web_climb.h"

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Quat;
using quest::Vec3;

namespace {

int g_failed = 0, g_checks = 0;
void check(bool ok, const char* what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAIL %s\n", what);
}

// The turn that takes -z to the unit `d` (the shortest).
Quat along(Vec3 d) {
    const float l = quest::length(d);
    d = d * (1.0f / l);
    const float w = 1 - d.z;
    if (w < 1e-4f) return Quat{0, 1, 0, 0};
    const float n = std::sqrt(d.y * d.y + d.x * d.x + w * w);
    return Quat{d.y / n, -d.x / n, 0, w / n};
}

// The two hands, the web one of them holds, and the port's bookkeeping of it as tasm2vr.cpp has it (WebTake, by_grip,
// by_trigger, hand over), round the real Motion and the real rule.
struct Sim {
    Motion m;
    web_climb::Climb climb;
    double now = 1.0;
    Vec3 pos[2] = {{-0.25f, 1.1f, -0.3f}, {0.25f, 1.1f, -0.3f}};
    Quat aim[2] = {{0, 0, 0, 1}, {0, 0, 0, 1}}, hand[2] = {{0, 0, 0, 1}, {0, 0, 0, 1}};
    float trig[2] = {0, 0}, grip[2] = {0, 0};
    Vec3 end{0, 21.0f, -0.4f};
    float speed = 0;
    int holder = -1;       // whose the web is
    bool flying = false, by_take = false, by_trigger = false;  // (the holder has it from the other hand)
    bool taken = false, taken_trigger = false;                 // the other hand has it too
    bool may[2] = {false, false}, was_closed[2] = {false, false};
    int shots = 0, takes = 0, handed = 0, dropped = 0;

    Sim() {
        MotionSettings s;
        s.swing_style = 0;
        m.configure(s);
    }
    void step(int frames = 1) {
        for (int f = 0; f < frames; f++) one();
    }
    void one() {
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, Quat{0, 0, 0, 1}};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true;
            fi.hand_grip[h] = quest::Pose{pos[h], hand[h]};
            fi.hand_aim[h] = quest::Pose{pos[h], aim[h]};
        }
        fi.controls.left_trigger = trig[0], fi.controls.right_trigger = trig[1];
        fi.controls.left_grip = grip[0], fi.controls.right_grip = grip[1];
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = in.pose_dt = 1.0f / 72;
        in.play = true;
        in.in_air = true;
        in.swinging = holder >= 0;
        for (int h = 0; h < 2; h++) {
            in.web_held[h] = holder == h;
            in.web_at[h] = may[h];
        }
        if (holder >= 0 && by_take) in.web_grip_hand = holder;
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        const auto hand_over = [&] {
            if (!taken) return false;
            holder = 1 - holder, by_take = true, by_trigger = taken_trigger, taken = taken_trigger = false;
            handed++;
            return true;
        };
        for (int h = 0; h < 2; h++) {
            if (ev.web_shot[h]) {
                shots++;
                if (taken && holder == 1 - h) taken = false;
                if (holder < 0) holder = h, by_take = by_trigger = false;
            }
        }
        for (int h = 0; h < 2; h++) {
            if (holder == h && !by_take && ev.web_let_go[h] && !hand_over()) holder = -1, dropped++;
        }
        if (holder >= 0 && by_take && !web_climb::keeps(by_trigger, grip[holder], trig[holder]) && !hand_over()) holder = -1, dropped++;
        climb.step(holder >= 0, false, speed, taken, now);
        for (int h = 0; h < 2; h++) {
            const bool closed = grip[h] > 0.55f, pressed = closed && !was_closed[h];
            was_closed[h] = closed;
            const bool can = holder == 1 - h;
            if (taken && can && !(taken_trigger ? web_climb::keeps(true, grip[h], trig[h]) : closed)) taken = taken_trigger = false;
            web_climb::Lie lie;
            if (can && !taken) {
                lie = web_climb::lie(pos[h], quest::rotate(aim[h], Vec3{0, 0, -1}), quest::rotate(hand[h], Vec3{0, 0, -1}), pos[holder], end);
            }
            if (can && !taken && (ev.web_take[h] || (pressed && lie.known && lie.dist < 0.2f))) {
                taken = true, taken_trigger = ev.web_take[h];
                takes++;
            }
            may[h] = climb.takes(h, closed ? web_climb::Lie{} : lie, now) && !taken;
        }
        now += 1.0 / 72;
    }
    void shoot_first(int h) {
        aim[h] = along(end - pos[h]);
        trig[h] = 1;
        step(20);
    }
    // a point of the web `up` metres over the hand that holds it, `off` beside it
    Vec3 on_web(float up, float off = 0) const {
        const Vec3 d = end - pos[holder];
        const Vec3 way = d * (1.0f / quest::length(d));
        return pos[holder] + way * up + Vec3{off, 0, 0};
    }
};

}  // namespace

int main() {
    // hand over hand by the triggers alone: each hand reaches up the web, its trigger takes it, the lower lets go and reaches
    for (int round_it = 0; round_it < 2; round_it++) {  // pointing along the web; round it, as round a rope (the handle along it)
        Sim s;
        s.shoot_first(0);
        check(s.holder == 0 && s.shots == 1, "the first web is shot as ever");
        s.step(40);  // he hangs on it
        for (int k = 0; k < 8; k++) {
            const int up = 1 - s.holder, low = s.holder;
            const Vec3 to = s.on_web(0.45f, 0.03f), from = s.pos[up];
            const Vec3 way = s.end - s.pos[low];
            s.aim[up] = round_it ? Quat{0, 0, 0, 1} : along(way);
            s.hand[up] = round_it ? along(way) : Quat{0, 0, 0, 1};
            s.trig[up] = 0;
            for (int i = 0; i < 14; i++) s.pos[up] = from + (to - from) * ((i + 1) / 14.0f), s.step();
            s.step(8);
            s.trig[up] = 0.4f;
            s.step();
            s.trig[up] = 1;
            s.step(2);
            check(s.taken && s.shots == 1, "a trigger on the web takes hold of it, no shot");
            s.trig[low] = 0;
            s.step(2);
            check(s.holder == up && !s.taken, "the lower hand lets go: the web is the upper one's");
            const Vec3 at = s.pos[up];  // it pulls him up: down to his chest
            for (int i = 0; i < 14; i++) s.pos[up] = at + Vec3{0, -0.45f * (i + 1) / 14.0f, 0}, s.step();
        }
        check(s.takes == 8 && s.handed == 8 && s.dropped == 0 && s.shots == 1, "eight holds up the web, hand over hand, one web");
        s.trig[0] = s.trig[1] = 0;
        s.step(2);
        check(s.holder < 0 && s.dropped == 1, "the last hand opens: the web lets go");
    }
    // the same by the grips (1.0.0's way), on and on too, and mixed
    for (int mixed = 0; mixed < 2; mixed++) {
        Sim s;
        s.shoot_first(0);
        s.step(40);
        for (int k = 0; k < 6; k++) {
            const int up = 1 - s.holder, low = s.holder;
            s.pos[up] = s.on_web(0.4f, 0.02f);
            s.aim[up] = along(s.end - s.pos[low]);
            s.trig[up] = s.grip[up] = 0;
            s.step(8);
            (mixed && k % 2 ? s.trig[up] : s.grip[up]) = 1;
            s.step(3);
            s.trig[low] = s.grip[low] = 0;
            s.step(2);
            s.pos[up] = s.pos[up] - Vec3{0, 0.4f, 0};
            s.step(10);
        }
        check(s.handed == 6 && s.dropped == 0 && s.shots == 1, mixed ? "grips and triggers in turn" : "hand over hand by the grips");
    }
    // shots near the web still shoot
    const auto pull = [](float speed, float off, float turn, bool handle_along, int& shots, int& takes) {
        Sim s;
        s.end = Vec3{0.4f, 22.0f, -22.0f};
        s.speed = speed;
        s.shoot_first(0);
        s.step(40);
        s.pos[1] = s.on_web(0.4f, off);
        const Vec3 way = s.end - s.pos[1];
        const Quat yaw{0, std::sin(turn / 2), 0, std::cos(turn / 2)};
        s.aim[1] = along(quest::rotate(yaw, way));
        s.hand[1] = handle_along ? along(way) : along(Vec3{1, 0, 0});
        s.step(3);
        s.trig[1] = 1;
        s.step(3);
        shots = s.shots - 1, takes = s.takes;
    };
    int shots = 0, takes = 0;
    pull(15, 0.03f, 0.60f, false, shots, takes);
    check(shots == 1 && takes == 0, "in a swing, a hand by the web aimed 30 degrees beside it: a shot of its own");
    pull(15, 0.03f, 0.60f, true, shots, takes);
    check(shots == 1 && takes == 0, "... however its handle lies");
    pull(15, 0.15f, 0.0f, false, shots, takes);
    check(shots == 1 && takes == 0, "in a swing, a hand 15 cm off, aimed where the web goes: a shot");
    pull(15, 0.02f, 0.05f, false, shots, takes);
    check(shots == 0 && takes == 1, "in a swing, the hand on the web aimed at the very place it goes to: it takes it");
    pull(0, 0.13f, 0.0f, true, shots, takes);
    check(shots == 1 && takes == 0, "hanging, a hand 13 cm off the web: a shot");
    pull(0, 0.03f, 1.8f, false, shots, takes);
    check(shots == 1 && takes == 0, "hanging, a hand on it aimed well away from it, not round it: a shot");
    pull(0, 0.03f, 0.3f, false, shots, takes);
    check(shots == 0 && takes == 1, "hanging, a hand on it pointing along it: it takes it");
    {   // both hands side by side, for a zip with both: the second web is shot, on his feet too
        Sim s;
        s.end = Vec3{0, 12.0f, -22.0f};
        s.pos[0] = Vec3{-0.04f, 1.35f, -0.45f};
        s.shoot_first(0);
        s.step(40);
        s.pos[1] = Vec3{0.04f, 1.37f, -0.47f};
        s.aim[1] = along(s.end - s.pos[1]);
        s.step(20);
        s.trig[1] = 1;
        s.step(3);
        check(s.shots == 2 && s.takes == 0, "both hands side by side (a zip with both): two webs, as ever");
    }
    // a fist's trigger is a fist's
    {
        Sim s;
        s.shoot_first(0);
        s.step(40);
        s.pos[1] = s.pos[0] + Vec3{0.5f, 0, 0};
        s.grip[1] = 1;
        s.step(5);
        s.pos[1] = s.on_web(0.4f, 0);
        s.step(10);
        s.trig[1] = 1;
        s.step(5);
        check(s.shots == 1 && s.takes == 0, "a closed fist's trigger at the web: nothing, as ever");
    }
    // anywhere, aimed anywhere: never from a hand off the strand, in a swing never aimed elsewhere, never under the holder
    {
        std::mt19937 r(7);
        std::uniform_real_distribution<float> u(-1, 1);
        long took = 0, wrong = 0;
        for (int i = 0; i < 200000; i++) {
            const Vec3 low{0, 1.2f, -0.3f}, to{10 * u(r), 12 + 10 * u(r), -12 + 10 * u(r)};
            const Vec3 at{0.3f * u(r), 1.2f + 0.8f * u(r), -0.4f + 0.5f * u(r)};
            const Vec3 a{u(r), u(r), u(r)}, hd{u(r), u(r), u(r)};
            if (quest::length(a) < 0.1f || quest::length(hd) < 0.1f) continue;
            const web_climb::Lie l = web_climb::lie(at, a, hd, low, to);
            web_climb::Climb c;
            const bool swinging = i % 2 == 0;
            const float v = swinging ? 5 + 20 * std::fabs(u(r)) : 0;
            for (int k = 0; k < 60; k++) c.step(true, false, v, false, k / 72.0), c.takes(1, l, k / 72.0);
            if (!c.takes(1, l, 60 / 72.0)) continue;
            took++;
            if (l.dist > 0.09f || l.along < 0.12f) wrong++;
            if (swinging && (l.aim > 0.36f || l.dist > 0.06f)) wrong++;
            if (!swinging && l.aim > 0.71f && l.handle > 0.66f) wrong++;
        }
        check(took > 200 && wrong == 0, "200000 hands anywhere: only those on the web, by the rule");
        std::printf("  200000 hands anywhere: %ld take it, %ld against the rule\n", took, wrong);
    }
    std::printf("web_climb_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
