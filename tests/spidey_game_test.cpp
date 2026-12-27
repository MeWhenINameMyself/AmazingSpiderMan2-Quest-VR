// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.6: the Spider-Sense's bindings and lengths, end to end on the PC: the REAL src/native/vr/spidey_sense.cpp (its frame
// and its hook) and the real motion.cpp, against a stand-in for the game's slow motion written from its code
// (SetSlowMotion 0x330f70, the frame-counted one 0x33103c, EndSlowMotion 0x3310e0, the update 0x331168). Built twice by
// tools/test_spidey.py: with today's spidey_sense, and with 0.6.5's own files (tests/spidey_065, frozen): `trace <seed>`
// runs the same random play through either and prints what the game was asked and what the hands felt; with the old values
// (a hand at the temple, 3 s) the two must be the same, line for line.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>

#include "vr/motion.h"
#include "xr.h"

static double g_now = 100;  // the test's clock: every clock of the code under test
namespace std::chrono {
struct test_clock {
    static steady_clock::time_point now() {
        return steady_clock::time_point(duration_cast<steady_clock::duration>(duration<double>(g_now)));
    }
};
}  // namespace std::chrono
#define steady_clock test_clock
#define __ANDROID__ 1
#include "vr/spidey_sense.cpp"
#undef __ANDROID__
#undef steady_clock

namespace tvr {
Host g_host;
unsigned char* g_stub_memory = nullptr;
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Quat;
using quest::Vec3;

namespace {

int g_bad = 0;
#define CHECK(c, ...) \
    do { \
        if (!(c)) { \
            g_bad++; \
            std::printf("FAIL spidey_game_test:%d ", __LINE__); \
            std::printf(__VA_ARGS__); \
            std::printf("\n"); \
        } \
    } while (0)

// ---- The game's slow motion, in its own memory.
int& word(std::uint32_t a) { return *reinterpret_cast<int*>(g_stub_memory + 0x1000000u + a); }
struct Game {
    int& frames = word(0x134fedc + 0xc);
    int& ms = word(0x134fedc + 0x10);
    int& factor = word(0x133c294);
    float& clock = *reinterpret_cast<float*>(&word(0x1340d78));
    void set(int percent, int timer) {
        if (frames > 0) return;
        ms = timer;
        factor = percent;
        if (timer != 0) clock = percent == 1 ? 0.04f : static_cast<float>(percent) * 0.01f;
    }
    void set_frames(int percent, int count) {
        if (ms > 0) return;
        frames = count;
        factor = percent;
        if (count != 0) clock = static_cast<float>(percent) * 0.01f;
    }
    void end() {
        factor = ms = frames = 0;
        clock = 1;
    }
    void update(int dt) {
        if (ms > 0) {
            ms -= dt;
            if (ms <= 0) end();
        }
        if (frames > 0 && --frames == 0) factor = ms = 0, clock = 1;
    }
};
Game* g_game = nullptr;
struct Call {
    double at;
    std::uint32_t what;
    int a, b;
};
std::vector<Call> g_calls;
std::uint32_t cpu_call(std::uint32_t address, const std::uint32_t* args, unsigned long n) {
    const std::uint32_t f = address - 0x1000000u;
    if (f == 0x4dab10) return 0x3f59999au;  // 1.0.2: a sound group's slider READ (0.85), about once a second: it changes nothing of the game's
    g_calls.push_back({g_now, f, n > 0 ? static_cast<int>(args[0]) : 0, n > 1 ? static_cast<int>(args[1]) : 0});
    if (f == 0x330f70) g_game->set(static_cast<int>(args[0]), static_cast<int>(args[1]));
    else if (f == 0x3310e0) g_game->end();
    else if (f == 0x1a63ac) return 0x2700000u;
    else if (f != 0x4ddf00 && f != 0xb84214) CHECK(false, "a call to 0x%x, which the port never made", f);
    return 0;
}

const Vec3 kHead{0, 1.6f, 0};
Quat about(Vec3 axis, float a) {
    const float s = std::sin(a * 0.5f);
    return Quat{axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f)};
}

// ---- One frame of the port's, as tasm2vr.cpp has it: both sticks' recentre, the bindings, the motion, the Spider-Sense,
// then the game's step.
struct Play {
    quest::FrameInfo fi;
    int with = 1, length = 5;
    bool enabled = true, left_handed = false;
    float cooldown = 20;
    bool world = true, scene = false, phone = false, options = false;
    bool blocked = false;      // a quick-time event up, a hand on a wall or round a web, the phone put away
    bool paused = false;       // the game's main loop does not run its updates
    bool hard_punch = false;   // asks the hit-stop this frame
    double dt = 1.0 / 72.0;
    Motion motion;
    MotionSettings ms;
    PadOut pad;
    bool both_was = false;
    double ms_left = 0;        // (the game counts whole milliseconds)
    int recentred = 0, started = 0, l2 = 0, r1 = 0;  // since clear()
    double started_at = -1;
    SpideyFrame last;
#ifndef SPIDEY_065
    RestTurnHold turn;
#endif
    Play() {
        fi.views_valid = true;
        fi.head = quest::Pose{kHead, Quat{0, 0, 0, 1}};
        hands_down();
    }
    void hands_down() {
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true;
            fi.hand_grip[h] = quest::Pose{Vec3{h == 0 ? -0.25f : 0.25f, 1.0f, 0}, Quat{0, 0, 0, 1}};
            fi.hand_aim[h] = fi.hand_grip[h];
        }
    }
    void temple(int h) {
        fi.hand_grip[h].position = kHead + Vec3{h == 0 ? -0.13f : 0.13f, 0, 0.03f};
        fi.hand_aim[h].orientation = about(Vec3{1, 0, 0}, 1.4f);
    }
    void clear() { recentred = started = l2 = r1 = 0, started_at = -1, g_calls.clear(); }
    void frame() {
        g_now += dt;
        quest::FrameInfo f = fi;
        const bool both = f.controls.left_click && f.controls.right_click;
        if (both && !both_was) recentred++;
        both_was = both;
        const bool play = world && !phone && !options;
#ifndef SPIDEY_065
        SpideyHow how;
        how.with = with;
        how.length = length;
        how.buttons = sense_buttons(f.controls, left_handed, blocked || phone);
        how.world = world;
        how.scene = scene;
        if (turn.update(how.buttons, enabled && with == kSenseRestStick && world)) {
            (left_handed ? f.controls.left_x : f.controls.right_x) = 0;
        }
#endif
        ms.left_handed = left_handed;
        motion.configure(ms);
        MotionInput in;
        in.fi = &f;
        in.now = g_now;
        in.dt = in.pose_dt = static_cast<float>(dt);
        in.play = world;
        in.own_turn = true;
        in.chord = both;
        (void)motion.update(in, pad);
        l2 += pad.value[1] > 0 ? 1 : 0;
        r1 += pad.value[12] > 0 ? 1 : 0;
#ifndef SPIDEY_065
        last = spidey_sense_frame(f, enabled, cooldown, how, play, g_now);
#else
        last = spidey_sense_frame(f, enabled, cooldown, play, g_now);
#endif
        if (last.started) started++, started_at = g_now;
        hit_stop_allow(world && !options);
        if (hard_punch) hit_stop_ask();
        hard_punch = false;
        if (!paused) {
            static Cpu cpu;
            (void)spidey_slowmo_hook(cpu);
            hit_stop_step();
            ms_left += dt * 1000;
            const int whole = static_cast<int>(ms_left);
            ms_left -= whole;
            g_game->update(whole);
        }
    }
    void run(double seconds) {
        for (const double t0 = g_now; g_now - t0 < seconds - 1e-6;) frame();
    }
};

// ---------------------------------------------------------------------------------------------------------------
// The trace: random play, the same in both builds. Every call into the game with its arguments, and each frame's feel.
// 0.6.8: the hands come to the temple only when 0.6.5 was ready again (its rest over since its last start, no slow motion in
// the game for a few of its steps): a use while it runs ENDS it now, and one with the charge refilled part way begins with
// what is left, as 0.6.5 never did (the_lengths and its_charge test those); everything else must be 0.6.5's, frame for frame.
int trace(unsigned seed) {
    std::mt19937 rng(seed);
    const auto upto = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    Play p;
    p.with = 0;
    p.length = 3;
    p.cooldown = 5;
    int hold[2] = {0, 0}, mode[2] = {0, 0};
    std::size_t told = 0;
    long fired = 0;
    double rest_at_start = 0;  // (0.6.8: its rest as the last one began)
    int quiet = 0;             // (... steps of the game without a slow motion, in a row)
    for (int i = 0; i < 60000; i++) {
        quiet = !p.paused && g_game->ms <= 0 && g_game->frames <= 0 ? quiet + 1 : 0;
        const bool ready = quiet >= 3 && (p.started_at < 0 || g_now - p.started_at > rest_at_start + 0.1);
        for (int h = 0; h < 2; h++) {
            if (--hold[h] <= 0) {
                hold[h] = 5 + upto(80);
                mode[h] = upto(10);
            }
            quest::Controls& c = p.fi.controls;
            float& grip = h == 0 ? c.left_grip : c.right_grip;
            float& trig = h == 0 ? c.left_trigger : c.right_trigger;
            grip = trig = 0;
            p.fi.hand_valid[h] = mode[h] != 9;
            if (mode[h] < 5 && ready) p.temple(h);
            else p.fi.hand_grip[h].position = Vec3{h == 0 ? -0.25f : 0.25f, 1.0f, -0.1f};
            if (mode[h] == 4) grip = 1;
            if (mode[h] == 3) p.fi.hand_grip[h].position.z += 0.01f * static_cast<float>(upto(12));
            if (mode[h] == 7) trig = 1;
        }
        quest::Controls& c = p.fi.controls;
        if (upto(12) == 0) c.left_click = !c.left_click;
        if (upto(20) == 0) c.right_click = !c.right_click;
        if (upto(20) == 0) c.a = !c.a;
        if (upto(20) == 0) c.x = !c.x;
        if (upto(30) == 0) c.left_rest_touch = !c.left_rest_touch;
        if (upto(10) == 0) c.right_x = static_cast<float>(upto(21) - 10) * 0.1f;
        if (upto(10) == 0) c.right_y = static_cast<float>(upto(21) - 10) * 0.1f;
        if (upto(10) == 0) c.left_y = static_cast<float>(upto(21) - 10) * 0.1f;
        if (upto(300) == 0) p.world = !p.world;
        else if (!p.world && upto(40) == 0) p.world = true;
        p.scene = !p.world && upto(2) == 0;
        if (upto(400) == 0) p.phone = !p.phone;
        else if (p.phone && upto(40) == 0) p.phone = false;
        if (upto(3000) == 0) p.enabled = !p.enabled;
        else if (!p.enabled && upto(100) == 0) p.enabled = true;
        if (upto(900) == 0) p.cooldown = static_cast<float>(5 * (1 + upto(5)));
        p.blocked = upto(5) == 0;
        if (upto(500) == 0) p.paused = !p.paused;
        else if (p.paused && upto(40) == 0) p.paused = false;
        const int dts = upto(40);
        p.dt = dts == 0 ? 0.1 : dts < 4 ? 1.0 / 36 : dts < 12 ? 1.0 / 90 : 1.0 / 72;
        // the game's own slow motions
        const int own = upto(900);
        if (own == 0) g_game->set(10, 1500);
        else if (own == 1) g_game->set(70, 300);
        else if (own == 2) g_game->set(20, -1);
        else if (own == 3) g_game->set_frames(20, 3);
        else if (own == 4 || (g_game->ms < 0 && upto(60) == 0)) g_game->end();
        else if (own == 5) g_game->set(25, 800);
        else if (own == 6) g_game->set(55, 800);
        p.hard_punch = upto(40) == 0;
        if (upto(2000) == 0) word(0x13530fc) = word(0x13530fc) != 0 ? 0 : 0x2600000;
        if (upto(50) == 0) game_sound("ev_mc_web_shot");
        p.frame();
        fired += p.last.started ? 1 : 0;
        if (p.last.started) rest_at_start = p.cooldown;
        for (; told < g_calls.size(); told++) {
            std::printf("%d call 0x%x %d %d\n", i, g_calls[told].what, g_calls[told].a, g_calls[told].b);
        }
        std::printf("%d %.4f %.4f %d%d%d %d %d %d %.2f L2 %d yaw %.5f\n", i, p.last.amp[0], p.last.amp[1], p.last.hint,
                    p.last.started, p.last.silent, g_game->ms, g_game->frames, g_game->factor, g_game->clock,
                    p.pad.value[1] > 0, p.motion.own_yaw());
    }
    const SpideyStats s = spidey_stats();
    const HitStopCount hs = hit_stop_stats();
    std::printf("uses %ld (asked %ld, refused %ld, not ready %ld), hit-stops %ld\n", fired, s.asked, s.refused, s.not_ready,
                hs.frozen);
    return 0;
}

#ifndef SPIDEY_065
// ---------------------------------------------------------------------------------------------------------------

void fresh(Play& p) {  // a new player: nothing used, nothing running, every stick at rest for a while
    g_gesture = SpideyGesture{};
    g_run = SenseRun{};
    g_holder = SenseHolder{};
    g_stop = HitStop{};
    g_ask = false, g_answer = 0, g_hold = kHoldLet, g_run_on = false;
    g_game->end();
    p.run(1.0);
    p.clear();
}
int calls_of(std::uint32_t f) {
    return static_cast<int>(std::count_if(g_calls.begin(), g_calls.end(), [&](const Call& c) { return c.what == f; }));
}
// The move stick's click, or the turn stick's.
bool& click_of(Play& p, bool move) {
    return move != p.left_handed ? p.fi.controls.left_click : p.fi.controls.right_click;
}
void click(Play& p, double seconds) {  // the move stick's, for whole frames
    click_of(p, true) = true;
    p.run(seconds);
    click_of(p, true) = false;
}

void the_click() {
    for (const bool lefty : {false, true}) {
        const char* who = lefty ? " (left-handed)" : "";
        for (double len = 0.02; len < 0.60; len += 0.01) {
            Play p;
            p.left_handed = lefty;
            fresh(p);
            click(p, len);
            const double up = g_now;
            p.run(1.0);
            CHECK((p.started == 1) != (p.l2 > 0), "a click of %.2f s%s: the Spider-Sense %d, the game's L2 %d frames: never both, "
                  "never neither", len, who, p.started, p.l2);
            // (0.6.9: short is under 0.4 s, 0.2 until 0.6.8: logs_15, 10 of the owner's 30 clicks were longer than 0.2 s)
            CHECK(len > 0.38 || p.started == 1, "a click of %.2f s%s is short", len, who);
            CHECK(len < 0.43 || p.l2 > 0, "a click of %.2f s%s is the serums'", len, who);
            if (p.started != 0) CHECK(p.started_at - up < 0.22, "it comes %.2f s after the click", p.started_at - up);
            CHECK(p.recentred == 0 && p.r1 == 0, "and nothing else");
        }
        Play p;  // the other stick's click is R1's, never this
        p.left_handed = lefty;
        for (double len = 0.02; len < 0.60; len += 0.02) {
            fresh(p);
            click_of(p, false) = true;
            p.run(len);
            click_of(p, false) = false;
            p.run(1.0);
            CHECK(p.started == 0, "the turn stick's click%s of %.2f s: none", who, len);
        }
    }
    // the other bindings and the option off: the click is nothing
    for (int with = 0; with < 4; with++) {
        Play p;
        p.with = with == 3 ? 1 : with;
        p.enabled = with != 3;
        fresh(p);
        click(p, 0.1);
        p.run(1.0);
        CHECK(p.started == (with == 1 ? 1 : 0), "binding %d: the click %d", with, p.started);
    }
}

void the_recentre() {
    // both sticks clicked, the two presses up to 0.15 s apart, each of any length: the recentre when they overlap, never this
    for (const bool lefty : {false, true}) {
        for (int apart = -11; apart <= 11; apart++) {  // frames (11 are 0.153 s)
            for (int one = 2; one <= 30; one += 2) {
                for (int two = 2; two <= 30; two += 4) {
                    Play p;
                    p.left_handed = lefty;
                    fresh(p);
                    for (int f = 0; f < 90; f++) {
                        p.fi.controls.left_click = f >= 20 && f < 20 + one;
                        p.fi.controls.right_click = f >= 20 + apart && f < 20 + apart + two;
                        p.frame();
                    }
                    const bool over = apart >= 0 ? apart < one : -apart < two;
                    CHECK(p.started == 0, "both sticks clicked %.2f s apart (%d and %d frames)%s: no Spider-Sense", apart / 72.0,
                          one, two, lefty ? ", left-handed" : "");
                    CHECK(p.recentred == (over ? 1 : 0), "the recentre as before (%d)", p.recentred);
                }
            }
        }
    }
}

void the_guards() {
    struct Guard {
        const char* what;
        std::function<void(Play&, int)> at;  // what else he does: frame 0 the press, 7 let go
    };
    const auto face = [](bool quest::Controls::*b, int from, int to) {
        return [=](Play& p, int f) { p.fi.controls.*b = f >= from && f < to; };
    };
    const Guard never[] = {
        {"X with it (a serum tried, let go early)", face(&quest::Controls::x, 4, 30)},
        {"A with it (a serum tried)", face(&quest::Controls::a, 2, 6)},
        {"B with it (a serum tried)", face(&quest::Controls::b, 5, 30)},
        {"Y with it", face(&quest::Controls::y, 3, 5)},
        {"X held already", face(&quest::Controls::x, -30, 3)},
        {"the stick pushed hard, clicking by accident", [](Play& p, int f) {
             p.fi.controls.left_y = f < -3 || f > 20 ? 0.0f : std::min(1.0f, static_cast<float>(f + 3) * 0.25f);
         }},
        {"the stick pushed as it is let go", [](Play& p, int f) { p.fi.controls.left_x = f >= 5 ? 0.9f : 0.0f; }},
        {"the stick pushed out halfway through it", [](Play& p, int f) { p.fi.controls.left_y = f >= 3 ? 0.8f : 0.1f; }},
        {"the stick pushed out 0.08 s before it", [](Play& p, int f) { p.fi.controls.left_y = f >= -6 ? 1.0f : 0.0f; }},
        {"a quick-time event up (a hand on a wall or round a web, the phone put away)", [](Play& p, int) { p.blocked = true; }},
        {"a quick-time event that comes up in it", [](Play& p, int f) { p.blocked = f >= 3; }},
        {"a quick-time event that comes up right after it", [](Play& p, int f) { p.blocked = f >= 10; }},
        {"a quick-time event just over", [](Play& p, int f) { p.blocked = f < 2; }},
        {"the phone in his hand", [](Play& p, int) { p.phone = true; }},
        {"a menu or a cutscene", [](Play& p, int) { p.world = false; }},
        {"a menu that opens in it", [](Play& p, int f) { p.world = f < 4; }},
        {"a menu that closes in it", [](Play& p, int f) { p.world = f >= 3; }},
        {"the VR options", [](Play& p, int) { p.options = true; }},
    };
    const auto tried = [](const Guard& g) {
        Play p;
        fresh(p);
        for (int f = -40; f < 60; f++) {
            g.at(p, f);
            p.fi.controls.left_click = f >= 0 && f < 7;
            p.frame();
        }
        return p.started;
    };
    for (const Guard& g : never) CHECK(tried(g) == 0, "%s: no Spider-Sense", g.what);
    const Guard fine[] = {
        {"nothing else", [](Play&, int) {}},
        {"the stick a little off its centre", [](Play& p, int) { p.fi.controls.left_x = p.fi.controls.left_y = 0.3f; }},
        {"running, the stick let go of, then the click", [](Play& p, int f) { p.fi.controls.left_y = f < -12 ? 1.0f : 0.0f; }},
        {"off again right after it", [](Play& p, int f) { p.fi.controls.left_y = f >= 8 ? 1.0f : 0.0f; }},
        {"a blow right after it", [](Play& p, int f) { p.fi.controls.x = f >= 9 && f < 14; }},
        {"turning", [](Play& p, int) { p.fi.controls.right_x = 0.9f; }},
        // 0.6.9 (fix15; logs_15 164-294 s: 18 of the owner's clicks refused for the stick pushed, as he ran and steered):
        // the stick held out (running, steering a swing), or let go of, is no guard; only one driven out with the click is
        {"the stick pushed all along (running)", [](Play& p, int) { p.fi.controls.left_y = 1.0f; }},
        {"steering a swing, the stick held out to the side", [](Play& p, int f) {
             p.fi.controls.left_x = 0.85f + 0.1f * std::sin(static_cast<float>(f) * 0.2f);
             p.fi.controls.left_y = 0.3f;
         }},
        {"the stick let go of just before it", [](Play& p, int f) { p.fi.controls.left_x = f < -6 ? 0.9f : 0.0f; }},
        {"the stick pushed out 0.2 s before it, held", [](Play& p, int f) { p.fi.controls.left_y = f >= -15 ? 1.0f : 0.0f; }},
        {"the stick eased from half out to the rim", [](Play& p, int f) {
             p.fi.controls.left_y = std::clamp(0.6f + 0.01f * static_cast<float>(f + 40), 0.6f, 1.0f);
         }},
        {"a web held in one hand, the other a fist", [](Play& p, int) {
             p.fi.controls.left_trigger = p.fi.controls.right_grip = 1;
         }},
    };
    for (const Guard& g : fine) CHECK(tried(g) == 1, "%s: it counts", g.what);
    {   // the VR options came up in the click and stayed (nothing looks at it meanwhile)
        Play p;
        fresh(p);
        p.fi.controls.left_click = true;
        p.run(0.05);
        g_now += 3.0;
        p.fi.controls.left_click = false;
        p.run(1.0);
        CHECK(p.started == 0, "a click let go behind the VR options: none");
    }
    // hard pushes of the stick that click it, at random: never
    std::mt19937 rng(5);
    const auto upto = [&](unsigned n) { return static_cast<int>(rng() % n); };
    Play p;
    fresh(p);
    for (int n = 0; n < 3000; n++) {
        const int at = upto(6), len = 1 + upto(14), push = 2 + upto(5);
        const int stay = at + len + upto(30);
        const float way = static_cast<float>(upto(628)) * 0.01f;
        for (int f = 0; f < stay + 14; f++) {
            const float r = f > stay ? 0.0f : std::min(1.0f, static_cast<float>(f + 1) / static_cast<float>(push));
            p.fi.controls.left_x = r * std::cos(way);
            p.fi.controls.left_y = r * std::sin(way);
            p.fi.controls.left_click = f >= at && f < at + len && r > 0.55f;
            p.frame();
        }
    }
    CHECK(p.started == 0, "3000 hard pushes that click the stick: %d", p.started);
}

void the_lengths() {
    for (const int s : {3, 5, 8, 12, 20, 30}) {
        for (const float rest : {5.0f, 20.0f}) {
            Play p;
            p.length = s;
            p.cooldown = rest;
            fresh(p);
            (void)spidey_stats();
            click(p, 0.1);
            p.run(0.5);
            CHECK(p.started == 1 && g_game->clock == 0.25f, "%d s: the world at a quarter", s);
            const double at = p.started_at;
            while (g_game->clock < 0.99f && g_now - at < 60) p.frame();
            CHECK(std::fabs(g_now - at - s) < 0.06, "%d s: it lasted %.2f s", s, g_now - at);
            CHECK(calls_of(0x330f70) == 2 && calls_of(0x3310e0) == 0 && calls_of(0x4ddf00) == 1,
                  "%d s: one slow motion, its last part eased, one sound", s);
            for (const Call& c : g_calls) {
                if (c.what == 0x330f70 && c.a == 25) CHECK(c.b == s * 1000, "%d s: asked as that", s);
                if (c.what == 0x330f70 && c.a != 25) CHECK(c.a == 55 && c.b <= 450 && c.b > 400, "%d s: its last part", s);
            }
            // 0.6.8: its charge, run out, refills at length / (rest - length) a second from its end (a rest no longer than it:
            // full at its end): the next click that finds a second of it (kSenseChargeLeast) begins with what is there
            const double ready = s + std::max(0.0, static_cast<double>(rest) - s) / s;
            while (g_now < at + ready + 5 && p.started == 1) {
                click(p, 0.06);
                p.run(0.3);
            }
            CHECK(p.started == 2 && p.started_at - at > ready - 0.06 && p.started_at - at < ready + 0.8,
                  "%d s, a rest of %.0f s: again after %.2f s (a second's charge at %.2f)", s, rest, p.started_at - at, ready);
            int asked = 0;
            for (const Call& c : g_calls) {
                if (c.what == 0x330f70 && c.a == 25 && c.at > at + 1) asked = c.b;
            }
            CHECK(rest <= s ? asked == s * 1000 : asked >= 1000 && asked < 1000 + 0.5 * 1000 * s / (rest - s) + 50,
                  "%d s, a rest of %.0f s: begun again with %d ms of it", s, rest, asked);
            const SpideyStats st = spidey_stats();
            CHECK(st.asked == 2 && st.refused == 0, "%d s: not asked of the game while it runs (%ld, %ld)", s, st.asked, st.refused);
        }
    }
    for (const int s : {3, 12}) {   // a cutscene: 0.6.5's 3 s run on as they did, a longer one is ended
        Play p;
        p.length = s;
        fresh(p);
        click(p, 0.1);
        p.run(1.0);
        p.world = false, p.scene = true;
        p.run(0.1);
        CHECK(g_game->clock == 0.25f, "%d s: not at once", s);
        p.run(0.3);
        CHECK((g_game->clock == 1.0f) == (s != 3) && calls_of(0x3310e0) == (s == 3 ? 0 : 1), "%d s in a cutscene", s);
    }
    {   // 12 s through the game's own menu: they go on
        Play p;
        p.length = 12;
        fresh(p);
        click(p, 0.1);
        p.run(1.0);
        p.world = false, p.paused = true;
        p.run(5.0);
        p.world = true, p.paused = false;
        p.run(1.0);
        CHECK(g_game->clock == 0.25f, "12 s through a pause");
        while (g_game->clock < 0.99f && g_now - p.started_at < 60) p.frame();
        CHECK(std::fabs(g_now - p.started_at - 17) < 0.2, "... and 12 s in all (%.1f)", g_now - p.started_at);
    }
}

// 0.6.8 (the owner: "whenever I click the Spidey Sense button again, I want it to just turn it off ... you'll have the
// remaining seconds left"): a click while it runs ends it at once, its seconds kept, and the next click begins them.
void its_charge() {
    const auto asked_ms = [] {
        int ms = -1;
        for (const Call& c : g_calls) {
            if (c.what == 0x330f70 && c.a == 25) ms = c.b;
        }
        return ms;
    };
    {   // 5 s (the default), a rest of 20: ended after a second, begun again with the four left
        Play p;
        fresh(p);
        (void)spidey_stats();
        click(p, 0.1);
        p.run(1.0);
        CHECK(p.started == 1 && g_game->clock == 0.25f, "begun");
        const std::size_t before = g_calls.size();
        click(p, 0.1);
        p.run(0.2);
        CHECK(g_calls.size() == before + 1 && g_calls.back().what == 0x330f70 && g_calls.back().a == 55 &&
                  g_calls.back().b <= 450, "a click while 5 s run: it eases out at once");
        p.run(0.5);
        CHECK(g_game->clock == 1.0f && p.started == 1, "... and is over in half a second");
        SpideyStats st = spidey_stats();
        CHECK(st.ended_by_him == 1 && st.not_ready == 0, "ended by him (%ld), no tap of not ready (%ld)", st.ended_by_him,
              st.not_ready);
        const double ended_at = g_now;
        click(p, 0.1);
        p.run(0.5);
        const int left = asked_ms();
        CHECK(p.started == 2 && left > 3800 && left < 4400, "the next click: begun again at once with what was left and refilled since (%d ms)",
              left);
        const double again = p.started_at;
        while (g_game->clock < 0.99f && g_now - again < 30) p.frame();
        CHECK(std::fabs(g_now - again - left / 1000.0) < 0.1, "... and it lasts that long (%.2f s)", g_now - again);
        // its charge is out now: a second of it back after (rest - length) / length seconds, all of it after rest - length
        (void)ended_at;
        const double out = g_now;
        click(p, 0.06);
        p.run(0.3);
        st = spidey_stats();
        CHECK(p.started == 2 && st.not_ready == 1, "nothing left: not ready (a soft double tap)");
        while (g_now < out + 2.7) p.frame();
        click(p, 0.06);
        p.run(0.3);
        CHECK(p.started == 2, "... nor 2.7 s later");
        while (g_now < out + 3.3) p.frame();
        click(p, 0.06);
        p.run(0.4);
        CHECK(p.started == 3 && asked_ms() >= 1000 && asked_ms() < 1300, "a second of it back 3 s after: begun with it (%d ms)",
              asked_ms());
    }
    {   // a full one is ready again after its rest from its start, as 0.6.7's (its back tick then)
        Play p;
        fresh(p);
        click(p, 0.1);
        p.run(0.5);
        const double at = p.started_at;
        while (g_now < at + 19.8) p.frame();
        bool back = false;
        while (g_now < at + 20.4) {
            p.frame();
            back = back || (p.last.amp[0] > 0.1f && p.last.amp[1] > 0.1f);
        }
        CHECK(back, "a full use: its back tick at its rest from its start (20 s)");
        click(p, 0.1);
        p.run(0.5);
        CHECK(p.started == 2 && asked_ms() == 5000, "... and the whole of it again (%d ms)", asked_ms());
    }
    {   // logs_14 102.7 s: swinging, the stick pushed to steer as it is clicked: it ends it all the same; (0.6.9: and begins it
        // too, logs_15: the stick held out is no guard, only one driven out with the click)
        Play p;
        fresh(p);
        (void)spidey_stats();
        click(p, 0.1);
        p.run(1.0);
        for (int f = 0; f < 60; f++) {  // steering, and clicked while pushed
            p.fi.controls.left_x = 0.9f;
            click_of(p, true) = f >= 20 && f < 27;
            p.frame();
        }
        p.fi.controls.left_x = 0;
        p.run(0.8);
        SpideyStats st = spidey_stats();
        CHECK(g_game->clock == 1.0f && p.started == 1 && st.ended_by_him == 1 && st.click_guarded == 0,
              "clicked with the stick pushed while it runs: ended (%.2f, ended %ld, refused %ld)", g_game->clock, st.ended_by_him,
              st.click_guarded);
        for (int f = 0; f < 60; f++) {
            p.fi.controls.left_x = 0.9f;
            click_of(p, true) = f >= 20 && f < 27;
            p.frame();
        }
        p.fi.controls.left_x = 0;
        p.run(0.8);
        st = spidey_stats();
        CHECK(p.started == 2 && st.click_guarded == 0 && st.click_out_ok == 1 && st.click_slow_ok == 0,
              "... clicked so with it over: begun with what is left (0.6.9: steering is no guard; the log counts it) (%ld, %ld, "
              "%ld)", st.click_guarded, st.guard_stick, st.click_out_ok);
        click(p, 0.1);
        p.run(0.8);
        st = spidey_stats();
        CHECK(g_game->clock == 1.0f && st.ended_by_him == 1, "... a clean click ends it");
        for (int f = 0; f < 60; f++) {  // the stick driven out with the click: an accident's
            p.fi.controls.left_x = f >= 18 ? 0.9f : 0.0f;
            click_of(p, true) = f >= 20 && f < 27;
            p.frame();
        }
        p.fi.controls.left_x = 0;
        p.run(0.8);
        st = spidey_stats();
        CHECK(p.started == 2 && st.click_guarded == 1 && st.guard_stick == 1,
              "... one driven out with the click: not begun, refused for the stick (%ld, %ld)", st.click_guarded, st.guard_stick);
        click(p, 0.1);
        p.run(0.5);
        CHECK(p.started == 3, "... a clean click begins what is left");
        p.run(0.5);
        (void)spidey_stats();
        click(p, 0.3);  // 0.6.9: a click of 0.3 s ends it (0.6.8: the serums' L2), the log counts it
        p.run(0.8);
        st = spidey_stats();
        CHECK(g_game->clock == 1.0f && st.ended_by_him == 1 && st.click_slow_ok == 1 && st.click_held == 0,
              "... a click of 0.3 s ends it, told as one 0.6.8 refused (%ld, %ld)", st.click_slow_ok, st.click_held);
    }
    {   // both sticks clicked while it runs: the recentre alone, it goes on
        Play p;
        fresh(p);
        click(p, 0.1);
        p.run(1.0);
        p.fi.controls.left_click = p.fi.controls.right_click = true;
        p.run(0.1);
        p.fi.controls.left_click = p.fi.controls.right_click = false;
        p.run(0.5);
        CHECK(g_game->clock == 0.25f && p.recentred == 1, "both sticks clicked while it runs: recentred, it goes on");
    }
    {   // a rest no longer than the length (30 s, a rest of 5): ended at 10 s, all 30 back at once
        Play p;
        p.length = 30;
        p.cooldown = 5;
        fresh(p);
        click(p, 0.1);
        p.run(10.0);
        click(p, 0.1);
        p.run(1.0);
        CHECK(g_game->clock == 1.0f, "30 s ended at 10 s");
        click(p, 0.1);
        p.run(0.5);
        CHECK(p.started == 2 && asked_ms() == 30000, "... and all 30 s again (%d ms)", asked_ms());
    }
    {   // 0.6.5's 3 s ended by the click too
        Play p;
        p.length = 3;
        fresh(p);
        click(p, 0.1);
        p.run(1.0);
        click(p, 0.1);
        p.run(0.8);
        CHECK(g_game->clock == 1.0f && p.started == 1, "3 s ended by the click");
    }
}

void until_he_ends_it() {
    const auto begun = [](Play& p) {
        p.length = 0;
        fresh(p);
        click(p, 0.1);
        p.run(1.0);
        CHECK(p.started == 1 && g_game->clock == 0.25f, "until he ends it: begun");
    };
    {
        Play p;
        begun(p);
        (void)hit_stop_stats();
        for (int i = 0; i < 100 * 72; i++) {
            p.hard_punch = i % 50 == 0;
            p.frame();
            if (g_game->clock != 0.25f || g_game->ms <= 0 || g_game->ms > 3000) {
                CHECK(false, "not slow at %d: %d ms, %.2f", i, g_game->ms, g_game->clock);
                break;
            }
        }
        CHECK(calls_of(0x330f70) == 1, "100 s on one call: the sound's mix never fades again (%d)", calls_of(0x330f70));
        const HitStopCount hs = hit_stop_stats();
        CHECK(hs.frozen == 0 && hs.busy > 100, "no hit-stop over it (%ld, %ld left out)", hs.frozen, hs.busy);
        const std::size_t before = g_calls.size();
        click(p, 0.1);
        p.run(0.2);
        CHECK(g_calls.size() == before + 1 && g_calls.back().what == 0x330f70 && g_calls.back().a == 55 &&
                  g_calls.back().b == 450, "the same click ends it: eased out");
        p.run(0.5);
        CHECK(g_game->clock == 1.0f && g_calls.size() == before + 1 && p.started == 1, "... and over in half a second");
        click(p, 0.1);  // its rest ran from its start: ready at once
        p.run(0.5);
        CHECK(p.started == 2, "its rest is over with it: again");
    }
    {   // ended soon: the rest runs out first; a click as it eases out is nothing more
        Play p;
        begun(p);
        click(p, 0.1);
        p.run(0.2);
        click(p, 0.06);
        p.run(1.0);
        CHECK(p.started == 1 && g_game->clock == 1.0f && calls_of(0x330f70) == 2, "ended after a second: it rests first");
        while (g_now < p.started_at + 19.5) p.frame();
        click(p, 0.1);
        p.run(1.0);
        CHECK(p.started == 1, "... for its 20 s from its start");
        click(p, 0.1);
        p.run(1.0);
        CHECK(p.started == 2, "... and then again");
    }
    {   // a quick-time event: it goes on, and the click does not count there
        Play p;
        begun(p);
        p.blocked = true;
        p.run(5);
        click(p, 0.1);
        p.run(5);
        CHECK(g_game->clock == 0.25f && calls_of(0x330f70) == 1, "through a quick-time event");
        p.blocked = false;
        p.run(0.5);
        click(p, 0.1);
        p.run(1.0);
        CHECK(g_game->clock == 1.0f, "... and ended after it");
    }
    {   // the phone: it goes on; the VR options too
        Play p;
        begun(p);
        p.phone = true;
        p.run(5);
        p.phone = false;
        p.options = true;
        p.run(5);
        p.options = false;
        p.run(0.5);
        CHECK(g_game->clock == 0.25f && calls_of(0x330f70) == 1, "through the phone and the VR options");
    }
    {   // a cutscene: a blink of one is none, then it is over, once
        Play p;
        begun(p);
        p.world = false, p.scene = true;
        p.run(0.1);
        p.world = true, p.scene = false;
        p.run(1.0);
        CHECK(g_game->clock == 0.25f && calls_of(0x3310e0) == 0, "0.1 s without 3D play: it goes on");
        p.world = false, p.scene = true;
        p.run(0.3);
        CHECK(g_game->clock == 1.0f && calls_of(0x3310e0) == 1, "a cutscene: over at once");
        p.run(10);
        p.world = true, p.scene = false;
        p.run(5);
        CHECK(g_game->clock == 1.0f && calls_of(0x3310e0) == 1 && calls_of(0x330f70) == 1 && p.started == 1,
              "... and it stays over: nothing begins by itself");
    }
    {   // the game's menu: its step stands still, the end comes with the first one after
        Play p;
        begun(p);
        p.world = false, p.paused = true;
        p.run(10);
        CHECK(calls_of(0x3310e0) == 0, "no call while the game stands still");
        p.world = true, p.paused = false;
        p.run(0.1);
        CHECK(g_game->clock == 1.0f && calls_of(0x3310e0) == 1, "the game's menu: over as he is back");
    }
    {   // the game's own slow motion comes over it, then it goes on; the bosses' "until ended" is never touched
        Play p;
        begun(p);
        g_game->set(10, 1500);
        p.run(1.3);
        CHECK(g_game->factor == 10 && calls_of(0x330f70) == 1, "the game's own runs its time");
        p.run(0.5);
        CHECK(g_game->factor == 25 && calls_of(0x330f70) == 2, "... then his again");
        g_game->set(20, -1);
        p.run(30);
        CHECK(g_game->factor == 20 && g_game->ms == -1 && calls_of(0x330f70) == 2, "a boss's until it is ended: left alone");
        g_game->end();
        p.run(0.1);
        CHECK(g_game->factor == 25, "... then his again");
        g_game->set(10, 1500);
        p.run(0.1);
        p.world = false, p.scene = true;
        p.run(0.5);
        CHECK(g_game->factor == 10 && calls_of(0x3310e0) == 0, "a cutscene under the game's own: that one is not ended");
        p.run(3);
        CHECK(g_game->clock == 1.0f, "... and his does not come back");
        CHECK(calls_of(0x4ddf00) == 1, "one sound in all (%d)", calls_of(0x4ddf00));
    }
    {   // ended by him while the game's own runs over it
        Play p;
        begun(p);
        g_game->set(10, 1500);
        p.run(0.2);
        click(p, 0.1);
        p.run(0.5);
        CHECK(g_game->factor == 10, "the game's own runs on");
        p.run(3);
        CHECK(g_game->clock == 1.0f && calls_of(0x330f70) == 1, "... his is over with it");
    }
    {   // the option turned off; its length changed
        Play p;
        begun(p);
        p.enabled = false;
        p.run(0.1);
        CHECK(g_game->clock == 1.0f && calls_of(0x3310e0) == 1, "the option turned off: over");
        Play q;
        begun(q);
        q.length = 5;
        q.run(3.2);
        CHECK(g_game->clock == 1.0f && calls_of(0x330f70) == 2 && calls_of(0x3310e0) == 0, "a length chosen meanwhile: eases out");
    }
    {   // with the temple and with the thumb rest it is ended the same way
        Play p;
        p.with = 0;
        p.length = 0;
        fresh(p);
        for (const bool on : {true, false}) {
            p.temple(1);
            p.run(0.6);
            p.hands_down();
            p.run(1.0);
            CHECK((g_game->clock == 0.25f) == on, "a hand at the temple %s it", on ? "begins" : "ends");
        }
        Play r;
        r.with = 2;
        r.length = 0;
        fresh(r);
        for (const bool on : {true, false}) {
            r.fi.controls.left_rest_touch = true;
            r.run(0.2);
            r.fi.controls.right_y = 1;
            r.run(0.3);
            r.fi.controls.right_y = 0;
            r.fi.controls.left_rest_touch = false;
            r.run(1.0);
            CHECK((g_game->clock == 0.25f) == on, "the thumb rest and the stick up %s it", on ? "begin" : "end");
        }
    }
}

void the_thumb_rest() {
    struct Push {
        const char* what;
        bool rest;
        float x, y;
        bool fires, turns;
    };
    const Push pushes[] = {
        {"straight up", true, 0, 1, true, false},
        {"up and a little aside", true, 0.4f, 0.9f, true, false},
        {"down and a little aside (free: for a later binding)", true, 0.4f, -0.9f, false, false},
        {"aside", true, 1, 0, false, true},
        {"the diagonal", true, 0.7f, 0.7f, false, true},
        {"up and a little aside, no thumb on the rest", false, 0.4f, 0.9f, false, true},
        {"half way up", true, 0.2f, 0.6f, false, false},
    };
    for (const bool lefty : {false, true}) {
        const char* who = lefty ? " (left-handed)" : "";
        const auto set = [&](Play& p, bool rest, float x, float y) {
            (lefty ? p.fi.controls.right_rest_touch : p.fi.controls.left_rest_touch) = rest;
            (lefty ? p.fi.controls.left_x : p.fi.controls.right_x) = x;
            (lefty ? p.fi.controls.left_y : p.fi.controls.right_y) = y;
        };
        for (const int turn : {0, 1}) {  // smooth, snap
            for (const Push& k : pushes) {
                Play p;
                p.with = 2;
                p.left_handed = lefty;
                p.ms.turn = turn;
                fresh(p);
                set(p, k.rest, 0, 0);
                p.run(0.3);
                const float yaw = p.motion.own_yaw();
                for (int f = 0; f <= 40; f++) {  // out and back (a little crooked: the sideways part goes last)
                    const float r = std::min({1.0f, static_cast<float>(f) / 8.0f, static_cast<float>(40 - f) / 8.0f});
                    set(p, k.rest, k.x * (f > 32 ? std::min(1.0f, r * 1.6f) : r), k.y * r);
                    p.frame();
                }
                set(p, k.rest, 0, 0);
                p.run(1.0);
                CHECK(p.started == (k.fires ? 1 : 0), "%s%s: %d", k.what, who, p.started);
                const float turned = std::fabs(quest::wrap_angle(p.motion.own_yaw() - yaw));
                // (snap: only a push right over turns him, as ever)
                // (half a push let go crooked: a third of a degree at most)
                if (!k.turns) CHECK(turned <= (k.y == 0.6f ? 0.005f : 0.0f), "%s%s: he turned %.4f", k.what, who, turned);
                else if (turn == 0) CHECK(turned > 0.1f, "%s%s: he turns (%.3f)", k.what, who, turned);
            }
        }
        Play p;  // one use a push, and the thumb must have been there first
        p.with = 2;
        p.left_handed = lefty;
        p.length = 0;
        p.ms.turn = 0;
        fresh(p);
        set(p, true, 0, 0);
        p.run(0.3);
        set(p, true, 0, 1);
        p.run(3.0);
        CHECK(p.started == 1 && g_game->clock == 0.25f, "held up: one use, not ended by it");
        set(p, false, 0, 0);
        fresh(p);
        set(p, false, 0, 1);
        p.run(0.3);
        set(p, true, 0, 1);
        p.run(1.0);
        CHECK(p.started == 0, "up already as the thumb comes to its rest: none");
        set(p, false, 0, 0);
        fresh(p);
        set(p, true, 0, 0);
        p.frame();
        set(p, true, 0, 1);
        p.run(1.0);
        CHECK(p.started == 0, "up as the thumb only brushes its rest: none");
        set(p, true, 0, 0);
        p.blocked = true;
        fresh(p);
        const float yaw = p.motion.own_yaw();
        set(p, true, 0.4f, 1);
        p.run(0.5);
        CHECK(p.started == 0 && p.motion.own_yaw() != yaw, "a swipe arrow up: none, and the stick whole for it");
    }
    // the other bindings: the turn is never held, whatever the thumb and the stick do
    std::mt19937 rng(9);
    RestTurnHold t;
    bool held = false;
    for (int i = 0; i < 40000; i++) {
        SenseButtons b;
        b.rest = rng() % 2 != 0;
        b.turn_x = static_cast<float>(rng() % 201) * 0.01f - 1;
        b.turn_y = static_cast<float>(rng() % 201) * 0.01f - 1;
        held = held || t.update(b, false);
    }
    CHECK(!held, "another binding chosen: the turn is never held");
}
#endif

#ifndef SPIDEY_065
// 1.0.1 (item 97): the game's ears. Its step sets them from its camera; with his head told, the hook sets them itself, in metres, and says so.
void the_ears() {
    static std::uint32_t s_seen[8][8];
    static int s_calls = 0;
    const auto was = g_host.cpu_call;
    g_host.cpu_call = [](std::uint32_t a, const std::uint32_t* args, unsigned long n) -> std::uint32_t {
        if (s_calls < 8) {
            s_seen[s_calls][0] = a;
            for (unsigned long i = 0; i < n && i < 7; i++) s_seen[s_calls][i + 1] = args[i];
        }
        s_calls++;
        return 0;
    };
    const std::uint32_t owner = 0x2700000, engine = 0x2710000;
    std::uint32_t& held = *reinterpret_cast<std::uint32_t*>(g_stub_memory + owner + 0x2a0);
    held = engine;
    Cpu cpu;
    cpu.r[0] = owner;
    Ears e;
    e.eye[0] = 1200, e.eye[1] = -350, e.eye[2] = 180, e.fwd[1] = 1, e.up[2] = 1;
    ears_say(e);  // (not on: a menu, a film on the screen)
    CHECK(!ear_hook(cpu) && s_calls == 0, "ears: off, and the hook took the game's step (%d calls)", s_calls);
    e.on = true;
    ears_say(e);
    const long heard = ears_heard();
    CHECK(ear_hook(cpu) && s_calls == 2 && ears_heard() == heard + 1, "ears: on, %d calls instead of 2", s_calls);
    const auto f = [](std::uint32_t w) { float v; std::memcpy(&v, &w, 4); return v; };
    const std::uint32_t *p = nullptr, *d = nullptr;
    for (int i = 0; i < 2; i++) (s_seen[i][0] % 0x1000000u == 0xbd4508u ? p : d) = s_seen[i];
    CHECK(p != nullptr && d != nullptr && d[0] % 0x1000000u == 0xbd4540u && p[1] == engine && d[1] == engine, "ears: not the place's and the direction's setters on its engine");
    if (p != nullptr && d != nullptr) {
        CHECK(std::fabs(f(p[2]) - 12) < 1e-4f && std::fabs(f(p[3]) + 3.5f) < 1e-4f && std::fabs(f(p[4]) - 1.8f) < 1e-4f, "ears: at %.2f %.2f %.2f, not his head in metres", f(p[2]), f(p[3]), f(p[4]));
        CHECK(f(d[2]) == 0 && f(d[3]) == 1 && f(d[4]) == 0 && f(d[5]) == 0 && f(d[6]) == 0 && f(d[7]) == 1, "ears: ahead and up are not his");
    }
    s_calls = 0;
    e.eye[1] = NAN;
    ears_say(e);
    CHECK(!ear_hook(cpu) && s_calls == 0, "ears: a place that is no number reached the game");
    e.eye[1] = 0;
    ears_say(e);
    held = 0;
    CHECK(!ear_hook(cpu) && s_calls == 0, "ears: no engine, and it was called");
    held = engine + 2;
    CHECK(!ear_hook(cpu) && s_calls == 0, "ears: an engine at an odd place was called");
    ears_say(Ears{});
    g_host.cpu_call = was;
}
#endif

}  // namespace

int main(int argc, char** argv) {
    g_stub_memory = static_cast<unsigned char*>(std::calloc(kStubMemory, 1));
    Game game;
    g_game = &game;
    game.factor = 100;
    game.clock = 1;
    word(0x13530fc) = 0x2600000;
    g_host.cpu_call = cpu_call;
    if (argc > 2 && std::strcmp(argv[1], "trace") == 0) return trace(static_cast<unsigned>(std::atoi(argv[2])));
#ifndef SPIDEY_065
    the_click();
    the_recentre();
    the_guards();
    the_lengths();
    its_charge();
    until_he_ends_it();
    the_thumb_rest();
    the_ears();
#endif
    std::printf("spidey_game_test: %s\n", g_bad == 0 ? "all cases hold" : "FAILED");
    return g_bad != 0;
}
