// SPDX-License-Identifier: GPL-3.0-or-later
// The Goblin's glider as it drives the game (vr/swing_drive.cpp as it is) on the PC, in a small stand-in: his movement component, the
// game's jump and landing (MC.gr.txt: down only with his feet on something and its "falling" under 100 ms), a street with a car, a
// kerb and a house. tools/test_glider.py makes the clock and the jni.h it needs and runs it, whole and broken on purpose.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/climb.h"
#include "vr/player.h"
#include "vr/swing_drive.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

double g_test_time = 100.0;
static std::vector<unsigned char> g_mem(64u << 20);
static unsigned char* g_mem_at = nullptr;
static std::uint32_t g_regs[16];
static constexpr std::uint32_t kB = kGameLoadBias, kPl = 0x2800000, kMv = 0x2801000, kHold = 0x2805000, kWorld = 0x2806000, kVt = 0x2807000,
                               kBuf = 0x2808000, kRayFn = 0x1700000;
static float& f32(std::uint32_t a) { return *reinterpret_cast<float*>(g_mem_at + a); }
static std::uint32_t& u32(std::uint32_t a) { return *reinterpret_cast<std::uint32_t*>(g_mem_at + a); }
static unsigned char& u8(std::uint32_t a) { return g_mem_at[a]; }
static std::int32_t& falling_ms() { return *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8); }
static constexpr float kSc = 100.0f, kRadius = 0.35f;
struct Box { float x0, x1, y0, y1, top; };

struct Game {
    int type = 13;             // 13 Idle, 14 running, 32 in the air, 26 on a wall, 40 a blow of the game's
    double since = 0;
    bool r2 = false, was_r2 = false, stuck = false;
    bool strict = false;       // a game that takes a fall of none for a landing (its ms off his feet run only as he falls)
    bool feet_told = false;
    float snap = 0;            // the game's feet reach this far down for the ground (0: they have to touch)
    Vec3 at{0, 0, 0};
    std::vector<Box> boxes;
    Vec3 v() const {
        return (Vec3{f32(kMv + 0xa0), f32(kMv + 0xa4), f32(kMv + 0xa8)} * f32(kMv + 0xac) + Vec3{0, 0, -1} * f32(kMv + 0xc4)) * (1.0f / kSc);
    }
    void set_v(const Vec3& v) {
        const float s = std::sqrt(v.x * v.x + v.y * v.y);
        if (s > 1e-4f) f32(kMv + 0xa0) = v.x / s, f32(kMv + 0xa4) = v.y / s, f32(kMv + 0xa8) = 0;
        f32(kMv + 0xac) = s * kSc, f32(kMv + 0xc4) = -v.z * kSc;
    }
    void enter(int t) {
        type = t, since = 0, f32(kMv + 0xc8) = 25.0f * kSc;
        if (t == 13) f32(kMv + 0xac) = f32(kMv + 0xc4) = 0;
    }
    float floor(float x, float y, float grow, float under) const {  // the highest thing under (x, y) not above `under`
        float f = 0;
        for (const Box& b : boxes)
            if (x > b.x0 - grow && x < b.x1 + grow && y > b.y0 - grow && y < b.y1 + grow && b.top <= under) f = std::max(f, b.top);
        return f;
    }
    void move(float dt) {
        f32(kMv + 0xc4) += f32(kMv + 0xc8) * dt;
        const Vec3 was = at;
        at = at + v() * dt;
        u8(kMv + 0x5d) = 0;
        for (const Box& b : boxes) {  // its sides (a step of 0.3 m he takes)
            if (at.z >= b.top - 0.3f || at.x < b.x0 - kRadius || at.x > b.x1 + kRadius || at.y < b.y0 - kRadius || at.y > b.y1 + kRadius) continue;
            Vec3 n{0, 0, 0};
            if (was.x <= b.x0 - kRadius) n.x = -1, at.x = b.x0 - kRadius;
            else if (was.x >= b.x1 + kRadius) n.x = 1, at.x = b.x1 + kRadius;
            else if (was.y <= b.y0 - kRadius) n.y = -1, at.y = b.y0 - kRadius;
            else n.y = 1, at.y = b.y1 + kRadius;
            u8(kMv + 0x5d) = 1, u32(kMv + 0x98) = 2;
            f32(kMv + 0x80) = n.x, f32(kMv + 0x84) = n.y, f32(kMv + 0x88) = 0;
        }
        const float fl = floor(at.x, at.y, kRadius * 0.9f, std::max(was.z, at.z) + 0.31f);
        const bool feet = at.z <= fl + 0.011f + (f32(kMv + 0xc4) >= 0 ? snap : 0.0f);
        if (at.z < fl) at.z = fl, f32(kMv + 0xc4) = std::min(f32(kMv + 0xc4), 0.0f);
        u8(kMv + 0x5c) = feet;
        if (strict) feet_told = feet, u8(kMv + 0x5c) = 0;
        if (feet || (strict && falling_ms() < 150 && std::fabs(f32(kMv + 0xc4)) < 30)) falling_ms() = 0;
        else falling_ms() += static_cast<int>(dt * 1000 + 0.5f);
        if (strict && std::fabs(f32(kMv + 0xc4)) < 30) falling_ms() = 0;
        put();
    }
    void put() { f32(kPl + 0x20) = at.x * kSc, f32(kPl + 0x24) = at.y * kSc, f32(kPl + 0x28) = at.z * kSc; }
};
static Game g;
static bool g_climbs = false;

static std::uint32_t cpu_call(std::uint32_t fn, const std::uint32_t* a, unsigned long) {
    if (fn == 0x1a63ac + kB) return kBuf;
    if (fn != kRayFn) return 1;
    const Vec3 p = Vec3{f32(a[1]), f32(a[1] + 4), f32(a[1] + 8)} * (1.0f / kSc), q = Vec3{f32(a[2]), f32(a[2] + 4), f32(a[2] + 8)} * (1.0f / kSc);
    float best = 2;
    const Vec3 d = q - p;
    if (p.z > 0 && q.z <= 0) best = -p.z / d.z;
    for (const Box& b : g.boxes) {
        const float lo[3] = {b.x0, b.y0, 0}, hi[3] = {b.x1, b.y1, b.top}, o[3] = {p.x, p.y, p.z}, w[3] = {d.x, d.y, d.z};
        float in = -1, out = 2;
        for (int i = 0; i < 3; i++) {
            if (std::fabs(w[i]) < 1e-6f) {
                if (o[i] < lo[i] || o[i] > hi[i]) in = 3;
                continue;
            }
            const float t0 = (lo[i] - o[i]) / w[i], t1 = (hi[i] - o[i]) / w[i];
            in = std::max(in, std::min(t0, t1)), out = std::min(out, std::max(t0, t1));
        }
        if (in >= 0 && in <= out) best = std::min(best, in);
    }
    if (best > 1) return 0;
    const Vec3 h = p + d * best;
    f32(a[5] + 8) = h.x * kSc, f32(a[5] + 12) = h.y * kSc, f32(a[5] + 16) = h.z * kSc;
    return 1;
}
namespace tvr {
Host g_host;
std::uint32_t* guest_regs(Cpu&) { return g_regs; }
float* guest_sregs(Cpu&) { return nullptr; }
int player_move_type() { return g.type; }
bool climb_has_him() { return g_climbs; }
void climb_after_swing(std::uint32_t) {}
void logf(int, const char*, ...) {}
namespace guest { std::uint32_t read_u32(std::uint32_t a) { return a != 0 && a < g_mem.size() ? u32(a) : 0; } }
namespace crash {
void set_phase(const char*) {}
const char* phase() { return ""; }
bool last_crash_in(const char*) { return false; }
}
}

static DriveAsk ask;
static float worst = 0, low = 1e9f;
static bool s_presses = true;
static void game_step(float dt = 1 / 60.0f) {
    ask.physics = true, ask.per_metre = kSc, ask.up_axis = 2, ask.up_sign = 1;
    swing_drive_set(ask);
    swing_drive_step();
    const glider::Told b = swing_drive_state().glider;
    g.r2 = s_presses && b.jump;  // (the frame presses the game's jump: glider_play.inl)
    g.since += dt;
    const bool falling = falling_ms() > 100, feet = u8(kMv + 0x5c) != 0 || (g.strict && (g.feet_told || !falling));
    if (g.type == 32 && feet && !falling && g.since > 0.1) g.enter(13);
    else if (g.type == 13 && g.r2 && !g.was_r2 && !g.stuck) g.enter(32), f32(kMv + 0xc4) = -7.0f * kSc;
    else if (g.type == 13 && !feet && g.since > 0.05) g.enter(32);
    else if (g.type == 40 && g.since > 0.5) g.enter(feet ? 13 : 32);
    g.was_r2 = g.r2;
    const Vec3 v0 = g.v();
    const bool rode = b.where == glider::kRiding && g.type == 32;
    g.move(dt);
    static Vec3 s_v;
    static bool s_rode = false;
    if (rode && s_rode) worst = std::max(worst, quest::length(v0 - s_v) / dt), low = std::min(low, g.at.z - g.floor(g.at.x, g.at.y, 0, g.at.z + 0.31f));
    s_v = v0, s_rode = rode;
    g_test_time += dt;
}
static void steps(int n) { for (int i = 0; i < n; i++) game_step(); }
static glider::Told told() { return swing_drive_state().glider; }
static int g_calls = 0, g_leaves = 0;
static void fresh(const Vec3& at) {
    ask = DriveAsk{};
    g_climbs = false, s_presses = true;
    ask.glider.calls = g_calls, ask.glider.leaves = ++g_leaves, ask.glider.look[1] = 1;
    g = Game{}, g.at = at;
    f32(kMv + 0xa0) = 0, f32(kMv + 0xa4) = 1, f32(kMv + 0xa8) = 0, f32(kMv + 0xb4) = f32(kMv + 0xb8) = 0, f32(kMv + 0xbc) = -1;
    f32(kMv + 0xb0) = 900, falling_ms() = 0;
    g.enter(at.z > 0 ? 32 : 13), g.put(), g.move(0.001f);
    steps(120);
    g.at = at, g.enter(at.z > 0 ? 32 : 13), g.set_v(Vec3{}), falling_ms() = at.z > 0 ? 300 : 0, g.put();
    worst = 0, low = 1e9f;
}
static void call() { ask.glider.calls = ++g_calls; }
static void look(float yaw, float pitch) { ask.glider.look[0] = std::sin(yaw) * std::cos(pitch), ask.glider.look[1] = std::cos(yaw) * std::cos(pitch), ask.glider.look[2] = std::sin(pitch); }

int main() {
    g_mem_at = g_mem.data();
    g_host.mem_base = &g_mem_at;
    g_host.cpu_call = &cpu_call;
    u32(0x134f4b0 + kB) = kPl, u32(kPl + 0x16c) = kMv, u32(0x134f4bc + kB) = kHold, u32(kHold + 0x48) = kWorld, u32(kWorld) = kVt + 0, u32(kVt + 0x3c) = kRayFn;
    {  // nobody calls it: nothing of it is there
        fresh({0, 0, 0});
        steps(60);
        CHECK(told().where == glider::kAway && g.type == 13 && std::fabs(g.at.z) < 0.02f, "not called: he stands");
    }
    {  // from the street
        fresh({0, 0, 0}), call();
        int n = 0;
        for (; n < 200 && !(told().where == glider::kRiding && g.type == 32); n++) steps(1);
        CHECK(n / 60.0f < 0.95f, "called on the street: he rides after %.2f s", n / 60.0f);
        float top = 0;
        for (int i = 0; i < 120; i++) steps(1), top = std::max(top, g.at.z);
        CHECK(top < 1.3f, "... no leap of it: %.2f m at the highest", top);
        CHECK(std::fabs(g.at.z - glider::kLift) < 0.08f && g.type == 32, "... then he floats %.2f m over the street (state %d)", g.at.z, g.type);
        steps(60 * 20);
        CHECK(told().where == glider::kRiding && told().landed == 0 && std::fabs(g.at.z - glider::kLift) < 0.08f && quest::length(g.at) < 3, "20 s of it: never set down (%ld), %.2f m up", told().landed, g.at.z);
        // on: a car 1.4 m high before him, a kerb, then the house
        g.boxes = {{-1, 1, 40, 44, 1.4f}, {-5, 5, 60, 70, 0.15f}, {-20, 200, 140, 160, 60}};
        ask.glider.y = 1, low = 1e9f;
        float over = 0;
        for (int i = 0; i < 60 * 5; i++) {
            steps(1);
            if (g.at.y > 40 && g.at.y < 44) over = std::max(over, g.at.z);
        }
        CHECK(g.at.y > 70 && over > 1.4f && over < 4.5f && told().walls == 0, "over the car (%.2f m), not into it (at %.0f m, %ld steps at a wall)", over, g.at.y, told().walls);
        steps(60 * 4);
        CHECK(g.at.y > 137 && g.at.y < 140 && told().where == glider::kRiding && worst < 90, "at the house: it stops him softly (%.0f m/s2, %.1f m from it), he rides on", worst, 140 - g.at.y);
        look(1.2f, 0), steps(120);
        CHECK(g.at.x > 10 && g.at.y < 140, "... and along it (%.1f)", g.at.x);
        look(0, 1.2f), g.boxes.clear(), steps(60 * 3);
        CHECK(g.at.z > 25, "up: %.0f m", g.at.z);
        look(0, -1.2f), ask.glider.boost = true, low = 1e9f, steps(60 * 6);
        CHECK(low > 0.05f && g.type == 32 && told().where == glider::kRiding, "a dive at the street: %.2f m at the lowest, he rides", low);
        CHECK(worst < glider::kCatchMost * 1.3f, "nothing harder than %.0f m/s2", worst);
        // off it at speed, high up
        ask.glider.boost = false, look(0, 0.9f), steps(150), look(0, 0), steps(60);
        const float fast = quest::length(g.v());
        ask.glider.leaves = ++g_leaves, ask.glider.hop = 6, steps(1);
        CHECK(told().where == glider::kGoing && told().why == glider::kAsked && g.v().z > 4 && std::fabs(std::hypot(g.v().x, g.v().y) - fast) < 4, "off: a hop, his speed goes on (%.1f of %.1f m/s)", std::hypot(g.v().x, g.v().y), fast);
        const float z = g.at.z;
        steps(100);
        CHECK(g.at.z < z && told().where == glider::kAway, "... and he falls as ever, the board gone");
    }
    for (const float h : {12.0f, 40.0f, 200.0f}) for (const float down : {5.0f, 25.0f, 45.0f}) {  // out of a fall
        fresh({0, 0, h}), g.set_v(Vec3{3, 8, -down}), worst = 0, call();
        const float left = h - down * 0.25f - 1.0f, need = down * down / (2 * 80.0f);
        steps(60 * 4);
        const bool may = left > need * 1.6f + 2;
        CHECK(!may || (told().where == glider::kRiding && low > 0.05f && g.type == 32), "from %.0f m at %.0f m/s: caught, %.2f m at the lowest", h, down, low);
        CHECK(!may || worst < glider::kCatchMost * 1.3f, "... %.0f m/s2", worst);
    }
    {  // the game sets him down all the same: it floats higher until it does not
        fresh({0, 0, 0}), g.snap = 0.60f, call(), steps(60 * 12);
        CHECK(told().where == glider::kRiding && told().lift > 0.6f && g.type == 32, "a game whose feet reach 60 cm down: it floats %.2f m up (set down %ld times)", told().lift, told().landed);
        const long n = told().landed;
        steps(60 * 10);
        CHECK(told().landed == n, "... and stays up");
    }
    {  // a game that takes a fall of none for a landing: held up all the same
        fresh({0, 0, 60}), g.strict = true, call(), steps(90);
        const float z = g.at.z;
        steps(60 * 5);
        CHECK(told().where == glider::kRiding && told().landed == 0 && std::fabs(g.at.z - z) < 1.5f, "a fall of none is no landing: set down %ld times, %.1f m from where he stopped", told().landed, g.at.z - z);
    }
    {  // nothing takes him off his feet: it gives up and says so
        fresh({0, 0, 0}), g.stuck = true, call(), steps(60 * 8);
        CHECK(told().where == glider::kAway && told().why == glider::kWillNotRise, "it cannot lift him: it goes, and says why (%d)", told().why);
    }
    {  // a blow of the game's own on it, a film, a web, a wall, a hand
        fresh({0, 0, 20}), call(), steps(90);
        CHECK(told().where == glider::kRiding, "rides");
        g.enter(40), steps(20);
        CHECK(told().where == glider::kRiding && told().others > 10, "a state of the game's own: it waits under him (%d, %ld)", told().where, told().others);
        steps(60);
        CHECK(told().where == glider::kRiding && g.type == 32, "... and goes on");
        ask.glider.body = true, steps(2);
        CHECK(told().where == glider::kGoing && told().why == glider::kFilm, "a film: it goes");
        fresh({0, 0, 60}), call(), steps(90), g_climbs = true, steps(2);
        CHECK(told().why == glider::kWallHand && told().where == glider::kGoing, "his hands take a wall: it goes");
        fresh({0, 0, 60}), call(), steps(90), ask.hold[0].on = true, ask.hold[0].id = 5, ask.hold[0].anchor[2] = 9000, steps(2);
        CHECK(told().why == glider::kWeb && told().where == glider::kGoing, "a web that a step of the game's asks for bears him: it goes");
    }
    {  // no ray (a run without calls into the game): it flies still
        fresh({0, 0, 30}), g_host.cpu_call = nullptr, call(), steps(120), ask.glider.y = 1, steps(120);
        CHECK(told().where == glider::kRiding && told().blind > 100 && quest::length(g.v()) > 15, "no ray to be had: it flies on, and says so (%ld)", told().blind);
        g.boxes = {{-100, 100, g.at.y + 20, g.at.y + 40, 90}}, steps(120);
        CHECK(told().v.y < 1.0f && told().walls > 10, "... and a wall it only feels as he touches it takes its speed (%.1f m/s)", told().v.y);
        g_host.cpu_call = &cpu_call;
    }
    {  // called and sent off again and again, at random, on street and in the air: never stuck, never under the street, sound
        unsigned dice = 11;
        const auto rnd = [&](float a, float b) { return dice = dice * 1103515245u + 12345u, a + (b - a) * static_cast<float>((dice >> 8) & 0xffff) / 65535.0f; };
        bool sound = true;
        fresh({0, 0, 0}), g.boxes = {{-1, 1, 40, 44, 1.4f}, {-60, -20, -60, 60, 25}, {30, 60, -60, 60, 40}};
        long rode = 0;
        for (int i = 0; i < 60 * 600; i++) {
            const float d = rnd(0, 1);
            if (d < 0.01f) call();
            else if (d < 0.013f) ask.glider.leaves = ++g_leaves, ask.glider.hop = rnd(0, 6);
            if (rnd(0, 1) < 0.03f) look(rnd(-3, 3), rnd(-1.4f, 1.4f)), ask.glider.y = rnd(-1, 1.6f), ask.glider.x = rnd(-1, 1), ask.glider.boost = rnd(0, 1) < 0.3f;
            if (std::fabs(g.at.x) > 200 || std::fabs(g.at.y) > 200 || g.at.z > 300) g.at = Vec3{0, 0, 20};
            steps(1);
            rode += told().where == glider::kRiding;
            sound = sound && std::isfinite(quest::length(g.at)) && g.at.z > -0.01f && quest::length(g.v()) < 90;
        }
        CHECK(sound && rode > 60 * 100, "ten minutes of anything: sound (%.0f s ridden)", static_cast<double>(rode) / 60);
        ask.glider.leaves = ++g_leaves, ask.glider.x = ask.glider.y = 0, steps(60 * 12);
        CHECK(told().where == glider::kAway && g.type == 13, "sent off at the end: he falls, lands and stands (state %d)", g.type);
    }
    std::printf("glider_drive_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
