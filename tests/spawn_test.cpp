// 1.0.1 (item 62c): vr/spawn.cpp as it is against the stand-in game (tests/people_game.h) with its factory, its removal and a street.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "people_game.h"
#include "vr/people_hold.h"
#include "vr/spawn.h"
#include "vr/swing_drive.h"
using namespace pg;
namespace sp = tvr::spawn;
int g_n = 0, g_bad = 0;
#define CHECK(c, ...) (g_n++, (c) ? 0 : (g_bad++, std::printf("FAIL %d ", __LINE__), std::printf(__VA_ARGS__), std::printf("\n")))
double g_test_time = 100;
static std::vector<int> s_held;
static float s_wall = 1e9f;   // a house from this x on (its roof 30 m up)
static float s_fence = 1e9f;  // a thin wall there: behind it is street again
static bool s_ground = true;
static int s_odd = 0;         // 1: the factory gives nobody, 2: a boss, 3: not in the list, 4: his place is not taken
static std::vector<int> s_made;
static int s_out = 0, s_slept = 0, s_shown = 0, s_aim = 0;
namespace tvr {
namespace people_hold {
bool has(int id) { return std::find(s_held.begin(), s_held.end(), id) != s_held.end(); }
}  // namespace people_hold
int swing_drive_world_ray(const float a[3], const float b[3], float hit[3]) {
    const auto at = [&](float t) { for (int i = 0; i < 3; i++) hit[i] = a[i] + (b[i] - a[i]) * t; };
    if (a[0] >= s_wall) return at(0), 1;
    float best = 2;
    if (b[0] > s_wall && b[0] != a[0]) best = std::min(best, (s_wall - a[0]) / (b[0] - a[0]));
    if ((a[0] < s_fence) != (b[0] < s_fence)) best = std::min(best, (s_fence - a[0]) / (b[0] - a[0]));
    if (s_ground && a[2] > 0 && b[2] <= 0) best = std::min(best, a[2] / (a[2] - b[2]));
    if (best > 1) return 0;
    return at(best), 1;
}
}  // namespace tvr
static std::uint32_t more(std::uint32_t fn, const std::uint32_t* a, unsigned long, bool& did) {
    did = true;
    if (fn == 0x41aae8 + kB) {
        s_made.push_back(static_cast<int>(a[1]));
        if (s_odd == 1) return 0;
        const std::uint32_t e = g.person(s_odd == 2 ? g.boss_vt : g.common_vt, 100, 0, 0, -9000);
        u8(e + 0x147) = 0;
        u32(u32(e) + 0x78) = 0x28f3f4 + kB, u32(u32(e) + 0xdc) = 0x26cc50 + kB, u32(u32(e) + 0x74) = 0x27dc8c + kB;
        u32(a[2]) = u32(e + 0x18);
        if (s_odd == 3) g.by.erase(g.id(e)), g.rebuild();
        return e;
    }
    if (fn == 0x28f3f4 + kB) return s_shown++, 0;
    if (fn == 0x266214 + kB) { if (s_odd != 4) for (std::uint32_t i = 0; i < 12; i += 4) u32(a[0] + 0x20 + i) = u32(a[1] + i); return 0; }
    if (fn == 0x26cc50 + kB) { for (std::uint32_t i = 0; i < 12; i += 4) u32(a[0] + 0x19c + i) = u32(a[1] + i); return 0; }
    if (fn == 0x28ca70 + kB) return 0;
    if (fn == 0x2d7934 + kB) return s_aim++, 0;  // (he aims at nobody)
    if (fn == 0x2abdf8 + kB) return s_out++, g.out_of_set(a[1]), 0;
    if (fn == 0x27dc8c + kB) return s_slept++, 0;
    if (fn == 0x4192f0 + kB) return g.remove(static_cast<int>(a[1])), 0;
    did = false;
    return 0;
}
static void fresh() {
    g.open();
    s_held.clear(), s_made.clear(), s_wall = s_fence = 1e9f, s_ground = true, s_odd = 0, s_out = s_slept = s_shown = 0;
    sp::frame({true, false, 100});
    u32(0x134f4b0 + kB) = 0, sp::step(), u32(0x134f4b0 + kB) = g.player, sp::step();  // (a load)
}
static void steps(double s) { for (int i = 0; i < static_cast<int>(s * 60); i++) g_test_time += 1 / 60.0, sp::step(); }
static int ask(const char* type, int n, float x = 0, float y = 600) {
    sp::Order o;
    std::snprintf(o.type, sizeof o.type, "%s", type);
    o.count = n, o.at[0] = x, o.at[1] = y;
    return sp::want(o);
}
static std::vector<std::uint32_t> all() {
    std::vector<std::uint32_t> v;
    for (auto& [id, o] : g.by) if (o != g.player && sp::ours(id)) v.push_back(o);
    return v;
}
int main(int argc, char** argv) {
    g.open();
    tvr::g_host.cpu_call = reinterpret_cast<decltype(tvr::g_host.cpu_call)>(&cpu_call);
    g_more = &more;
    const std::string what = argc > 1 ? argv[1] : "";
    if (!what.empty()) {  // a game that does not do as read: one line, nobody more in this run
        fresh();
        s_odd = what[0] - '0';
        ask("fists", 3), steps(4);
        const std::size_t made = s_made.size();
        CHECK(made == 1 && all().empty() && ask("fists", 1) == 0 && sp::state().why[0] != 0, "case %s: %d made, %d left, %s", what.c_str(), static_cast<int>(made), static_cast<int>(all().size()), sp::state().why);
        steps(3);
        CHECK(s_made.size() == made, "... never again");
        if (what[0] == '2' || what[0] == '4') CHECK(g.by.size() == 1, "... and that one is taken away (%d)", static_cast<int>(g.by.size()));
        std::printf("spawn_test (%s): %d checks, %d failed\n", what.c_str(), g_n, g_bad);
        return g_bad != 0;
    }
    {
        fresh();
        CHECK(ask("fists", 4) == 4 && sp::state().coming == 4, "four asked for");
        steps(0.2);
        CHECK(all().size() == 1, "one at a time (%d)", static_cast<int>(all().size()));
        steps(3);
        const auto v = all();
        CHECK(v.size() == 4 && s_made == std::vector<int>(4, 50002) && sp::state().here == 4 && sp::state().coming == 0, "four there: %d", static_cast<int>(v.size()));
        for (std::uint32_t e : v) {
            CHECK(std::fabs(f32(e + 0x28)) < 0.5f && u8(e + 0x147) == 1, "on the ground, awake: %g", static_cast<double>(f32(e + 0x28)));
            CHECK(std::hypot(f32(e + 0x20), f32(e + 0x24)) >= 259, "not in his face: %g", static_cast<double>(std::hypot(f32(e + 0x20), f32(e + 0x24))));
            CHECK(f32(e + 0x19c) * f32(e + 0x20) + f32(e + 0x1a0) * f32(e + 0x24) < 0, "they look at him");
            for (std::uint32_t o : v) CHECK(o == e || std::hypot(f32(e + 0x20) - f32(o + 0x20), f32(e + 0x24) - f32(o + 0x24)) > 110, "apart");
        }
        CHECK(ask("mixed", 4) == 4, "four more"), steps(3);
        CHECK(all().size() == 8 && s_made[4] != s_made[5] && ask("fists", 1) == 0 && sp::state().why[0] != 0, "eight, no more: %s", sp::state().why);
        // beaten: he lies a while, then he goes; one in the hand stays till he is let go
        u8(v[0] + 0x5d) = 1, g.rebuild();
        u8(v[0] + 0x280) = 1, u8(v[1] + 0x280) = 1, s_held = {g.id(v[1])};
        const int first = g.id(v[0]), second = g.id(v[1]);
        steps(5);
        CHECK(sp::state().here == 6 && sp::state().beaten == 2 && sp::ours(first), "two beaten, lying there");
        steps(9);
        CHECK(!sp::ours(first) && g.removed[first] == 1 && s_out == 1 && s_slept == 1 && sp::ours(second), "one gone the game's own way, the other in his hand");
        s_held.clear(), steps(1);
        CHECK(!sp::ours(second) && g.removed[second] == 1, "let go: gone");
        // a scene: nobody new; a mission: all gone
        sp::frame({false, false, 100});
        CHECK(ask("fists", 1) == 1, "asked in the menu"), steps(2);
        CHECK(all().size() == 6, "none while it lasts"), sp::frame({true, false, 100}), steps(1);
        CHECK(all().size() == 7, "then he comes");
        sp::frame({true, true, 100}), steps(0.1);
        CHECK(all().empty() && g.by.size() == 1 && ask("fists", 1) == 0, "a mission begins: nobody of ours");
    }
    {  // asked for at his very feet: round him, not in him
        fresh();
        ask("fists", 3, 0, 0), steps(4);
        CHECK(all().size() == 3, "three round him: %d", static_cast<int>(all().size()));
        for (std::uint32_t e : all()) CHECK(std::hypot(f32(e + 0x20), f32(e + 0x24)) >= 259, "not in him: %g", static_cast<double>(std::hypot(f32(e + 0x20), f32(e + 0x24))));
    }
    {  // where somebody of ours stands already
        fresh();
        ask("fists", 1), steps(1), ask("fists", 1), steps(1);
        const auto v = all();
        CHECK(v.size() == 2 && std::hypot(f32(v[0] + 0x20) - f32(v[1] + 0x20), f32(v[0] + 0x24) - f32(v[1] + 0x24)) > 110, "the next beside the first");
    }
    {  // a mission's own enemy is never touched, and ours that the game took away is not written
        fresh();
        const std::uint32_t story = g.enemy(100, 300, 600);
        ask("bat", 2), steps(2);
        const auto v = all();
        CHECK(v.size() == 2, "two");
        g.remove(g.id(v[0])), steps(0.1);
        CHECK(sp::state().here == 1 && sp::state().beaten == 0, "the game took one away: one left, none beaten");
        sp::clear("a test");
        CHECK(all().empty() && g.by.count(g.id(story)) == 1 && u8(v[0] + 0x147) == 0xcd, "only ours go");
    }
    {  // far away; a wall; no ground
        fresh();
        ask("fists", 1), steps(1);
        const auto v = all();
        CHECK(v.size() == 1, "one"), f32(v[0] + 0x24) = 14000, steps(0.1);
        CHECK(all().empty(), "far away: gone");
        s_wall = 100, ask("fists", 4), steps(3);
        CHECK(all().size() == 4, "by a wall: %d", static_cast<int>(all().size()));
        for (std::uint32_t e : all()) CHECK(f32(e + 0x20) < 100, "never in it: %g", static_cast<double>(f32(e + 0x20)));
        sp::clear("a test"), s_wall = 1e9f, s_fence = 100, ask("fists", 4), steps(3);
        CHECK(all().size() == 4, "by a fence: %d", static_cast<int>(all().size()));
        for (std::uint32_t e : all()) CHECK(f32(e + 0x20) < 100, "never behind it: %g", static_cast<double>(f32(e + 0x20)));
        s_fence = 1e9f;
        sp::clear("a test"), s_ground = false, ask("fists", 2), steps(3);
        CHECK(all().empty() && sp::state().coming == 0 && sp::state().why[0] != 0, "no ground: told: %s", sp::state().why);
    }
    {  // a house before him (its street goes on behind it, the ground is 0 there too): they come on his side, though he looked past it
        fresh();
        s_fence = 300;
        ask("fists", 3, 600, 0), steps(4);
        CHECK(!all().empty(), "some on this side");
        for (std::uint32_t e : all()) CHECK(f32(e + 0x20) < 300, "never behind the house he looks at: %g", static_cast<double>(f32(e + 0x20)));
        sp::clear("a test"), s_fence = 1e9f;
    }
    {  // one in his hand as he sends them away: gone when he lets go, not before, and not forgotten
        fresh();
        ask("fists", 2), steps(2);
        const auto v = all();
        CHECK(v.size() == 2, "two"), s_held = {g.id(v[0])};
        CHECK(sp::clear("a test") == 1 && sp::ours(g.id(v[0])) && !sp::ours(g.id(v[1])), "one left, in his hand");
        steps(2);
        CHECK(sp::ours(g.id(v[0])), "still there");
        const int id = g.id(v[0]);
        s_held.clear(), steps(0.1);
        CHECK(!sp::ours(id) && g.removed[id] == 1, "let go: gone");
    }
    {  // whom he aims at is his own matter, but for the one who goes
        fresh();
        ask("fists", 2), steps(2);
        const auto v = all();
        CHECK(v.size() == 2, "two");
        const std::uint32_t aims = u32(g.player + 0x164) + 0x80;
        s_aim = 0, u32(aims) = static_cast<std::uint32_t>(g.id(v[1]));
        u8(v[0] + 0x280) = 1, steps(13);
        CHECK(all().size() == 1 && s_aim == 0, "a body goes: he keeps the one he aims at (%d)", s_aim);
        sp::clear("a test");
        CHECK(all().empty() && s_aim == 1, "that one goes: he aims at nobody (%d)", s_aim);
    }
    {  // a level: nobody of before, nothing written
        fresh();
        ask("fists", 2), steps(2);
        const auto v = all();
        u32(0x134f4b0 + kB) = 0, steps(0.1);
        const std::size_t calls = g.calls.size();
        steps(1);
        CHECK(v.size() == 2 && sp::state().here == 0 && g.calls.size() == calls, "a load: forgotten, no call");
    }
    CHECK(g.wrong_calls == 0, "%d calls the game does not have", g.wrong_calls);
    std::printf("spawn_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
