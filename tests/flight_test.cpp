// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89b): the flight's rules (vr/flight.h) and the flight as it drives the game (vr/swing_drive.cpp flight_step, as it is) in the
// stand-in street of tests/glider_drive_test.cpp (its main another name: tools/test_flight.py makes glider_drive_inl.h of it).
#include "glider_drive_inl.h"

namespace fl = tvr::flight;
static float hardest = 0;
static fl::Told now_() { return swing_drive_state().flight; }
static int g_flight_id = 0;
static void go(const Vec3& want) { ask.flight.want[0] = want.x, ask.flight.want[1] = want.y, ask.flight.want[2] = want.z; }
static void start(const Vec3& at, const Vec3& v = {}) {
    fresh(at);
    ask.glider.calls = 0;
    ask.flight.id = -1, go({});
    steps(2), g.at = at, g.set_v(v), g.put();
    g.enter(32), falling_ms() = 300, g.set_v(v);
    ask.flight.id = ++g_flight_id, hardest = 0;
}
static void fly(int n) {
    for (int i = 0; i < n; i++) {
        const Vec3 was = g.v();
        game_step();
        hardest = std::max(hardest, quest::length(g.v() - was) * 60);
    }
}

static void rules() {
    const Vec3 l = fl::fists({-0.17f, -0.12f, -0.62f}, {0.17f, -0.12f, -0.62f}), up = fl::fists({-0.15f, 0.55f, -0.05f}, {0.15f, 0.55f, -0.05f});
    CHECK(quest::length(l) > 0.97f && std::fabs(l.y) < 0.02f && l.z < -0.97f, "both fists level ahead: level, all of it (%g %g %g)", l.x, l.y, l.z);
    CHECK(up.y > 0.97f, "both up: up (%g)", up.y);
    CHECK(quest::length(fl::fists({-0.15f, -0.12f, -0.29f}, {0.15f, -0.12f, -0.29f})) < 0.01f, "fists by him ask for nothing");
    const float half = quest::length(fl::fists({-0.15f, -0.12f, -0.45f}, {0.15f, -0.12f, -0.45f}));
    CHECK(half > 0.4f && half < 0.6f, "half way out: half the speed (%g)", half);
    const Vec3 look{0, 0.5f, -0.866f}, right{1, 0, 0};
    CHECK(quest::length(fl::stick(0.05f, 0.1f, look, right)) == 0, "a stick at rest asks for nothing");
    const Vec3 f = fl::stick(0, 1, look, right), s = fl::stick(1, 0, look, right), b = fl::stick(0, -1, look, right);
    CHECK(quest::length(f - look) < 0.01f && quest::length(s - right) < 0.01f && quest::length(b + look) < 0.01f, "the stick: where he looks, to his side, back");
    CHECK(quest::length(fl::both(l, l)) <= 1.001f && std::fabs(quest::length(fl::both(l, l * -1.0f))) < 0.01f, "both add up, never past all of it");
    CHECK(std::fabs(fl::lies({0, 0, 9}, {0, 0, 1}, {0, 1, 0}, 9)) < 0.01f && std::fabs(fl::lies({0, 9, 0}, {0, 0, 1}, {0, 1, 0}, 9) - fl::kLies) < 0.01f && fl::lies({0, -9, 0}, {0, 0, 1}, {0, 1, 0}, 9) == 0 &&
              fl::lies({0, 4.5f, 0}, {0, 0, 1}, {0, 1, 0}, 9) < 0.6f * fl::kLies, "he lies forward by his speed ahead; upright as he rises, hangs, backs off");
    CHECK(quest::length(fl::faces({5, 0, 0}, {5, 1, 0}, {5, 0, 1}, {1, 0, 0}) - Vec3{-1, 0, 0}) < 0.01f && quest::length(fl::faces({5, 0, 0}, {5, 0, 0}, {5, 0, 0}, {1, 0, 0}) - Vec3{-1, 0, 0}) < 0.01f, "how a wall faces him");
    fl::In wall;
    wall.want = {9, 0, 0}, wall.wall = {-1, 0, 0};
    CHECK(fl::step({5, 0, 0}, wall, 0.016f).x == 0 && fl::step({-5, 0, 0}, wall, 0.016f).x < 0, "at a wall he touches nothing goes into it, off it he may");
    CHECK(!fl::sound({NAN, 0, 0}) && quest::length(fl::fists({NAN, 0, 0}, {0, 0, 0})) == 0 && quest::length(fl::stick(0, 1, {NAN, 0, 0}, right)) == 0, "nothing of a broken number");
}

int main() {
    g_mem_at = g_mem.data();
    g_host.mem_base = &g_mem_at;
    g_host.cpu_call = &cpu_call;
    u32(0x134f4b0 + kB) = kPl, u32(kPl + 0x16c) = kMv, u32(0x134f4bc + kB) = kHold, u32(kHold + 0x48) = kWorld, u32(kWorld) = kVt + 0, u32(kVt + 0x3c) = kRayFn;
    rules();
    {  // no flight: a fall is the fall it was, to the bit, whatever number says none
        std::vector<Vec3> one, two;
        for (std::vector<Vec3>* w : {&one, &two}) {
            start({0, 0, 20}, {6, 0, 4});
            ask.flight.id = w == &one ? 0 : -1;
            for (int i = 0; i < 180; i++) game_step(), w->push_back(g.at);
        }
        bool same = true;
        for (std::size_t i = 0; i < one.size(); i++) same = same && one[i].x == two[i].x && one[i].z == two[i].z;
        CHECK(same && one.back().z < 0.02f && now_().id == 0, "without a flight he falls (%g)", one.back().z);
    }
    {  // he hangs
        start({0, 0, 12});
        fly(300);
        CHECK(std::fabs(g.at.z - 12) < 0.3f && std::fabs(g.at.x) < 0.1f && now_().id == g_flight_id && g.type == 32, "asked nothing he hangs where he is (%g, move %d)", g.at.z, g.type);
        ask.flight.id = 0, go({9, 0, 0}), fly(120);  // a menu over the game
        CHECK(std::fabs(g.at.z - 12) < 0.3f && std::fabs(g.at.x) < 0.1f && now_().id == g_flight_id, "a menu: he hangs on (%g)", g.at.z);
        ask.flight.id = g_flight_id, go({9, 0, 0}), fly(90);
        CHECK(std::fabs(quest::length(g.v()) - 9) < 0.1f && std::fabs(g.at.z - 12) < 0.35f && g.at.x > 8 && hardest < 20, "level at 9 m/s (%g, %g m off, %g m/s2)", quest::length(g.v()), g.at.x, hardest);
        go({0, 0, 9}), fly(120);
        CHECK(g.at.z > 24 && std::fabs(g.v().z - 9) < 0.2f, "up (%g)", g.at.z);
        ask.flight.id = -1, g.set_v({0, 0, 1});  // (whatever the game makes of his speed in that step)
        const float z = g.at.z;
        fly(6);
        CHECK(now_().id == 0 && g.v().z > 5, "let go: his speed is still his (%g)", g.v().z);
        fly(300);
        CHECK(g.at.z < z - 10 && g.at.z < 0.02f + 26, "... and he falls (%g)", g.at.z);
    }
    {  // out of a swing
        start({0, 0, 30}, {30, 0, -6});
        go({9, 0, 0}), fly(150);
        CHECK(std::fabs(quest::length(g.v()) - 9) < 0.3f && hardest < 60, "from a swing's 30 m/s to his own 9 (%g, %g m/s2)", quest::length(g.v()), hardest);
        CHECK(g.at.z > 26, "... hardly lower (%g)", g.at.z);
    }
    {  // a house before him: he brakes, stands before it, goes along it
        start({0, 0, 8});
        g.boxes.push_back({20, 30, -40, 40, 60});
        go({16, 0, 0});
        float near = 1e9f, into = 0;
        for (int i = 0; i < 400; i++) fly(1), near = std::min(near, 20 - g.at.x), into = std::max(into, u8(kMv + 0x5d) ? g.v().x : 0);
        CHECK(near > 0.36f && std::fabs(g.v().x) < 0.5f && now_().braked > 0, "at a wall he brakes before it (%g m from it, %g m/s)", near, g.v().x);
        go({6, 7, 0}), fly(180);
        CHECK(g.at.x < 20 - kRadius + 0.01f && g.v().y > 5, "along it he goes on (%g m/s)", g.v().y);
    }
    {  // down to the street
        start({0, 0, 14});
        go({0, 0, -9});
        float touch = 0;
        int n = 0;
        while (g.type == 32 && n++ < 900) touch = -g.v().z, fly(1);
        CHECK(g.type == 13 && touch < 2.6f && now_().others + (now_().id == 0 ? 1 : 0) >= 0, "he sets himself down softly (%g m/s, after %d steps)", touch, n);
        fly(30);
        CHECK(g.type == 13 && now_().others > 5, "on his feet he stays on them, the drive says so (%ld)", now_().others);
    }
    {  // a web, a hand at a wall: theirs; a blow of the game's: he goes on after it
        start({0, 0, 20});
        go({9, 0, 0}), fly(60);
        ask.hold[0].on = true, ask.hold[0].id = 1, ask.hold[0].anchor[0] = 1000, ask.hold[0].anchor[2] = 6000;
        fly(4);
        CHECK(now_().id == 0 && swing_drive_state().riding, "a web bears him: the flight is over");
        start({0, 0, 20});
        go({9, 0, 0}), fly(60), g_climbs = true, fly(2);
        CHECK(now_().id == 0, "a wall in his hand: over");
        start({0, 0, 20});
        go({9, 0, 0}), fly(60), g.enter(40), fly(10);
        CHECK(now_().id == g_flight_id && now_().others > 0, "a blow in the air: it waits (%ld)", now_().others);
        while (g.type == 40) fly(1);
        fly(60);
        CHECK(now_().id == g_flight_id && std::fabs(quest::length(g.v()) - 9) < 0.5f, "... and goes on (%g)", quest::length(g.v()));
    }
    {  // somebody else stands there (a load) while nobody asks
        start({0, 0, 20});
        fly(10), ask.flight.id = 0;
        u32(0x134f4b0 + kB) = kPl + 0x4000, u32(kPl + 0x4000 + 0x16c) = kMv, f32(kPl + 0x4020) = 0;
        fly(2);
        CHECK(now_().id == 0, "a load: nobody flies on");
        u32(0x134f4b0 + kB) = kPl;
    }
    {  // broken numbers
        start({0, 0, 20});
        go({NAN, 0, 0}), fly(30);
        CHECK(std::isfinite(g.at.x + g.at.z) && std::fabs(g.at.z - 20) < 0.3f, "a broken wish: he hangs (%g)", g.at.z);
    }
    printf("flight_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
