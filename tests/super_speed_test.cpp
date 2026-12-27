// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89b): the super speed: vr/climb.cpp ground_step_hook as it is, round a stand-in of the game's own ground step (0x2c8880: walk
// 3.1, run 7, sprint to 18 m/s by 3 m/s2, its speed kept from step to step). In the street of tests/climb_drive_test.cpp (its main another
// name: tools/test_sprint.py makes climb_drive_inl.h of it).
#include "climb_drive_inl.h"
#include "vr/sprint.h"

static int g_own_steps = 0;
static float s_most = 1800;  // the game's cap; a mission's own walk 200
static void the_games_step(std::uint32_t ms) {
    g_own_steps++;
    const float dt = static_cast<float>(ms) * 0.001f, is = f32(kMv + 0xac), top = u32(kStick + 0xf4) > 5000 ? s_most : 700;
    f32(kMv + 0xac) = is < 700 ? std::min(700.0f, is + 3000 * dt) : is > top ? top : std::min(top, is + 300 * dt);
    f32(kMv + 0xa0) = 0, f32(kMv + 0xa4) = 1, f32(kMv + 0xa8) = 0;
}
static std::uint32_t with_ground(std::uint32_t fn, const std::uint32_t* a, unsigned long n) {
    if (fn != 0x2c8880 + kB) return cpu_call(fn, a, n);
    std::copy(a, a + 3, g_regs);
    Cpu* cpu = nullptr;
    if (!ground_step_hook(*cpu)) the_games_step(g_regs[1]);  // (our own call comes in by the same door)
    return 1;
}
static float run(const SprintSay& say, int n, std::uint32_t ms = 16) {
    sprint_say(say);
    for (int i = 0; i < n; i++) {
        const std::uint32_t a[3] = {kSt, ms, kPl};
        with_ground(0x2c8880 + kB, a, 3);
    }
    return f32(kMv + 0xac) / kSc;
}
static void stands() { f32(kMv + 0xac) = 0, u8(kMv + 0x5d) = 0, s_most = 1800, g_own_steps = 0; run(SprintSay{true, false, 1, 0}, 1), f32(kMv + 0xac) = 0, g_own_steps = 0; }

int main() {
    setup();
    reset(13, {0, 0, 0}, {0, 0, 0});
    g_host.cpu_call = &with_ground;
    u32(0x134f4b0 + kB) = kPl;
    const SprintSay off{}, sprints{true, true, 3, 0}, super{true, true, 9, kSuperFast};
    {
        stands();
        const long fast = sprint_fast_steps();
        const float walk = run(off, 60);
        CHECK(walk == 7 && g_own_steps == 60, "neither: the game's own step, once each (%g, %d)", walk, g_own_steps);
        const float s = run(sprints, 400);
        CHECK(std::fabs(s - 18) < 0.01f && g_own_steps == 460 && sprint_fast_steps() == fast, "the sprint: 18 m/s and no more (%g)", s);
    }
    {
        stands();
        const float a = run(super, 12), b = run(super, 45), c = run(super, 300);
        CHECK(a < 18 && b > 24 && std::fabs(c - kSuperFast) < 0.01f, "the super speed: %g m/s after 0.2 s, %g after 0.9 s, %g at most", a, b, c);
        CHECK(g_own_steps == 357, "the game's own step runs once each step, never twice (%d)", g_own_steps);
        const float d = run(sprints, 1);
        CHECK(d <= 18, "let go: the game's own speed at once (%g)", d);
    }
    {  // rev101: over by the VR menu (climb_off says SprintSay{}), and one after it begins at his own speed, not at the last one's 27 m/s
        stands(), run(super, 200);
        const float menu = run(SprintSay{}, 30);
        CHECK(menu <= 18, "the VR menu opens in it: the game's own speed (%g)", menu);
        f32(kMv + 0xac) = 700;
        const float again = run(super, 2);
        CHECK(again < 12, "the next begins at the speed he has then (%g)", again);
    }
    {
        stands(), s_most = 200;

        for (int i = 0; i < 60; i++) f32(kMv + 0xac) = 0, run(super, 1);
        CHECK(f32(kMv + 0xac) < 400, "while the game itself does not let him run he does not (%g)", f32(kMv + 0xac));
    }
    {
        stands(), run(super, 200);
        u8(kMv + 0x5d) = 1, f32(kMv + 0x80) = 0, f32(kMv + 0x84) = -1, f32(kMv + 0x88) = 0;
        const float into = run(super, 3);
        f32(kMv + 0x80) = 1, f32(kMv + 0x84) = 0;
        const float along = run(super, 60);
        CHECK(into <= 18 && along > 26, "into a wall no faster than the game has him (%g), along it he runs on (%g)", into, along);
    }
    {
        stands(), run(super, 100);
        const std::uint32_t kept = f32(kMv + 0xac) > 0;
        const std::uint32_t a[3] = {kSt, 16, kPl + 0x100};
        const int own = g_own_steps;
        with_ground(0x2c8880 + kB, a, 3);
        CHECK(kept && g_own_steps == own + 1, "somebody else's step is his own");
        sprint_say(super);
        const std::uint32_t z[3] = {kSt, 0, kPl};
        with_ground(0x2c8880 + kB, z, 3);
        CHECK(std::isfinite(f32(kMv + 0xac)) && g_own_steps == own + 2, "a step of no time");
    }
    std::printf("super_speed_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
