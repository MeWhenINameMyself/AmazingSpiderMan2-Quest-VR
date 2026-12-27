// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 101): the Flash slows the world. The frame's part (vr/flash_time_play.inl), the slow motion (vr/spidey_sense.cpp), his own time
// (vr/climb.cpp with own_time.inl) and his blows' clips (cut out of vr/game_events.cpp) as they are, in speed_test.cpp's stand-in street with a
// slow motion written from the game's code (0x330f70, 0x3310e0, 0x331168) and somebody who walks by. He must go, jump, fall and strike as at
// full speed, by the headset's clock; everybody else at the slowed one. tools/test_flash_time.py builds it whole and broken.
#define main speed_test_main
#include "speed_test.cpp"
#undef main
#include <atomic>
#include <mutex>
#include <string>

#include "vr/motion.h"
#include "xr.h"
#define __ANDROID__ 1
#include "vr/spidey_sense.h"
#undef __ANDROID__
#include "vr/flash_time.h"
#include "vr/game_events.h"

// ---- the blow's clip: game_events.cpp's own lines
namespace tvr {
namespace blow {
constexpr std::uint32_t kBias = kGameLoadBias;
constexpr int kMaxEnemies = 16;
std::uint32_t rd(std::uint32_t a) { return guest::read_u32(a); }
unsigned rd8(std::uint32_t a) { return u8(a); }
bool is_player(std::uint32_t o, std::uint32_t, std::uint32_t) { return o == kPl; }
int read_enemies(std::uint32_t, float (*)[3], std::uint32_t*) { return 0; }
}  // namespace blow
namespace guest { float read_f32(std::uint32_t a) { return a != 0 && a < g_mem.size() ? f32(a) : 0; } }
}  // namespace tvr
#include "vr/combat_speed.h"
#include "vr/web_taps.h"
namespace tvr::blow {
#include "vr/combat_step_cut.h"
}

// ---- the frame's part
static std::vector<std::string> g_said, g_sounds;
static void told(const char* f, ...) {
    char b[900];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_said.push_back(b);
}
static bool said(const char* what) {
    for (const std::string& s : g_said) if (s.find(what) != std::string::npos) return true;
    return false;
}
struct JNIEnv;
static struct { bool flash_time = true, ability_press = true; int flash_time_speed = 16, flash_time_length = 10; float flash_time_rest = 15; } g_settings;
static struct { bool turned = false; } g_ab;
static bool g_is_flash = true, g_opts_shown = false, g_dead = false;
static std::uint32_t g_who = kPl;
static float g_body_hspeed = 0;
static int g_pulses = 0;
enum { kFeelSwing };
static bool ability_turn_has() { return g_is_flash && g_settings.flash_time; }
static bool speed_on() { return false; }
namespace tvr {
std::uint32_t player_object() { return g_who; }
bool player_health(float& h, std::uint32_t&) { return h = g_dead ? 0.0f : 1.0f, true; }
}
static void clip(int, double, float, float, float, int) { g_pulses++; }
static void port_sound(JNIEnv*, const char* s, float) { g_sounds.push_back(s); }
#undef LOGI
#define LOGI(...) told(__VA_ARGS__)
#include "vr/flash_time_play.inl"

// ---- the game's slow motion and its clock
static int& w32(std::uint32_t a) { return *reinterpret_cast<int*>(g_mem_at + a + kB); }

struct SlowGame {
    int& frames() { return w32(0x134fee8); }
    int& ms() { return w32(0x134feec); }
    int& factor() { return w32(0x133c294); }
    float& scale() { return f32(0x1340d78 + kB); }
    double scaled = 0;
    int sets = 0;
    void set(int percent, int timer) {
        if (frames() > 0) return;
        ms() = timer, factor() = percent, sets++;
        if (timer != 0) scale() = percent == 1 ? 0.04f : static_cast<float>(percent) * 0.01f;
    }
    void end() { factor() = ms() = frames() = 0, scale() = 1; }
    void update(int dt) {
        if (ms() > 0 && (ms() -= dt) <= 0) end();
        if (frames() > 0 && --frames() == 0) factor() = ms() = 0, scale() = 1;
    }
    int step(int real) {  // the ms this step has: differences of the scaled clock's whole ms
        const double was = scaled;
        scaled += real * static_cast<double>(scale());
        return static_cast<int>(std::floor(scaled)) - static_cast<int>(std::floor(was));
    }
} s_slow;
static constexpr std::uint32_t kTrack = 0x2810000, kLine = 0x2811000;
static std::uint32_t game_fn(std::uint32_t fn, const std::uint32_t* a, unsigned long n) {
    if (fn == 0x330f70 + kB) return s_slow.set(static_cast<int>(a[0]), static_cast<int>(a[1])), 0;
    if (fn == 0x3310e0 + kB) return s_slow.end(), 0;
    if (fn == 0x237ebc + kB) std::memcpy(&f32(kLine + 0x24), &a[1], 4);
    return cpu_call(fn, a, n);
}

struct World {
    double walker = 0;       // m the passer-by has gone (1.4 m/s)
    double line = 0;         // ms of the blow's clip that have played
    int hz = 72, at = 0;
    bool paused = false, plays = true;
    float most_clip = 0, times = 1;
    int drawn_wrong = 0;
    Runner run;
    bool runs = false;       // the super speed; else the game's own walk
    double real = 0;         // s
    int ms() { at++; return hz == 72 ? (at % 9 == 0 ? 13 : 14) : hz == 120 ? (at % 3 == 0 ? 9 : 8) : 11; }
    void frame(bool click = false) {
        const int real_ms = ms();
        MotionInput in;
        in.play = plays, in.menus = paused;
        g_ab.turned = click;
        flash_time_frame(nullptr, in, g_test_time, static_cast<float>(real_ms) * 0.001f);
        g_ab.turned = false;
        real += real_ms * 0.001;
        if (paused) {
            g_test_time += real_ms * 0.001;
            return;
        }
        Cpu* cpu = nullptr;
        u32(kApp + 0x324) = static_cast<std::uint32_t>(real_ms);
        spidey_slowmo_hook(*cpu);
        s_slow.update(real_ms);
        const int game_ms = s_slow.step(real_ms);
        walker += 1.4 * game_ms * 0.001;
        const float dt = static_cast<float>(game_ms) * 0.001f;
        const std::uint32_t skill = u32(kPl + 0x4f4);
        if (runs) run.frame(dt, true, static_cast<std::uint32_t>(real_ms));
        else {
            g_ask_now = ClimbAsk{};
            g_ask_now.per_metre = kSc, g_ask_now.up_axis = 2, g_ask_now.up_sign = 1, g_ask_now.steer[0] = walk ? 1.0f : 0.0f;
            u8(kStick + 0xd) = walk;
            sprint_say(SprintSay{});
            if (legs != 1) own_clip_say(legs);
            step(dt, true, static_cast<std::uint32_t>(real_ms));
        }
        if (static_cast<int>(skill) > 0) {  // his step: the clip goes on, then SelectTarget, with the ms his update has
            line += game_ms * f32(kLine + 0x24);
            f32(kLine + 4) = static_cast<float>(line);
            blow::combat_step(kPl, g_no_hook ? u32(kPl + 0x240) : (game_ms > 0 ? g_regs_ms(real_ms, game_ms) : 0));
        }
        if (static_cast<int>(skill) > 0 && blow::g_cd.ours && times > 1) {  // (what stands there is his own time's at once, not a step later)
            drawn_wrong += !(std::fabs(f32(kAnim + 0x1c) - blow::g_cd.wrote * times) < 0.001f * times && f32(kLine + 0x24) == f32(kAnim + 0x1c));
        }
        most_clip = std::max(most_clip, f32(kAnim + 0x1c));
    }
    static std::uint32_t g_regs_ms(int real_ms, int game_ms) { return u32(kPl + 0x240) != static_cast<std::uint32_t>(game_ms) ? static_cast<std::uint32_t>(real_ms) : static_cast<std::uint32_t>(game_ms); }
    bool walk = false;
    float legs = 1;
    void frames(double s) { for (const double e = real + s; real < e;) frame(); }
};
static World fresh(int hz = 72, const std::vector<Box>& box = {}) {
    g_settings = {}, g_ab = {}, g_is_flash = true, g_opts_shown = g_dead = g_no_hook = false, g_who = kPl;
    g_ft = FlashTimePlay{};
    World w;
    w.hz = hz;
    s_slow.end();
    for (int i = 0; i < 5; i++) {  // (what the last one left runs out)
        world_slow_say(16, false, kHoldEnd);
        w.frame();
    }
    g_ft = FlashTimePlay{};
    world_slow_answer(), world_slow_again(), own_time_say(0), own_clip_say(1);
    s_slow.end(), s_slow.scaled = 0, s_slow.sets = 0;
    u32(kPl + 0x4f4) = 0, u32(kPl + 0x23c) = 100;
    street(box);
    f32(kLine + 0x24) = 1, u32(kStick + 0xf4) = 0;
    g_said.clear(), g_sounds.clear(), g_pulses = 0;
    w = World{};
    w.hz = hz;
    return w;
}
static World slowed(int hz, int speed, const std::vector<Box>& box = {}) {
    World w = fresh(hz, box);
    g_settings.flash_time_speed = speed, g_settings.flash_time_length = 0;
    w.frame(true), w.frames(0.2);
    return w;
}

struct Way { double walk, run, up, air, clip, passer; };
static Way measure(int hz, int speed) {  // speed 100: the click never came
    const auto begin = [&] { return speed == 100 ? fresh(hz) : slowed(hz, speed); };
    Way r{};
    {
        World w = begin();
        w.walk = true;
        w.frames(1.5);
        const double t = w.real, x = g.at.x, p = w.walker, c = g.clip;
        w.frames(2);
        r.walk = (g.at.x - x) / (w.real - t), r.passer = (w.walker - p) / (w.real - t), r.clip = (g.clip - c) / (w.real - t);
    }
    {
        World w = begin();
        w.runs = true;
        w.frames(2.5);
        const double t = w.real, x = g.at.x;
        w.frames(1);
        r.run = (g.at.x - x) / (w.real - t);
    }
    {
        World w = begin();
        w.frame();
        g.enter(32), f32(kMv + 0xc4) = -7 * kSc, u8(kMv + 0x5c) = 0, g.at.z = 0.02f, g.put();
        const double t = w.real;
        int n = 0;
        for (; n < 2000 && (n < 3 || g.at.z > 0.001f); n++) w.frame(), r.up = std::max(r.up, static_cast<double>(g.at.z));
        r.air = w.real - t;
    }
    return r;
}

struct Blow { double hit, over; float most; };
static Blow strike(int hz, int speed, int mode, float legs, bool hook = true) {
    World w = speed == 100 ? fresh(hz) : slowed(hz, speed);
    g_no_hook = !hook;
    if (!hook) w.frames(1);
    w.legs = legs;
    w.frames(0.2);
    const combat_speed::Clip& c = combat_speed::kClips[0];
    blow::g_cd.mode = mode;
    // the game begins it: its clip from the start at the game's speed, 1
    u32(kPl + 0x4f4) = static_cast<std::uint32_t>(c.skill), u8(kPl + 0x574) = 0;
    blow::g_cd.skill = c.skill, blow::g_cd.since = 0, blow::g_cd.landed_seen = false;
    f32(kAnim + 0x1c) = f32(kLine + 0x24) = 1, f32(kLine + 0x10) = 0, f32(kLine + 0x14) = c.length;
    w.line = 0, w.most_clip = 0, w.times = 100.0f / static_cast<float>(speed);
    const double t = w.real;
    Blow b{-1, -1, 0};
    for (int i = 0; i < 3000 && w.line < c.length; i++) {
        w.frame();
        if (b.hit < 0 && w.line >= c.attack) b.hit = w.real - t, u8(kPl + 0x574) = 1;
    }
    b.over = w.real - t, b.most = w.most_clip;
    CHECK(w.drawn_wrong == 0, "mode %d, %d%%: %d steps with a blow's speed not in his own time", mode, speed, w.drawn_wrong);
    u32(kPl + 0x4f4) = static_cast<std::uint32_t>(-1);
    blow::combat_give_back();
    w.legs = 1, own_clip_say(1);
    w.frames(0.1);
    if (speed == 100) CHECK(f32(kAnim + 0x1c) == 1.0f, "after the blow his clips are the game's (%g)", f32(kAnim + 0x1c));
    else CHECK(std::fabs(f32(kAnim + 0x1c) - 100.0f / static_cast<float>(speed)) < 0.01f, "after the blow his clips are his own time's (%g)", f32(kAnim + 0x1c));
    w.frame(true), w.frames(1);
    if (speed != 100) CHECK(f32(kAnim + 0x1c) == 1.0f && u32(kPl + 0x23c) == 100, "the world back: clips and percent the game's (%g, %u)", f32(kAnim + 0x1c), u32(kPl + 0x23c));
    g_no_hook = false;
    return b;
}
static bool near_to(double a, double b, double part) { return std::fabs(a - b) <= part * std::fabs(b); }

int main() {
    setup();
    g_host.cpu_call = &game_fn;
    u32(kPl) = 0x12fa4c0 + kB, u32(kAnim) = 0x12f6198 + kB, u32(0x12f6198 + kB + 0x48) = 0x237ebc + kB;
    u32(kAnim + 0x40) = kTrack, u32(kTrack) = 0x131e33c + kB, u32(kTrack + 0xc) = kLine, u32(kLine) = 0x131df44 + kB, f32(kLine + 0x24) = 1;
    f32(0x1340d78 + kB) = 1;
    // ---- he at his own speed, the world slow
    for (const int hz : {72, 90, 120}) {
        const Way full = measure(hz, 100);
        CHECK(near_to(full.passer, 1.4, 0.02) && full.walk > 6 && full.run > 28 && full.up > 0.5 && near_to(full.clip, 1, 0.02), "%d Hz at full speed: %g, %g, %g, %g", hz, full.passer, full.walk, full.run, full.up);
        for (const int s : flash_time::kSpeeds) {
            const Way w = measure(hz, s);
            CHECK(near_to(w.passer, 1.4 * s / 100, 0.03), "%d Hz, %d%%: who walks by goes %g m/s", hz, s, w.passer);
            CHECK(near_to(w.walk, full.walk, 0.02), "%d Hz, %d%%: he walks %g m/s, at full speed %g", hz, s, w.walk, full.walk);
            CHECK(near_to(w.run, full.run, 0.03), "%d Hz, %d%%: he runs %g m/s, at full speed %g", hz, s, w.run, full.run);
            CHECK(near_to(w.up, full.up, 0.04) && near_to(w.air, full.air, 0.05), "%d Hz, %d%%: his jump %g m, %g s; at full speed %g, %g", hz, s, w.up, w.air, full.up, full.air);
            CHECK(near_to(w.clip, full.clip, 0.03), "%d Hz, %d%%: his clip plays %g s a second, at full speed %g", hz, s, w.clip, full.clip);
        }
    }
    // ---- his blows
    for (const int mode : {0, 1, 2}) {
        const Blow full = strike(72, 100, mode, 1);
        const Blow legs = strike(72, 100, mode, 2.2f);
        CHECK(near_to(legs.over, full.over, 0.05) && near_to(legs.most, full.most, 0.02), "out of a run (mode %d): the blow takes %g s, clip %g; standing %g, %g", mode, legs.over, legs.most, full.over, full.most);
        for (const int s : flash_time::kSpeeds) {
            const Blow b = strike(72, s, mode, 1);
            CHECK(std::fabs(b.hit - full.hit) < 0.06 && std::fabs(b.over - full.over) < 0.12, "mode %d, %d%%: the blow lands after %g s, is over after %g; at full speed %g, %g", mode, s, b.hit, b.over, full.hit, full.over);
            CHECK(b.most <= full.most * 100 / static_cast<float>(s) * 1.2f, "mode %d, %d%%: its clip never runs away (%g; at full speed %g)", mode, s, b.most, full.most);
        }
    }
    {  // the second way: his update's hook does not run
        World w = slowed(72, 16);
        g_no_hook = true;  // (whole ms: 2 times 6.25 is 12, a few percent are lost)
        w.walk = true, w.frames(2);
        const double t = w.real, x = g.at.x, c = g.clip;
        w.frames(2);
        CHECK(u32(kPl + 0x23c) == 625 && near_to((g.at.x - x) / (w.real - t), 7, 0.05), "without the hook: his percent %u, %g m/s", u32(kPl + 0x23c), (g.at.x - x) / (w.real - t));
        CHECK(near_to((g.clip - c) / (w.real - t), 1, 0.05), "... his clip %g s a second", (g.clip - c) / (w.real - t));
        w.frames(8);
        CHECK(said("BY HIS PERCENT"), "... the log says so");
        w.frame(true), w.frames(1);
        CHECK(u32(kPl + 0x23c) == 100 && f32(kAnim + 0x1c) == 1.0f, "... and it is put back (%u, %g)", u32(kPl + 0x23c), f32(kAnim + 0x1c));
        g_no_hook = false;
        w = slowed(72, 16);
        bool left = true;
        for (int i = 0; i < 200; i++) w.frame(), left = left && u32(kPl + 0x23c) == 100;
        CHECK(left, "with the hook the percent is left alone");
        w.paused = true, w.frames(3);
        w.paused = false, w.frame();
        CHECK(u32(kPl + 0x23c) == 100, "a menu is no missing hook");
    }
    // ---- it begins, goes on, ends
    {
        World w = fresh();
        g_settings.flash_time_length = 10;
        w.frames(1);
        CHECK(s_slow.sets == 0 && !g_ft.slow.on(), "nothing by itself");
        w.frame(true);
        CHECK(s_slow.factor() == 16 && s_slow.ms() > 0, "the click slows the world at once (%d)", s_slow.factor());
        w.frame();
        CHECK(said("slowed world ON") && g_sounds.size() == 1 && g_sounds[0] == "time_slow" && g_pulses >= 2, "heard and felt");
        const double t = w.real;
        bool gap = false;
        while (g_ft.slow.on() && w.real - t < 30) w.frame(), gap = gap || (g_ft.slow.on() && s_slow.factor() != 16);
        CHECK(!gap && std::fabs(w.real - t - 10) < 0.2, "ten seconds without a gap (%g)", w.real - t);
        CHECK(said("its time is over"), "the log says why");
        bool eased = false;
        for (int i = 0; i < 60; i++) w.frame(), eased = eased || s_slow.factor() == flash_time::kEase;
        CHECK(eased && s_slow.factor() == 0 && !world_slow_on() && s_slow.scale() == 1.0f, "it eases out and is over (%d)", s_slow.factor());
        CHECK(g_sounds.size() == 2 && g_sounds[1] == "time_back", "... heard");
        const int sets = s_slow.sets;
        w = World{};
        w.frame(true), w.frame();
        CHECK(s_slow.sets == sets && said("not yet"), "at once again: not yet");
        w.frames(2);
        w.frame(true), w.frame();
        CHECK(g_ft.slow.runs(), "with a second of it back: yes");
        w.frame(true);
        CHECK(!g_ft.slow.on() && said("he ended it"), "his click ends it");
        w.frames(1);
        CHECK(s_slow.factor() == 0, "... and the world is back");
        w.frames(16);
        CHECK(std::fabs(g_ft.slow.left() - 10) < 0.01f, "full again after its rest (%g)", g_ft.slow.left());
    }
    {  // a menu holds it: nothing is used up, nothing ends
        World w = fresh();
        w.frame(true), w.frames(3);
        const float left = g_ft.slow.left();
        w.paused = true, w.frames(20);
        CHECK(g_ft.slow.runs() && std::fabs(g_ft.slow.left() - left) < 0.05f, "a menu: it waits (%g, %g)", left, g_ft.slow.left());
        w.frame(true);
        CHECK(g_ft.slow.runs(), "a click in a menu is the menu's");
        w.paused = false, w.frames(1);
        CHECK(g_ft.slow.runs() && s_slow.factor() == 16, "... and goes on");
    }
    for (const int how : {0, 1, 2, 3, 4, 5}) {  // what ends it besides him
        World w = fresh();
        g_settings.flash_time_length = 0;
        w.frame(true), w.frames(15);
        CHECK(g_ft.slow.runs() && s_slow.factor() == 16, "until he ends it: 15 s on");
        if (how == 0) g_settings.flash_time = false;
        if (how == 1) g_is_flash = false;
        if (how == 2) g_dead = true;
        if (how == 3) g_who = kPl + 0x100;
        if (how == 4) w.plays = false;
        if (how == 5) g_settings.ability_press = false, g_is_flash = false;
        w.frames(how == 4 ? 0.4 : 0.1);
        CHECK(!g_ft.slow.on() && said("slowed world OFF"), "ended by %d", how);
        w.frames(1);
        CHECK(s_slow.factor() == 0 && !world_slow_on() && f32(kAnim + 0x1c) == 1.0f, "%d: the world is back (%d)", how, s_slow.factor());
        g_settings.flash_time = g_settings.ability_press = g_is_flash = true, g_dead = false, g_who = kPl, w.plays = true;
        const int sets = s_slow.sets;
        w.frames(3);
        CHECK(s_slow.sets == sets && !g_ft.slow.on(), "%d: it does not come back by itself", how);
    }
    {  // the game's own slow motions
        World w = fresh();
        s_slow.frames() = 40, s_slow.factor() = 20, s_slow.scale() = 0.2f;
        w.frame(true), w.frame();
        CHECK(!g_ft.slow.on() && said("not now") && s_slow.factor() == 20, "over the game's own it does not begin");
        w.frames(1);
        CHECK(s_slow.factor() == 0 && !g_ft.slow.on(), "... nor later by itself");
        g_settings.flash_time_length = 0;
        w.frame(true), w.frames(1);
        s_slow.set(30, 900);
        w.walk = true, w.frames(0.5);
        CHECK(s_slow.factor() == 30, "the game's own over his is the game's (%d)", s_slow.factor());
        w.frames(1);
        CHECK(s_slow.factor() == 16 && g_ft.slow.runs(), "... after it his goes on (%d)", s_slow.factor());
    }
    {  // everybody else: nothing
        World w = fresh();
        g_is_flash = false;
        w.walk = true;
        for (int i = 0; i < 300; i++) w.frame(i % 40 == 5);
        CHECK(s_slow.sets == 0 && g_said.empty() && g_sounds.empty() && g_pulses == 0 && u32(kPl + 0x23c) == 100 && f32(kAnim + 0x1c) == 1.0f, "somebody else's click is nothing");
        s_slow.set(25, 3000);
        const double x = g.at.x, t = w.real;
        w.frames(2);
        CHECK(near_to((g.at.x - x) / (w.real - t), 7 * 0.25, 0.05), "the Spider-Sense's world slows him too, as ever (%g)", (g.at.x - x) / (w.real - t));
    }
    printf("flash_time_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
