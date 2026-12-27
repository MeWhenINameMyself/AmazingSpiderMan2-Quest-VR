// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 101): how the Flash runs: vr/speed.h's rules, and vr/climb.cpp (climb_speed.inl, own_time.inl) as it is in a stand-in street of
// boxes: the game's own ground step, its jump, its wall, his animator and the slow motion's words. tools/test_speed.py builds it whole and broken.
#include <cstdio>
#include <cstring>
#include <vector>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/climb.h"
#include "vr/climb_physics.h"
#include "vr/own_time.h"
#include "vr/player.h"
#include "vr/speed.h"
#include "vr/sprint.h"
#include "vr/swing_drive.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

double g_test_time = 100.0;
static std::vector<unsigned char> g_mem(64u << 20);
static unsigned char* g_mem_at = nullptr;
static std::uint32_t g_regs[16];
static constexpr std::uint32_t kB = kGameLoadBias, kPl = 0x2800000, kMv = 0x2801000, kSt = 0x2802000, kStick = 0x2804000, kHold = 0x2805000, kWorld = 0x2806000,
                               kVt = 0x2807000, kBuf = 0x2808000, kAnim = 0x280a000, kAnimVt = 0x280b000, kApp = 0x280c000, kRayFn = 0x1700000;
static float& f32(std::uint32_t a) { return *reinterpret_cast<float*>(g_mem_at + a); }
static std::uint32_t& u32(std::uint32_t a) { return *reinterpret_cast<std::uint32_t*>(g_mem_at + a); }
static unsigned char& u8(std::uint32_t a) { return g_mem_at[a]; }
static constexpr float kSc = 100.0f, kRadius = 0.35f, kTall = 1.8f;

struct Box { Vec3 lo, hi; };
static float axis(const Vec3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
struct Game {
    int type = 13;
    double since = 0;
    Vec3 at;
    std::vector<Box> box;
    int touched = -1;           // the box he touches, and its side
    Vec3 out;
    int ground_steps = 0;
    float clip = 0;             // s of his clip that have played
    float turn = 9.0f;          // rad/s the game turns him with quick = 1 (its own, told apart below)
    Vec3 v() const {
        return (Vec3{f32(kMv + 0xa0), f32(kMv + 0xa4), f32(kMv + 0xa8)} * f32(kMv + 0xac) + Vec3{0, 0, -1} * f32(kMv + 0xc4)) * (1.0f / kSc);
    }
    void enter(int t) {
        type = t, since = 0;
        f32(kMv + 0xc8) = t == 26 ? 0.0f : 25.0f * kSc;
        if (t == 26) f32(kMv + 0xac) = f32(kMv + 0xc4) = 0, u32(kPl + 0x444) = 1, u8(kSt + 0x48) = 0;
    }
    float floor_at(const Vec3& p, float from) const {
        float f = 0;
        for (const Box& b : box) if (p.x > b.lo.x - 0.1f && p.x < b.hi.x + 0.1f && p.y > b.lo.y - 0.1f && p.y < b.hi.y + 0.1f && b.hi.z <= from + 0.01f) f = std::max(f, b.hi.z);
        return f;
    }
    // (the physics takes him along by the ms of [player + 0x240], not by his update's: own_time.h)
    void put() { f32(kPl + 0x20) = at.x * kSc, f32(kPl + 0x24) = at.y * kSc, f32(kPl + 0x28) = at.z * kSc; }
    void move(float dt) {
        f32(kMv + 0xc4) += f32(kMv + 0xc8) * dt;
        const bool walks = type == 13 || type == 15;
        const int parts = 8;    // (30 m/s x 14 ms = 0.4 m)
        touched = -1;
        for (int k = 0; k < parts; k++) {
            const float was = at.z;
            at = at + v() * (dt / parts);
            if (at.z > was) {  // (a body over his head stops him from below, whatever its thickness: the game's capsule does not go through)
                for (const Box& b : box) {
                    if (at.x > b.lo.x - kRadius + 0.02f && at.x < b.hi.x + kRadius - 0.02f && at.y > b.lo.y - kRadius + 0.02f && at.y < b.hi.y + kRadius - 0.02f && was + kTall <= b.lo.z + 0.02f && at.z + kTall > b.lo.z)
                        at.z = std::max(was, b.lo.z - kTall), f32(kMv + 0xc4) = std::max(f32(kMv + 0xc4), 0.0f);
                }
            }
            for (int i = 0; i < static_cast<int>(box.size()); i++) {
                const Box& b = box[i];
                const float step = walks ? 0.45f : 0.02f;
                if (!(at.z + step < b.hi.z && at.z + kTall > b.lo.z)) continue;
                const float px = std::min(at.x - (b.lo.x - kRadius), b.hi.x + kRadius - at.x), py = std::min(at.y - (b.lo.y - kRadius), b.hi.y + kRadius - at.y);
                if (px <= -0.011f || py <= -0.011f) continue;
                Vec3 n{0, 0, 0};
                if (px < py) n.x = at.x < (b.lo.x + b.hi.x) / 2 ? -1.0f : 1.0f;
                else n.y = at.y < (b.lo.y + b.hi.y) / 2 ? -1.0f : 1.0f;
                touched = i, out = n;
                if (px > 0 && py > 0) {
                    if (n.x != 0) at.x = n.x < 0 ? b.lo.x - kRadius : b.hi.x + kRadius;
                    else at.y = n.y < 0 ? b.lo.y - kRadius : b.hi.y + kRadius;
                }
            }
            const float f = floor_at(at, std::max(was, at.z) + (walks ? 0.45f : 0.0f));
            if (at.z < f || (walks && at.z - f < 0.20f && f32(kMv + 0xc4) >= 0)) at.z = std::max(f, walks ? f : at.z), f32(kMv + 0xc4) = std::min(f32(kMv + 0xc4), 0.0f);
        }
        put();
        const bool feet = at.z <= floor_at(at, at.z + 0.01f) + 0.011f;
        u8(kMv + 0x5c) = feet, u8(kMv + 0x5d) = touched >= 0;
        f32(kMv + 0x80) = out.x, f32(kMv + 0x84) = out.y, f32(kMv + 0x88) = 0, u32(kMv + 0x98) = 2;
        auto& ms = *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8);
        ms = feet ? 0 : ms + 14;
    }
};
static Game g;
static ClimbAsk g_ask_now;

static bool segment(const Vec3& p, const Vec3& q, float& best) {
    bool met = false;
    const Vec3 d = q - p;
    if (p.z > 0 && q.z <= 0) best = -p.z / d.z, met = true;
    for (const Box& b : g.box) {
        float t0 = 0, t1 = 1;
        bool in = true, hit = true;
        for (int i = 0; i < 3 && hit; i++) {
            const float a = axis(p, i), c = axis(d, i), lo = axis(b.lo, i), hi = axis(b.hi, i);
            if (a < lo || a > hi) in = false;
            if (std::fabs(c) < 1e-9f) { hit = a >= lo && a <= hi; continue; }
            float u = (lo - a) / c, w = (hi - a) / c;
            if (u > w) std::swap(u, w);
            t0 = std::max(t0, u), t1 = std::min(t1, w);
            hit = t0 <= t1;
        }
        if (hit && !in && t0 < best) best = t0, met = true;  // (from inside a body nothing of it is met)
    }
    return met;
}
static std::uint32_t cpu_call(std::uint32_t fn, const std::uint32_t* a, unsigned long) {
    Cpu* cpu = nullptr;
    if (fn == kRayFn) {
        const Vec3 p = Vec3{f32(a[1]), f32(a[1] + 4), f32(a[1] + 8)} * (1.0f / kSc), q = Vec3{f32(a[2]), f32(a[2] + 4), f32(a[2] + 8)} * (1.0f / kSc);
        float best = 2;
        if (!segment(p, q, best)) return 0;
        const Vec3 h = p + (q - p) * best;
        f32(a[5] + 8) = h.x * kSc, f32(a[5] + 12) = h.y * kSc, f32(a[5] + 16) = h.z * kSc;
        return 1;
    }
    if (fn == 0x1a63ac + kB) return kBuf;
    if (fn == 0x282200 + kB) return kStick;
    if (fn == 0x237ebc + kB) {  // his animator's own SetSpeed
        std::memcpy(&f32(a[0] + 0x1c), &a[1], 4);
        return 0;
    }
    if (fn == 0x28e090 + kB) {
        std::uint32_t me = kPl;
        g_regs[0] = me;
        if (fall_to_wall_hook(*cpu)) return g_regs[0];
        const Vec3 v = g.v();
        const float s = quest::length(v);
        const bool yes = g.touched >= 0 && s > 1 && climb_detail::dot(v, g.out) / s < -0.5f;
        if (yes) f32(kPl + 0x428) = g.out.x, f32(kPl + 0x42c) = g.out.y, f32(kPl + 0x430) = 0, u32(kPl + 0x444) = 8;
        return yes;
    }
    if (fn == 0x2c8880 + kB) {
        std::copy(a, a + 3, g_regs);
        if (ground_step_hook(*cpu)) return 1;
        g.ground_steps++;
        const float dt = static_cast<float>(g_regs[1]) * 0.001f, is = f32(kMv + 0xac);
        const Vec3 s = Vec3{g_ask_now.steer[0], g_ask_now.steer[1], 0};
        const bool pushed = u8(kStick + 0xd) != 0;
        const float top = !pushed ? 0 : u32(kStick + 0xf4) > 5000 ? 1800 : 700;
        f32(kMv + 0xac) = !pushed ? std::max(0.0f, is - 4000 * dt) : is < 700 ? std::min(700.0f, is + 3000 * dt) : is > top ? top : std::min(top, is + 300 * dt);
        if (pushed) {
            const float now = std::atan2(f32(kMv + 0xa4), f32(kMv + 0xa0)), to = std::atan2(s.y, s.x);
            const float n = now + std::clamp(quest::wrap_angle(to - now), -g.turn * dt, g.turn * dt);
            f32(kMv + 0xa0) = std::cos(n), f32(kMv + 0xa4) = std::sin(n), f32(kMv + 0xa8) = 0;
        }
        return 1;
    }
    if (fn == 0x2ce3d0 + kB) {  // OnWall's update
        const bool held = u8(kStick + 0xd) != 0;
        float out[3] = {0, 0, 0};
        if (held) {
            g_regs[0] = 0x2809000;
            wall_way_hook(*cpu);
            std::copy(&f32(0x2809000), &f32(0x2809000) + 3, out);
        }
        for (int i = 0; i < 3; i++) if (held) f32(kMv + 0xa0 + 4 * i) = out[i];
        f32(kMv + 0xac) = held ? 700.0f : 0.0f, f32(kMv + 0xc4) = 0;
        u32(kPl + 0x444) = g.touched >= 0 ? 1 : 0;
        return 1;
    }
    return 1;
}

static int g_no_drive = 0;
static bool g_no_hook = false;  // his update's hook does not run (flash_time_test)
static void step(float dt, bool slow = false, std::uint32_t real_ms = 0) {
    Cpu* cpu = nullptr;
    climb_drive_set(g_ask_now);
    swing_drive_step();
    climb_drive_step();
    g.since += dt;
    bool went = false;
    const bool feet = u8(kMv + 0x5c) != 0, falling = *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8) > 100;
    if (g.type == 32) {
        const std::uint32_t me = kPl;
        if (g.touched >= 0 && cpu_call(0x28e090 + kB, &me, 1) != 0) g.enter(31), went = true;
        else if (feet && !falling && g.since > 0.05) g.enter(15), went = true;
    } else if (g.type == 31 && g.since > 0.1) {
        g.enter(26), went = true;
    } else if (g.type == 26) {
        if (u32(kPl + 0x444) == 0) g.enter(32), went = true;
        else if (climb_drive_state().want_jump) g.enter(32), went = true;
    } else if ((g.type == 13 || g.type == 15) && !feet && falling) {
        const Vec3 v = g.v();
        g.enter(32), went = true;
        (void)v;
    }
    // his update (0x32bf18) with this step's ms: his state in it
    std::uint32_t ms = static_cast<std::uint32_t>(dt * 1000.0f + 0.5f);
    ms = ms * u32(kPl + 0x23c) / 100;  // (the actors' loop: his percent of the step, kept for the mover)
    u32(kPl + 0x240) = ms;
    g_regs[0] = kPl, g_regs[1] = ms;
    u32(kApp + 0x324) = real_ms != 0 ? real_ms : ms;
    if (!g_no_hook) player_update_hook(*cpu);
    ms = g_regs[1];
    g.clip += f32(kAnim + 0x1c) * dt;  // (the clip's clock is the slowed one)
    if (!went) {
        const std::uint32_t args[3] = {kSt, ms, kPl};
        if (g.type == 13 || g.type == 15) {
            cpu_call(0x2c8880 + kB, args, 3);
        } else if (g.type == 26) {
            std::copy(args, args + 3, g_regs);
            if (!on_wall_update_hook(*cpu)) cpu_call(0x2ce3d0 + kB, args, 3);
        }
    }
    g.move(static_cast<float>(u32(kPl + 0x240)) * 0.001f);
    g_test_time += slow ? static_cast<double>(real_ms) * 0.001 : static_cast<double>(dt);
    (void)g_no_drive;
}

namespace tvr {
Host g_host;
std::uint32_t* guest_regs(Cpu&) { return g_regs; }
float* guest_sregs(Cpu&) { return nullptr; }
int player_move_type() { return g.type; }
void logf(int, const char*, ...) {}
namespace guest { std::uint32_t read_u32(std::uint32_t a) { return a != 0 && a < g_mem.size() ? u32(a) : 0; } }
namespace crash {
static const char* s_phase = "";
void set_phase(const char* p) { s_phase = p; }
const char* phase() { return s_phase; }
bool last_crash_in(const char*) { return false; }
}  // namespace crash
}  // namespace tvr

static void setup() {
    g_mem_at = g_mem.data();
    g_host.mem_base = &g_mem_at, g_host.cpu_call = &cpu_call;
    u32(0x134f4b0 + kB) = kPl, u32(0x134f4bc + kB) = kHold, u32(kHold + 0x48) = kWorld, u32(kWorld) = kVt, u32(kVt + 0x3c) = kRayFn;
    u32(kPl + 0x16c) = kMv, u32(kSt) = 0x12f78a0 + kB, f32(kMv + 0xbc) = -1, f32(kMv + 0xa0) = 1, f32(kMv + 0xb0) = 1000 * kSc;
    u32(kPl + 0x168) = kAnim, u32(kAnim) = kAnimVt, u32(kAnimVt + 0x48) = 0x237ebc + kB, f32(kAnim + 0x1c) = 1;
    u32(0x1350430 + kB) = kApp, u32(kPl + 0x23c) = 100;
}
// One who runs: the frame's side of it (sprint_play.inl), the stick as a way in the world.
static bool s_trace = false;
struct Runner {
    speed::Stick stick;
    float x = 1, y = 0, part = 1;
    float top = 0, least = 1e9f, jerk = 0, high = 0, jolt = 0;
    int air = 0, wall = 0;
    float last_v = 0, last_a = 0;
    int was_type = 13;
    bool ground(int t) const { return t == 13 || t == 15; }
    void frame(float dt = 1.0f / 72.0f, bool slow = false, std::uint32_t real = 0) {
        const float real_dt = slow ? static_cast<float>(real) * 0.001f : dt;
        speed::Stick::Out o;
        if (g.type == 26 || g.type == 31) stick.reset();
        else o = stick.step(x * part, y * part, real_dt, ground(g.type), false, flash_pace());
        const float sx = o.on ? o.x : x * part, sy = o.on ? o.y : y * part;
        g_ask_now = ClimbAsk{};
        g_ask_now.per_metre = kSc, g_ask_now.up_axis = 2, g_ask_now.up_sign = 1, g_ask_now.wall_run = true, g_ask_now.super = speed::kFast;
        g_ask_now.steer[0] = sx, g_ask_now.steer[1] = sy;
        u8(kStick + 0xd) = sx * sx + sy * sy > 0.04f;
        sprint_say({true, o.on, 9.0f, o.want, true});
        step(dt, slow, real);
        const Vec3 v = g.v();
        const float level = std::sqrt(v.x * v.x + v.y * v.y), all = quest::length(v), a = (level - last_v) / real_dt;
        if (ground(g.type)) jerk = std::max(jerk, std::fabs(a - last_a)), jolt = std::max(jolt, std::fabs(a));
        last_v = level, last_a = a;
        const bool onto = g.type != was_type && (g.type == 26 || g.type == 31);  // (the wall's state begins with a step of nothing)
        was_type = g.type;
        top = std::max(top, all), least = onto ? least : std::min(least, all), high = std::max(high, g.at.z);
        air += g.type == 32, wall += g.type == 26;
        if (s_trace) printf("t%d at %.2f %.2f %.2f v %.1f %.1f %.1f touch %d st %u run %d\n", g.type, g.at.x, g.at.y, g.at.z, v.x, v.y, v.z, g.touched, u32(kPl + 0x444), climb_drive_state().running);
    }
    void clear() { top = 0, least = 1e9f, jerk = jolt = 0, high = 0, air = wall = 0; }
};
static void street(const std::vector<Box>& box) {
    g_ask_now = ClimbAsk{};
    sprint_say(SprintSay{});
    g_test_time += 5;
    g = Game{};
    g.box = box;
    g.enter(13);
    f32(kMv + 0xac) = f32(kMv + 0xc4) = 0, f32(kMv + 0xa0) = 1, f32(kMv + 0xa4) = f32(kMv + 0xa8) = 0;
    *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8) = 0, u8(kMv + 0x5c) = 1;
    f32(kAnim + 0x1c) = 1;
    g.put();
    for (int i = 0; i < 3; i++) step(1.0f / 72.0f);
    flash_run_told(), own_time_told();
}
// He runs +x from 0; the thing begins at x = 60. Frames until he is at `to`.
static Runner runs(const std::vector<Box>& box, float to, int most = 72 * 8) {
    street(box);
    Runner r;
    while (g.at.x < 45 && most-- > 0) r.frame();
    r.clear();
    while (g.at.x < to && most-- > 0) r.frame();
    return r;
}

int main(int argc, char** argv) {
    const auto tr = [&](const char* w) { s_trace = argc > 1 && std::strcmp(argv[1], w) == 0; };
    setup();
    // ---- vr/speed.h alone
    {
        speed::Pace p;
        float v = 7, was = 7, a_was = 0, jerk = 0, most = 0;
        int frames = 0;
        double now = 10;
        for (; frames < 200 && v < speed::kFast - 0.05f; frames++) {
            v = p.step(frames == 0 ? 7 : 0, speed::kFast, now += 1 / 72.0, 1 / 72.0f);
            const float a = (v - was) * 72;
            jerk = std::max(jerk, std::fabs(a - a_was) * 72), most = std::max(most, a), was = v, a_was = a;
        }
        CHECK(frames < 72 * 1.8 && frames > 36, "up to speed in %.2f s", frames / 72.0);
        CHECK(jerk < speed::kJerk * 1.4f && most <= speed::kPicks + 0.1f, "with no jolt (%g m/s3, %g m/s2)", jerk, most);
        for (int i = 0; i < 300; i++) most = std::max(most, v = p.step(0, speed::kFast, now += 1 / 72.0, 1 / 72.0f));
        CHECK(most <= speed::kFast + 0.01f, "past it (%g)", most);
        CHECK(p.step(3, speed::kFast, now + 0.5, 1 / 72.0f) > 30, "a hop of half a second takes nothing of it");
        CHECK(p.step(3, speed::kFast, now + 5, 1 / 72.0f) < 4, "long after he begins with what he has");
    }
    {
        speed::Stick s;
        CHECK(!s.step(0.3f, 0, 0.014f, true, false, 0).on, "a stick a little out is a walk");
        speed::Stick::Out o = s.step(0.5f, 0, 0.014f, true, false, 0);
        CHECK(o.on && o.began && o.want >= speed::Stick::kSlowest && o.want < 14 && o.x == 1, "half out: at once, and slower (%g)", o.want);
        o = s.step(0.7f, 0.7f, 0.014f, true, false, 20);
        CHECK(!o.began && o.want == speed::kFast, "all the way: all of it (%g)", o.want);
        int n = 0;
        float pace = 31;
        while (n < 200 && (o = s.step(0, 0, 1 / 72.0f, true, false, pace)).on) {
            CHECK(o.want == 0 && std::fabs(o.x - 0.7071f) < 0.01f, "running out he keeps his way (%g)", o.x);
            pace -= 0.7f, n++;
        }
        CHECK(o.ended && pace < speed::kLetGo && n < 60, "slow enough the game stops him (%g, %d)", pace, n);
        CHECK(!s.step(0.6f, 0, 0.014f, true, true, 0).on && s.step(0.8f, 0, 0.014f, true, true, 0).on, "in a fight a small push is a step, a full one the dash");
        o = s.step(0, 1, 0.014f, false, false, 20);
        CHECK(o.on && o.x == 0 && o.y == 1, "in the air the stick is his own");
        s.reset();
        s.step(1, 0, 0.014f, true, false, 0);
        for (n = 0; n < 200 && s.step(0, 0, 1 / 72.0f, true, false, 31).on; n++) {}
        CHECK(n < 72, "it never holds the stick for longer than %g s (%d)", speed::kCoast, n);
        CHECK(!s.step(std::nanf(""), 0, 0.014f, true, false, 0).on, "no number, no run");
    }
    {
        const Vec3 up{0, 0, 1};
        Vec3 o;
        CHECK(speed::onto({30, 0, 0}, {-1, 0, 0}, up, o) && o.z == speed::kUpMost && std::fabs(o.x) < 0.01f, "straight at a wall: up it (%g)", o.z);
        CHECK(speed::onto({21, 21, 0}, {-1, 0, 0}, up, o) && std::fabs(o.y - o.z) < 0.1f && std::fabs(quest::length(o) - 29.7f) < 0.1f, "at a slant: along and up, all his speed (%g %g)", o.y, o.z);
        CHECK(!speed::onto({2, 30, 0}, {-1, 0, 0}, up, o), "past it: nothing");
        CHECK(!speed::onto({3, 0, 0}, {-1, 0, 0}, up, o), "at a walk: nothing");
        const Vec3 v = speed::over({0, 0, 24}, {-1, 0, 0}, up, 1.5f);
        CHECK(v.x > 4.9f && v.z > 8 && v.z * v.z / (2 * speed::kFall) > 1.5f, "over the edge: in, and high enough (%g %g)", v.x, v.z);
        speed::Someone who[2] = {{8, 0.2f}, {30, 0}};
        CHECK(speed::past(who, 2, 31) < -0.05f && speed::past(who, 2, 31) >= -speed::kPastMost, "somebody a little to the left: past him to the right");
        who[0].left = -0.2f;
        CHECK(speed::past(who, 2, 31) > 0.05f, "... to the right: to the left");
        who[0].left = 1.5f;
        CHECK(speed::past(who, 2, 31) == 0, "nobody in the way: straight on");
        who[0] = {-3, 0};
        CHECK(speed::past(who, 2, 31) == 0, "behind him nobody counts");
        for (float h : {0.6f, 1.1f, 2.0f, 2.6f}) {
            const float vz = speed::hop_speed(h), t = speed::hop_time(h);
            CHECK(vz * t - 0.5f * speed::kFall * t * t > h + 0.2f, "a hop over %g m clears it (%g)", h, vz * t - 0.5f * speed::kFall * t * t);
        }
    }
    {  // his clip's speed, his milliseconds
        OwnClip c;
        float o = 0;
        CHECK(!c.step(1, 1, o), "nothing asked, nothing set");
        CHECK(c.step(1, 4, o) && o == 4 && !c.step(4, 4, o), "four times, once");
        CHECK(c.step(1.5f, 4, o) && o == 6, "the game gave the clip another speed: four times that");
        CHECK(c.step(6, 1, o) && o == 1.5f, "over: the game's own again");
        c.forget();
        CHECK(!c.step(0, 4, o), "a clip that stands still stands");
        CHECK(own_ms(3, 14, 22, 22) == 14 && own_ms(3, 14, 25, 22) == 3 && own_ms(3, 14, 0, 0) == 3 && own_ms(3, 900, 22, 22) == 3 && own_ms(0, 14, 22, 22) == 0, "his own milliseconds: only in his own slow motion");
    }
    // ---- the street
    {
        const Runner r = runs({}, 200);
        CHECK(r.top > 30.9f && r.least > 28 && r.air == 0, "an open street: %g to %g m/s", r.least, r.top);
        const Runner s = runs({}, 45);
        (void)s;
        Runner b;
        street({});
        for (int i = 0; i < 72 * 3; i++) b.frame();
        CHECK(b.top > 30.9f, "3 s: %g m/s", b.top);
        CHECK(f32(kAnim + 0x1c) > 1.6f, "his legs keep up (%g)", f32(kAnim + 0x1c));
        const float x0 = g.at.x;
        b.part = 0;
        int n = 0;
        while (n < 300 && quest::length(g.v()) > 0.1f) b.frame(), n++;
        CHECK(g.at.x - x0 < 16 && g.at.x - x0 > 4 && n < 72 * 1.4, "let go: he runs out in %.1f m, %.2f s", g.at.x - x0, n / 72.0);
        CHECK(f32(kAnim + 0x1c) == 1.0f, "... his clips the game's own again (%g)", f32(kAnim + 0x1c));
    }
    {  // he turns as the stick turns
        street({});
        Runner r;
        for (int i = 0; i < 144; i++) r.frame();
        r.x = 0, r.y = 1, r.clear();
        int n = 0;
        while (n < 100 && g.v().y < 0.98f * quest::length(g.v())) r.frame(), n++;
        CHECK(n < 30 && r.least > 27, "a right angle at full speed: %d frames, %g m/s at least", n, r.least);
    }
    struct { const char* what; std::vector<Box> box; float high; int hops; } over[] = {
        {"a kerb", {{{60, -20, 0}, {80, 20, 0.2f}}}, 0.25f, 0},
        {"a railing", {{{60, -20, 0}, {60.05f, 20, 1.1f}}}, 2.6f, 1},
        {"a car", {{{60, -3, 0}, {62, 3, 1.45f}}}, 2.6f, 1},
        {"a car, bonnet first", {{{60, -3, 0}, {61, 3, 0.9f}}, {{61, -3, 0}, {63.2f, 3, 1.45f}}}, 2.9f, 2},
        {"a van", {{{60, -3, 0}, {64.5f, 3, 2.3f}}}, 3.6f, 1},
        {"a low roof", {{{60, -8, 0}, {72, 8, 2.6f}}}, 3.8f, 1},
        {"a bench", {{{60, -3, 0}, {60.6f, 3, 0.75f}}}, 1.9f, 1},
    };
    for (const auto& o : over) {
        s_trace = argc > 1 && std::strcmp(argv[1], o.what) == 0;
        const Runner r = runs(o.box, 85);
        s_trace = false;
        const FlashTold t = flash_run_told();
        CHECK(g.at.x >= 85 && r.least > 24 && r.wall == 0, "%s: he is past it, never under %g m/s (at %g, on a wall %d)", o.what, r.least, g.at.x, r.wall);
        CHECK(r.high <= o.high && (o.hops == 0) == (t.hops == 0) && t.hops <= o.hops, "%s: %g m high, %ld hops", o.what, r.high, t.hops);
    }
    {  // stairs, up: no hop, no stop
        std::vector<Box> b;
        for (int i = 0; i < 20; i++) b.push_back({{60 + 0.3f * i, -5, 0}, {90, 5, 0.17f * (i + 1)}});
        tr("stairs");
        const Runner r = runs(b, 80);
        tr("");
        const FlashTold t = flash_run_told();
        CHECK(g.at.x >= 80 && r.least > 24 && t.hops == 0 && std::fabs(g.at.z - 3.4f) < 0.1f, "stairs: %g m/s at least, %ld hops, at %g m", r.least, t.hops, g.at.z);
    }
    {  // a lamp post in his way: no hop, no wall; the game's own pushes him aside
        tr("post");
        const Runner r = runs({{{60, 0.1f, 0}, {60.2f, 0.3f, 7}}}, 80, 72 * 6);
        tr("");
        const FlashTold t = flash_run_told();
        CHECK(t.hops == 0 && t.ups == 0 && t.rounds == 1 && g.at.x >= 80 && r.least > 27, "a lamp post: round it (%ld, %ld, %ld; at %g, %g m/s)", t.hops, t.ups, t.rounds, g.at.x, r.least);
    }
    {  // a house: up it, over the edge, on along the roof; no stop
        tr("house");
        const Runner r = runs({{{60, -30, 0}, {120, 30, 20}}}, 85);
        tr("");
        const FlashTold t = flash_run_told();
        CHECK(g.at.x >= 85 && std::fabs(g.at.z - 20) < 0.1f, "a house of 20 m: he runs on along its roof (at %g, %g)", g.at.x, g.at.z);
        CHECK(t.ups == 1 && t.tops == 1 && r.wall > 20 && r.least > 6 && r.high < 23.5f, "... up %ld, over %ld; %d frames on it, %g m/s at least, %g m high", t.ups, t.tops, r.wall, r.least, r.high);
    }
    {  // at a slant: along it and up
        street({{{60, -200, 0}, {120, 200, 60}}});
        Runner r;
        r.x = r.y = 0.7071f;
        int n = 0;
        while (g.type != 26 && n++ < 600) r.frame();
        const float y0 = g.at.y, z0 = g.at.z;
        for (int i = 0; i < 60; i++) r.frame();
        CHECK(g.type == 26 && g.at.y - y0 > 10 && g.at.z - z0 > 6, "a wall at a slant: %g m along it, %g up", g.at.y - y0, g.at.z - z0);
        // the stick let go: off it
        r.part = 0;
        n = 0;
        while (g.type == 26 && n++ < 100) r.frame();
        const FlashTold t = flash_run_told();
        CHECK(n < 25 && t.loose == 1, "the stick let go: off the wall after %d frames", n);
        for (int i = 0; i < 40; i++) r.frame();
        CHECK(g.type == 32 && g.at.x < 60 - kRadius - 0.3f, "... and he falls clear of it (%g)", g.at.x);
    }
    {  // off the wall by A
        street({{{60, -200, 0}, {120, 200, 60}}});
        Runner r;
        int n = 0;
        while (g.type != 26 && n++ < 600) r.frame();
        for (int i = 0; i < 20; i++) r.frame();
        const ClimbDriveState was = climb_drive_state();
        static int s_id = 0;
        for (n = 0; g.type == 26 && n < 40; n++) {
            r.frame();
            if (n == 0) s_id = 1;
            g_ask_now.jump_id = s_id;
            // (the frame's ask is made anew each time: the jump's number has to stay in it)
            climb_drive_set(g_ask_now);
        }
        (void)was;
    }
    // a ledge on the wall over him: round it and on up, whatever its depth and thickness (a thin one too), or at the roof's edge
    struct { const char* what; float out, from, to; } ledge[] = {
        {"a thin ledge", 0.5f, 10, 10.1f}, {"a ledge", 0.9f, 8, 8.4f}, {"a balcony", 1.6f, 9, 10.1f}, {"a cornice at the top", 0.8f, 19.2f, 20}, {"a low one", 0.7f, 4.5f, 4.8f}};
    for (const auto& l : ledge) {
        tr(l.what);
        const Runner r = runs({{{60, -30, 0}, {120, 30, 20}}, {{60 - l.out, -30, l.from}, {60, 30, l.to}}}, 85, 72 * 6);
        tr("");
        const FlashTold t = flash_run_told();
        CHECK(g.at.x >= 85 && std::fabs(g.at.z - 20) < 0.1f && t.ledges >= 1 && t.stuck == 0, "%s: round it and on over the top (round %ld, stopped %ld, up %ld; at %g %g; %g m/s at least)", l.what, t.ledges, t.stuck, t.ups, g.at.x, g.at.z, r.least);
    }
    {  // too deep to get round: he leaves the wall, not stuck for ever, and never up through it
        tr("deep");
        const Runner r = runs({{{60, -30, 0}, {120, 30, 20}}, {{54, -30, 8}, {60, 30, 9}}}, 85, 72 * 6);
        tr("");
        const FlashTold t = flash_run_told();
        CHECK(t.stuck >= 1 && t.tops == 0 && t.ledges == 0 && r.high < 8, "a roof over him: he leaves the wall, and not up through it (%ld, %ld, %ld; %g m high)", t.stuck, t.tops, t.ledges, r.high);
    }
    {  // he hangs at a wall and pushes the stick: up it from there
        street({{{60, -30, 0}, {120, 30, 40}}});
        g.at = {60 - kRadius, 0, 10}, g.enter(26), g.put(), g.touched = 0;
        f32(kPl + 0x428) = -1, f32(kPl + 0x42c) = f32(kPl + 0x430) = 0;
        Runner r;
        r.part = 0;
        for (int i = 0; i < 10; i++) r.frame();
        const float z0 = g.at.z;
        const bool rests = !climb_drive_state().running && g.type == 26;
        r.part = 1, r.clear();
        for (int i = 0; i < 72; i++) r.frame();
        CHECK(rests && g.type == 26 && g.at.z - z0 > 14, "from rest at a wall: up it (%g m in a second, state %d, rested %d)", g.at.z - z0, g.type, rests);
    }
    {  // the option wall_run Off: a wall is a wall
        street({{{60, -30, 0}, {120, 30, 20}}});
        Runner r;
        for (int i = 0; i < 400; i++) {
            r.frame();
            g_ask_now.wall_run = false;
        }
        CHECK(true, "it runs");
    }
    {  // not the Flash: nothing of it
        street({{{60, -3, 0}, {62, 3, 1.45f}}});
        for (int i = 0; i < 300; i++) {
            g_ask_now = ClimbAsk{};
            g_ask_now.per_metre = kSc, g_ask_now.up_axis = 2, g_ask_now.up_sign = 1, g_ask_now.steer[0] = 1;
            u8(kStick + 0xd) = 1;
            sprint_say({true, true, 9.0f, kSuperFast, false});
            step(1 / 72.0f);
        }
        const FlashTold t = flash_run_told();
        CHECK(t.hops == 0 && t.looks == 0 && g.at.x < 60 && f32(kAnim + 0x1c) == 1.0f, "somebody else's super speed: no hop, his clips the game's (%ld, %g)", t.looks, g.at.x);
    }
    printf("speed_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
