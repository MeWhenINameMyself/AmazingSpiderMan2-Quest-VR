// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (items 97, 98): the sprint (vr/sprint.h) and how loud a placed sound is in each ear (vr/ears.h). tools/test_sprint.py
#include <cstdio>

#include "vr/ears.h"
#include "vr/sprint.h"

using namespace tvr;
namespace {
int g_bad = 0, g_all = 0;
void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what), g_all++, g_bad += !ok; }
constexpr float kDt = 1.0f / 72;
struct Run {
    SprintKeeper k;
    SprintKeeper::Out o;
    float speed = 0;
    int began = 0, ended = 0;
    // `s` seconds of the stick at length r, way a (degrees)
    void hold(float r, float a, float s, bool fight = false, bool feet = true) {
        for (int i = 0; i < static_cast<int>(s / kDt + 0.5f); i++) {
            o = k.step({r * std::sin(a * 0.0174533f), r * std::cos(a * 0.0174533f), kDt, speed, fight, feet});
            began += o.began, ended += o.ended != 0;
        }
    }
    float len() const { return std::sqrt(o.x * o.x + o.y * o.y); }
    float game() const {  // as the game has it: motion.cpp's dead zone (0.15) taken from each axis; over 0.8 it runs
        const auto dead = [](float v) { return std::max(0.0f, (std::fabs(v) - 0.15f) / 0.85f); };
        return std::sqrt(dead(o.x) * dead(o.x) + dead(o.y) * dead(o.y));
    }
};
}  // namespace

int main() {
    for (float a : {0.0f, 45.0f, 90.0f, 180.0f, 250.0f}) {
        Run r;
        r.hold(1, a, 0.35f);
        const bool early = r.k.on();
        r.hold(1, a, 0.2f);
        check(!early && r.k.on() && r.began == 1, "all the way for half a second, whichever way: he sprints");
    }
    { Run r; r.hold(1, 0, 1); r.k.reset(); r.began = 0; r.hold(0.75f, 0, 5); check(r.began == 0 && r.game() > 0.84f, "three quarters of the way: never a sprint, a jog"); r.hold(0.84f, 0, 5); check(r.began == 0 && r.game() > 0.84f, "nearly all the way: a jog, never a sprint"); r.hold(0.4f, 0, 3); check(r.began == 0 && std::fabs(r.len() - 0.4f) < 1e-4f, "a small push: a walk"); }
    { Run r; r.hold(1, 0, 1); r.hold(0.7f, 10, 0.25f); check(r.k.on() && std::fabs(r.len() - 1) < 1e-4f, "a slip of the thumb: he sprints on, the game's stick stays full"); r.hold(1, 0, 1); r.hold(0.85f, 0, 4); check(r.k.on() && r.ended == 0, "a tired thumb at 85 %: he sprints on"); r.hold(0.7f, 0, 0.5f); check(!r.k.on() && r.ended == 1 && r.game() > 0.84f, "eased off to two thirds: he jogs on, he does not drop to a walk"); r.hold(0.5f, 0, 0.1f); check(std::fabs(r.len() - 0.5f) < 1e-4f, "... and on to a half: a walk, his own stick"); }
    // (review98)
    { Run r; r.hold(1, 0, 1); r.hold(0.5f, 0, 0.23f); check(!r.k.on() && r.ended == 1, "eased right off to a walk: he slows within a quarter of a second"); }
    { Run r; r.hold(1, 180, 1); r.hold(0, 0, 0.3f); r.hold(0.88f, 0, 0.6f); check(r.k.on(), "a stick off its middle (1.0 one way, 0.88 the other): he sprints both ways"); }
    { bool jogs = true, walks = true; for (int a = 0; a < 360; a += 5) { Run r; r.hold(1, 0, 0.1f); r.hold(0.68f, static_cast<float>(a), 0.5f); jogs = jogs && !r.k.on() && r.game() > 0.82f; r.hold(0.45f, static_cast<float>(a), 0.2f); walks = walks && r.game() < 0.78f; } check(jogs && walks, "two thirds of the way he jogs, less he walks, whichever way (the game's 0.8, after the dead zone)"); }
    { Run r; r.hold(0.68f, 0, 1, true); check(std::fabs(r.len() - 0.68f) < 1e-4f, "in a fight the stick is his own until he sprints"); }
    { Run r; r.hold(1, 0, 1); r.hold(0.5f, 40, 0.1f, false, false); check(std::fabs(r.len() - 0.5f) < 1e-4f, "off the ground (a jump, a swing) the stick is his own at once"); r.hold(1, 0, 0.1f, false, false); r.hold(1, 0, 0.1f); check(r.k.on() && r.ended == 0, "... and landing with it all the way he sprints on"); }
    { Run r; r.hold(1, 0, 1); r.hold(0.1f, 0, 0.09f); r.hold(1, 180, 0.5f); check(r.k.on() && r.ended == 0 && r.o.y < -0.99f, "a flick from ahead to behind across the middle: he sprints on, the new way"); r.hold(0, 0, 0.15f); check(!r.k.on() && r.len() == 0, "let go: he stops within 0.15 s"); }
    { Run r; for (int i = 0; i < 36; i++) r.hold(1, i * 10.0f, 0.05f); check(r.k.on() && r.ended == 0, "all the way round the rim: he sprints on"); }
    { Run r; r.hold(0.90f, 0, 1); check(r.k.on(), "a worn stick that stops at 0.90: all the way for it is enough"); }
    { Run r; r.hold(1, 0, 0.8f, true); check(!r.k.on(), "in a fight a step at somebody is no sprint yet"); r.hold(1, 0, 0.4f, true); check(r.k.on(), "in a fight, held a second: he sprints"); }
    { Run r; r.speed = 7; r.hold(1, 0, 1); check(r.o.quick == 2, "he gains speed twice as quick as the game's"); r.speed = 17; r.hold(1, 0, 1); r.speed = 6; r.hold(1, 0, 0.1f, false, false); r.hold(1, 0, 0.1f); check(r.k.on() && r.o.quick == 5, "a hop took his speed: it is back at once"); r.hold(1, 0, 6); check(r.o.quick == 2, "... and no longer than that"); }
    { Run r; for (int i = 0; i < 400; i++) r.hold(i % 7 == 0 ? NAN : 1.0f, 0, kDt); check(std::isfinite(r.k.reach()), "a broken read breaks nothing"); }
    const float eye[3] = {100, 200, 170}, fwd[3] = {0, 1, 0}, up[3] = {0, 0, 1};
    const auto at = [&](float x, float y, float n = 0) { const float p[3] = {100 + x * 100, 200 + y * 100, 170}; return ears_at(eye, fwd, up, p, 100, 0.6f, n); };
    check(at(5, 0).right > 3 * at(5, 0).left && at(-5, 0).left > 3 * at(-5, 0).right, "on his right: his right ear; on his left: his left (right = forward x up)");
    check(std::fabs(at(0, 5).left - 0.6f) < 0.001f && std::fabs(at(0, 5).right - 0.6f) < 0.001f, "ahead: both ears, as loud as it was");
    check(at(0, -5).left < at(0, 5).left && at(0, -5).left > 0.4f, "behind: a little duller");
    check(at(0.02f, 0).left > 0.9f * at(0.02f, 0).right, "at his own head: the middle");
    check(std::fabs(at(0, 8, 2).left - 0.15f) < 0.001f, "four times as far as its near place: a quarter as loud");
    check(ears_fresh(true, 999, 1000) && ears_fresh(true, 970, 1000) && !ears_fresh(true, 900, 1000) && !ears_fresh(false, 999, 1000), "third person, a flat cutscene: no longer heard from where first person last was");
    std::printf("sprint_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
