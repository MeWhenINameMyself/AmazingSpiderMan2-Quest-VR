// SPDX-License-Identifier: GPL-3.0-or-later
// The port's climbing and wall runs as they drive the game (vr/climb.cpp with vr/swing_drive.cpp, as they are) on the PC,
// against a small stand-in for the game: its player, his movement component (way, speed, fall, weight, what he touches), the
// states a wall and a jump go through (notes/swarm/session18/controls/MC.gr.txt, session30/climb/report.md) and a building.
// python -I tools/test_climb.py (it makes the two headers this needs: a clock the test moves, a jni.h of nothing).
// Arguments for a look at it: any first one prints the cases frame by frame, a number after it that seed of the random runs.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/climb.h"
#include "vr/climb_physics.h"
#include "vr/player.h"
#include "vr/swing_drive.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ---- the stand-in game
double g_test_time = 100.0;  // (the clock climb.cpp and swing_drive.cpp read)
static std::vector<unsigned char> g_mem(64u << 20);
static unsigned char* g_mem_at = nullptr;
static std::uint32_t g_regs[16];
static constexpr std::uint32_t kB = kGameLoadBias, kPl = 0x2800000, kMv = 0x2801000, kSt = 0x2802000, kSw = 0x2803000,
                               kStick = 0x2804000, kHold = 0x2805000, kWorld = 0x2806000, kVt = 0x2807000, kBuf = 0x2808000,
                               kRayFn = 0x1700000;
static float& f32(std::uint32_t a) { return *reinterpret_cast<float*>(g_mem_at + a); }
static std::uint32_t& u32(std::uint32_t a) { return *reinterpret_cast<std::uint32_t*>(g_mem_at + a); }
static unsigned char& u8(std::uint32_t a) { return g_mem_at[a]; }
static constexpr float kSc = 100.0f, kRadius = 0.35f;

struct Game {
    int type = 32;
    double since = 0;      // in this state
    bool r2 = false;       // Jump held
    bool roof_found = true;  // the game finds the top itself (ClimbToRoof)
    bool r2_swings = false;  // ... a web of the game's is there to swing on
    Vec3 at{0, 0, 10};
    float wall_x = 3.0f, top = 30.0f;  // a building: x >= wall_x, up to `top`
    float far_x = -1000;               // ... and one over the street: x <= far_x
    bool ran_over = false;
    int calls = 0;
    int wall_updates = 0, wraps = 0;
    float thrown = 0;      // the fastest he ever moved since it was cleared
    // 1.0.1 (item 55 a; only the cases F1-F3 set them, every other case as before): the game's jump from his feet asks for
    // the wall only after this long (MC.gr.txt [35] JumpFromIdleStart "WaitMilliseconds > 500"); a game that keeps him on
    // his feet in Idle (nothing lifts him there)
    double jump_wait = 0;
    bool jump_start = false;
    bool feet_stuck = false;
    Vec3 v() const {
        return (Vec3{f32(kMv + 0xa0), f32(kMv + 0xa4), f32(kMv + 0xa8)} * f32(kMv + 0xac) +
                Vec3{f32(kMv + 0xb4), f32(kMv + 0xb8), f32(kMv + 0xbc)} * f32(kMv + 0xc4)) * (1.0f / kSc);
    }
    float weight() const { return f32(kMv + 0xc8) / kSc; }
    void set_v(const Vec3& v) {  // as a jump has it
        const Vec3 l{v.x, v.y, 0};
        const float s = quest::length(l);
        if (s > 1e-4f) f32(kMv + 0xa0) = l.x / s, f32(kMv + 0xa4) = l.y / s, f32(kMv + 0xa8) = 0;
        f32(kMv + 0xac) = s * kSc;
        f32(kMv + 0xc4) = -v.z * kSc;
    }
    void enter(int t) {  // its state enters give him his weight (0x40fac4), the wall's takes it
        type = t;
        jump_start = false;
        since = 0;
        f32(kMv + 0xc8) = t == 26 || t == 28 ? 0.0f : 25.0f * kSc;
        if (t == 26) {
            f32(kMv + 0xac) = f32(kMv + 0xc4) = 0;
            u32(kPl + 0x444) = 1;
            u8(kSt + 0x48) = 0;
        }
        if (t == 13 || t == 28) f32(kMv + 0xac) = f32(kMv + 0xc4) = 0;
    }
    void put() {
        f32(kPl + 0x20) = at.x * kSc, f32(kPl + 0x24) = at.y * kSc, f32(kPl + 0x28) = at.z * kSc;
    }
    bool touches_far() const { return at.z < top && at.x <= far_x + kRadius + 0.011f; }
    bool touches() const { return touches_far() || (at.z < top && at.x >= wall_x - kRadius - 0.011f); }
    float out_x() const { return touches_far() ? 1.0f : -1.0f; }  // (the wall's normal)
    void touch() {
        const bool w = touches();
        u8(kMv + 0x5d) = w;
        f32(kMv + 0x80) = out_x(), f32(kMv + 0x84) = 0, f32(kMv + 0x88) = 0;
        u32(kMv + 0x98) = 2;
        const float floor = at.x >= wall_x ? top : 0.0f;
        const bool feet = at.z <= floor + 0.011f;
        u8(kMv + 0x5c) = feet;
        auto& ms = *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8);
        ms = feet ? 0 : ms + 14;
    }
    void move(float dt) {
        const Vec3 was = at;
        if (feet_stuck && type == 13) f32(kMv + 0xac) = 0, f32(kMv + 0xc4) = std::max(f32(kMv + 0xc4), 0.0f);
        f32(kMv + 0xc4) += f32(kMv + 0xc8) * dt;
        at = at + v() * dt;
        thrown = std::max(thrown, quest::length(v()));
        if (at.z < top - 0.05f && was.x < wall_x && at.x > wall_x - kRadius) at.x = wall_x - kRadius;
        if (at.x < far_x + kRadius) at.x = far_x + kRadius;
        const float floor = at.x >= wall_x - kRadius && at.z > top - 0.3f ? top : 0.0f;
        if (at.z < floor) at.z = floor, f32(kMv + 0xc4) = std::min(f32(kMv + 0xc4), 0.0f);
        put();
        touch();
    }
};
static Game g;

// the game's own code the port calls
static std::uint32_t cpu_call(std::uint32_t fn, const std::uint32_t* a, unsigned long n) {
    g.calls++;
    if (fn == kRayFn) {  // the world's ray (world, from, to, .., out at [5], ..)
        const Vec3 p = Vec3{f32(a[1]), f32(a[1] + 4), f32(a[1] + 8)} * (1.0f / kSc);
        const Vec3 q = Vec3{f32(a[2]), f32(a[2] + 4), f32(a[2] + 8)} * (1.0f / kSc);
        float best = 2;
        const Vec3 d = q - p;
        if (p.x < g.wall_x && q.x >= g.wall_x) {
            const float t = (g.wall_x - p.x) / d.x;
            if (p.z + d.z * t < g.top) best = std::min(best, t);
        }
        if (p.z > g.top && q.z <= g.top) {
            const float t = (g.top - p.z) / d.z;
            if (p.x + d.x * t >= g.wall_x) best = std::min(best, t);
        }
        if (p.z > 0 && q.z <= 0) best = std::min(best, -p.z / d.z);
        if (best > 1) return 0;
        const Vec3 h = p + d * best;
        f32(a[5] + 8) = h.x * kSc, f32(a[5] + 12) = h.y * kSc, f32(a[5] + 16) = h.z * kSc;
        return 1;
    }
    if (fn == 0x1a63ac + kB) return kBuf;
    if (fn == 0x282200 + kB) return kStick;
    Cpu* cpu = nullptr;
    if (fn == 0x28e090 + kB) {  // may he go onto the wall he touches
        if (fall_to_wall_hook(*cpu)) return g_regs[0];
        const Vec3 v = g.v(), nn{g.out_x(), 0, 0};
        const float s = quest::length(v);
        const bool yes = g.touches() && s > 1.0f && climb_detail::dot(v, nn) / s < -0.5f;
        if (yes) f32(kPl + 0x428) = nn.x, f32(kPl + 0x42c) = f32(kPl + 0x430) = 0, u32(kPl + 0x444) = 8, u8(kPl + 0x440) = 1;
        return yes;
    }
    if (fn == 0x2ce3d0 + kB) {  // OnWall's update
        g.wall_updates++;
        const bool held = u8(kStick + 0xd) != 0;
        float out[3] = {0, 0, 0};
        if (held) {
            g_regs[0] = 0x2809000;
            wall_way_hook(*cpu);
            std::copy(&f32(0x2809000), &f32(0x2809000) + 3, out);
        }
        const float s = held ? (static_cast<int>(u32(kStick + 0x30)) > 1000 ? 7.0f : 1.2f) : 0.0f;
        if (held) std::copy(out, out + 3, &f32(kPl + 0x19c));
        for (int i = 0; i < 3; i++) if (held) f32(kMv + 0xa0 + 4 * i) = out[i];
        f32(kMv + 0xac) = s * kSc;
        f32(kMv + 0xc4) = 0;
        const bool running = held && u32(kStick + 0x30) > 1000;
        u32(kPl + 0x444) = g.roof_found && held && out[2] > 0.7f && g.at.z > g.top - 1.6f ? (running ? 4 : 3) : 1;
        if (g.at.z < 0.05f && out[2] < -0.5f) u32(kPl + 0x444) = 5;
        return 1;
    }
    if (fn == 0x2dae3c + kB || fn == 0x2cb8a4 + kB) return 1;
    printf("a call of %x\n", fn);
    return 0;
}

// one step of the game, in its order: the step's hook, the state machine (its transitions, or the state's update), the mover
static void game_step(float dt) {
    Cpu* cpu = nullptr;
    swing_drive_step();
    climb_drive_step();
    g.since += dt;
    const auto ask_wall = [&] {
        g_regs[0] = kPl;
        const std::uint32_t me = kPl;
        return g.touches() && cpu_call(0x28e090 + kB, &me, 1) != 0;
    };
    bool went = true;
    for (int k = 0; k < 4 && went; k++) {
        went = false;
        const int t = g.type;
        const bool feet = u8(kMv + 0x5c) != 0;
        if (t == 32 || t == 20) {
            const bool falling = *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8) > 100;
            const bool waits = g.jump_start && g.since < g.jump_wait;  // (F1-F3 only)
            if ((t == 32 || g.since > 0.2) && !waits && ask_wall()) g.enter(31), went = true;
            else if (feet && !falling && g.since > 0.1) g.enter(13), went = true;
            else if (g.r2 && g.r2_swings && g.since > 0.1) g.enter(19), went = true;
        } else if (t == 31 && g.since > 0.1) {
            g.enter(26), went = true;
        } else if (t == 19 && !g.r2) {
            g.enter(20), went = true;
        } else if (t == 26) {
            const std::uint32_t st = u32(kPl + 0x444);
            if (st == 0 || st == 5) g.enter(13), went = true;
            else if (g.r2) g.enter(30), went = true;
            else if (st == 3 || st == 4) g.enter(28), went = true, g.ran_over = st == 4;
        } else if (t == 28 && g.since > 0.6) {
            g.at.x = g.ran_over ? g.wall_x - 0.1f : g.wall_x + 0.5f, g.at.z = g.top + (g.ran_over ? 0.3f : 0.0f);
            g.put(), g.touch();
            g.enter(g.ran_over ? 32 : 13), went = true;
        } else if (t == 30 && !g.r2 && g.since > 0.1) {  // (Jump pressed on the wall: TurnOutOfWall, till it is let go)
            g.enter(32), went = true;
            g.set_v({-5, 0, 5});
        } else if (t == 13) {
            if (g.r2) {
                g.enter(32), went = true;
                g.jump_start = true;
                f32(kMv + 0xc4) = -7.0f * kSc;
            } else if (!feet && g.since > 0.05) {
                g.enter(32), went = true;
            }
        }
    }
    if (!went) {
        const std::uint32_t ms = static_cast<std::uint32_t>(dt * 1000.0f + 0.5f);
        if (g.type == 26) {
            const std::uint32_t args[3] = {kSt, ms, kPl};
            std::copy(args, args + 3, g_regs);
            if (on_wall_update_hook(*cpu)) g.wraps++;
            else cpu_call(0x2ce3d0 + kB, args, 3);
        } else if (g.type == 19) {
            const std::uint32_t args[3] = {kSw, ms, kPl};
            std::copy(args, args + 3, g_regs);
            swing_update_hook(*cpu);
        }
    }
    g.move(dt);
    g_test_time += dt;
}

namespace tvr {
Host g_host;
std::uint32_t* guest_regs(Cpu&) { return g_regs; }
float* guest_sregs(Cpu&) { return nullptr; }
int player_move_type() { return g.type; }
void logf(int, const char*, ...) {}
namespace guest {
std::uint32_t read_u32(std::uint32_t a) { return a != 0 && a < g_mem.size() ? u32(a) : 0; }
}  // namespace guest
namespace crash {
static const char* s_phase = "";
void set_phase(const char* p) { s_phase = p; }
const char* phase() { return s_phase; }
bool last_crash_in(const char*) { return false; }
}  // namespace crash
}  // namespace tvr

// ---- 1.0.1 (item 55 c, the owner: swinging into a building and catching it with the hands into a climb is PRAISED: its
// timing, momentum and feel stay exactly): the golden trace. Every case below, frame by frame (his state, place, speed,
// weight, holds, the drive's state and its counters), as recorded on the 1.0.1 joined tree (W/j82/tree_joined) before any
// change of item 55: the catch cases (G1-G4) line by line, every other case as one hash. A change that alters any of it
// differs (tools/test_climb.py: CLIMB_GOLDEN = tests/data/climb_catch_trace.txt; CLIMB_GOLDEN_RECORD=1 writes it anew).
struct Gold {
    std::string text;           // the trace as this run has it
    std::string name, next;     // the case's name; a name asked for the next case (kept line by line)
    bool keep = false, held = false, open = false;
    bool skip = false;          // 1.0.1 (item 55 a): the cases after the trace (F1-F3) are not in it
    int n = 0, frame = 0;
    unsigned long long hash = 1469598103934665603ull;
    ClimbDriveStats tot;        // its counters, summed over the case
};
static Gold s_gold;
static void gold_end() {
    if (!s_gold.open) return;
    char b[200];
    std::snprintf(b, sizeof b, "#case %d %s: %d frames, fnv %016llx\n", s_gold.n, s_gold.name.c_str(), s_gold.frame, s_gold.hash);
    s_gold.text += b;
    s_gold.open = false;
}
static void gold_case() {  // (the end of reset(): a new case, unless one is held over many)
    if (s_gold.skip) return;
    if (s_gold.held && s_gold.open) return;
    gold_end();
    s_gold.n++;
    s_gold.open = true;
    s_gold.frame = 0;
    s_gold.hash = 1469598103934665603ull;
    s_gold.tot = ClimbDriveStats{};
    s_gold.keep = !s_gold.next.empty();
    s_gold.name = s_gold.keep ? s_gold.next : "c" + std::to_string(s_gold.n);
    s_gold.next.clear();
}
static void gold_frame(const ClimbAsk& ask, const DriveAsk& drive, const ClimbDriveState& st) {
    if (!s_gold.open) return;
    const ClimbDriveStats s = climb_drive_stats();  // (only counters: nothing in climb.cpp reads them)
    ClimbDriveStats& t = s_gold.tot;
    t.steps += s.steps, t.air_steps += s.air_steps, t.wall_steps += s.wall_steps, t.ground_steps += s.ground_steps;
    t.wraps += s.wraps, t.fed += s.fed, t.presses += s.presses, t.attach_asked += s.attach_asked, t.attached += s.attached;
    t.attach_no += s.attach_no, t.distance_told += s.distance_told, t.run_over += s.run_over, t.run_lost += s.run_lost;
    t.edges += s.edges, t.climbed += s.climbed, t.run_metres += s.run_metres;
    const Vec3 v = g.v();
    char b[640];
    std::snprintf(b, sizeof b,
                  "%d %d t%d at %.4f %.4f %.4f v %.4f %.4f %.4f w %.4f s%u ask %d%d drive %d%d ride %d | %d %d %d %d %d %.4f %.4f %.4f "
                  "%.4f %.4f | %ld %ld %ld %ld %ld %ld %ld %ld %.4f | %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %.4f %.4f\n",
                  s_gold.n, s_gold.frame, g.type, g.at.x, g.at.y, g.at.z, v.x, v.y, v.z, g.weight(), u32(kPl + 0x444),
                  ask.hold[0].on, ask.hold[1].on, drive.hold[0].on, drive.hold[1].on, swing_drive_state().riding, st.climbing,
                  st.hanging, st.running, st.want_jump, st.clambering, st.climb_speed, st.run_speed, st.slide, st.stretch[0],
                  st.stretch[1], st.launches, st.pushes, st.jumps, st.clambers, st.clambered, st.runs, st.run_ends, st.wall_hits,
                  st.launch_speed, t.steps, t.air_steps, t.wall_steps, t.ground_steps, t.wraps, t.fed, t.presses, t.attach_asked,
                  t.attached, t.attach_no, t.distance_told, t.run_over, t.run_lost, t.edges, t.climbed, t.run_metres);
    s_gold.frame++;
    if (s_gold.keep) s_gold.text += b;
    for (const char* p = b; *p; p++) s_gold.hash = (s_gold.hash ^ static_cast<unsigned char>(*p)) * 1099511628211ull;
}
static std::vector<std::string> gold_lines(const std::string& s) {
    std::vector<std::string> out;
    std::size_t at = 0;
    while (at < s.size()) {
        std::size_t e = s.find('\n', at);
        if (e == std::string::npos) e = s.size();
        std::string l = s.substr(at, e - at);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(l);
        at = e + 1;
    }
    return out;
}
static bool gold_same(const std::string& a, const std::string& b) {  // the same words, numbers within 1.5e-4
    if (a == b) return true;
    std::vector<std::string> wa, wb;
    for (const auto* w : {&a, &b}) {
        auto& o = w == &a ? wa : wb;
        std::size_t i = 0;
        while (i < w->size()) {
            while (i < w->size() && (*w)[i] == ' ') i++;
            std::size_t j = i;
            while (j < w->size() && (*w)[j] != ' ') j++;
            if (j > i) o.push_back(w->substr(i, j - i));
            i = j;
        }
    }
    if (wa.size() != wb.size()) return false;
    for (std::size_t i = 0; i < wa.size(); i++) {
        if (wa[i] == wb[i]) continue;
        char* ea = nullptr;
        char* eb = nullptr;
        const double x = std::strtod(wa[i].c_str(), &ea), y = std::strtod(wb[i].c_str(), &eb);
        if (*ea || *eb || wa[i].find('.') == std::string::npos || std::fabs(x - y) > 1.5e-4) return false;
    }
    return true;
}
static void gold_check() {
    gold_end();
    const char* path = std::getenv("CLIMB_GOLDEN");
    if (!path || !*path) {
        printf("(the golden trace: CLIMB_GOLDEN not set, not compared)\n");
        return;
    }
    const char* rec = std::getenv("CLIMB_GOLDEN_RECORD");
    if (rec && *rec == '1') {
        FILE* f = std::fopen(path, "wb");
        CHECK(f != nullptr, "the golden trace: cannot write %s", path);
        if (f) std::fwrite(s_gold.text.data(), 1, s_gold.text.size(), f), std::fclose(f);
        printf("the golden trace recorded: %s (%zu lines)\n", path, gold_lines(s_gold.text).size());
        return;
    }
    std::string was;
    if (FILE* f = std::fopen(path, "rb")) {
        char b[65536];
        std::size_t k;
        while ((k = std::fread(b, 1, sizeof b, f)) > 0) was.append(b, k);
        std::fclose(f);
    }
    CHECK(!was.empty(), "the golden trace: %s missing", path);
    const auto a = gold_lines(was), b = gold_lines(s_gold.text);
    int differ = 0;
    for (std::size_t i = 0; i < std::max(a.size(), b.size()); i++) {
        const std::string x = i < a.size() ? a[i] : "(none)", y = i < b.size() ? b[i] : "(none)";
        if (gold_same(x, y)) continue;
        if (++differ <= 4) printf("golden line %zu:\n  was %s\n  now %s\n", i + 1, x.c_str(), y.c_str());
    }
    CHECK(!was.empty() && differ == 0, "the golden trace (the praised swing-catch-climb flow and every other case): %d lines "
          "differ of %zu", differ, a.size());
    printf("the golden trace: %zu lines, %d differ\n", b.size(), differ);
}

// 1.0.1 (item 55 a) option climb_from_feet_direct as tools/test_climb.py asks it: CLIMB_FEET_DIRECT=0 Off, else On (its
// default)
static bool feet_direct_on() {
    const char* e = std::getenv("CLIMB_FEET_DIRECT");
    return !(e && *e == '0');
}

// ---- the lead's side (tasm2vr.cpp climb_ask): his hands on it
struct Lead {
    ClimbAsk ask;
    DriveAsk drive;
    Vec3 hand[2] = {{0.4f, -0.2f, 1.3f}, {0.4f, 0.2f, 1.3f}};  // from his place
    inline static int ids = 0;  // (a hold's number never comes again)
    ClimbDriveState st, was;
    bool swings = false;        // the game's own swing state with the web (R2 held by it)
    Lead() {
        st = was = climb_drive_state();
        ask.throw_id = ask.jump_id = 0;
        ask.climbing = ask.wall_run = true;
        ask.feet_direct = feet_direct_on();
        ask.per_metre = kSc;
        ask.eye_valid = true;
        ask.eye[2] = 1.65f * kSc;
        drive.physics = true;
        drive.per_metre = kSc;
        drive.up_axis = 2;
        drive.up_sign = 1;
    }
    WebOff web_off;             // (g_climb_web: tools/test_climb.py checks that tasm2vr.cpp does with it as here)
    void pulled() {
        both_off();
        web_off.pulled(g_test_time);
    }
    void hold(int h) {
        web_off.taken();
        ClimbAskHold& k = ask.hold[h];
        k.on = true;
        k.id = ++ids;
        const Vec3 a = g.at + hand[h];
        k.anchor[0] = a.x * kSc, k.anchor[1] = a.y * kSc, k.anchor[2] = a.z * kSc;
        k.n[0] = -1, k.n[1] = k.n[2] = 0;
    }
    void let_go(int h) { ask.hold[h].on = false; }
    void both_off() { let_go(0), let_go(1); }
    void fling(int h, const Vec3& v) {  // the last hold let go of with the arm moving
        let_go(h);
        ask.throw_id++;
        ask.throw_v[0] = v.x, ask.throw_v[1] = v.y, ask.throw_v[2] = v.z;
    }
    void jump() {  // A
        both_off();
        ask.jump_id++;
    }
    // 0.6.8 open hand h, at the wall, its arm's speed as it would move him (`v`, m/s; ThrowMeter): a push off the wall
    void push(int h, const Vec3& v, bool at_wall = true) {
        ask.push_open[h] = at_wall;
        ask.push_v[h][0] = v.x, ask.push_v[h][1] = v.y, ask.push_v[h][2] = v.z;
    }
    void hands_still() { push(0, {0, 0, 0}, false), push(1, {0, 0, 0}, false); }
    void web(int h, const Vec3& to) {  // hand h's web bears him (DriveAsk)
        DriveHold& k = drive.hold[h];
        k.on = true;
        k.id = ++ids;
        k.anchor[0] = to.x * kSc, k.anchor[1] = to.y * kSc, k.anchor[2] = to.z * kSc;
        k.hand[0] = hand[h].x * kSc, k.hand[1] = hand[h].y * kSc, k.hand[2] = hand[h].z * kSc;
    }
    void frame(float dt = 1.0f / 72.0f) {
        for (int h = 0; h < 2; h++) {
            ask.hold[h].hand[0] = hand[h].x * kSc, ask.hold[h].hand[1] = hand[h].y * kSc, ask.hold[h].hand[2] = hand[h].z * kSc;
        }
        // (in play: MotionInput.climb_r2; a web that bears him holds it too)
        g.r2 = (climb_drive_state().want_jump && (ask.climbing || ask.wall_run)) || (swings && (drive.hold[0].on || drive.hold[1].on));
        ask.web = web_off.step(g_test_time, g.type >= 26 && g.type <= 31);
        swing_drive_set(drive);
        climb_drive_set(ask);
        was = st;
        game_step(dt);
        st = climb_drive_state();
        gold_frame(ask, drive, st);
        for (int h = 0; h < 2; h++) {
            if (st.slips[h] != was.slips[h] || st.refused[h] != was.refused[h] || st.clambers != was.clambers) let_go(h);
        }
    }
};

static void reset(int type, const Vec3& at, const Vec3& v) {
    // (what climb.cpp and swing_drive.cpp keep: nothing asked for a moment)
    climb_drive_set(ClimbAsk{});
    swing_drive_set(DriveAsk{});
    g = Game{};
    g.at = {-50, 0, 20};
    g.put();
    g.touch();
    for (int i = 0; i < 3; i++) g.enter(32), game_step(1.0f / 72.0f);
    g_test_time += 2;
    g = Game{};
    g.at = at;
    g.put();
    *reinterpret_cast<std::int32_t*>(g_mem_at + kMv + 0xd8) = 500;
    g.enter(type);
    g.set_v(v);
    f32(kPl + 0x428) = -1, f32(kPl + 0x42c) = f32(kPl + 0x430) = 0;
    f32(kPl + 0x19c) = 0, f32(kPl + 0x1a0) = 0, f32(kPl + 0x1a4) = 1;
    g.touch();
    climb_drive_stats();
    gold_case();
}

static void setup() {
    g_mem_at = g_mem.data();
    g_host.mem_base = &g_mem_at;
    g_host.cpu_call = &cpu_call;
    u32(0x134f4b0 + kB) = kPl;
    u32(0x134f4bc + kB) = kHold;
    u32(kHold + 0x48) = kWorld;
    u32(kWorld) = kVt;
    u32(kVt + 0x3c) = kRayFn;
    u32(kPl + 0x16c) = kMv;
    u32(kSt) = 0x12f78a0 + kB;
    f32(kMv + 0xbc) = -1;  // the gravity's way
    f32(kMv + 0xa0) = 1;
    f32(kMv + 0xb0) = 1000 * kSc;
}

int main(int argc, char** argv) {
    setup();
    const bool trace = argc > 1;
    const auto say = [&](const char* what, const Lead& l) {
        if (trace) {
            printf("%-10s t%2d at (%.2f %.2f %.2f) v (%.1f %.1f %.1f) w %.0f st %u hold %d run %d jump %d clamber %d\n", what,
                   g.type, g.at.x, g.at.y, g.at.z, g.v().x, g.v().y, g.v().z, g.weight(), u32(kPl + 0x444), l.st.climbing,
                   l.st.running, l.st.want_jump, l.st.clambering);
        }
    };

    {  // a hand takes hold in a fall beside the wall: he stops there, comes to the wall, and climbs as far as it is drawn down
        reset(32, {2.4f, 0, 10}, {0, 0, -3});
        Lead l;
        l.hold(0);
        const float z0 = g.at.z;
        for (int i = 0; i < 72; i++) l.frame(), say("catch", l);
        CHECK(g.type == 26 && l.st.climbing, "caught: type %d, climbing %d", g.type, l.st.climbing);
        CHECK(std::fabs(g.at.z - z0) < 0.06f, "caught: he hangs %.2f m off", g.at.z - z0);
        for (int i = 0; i < 36; i++) l.hand[0].z -= 0.5f / 36, l.frame();
        for (int i = 0; i < 20; i++) l.frame();
        CHECK(std::fabs(g.at.z - z0 - 0.5f) < 0.03f, "drawn down 0.5 m he climbed %.2f", g.at.z - z0);
        CHECK(g.wraps > 50, "the wall's update wrapped %d times", g.wraps);
        l.let_go(0);
        for (int i = 0; i < 20; i++) l.frame();
        CHECK(g.type == 26 && quest::length(g.v()) < 0.1f, "let go gently on the wall: the game keeps him there (type %d)", g.type);
    }
    {  // let go gently in the air (nothing but the hand held him): he falls, with his weight
        reset(32, {1.5f, 0, 10}, {0, 0, -3});
        Lead l;
        l.hand[0] = {0.4f, 0, 1.6f};
        l.hold(0);
        g.wall_x = 2.6f;  // (too far for his body in this time)
        for (int i = 0; i < 10; i++) l.frame(), say("hang", l);
        CHECK(l.st.hanging && g.weight() == 0, "hangs: %d, weight %.1f", l.st.hanging, g.weight());
        l.let_go(0);
        for (int i = 0; i < 30; i++) l.frame();
        CHECK(g.weight() > 10 && g.v().z < -5, "let go: weight %.1f, falls at %.1f", g.weight(), g.v().z);
    }
    for (int on = 1; on < 5; on++) {  // a web pulled while a hand holds him in the air, let go of `on` frames later
        reset(32, {1.5f, 0, 10}, {0, 0, -3});
        Lead l;
        l.hand[0] = {0.4f, 0, 1.6f};
        l.hold(0);
        g.wall_x = 2.6f;
        for (int i = 0; i < 10; i++) l.frame();
        l.pulled();
        l.web(1, {0, 0, 40});
        for (int i = 0; i < on; i++) l.frame(), say("web", l);
        l.drive.hold[1].on = false;
        for (int i = 0; i < 40; i++) l.frame(), say("web off", l);
        CHECK(g.weight() > 10 && g.v().z < -4, "a web pulled off a hold, let go %d frames later: weight %.1f, falls at %.1f", on,
              g.weight(), g.v().z);
    }
    // a flight into the wall: a run along it, its speed kept, on the game's own wall state
    for (const float deg : {20.0f, 45.0f, 70.0f}) {
        const float into = std::sin(deg / 57.3f) * 14, along = std::cos(deg / 57.3f) * 14;
        reset(32, {2.65f - into * 0.1f, 0, 12}, {into, along, 0});
        Lead l;
        float fast = 0;
        int wall = 0, stuck = 0;
        for (int i = 0; i < 400 && !(l.was.running && !l.st.running); i++) {
            l.frame(), say("run", l);
            if (g.type == 26 && l.st.running) wall++, fast = std::max(fast, quest::length(g.v()));
            stuck += g.type == 32 && l.st.running ? 1 : 0;
        }
        CHECK(wall > 30, "a flight at %.0f deg into a wall: %d frames of a run on it", deg, wall);
        CHECK(fast > along - 0.5f && fast < 15.0f, "... at %.1f m/s (%.1f along it before)", fast, along);
        CHECK(stuck < 30, "... %d frames of it still in the air", stuck);
        for (int i = 0; i < 60; i++) l.frame();
        CHECK(g.type != 32 || g.weight() > 10, "... and after it: type %d, weight %.1f", g.type, g.weight());
    }
    {  // A off a run: off the wall and up, his speed along it his
        reset(32, {1, 0, 12}, {8, 12, 0});
        Lead l;
        for (int i = 0; i < 60; i++) l.frame();
        CHECK(g.type == 26 && l.st.running, "a run (type %d)", g.type);
        l.jump();
        g.thrown = 0;
        for (int i = 0; i < 12; i++) l.frame(), say("jump", l);
        CHECK(g.type == 32 && g.v().x < -3 && g.v().y > 8 && !l.st.running, "A off it: type %d, (%.1f %.1f %.1f)", g.type, g.v().x,
              g.v().y, g.v().z);
        for (int i = 0; i < 40; i++) l.frame();
        CHECK(g.type == 32 && g.v().z < -3 && g.weight() > 10, "... and he falls on: type %d at %.1f", g.type, g.v().z);
    }
    for (const float speed : {9.0f, 16.0f, 24.0f}) {  // swinging on a web into the wall: the run begins, the swing's state ends
        reset(19, {2.65f - 0.15f * speed * 0.8f, 0, 14}, {0.8f * speed, 0.6f * speed, 0});
        Lead l;
        l.swings = true;
        l.web(1, {1, 4, 34});
        int wall = 0, loose = 0;
        for (int i = 0; i < 160; i++) {
            l.frame(), say("swing", l);
            if (l.st.runs != l.was.runs) l.drive.hold[1].on = false;  // (the lead stands it down)
            wall += g.type == 26 && l.st.running;
            loose += l.st.running && g.type != 26 && g.type != 31 && g.at.x < g.wall_x - kRadius - 0.1f;
        }
        CHECK(l.st.runs > 0 && wall > 20, "a swing at %.0f m/s into the wall: %d frames of a run on it", speed, wall);
        CHECK(loose == 0, "... %d frames of it off the wall", loose);
    }
    {  // a web pulled on a run: off the wall at the run's speed, and the web bears him
        reset(32, {1, 0, 12}, {8, 12, 0});
        Lead l;
        for (int i = 0; i < 60; i++) l.frame();
        l.pulled();
        l.web(0, {-6, 24, 40});
        for (int i = 0; i < 60; i++) l.frame(), say("pulled", l);
        CHECK(!l.st.running && swing_drive_state().riding && g.at.x < g.wall_x - 0.5f, "a web pulled on a run: riding %d, at x %.2f, type %d",
              swing_drive_state().riding, g.at.x, g.type);
    }
    for (const float wide : {6.0f, 10.0f, 14.0f}) {  // a web yanked off the wall, over the street and into the wall there: a wall run
        reset(32, {2.6f, 0, 14}, {0, 0, -2});
        g.far_x = g.wall_x - wide;
        Lead l;
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame();
        CHECK(g.type == 26 && l.st.climbing, "on the wall (type %d)", g.type);
        const long runs = l.st.runs;
        l.pulled();
        l.web(1, {g.far_x, 30, 30});
        const float zip[3] = {-14, 14, 8};  // (phys_webs_pulled: the pull throws him at it)
        swing_drive_launch(zip);
        const double from = g_test_time;
        double at = -1;
        int on = 0;
        for (int i = 0; i < 120; i++) {
            l.frame(), say("street", l);
            if (at < 0 && g.touches_far()) at = g_test_time - from;
            if (l.st.runs != l.was.runs) l.drive.hold[1].on = false;
            on += g.type == 26 && l.st.running && g.touches_far();
        }
        CHECK(at > 0 && l.st.runs > runs && on > 20, "a web over a street of %.0f m: there after %.2f s, %ld runs, %d frames of one", wide,
              at, l.st.runs - runs, on);
    }
    for (const bool swings : {false, true}) {  // 0.6.11 the zip where he looks off a web: at once, along his look, then the air's fall
        reset(32, {-30, 0, 40}, {10, 0, 0});
        g.r2_swings = swings;
        Lead l;
        l.swings = swings;
        l.web(1, {-18, 0, 70});
        for (int i = 0; i < 30; i++) l.frame();
        CHECK(swing_drive_state().riding && g.type == (swings ? 19 : 32), "on the web (type %d)", g.type);
        const float z[3] = {-12, 24, 12};  // (up, back and across his swing)
        const Vec3 want{-12, 24, 12};
        swing_drive_look(z);
        l.drive.hold[1].on = false;  // (look_zip: every web let go with it)
        const Vec3 was = g.at;
        l.frame();
        const Vec3 v1 = g.v();
        CHECK(quest::length(v1 - want) < 1.0f, "his at the next step (the game's swing %d): %.1f %.1f %.1f, type %d", swings, v1.x, v1.y, v1.z, g.type);
        for (int i = 0; i < 12; i++) l.frame();
        const Vec3 went = g.at - was;
        const float off = std::acos(climb_detail::dot(went, want) / (quest::length(went) * quest::length(want))) * 57.3f;
        CHECK(off < 4 && quest::length(went) > 4.0f, "straight along his look: %.1f deg off, %.1f m in %.2f s", off, quest::length(went), 13 / 72.0);
        CHECK(g.type == 32 || g.type == 20, "in the air (type %d)", g.type);
        CHECK(g.weight() < 5, "the webs pull him: hardly falling (%.1f)", g.weight());
        for (int i = 0; i < 12; i++) l.frame();
        CHECK(g.weight() > 14, "then the air's own gravity: %.1f", g.weight());
        l.web(0, {-60, 30, 80});
        for (int i = 0; i < 3; i++) l.frame();
        CHECK(swing_drive_state().riding && quest::length(g.v()) > 20, "and the next web bears him on at once, at %.1f m/s", quest::length(g.v()));
        l.drive.hold[0].on = false;
        const float before = quest::length(g.v());
        for (int i = 0; i < 4; i++) l.frame();
        CHECK(std::fabs(quest::length(g.v()) - before) < 4, "given once: let go of the next web he flies on as he went (%.1f of %.1f)", quest::length(g.v()), before);
    }
    for (const int after : {6, 20, 50}) {  // a web pulled off the wall, and the wall gripped again within its second: the hold has him
        reset(32, {2.6f, 0, 14}, {0, 0, -2});
        Lead l;
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame();
        CHECK(g.type == 26 && l.st.climbing, "on the wall (type %d)", g.type);
        l.pulled();
        l.web(1, {2.3f, 0, 44});
        for (int i = 0; i < after; i++) l.frame();
        l.drive.hold[1].on = false;  // (a hold taken stands the webs down: climb_stand_webs)
        l.hold(0);
        const float z = g.at.z;
        float most = 0;
        for (int i = 0; i < 90; i++) {
            l.frame(), say("again", l);
            most = std::max(most, std::fabs(g.at.z - z));
        }
        CHECK(l.ask.hold[0].on && l.st.climbing && most < 0.25f, "gripped again %d frames after the web: held %d, he moved %.2f m", after,
              l.ask.hold[0].on, most);
        const long threw = l.st.launches;
        l.fling(0, {-2, 0, 2});
        for (int i = 0; i < 12; i++) l.frame();
        CHECK(l.st.launches == threw + 1 && g.type == 32 && g.v().x < -2, "... and thrown off it: type %d at %.1f", g.type, g.v().x);
    }
    // 0.6.8 (move46) a push off the game's own wall with open hands, no hold: off it, and its wall not again at once
    const auto wall_asked = [] {  // (what the game's own jumps and falls ask: may he go onto the wall he touches)
        g.at.x = g.wall_x - kRadius;
        g.put(), g.touch();
        g.set_v({3, 0, -0.5f});
        g_regs[0] = kPl;
        const std::uint32_t me = kPl;
        return cpu_call(0x28e090 + kB, &me, 1) != 0;
    };
    {
        reset(26, {3.0f - kRadius, 0, 14}, {0, 0, 0});
        Lead l;
        for (int i = 0; i < 30; i++) l.frame(), say("on wall", l);
        CHECK(g.type == 26 && !l.st.climbing, "on the game's own wall, no hold (type %d)", g.type);
        const long p0 = l.st.pushes;
        for (int i = 0; i < 8; i++) l.push(0, {-2.2f, 0, 0.3f}), l.frame(), say("push", l);
        l.hands_still();
        double off_at = -1;
        for (int i = 0; i < 40; i++) {
            l.frame(), say("pushed", l);
            if (off_at < 0 && g.type == 32) off_at = g_test_time;
        }
        CHECK(l.st.pushes == p0 + 1 && off_at > 0 && g.at.x < g.wall_x - kRadius - 0.5f,
              "pushed off it with an open hand: %ld pushes, type %d, %.2f m off it", l.st.pushes - p0, g.type,
              g.wall_x - kRadius - g.at.x);
        CHECK(l.st.launch_speed > 3.0f, "... flown off at %.1f m/s", l.st.launch_speed);
        while (g_test_time < off_at + 0.5) l.frame();
        CHECK(!wall_asked(), "... and its wall, met again 0.5 s after, does not take him straight back");
        while (g_test_time < off_at + 1.0) l.frame();
        CHECK(wall_asked(), "... 1 s after, the game's own wall takes him again");
    }
    {   // both hands, each slower; a slow one, one up the wall, a fist, and one with a hold: not a push
        reset(26, {3.0f - kRadius, 0, 14}, {0, 0, 0});
        Lead l;
        for (int i = 0; i < 30; i++) l.frame();
        const long p0 = l.st.pushes;
        for (int i = 0; i < 8; i++) l.push(0, {-1.25f, 0, 0}), l.push(1, {-1.25f, 0.2f, 0}), l.frame();
        l.hands_still();
        for (int i = 0; i < 40; i++) l.frame();
        CHECK(l.st.pushes == p0 + 1 && g.type == 32, "both hands at 1.25 m/s: pushed off (%ld, type %d)", l.st.pushes - p0, g.type);
        const struct { const char* what; Vec3 v; bool at_wall; bool hold; } nots[] = {
            {"a slow push (1.0 m/s)", {-1.0f, 0, 0}, true, false},
            {"a hand reaching up the wall", {-0.5f, 0, 2.5f}, true, false},
            {"a hand away from the wall (a fist, or far from it)", {-2.2f, 0, 0}, false, false},
            {"a push while a hand holds (a throw's, as it lets go)", {-2.2f, 0, 0}, true, true},
        };
        for (const auto& n : nots) {
            reset(26, {3.0f - kRadius, 0, 14}, {0, 0, 0});
            Lead k;
            if (n.hold) k.hold(1);
            for (int i = 0; i < 30; i++) k.frame();
            const long q0 = k.st.pushes;
            for (int i = 0; i < 8; i++) k.push(0, n.v, n.at_wall), k.frame();
            k.hands_still();
            for (int i = 0; i < 30; i++) k.frame();
            CHECK(k.st.pushes == q0 && g.type == 26, "%s: still on the wall (%ld, type %d)", n.what, k.st.pushes - q0, g.type);
        }
    }
    {   // thrown off a hold (a pull and a let-go): the game's own wall does not catch him straight back either
        reset(32, {2.6f, 0, 14}, {0, 0, -2});
        Lead l;
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame();
        CHECK(g.type == 26 && l.st.climbing, "on the wall by a hold (type %d)", g.type);
        l.fling(0, {-2, 0, 2});
        double off_at = -1;
        for (int i = 0; i < 40 && off_at < 0; i++) {
            l.frame(), say("thrown", l);
            if (g.type == 32) off_at = g_test_time;
        }
        CHECK(off_at > 0, "thrown off it");
        while (g_test_time < off_at + 0.5) l.frame();
        CHECK(!wall_asked(), "thrown off: its wall, met again 0.5 s after, does not take him straight back");
        while (g_test_time < off_at + 1.0) l.frame();
        CHECK(wall_asked(), "... 1 s after, it does");
    }
    {   // A off it (a jump) keeps 0.6.7's 0.35 s
        reset(32, {2.6f, 0, 14}, {0, 0, -2});
        Lead l;
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame();
        l.jump();
        double off_at = -1;
        for (int i = 0; i < 40 && off_at < 0; i++) {
            l.frame();
            if (g.type == 32) off_at = g_test_time;
        }
        while (g_test_time < off_at + 0.5) l.frame();
        CHECK(off_at > 0 && wall_asked(), "A off it: its wall 0.5 s after takes him, as in 0.6.7");
    }
    // 0.6.8 (move47) no push from a run, a swing or a fall: only on the wall (or touching it in the air, not swinging)
    {   // a wall run (the port's): the hands thrust at the wall are no push, the run goes on
        reset(32, {1, 0, 12}, {8, 12, 0});
        Lead l;
        for (int i = 0; i < 60; i++) l.frame();
        const bool ran = g.type == 26 && l.st.running;
        const long p0 = l.st.pushes;
        for (int i = 0; i < 8; i++) l.push(0, {-2.4f, 0, 0.3f}), l.push(1, {-2.4f, 0, 0.3f}), l.frame(), say("run push", l);
        l.hands_still();
        for (int i = 0; i < 10; i++) l.frame();
        CHECK(ran && l.st.pushes == p0 && l.st.running, "on a wall run, open hands thrust at the wall: no push, the run goes "
              "on (%d, %ld, running %d)", ran, l.st.pushes - p0, l.st.running);
    }
    {   // swinging (the game's swing state, a web bearing him) along the wall, touching it: no push
        reset(19, {3.0f - kRadius, 0, 14}, {0, 3, 0});
        Lead l;
        l.ask.wall_run = false;
        l.swings = true;
        l.web(1, {2.9f, 3, 30});
        for (int i = 0; i < 4; i++) l.frame(), say("swing at wall", l);
        const bool swinging = g.type == 19 && g.touches();
        const long p0 = l.st.pushes;
        int swing_frames = 0;
        for (int i = 0; i < 8; i++) {
            l.push(0, {-2.4f, 0, 0.3f}), l.frame(), say("swing push", l);
            swing_frames += g.type == 19;
        }
        l.hands_still();
        for (int i = 0; i < 10; i++) l.frame();
        CHECK(swinging && swing_frames == 8 && l.st.pushes == p0, "swinging along the wall, touching it, a hand thrust at it: "
              "no push (swinging %d, %d frames, %ld)", swinging, swing_frames, l.st.pushes - p0);
    }
    {   // a fall away from any wall: no push; falling along the wall, touching it: a push (off it, not caught back)
        reset(32, {1.0f, 0, 14}, {0, 0, -3});
        Lead l;
        for (int i = 0; i < 4; i++) l.frame();
        const long p0 = l.st.pushes;
        for (int i = 0; i < 8; i++) l.push(0, {-2.4f, 0, 0.3f}), l.frame();
        l.hands_still();
        for (int i = 0; i < 10; i++) l.frame();
        CHECK(l.st.pushes == p0, "falling 2 m from the wall, a hand thrust: no push (%ld)", l.st.pushes - p0);
        reset(32, {3.0f - kRadius, 0, 14}, {0, 0, -1});
        Lead k;
        k.ask.wall_run = false;
        for (int i = 0; i < 2; i++) k.frame(), say("fall at wall", k);
        const long q0 = k.st.pushes;
        const int was = g.type;
        for (int i = 0; i < 8; i++) k.push(0, {-2.4f, 0, 0.3f}), k.frame(), say("fall push", k);
        k.hands_still();
        for (int i = 0; i < 30; i++) k.frame();
        CHECK(k.st.pushes == q0 + 1 && g.at.x < g.wall_x - kRadius - 0.3f, "falling along the wall (type %d), a hand thrust "
              "at it: pushed off (%ld, %.2f m off it)", was, k.st.pushes - q0, g.wall_x - kRadius - g.at.x);
    }
    {  // a run up and over the top
        reset(32, {1, 0, 22}, {14, 0, 6});
        Lead l;
        l.ask.steer[0] = 1;
        int t28 = 0;
        for (int i = 0; i < 200; i++) l.frame(), say("over", l), t28 += g.type == 28;
        CHECK(t28 > 10 && g.at.z >= g.top - 0.05f && g.at.x > g.wall_x, "a run up over the top: at (%.1f, %.1f), type %d", g.at.x,
              g.at.z, g.type);
        CHECK(!l.st.running, "... and it is over");
    }
    {  // off a hold on the wall by a throw up and out
        reset(32, {2.4f, 0, 10}, {0, 0, -3});
        Lead l;
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame();
        l.fling(0, {-1, 0, 3});
        g.thrown = 0;
        const float z = g.at.z;
        float high = z;
        for (int i = 0; i < 60; i++) l.frame(), say("throw", l), high = std::max(high, g.at.z);
        CHECK(l.st.launches - 0 > 0 && high > z + 1.0f, "a throw up: %.2f m", high - z);
        CHECK(g.type == 32 && g.weight() > 10, "... in the air (type %d), weight %.1f", g.type, g.weight());
    }
    for (const bool game_finds : {true, false}) {  // climbed to the top: the game's own way over it, or the port's
        reset(32, {2.4f, 0, 28.0f}, {0, 0, -1});
        g.roof_found = game_finds;
        Lead l;
        l.hold(0);
        for (int i = 0; i < 30; i++) l.frame();
        const long c = l.st.clambers;
        for (int i = 0; i < 400 && l.st.clambers == c; i++) {
            if (l.hand[0].z > 1.0f) l.hand[0].z -= 0.01f;
            l.frame(), say("top", l);
            if (l.hand[0].z <= 1.0f && l.ask.hold[0].on && g.at.z < g.top - 0.9f) {  // hand over hand
                l.hand[0].z = 1.6f;
                l.hold(0);
            }
        }
        CHECK(l.st.clambers > c, "over the top (%s): %ld clambers, at %.1f", game_finds ? "the game's" : "the port's",
              l.st.clambers - c, g.at.z);
        for (int i = 0; i < 150; i++) l.frame(), say("over", l);
        CHECK(g.at.z >= g.top - 0.05f && g.at.x > g.wall_x - 0.4f && g.type == 13, "... he stands on it: (%.2f, %.2f), type %d",
              g.at.x, g.at.z, g.type);
    }
    {  // at a ledge a moment, down again for a while, and up again: the game has its half second to find the top each time
        reset(32, {2.4f, 0, 28.0f}, {0, 0, -1});
        g.roof_found = false;
        Lead l;
        l.hand[0] = {0.4f, 0, 1.9f};
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame();
        const long c = l.st.clambers;
        const auto draw = [&](float to) {  // (a metre a second)
            while (std::fabs(l.hand[0].z - to) > 0.01f && l.st.clambers == c) l.hand[0].z += l.hand[0].z < to ? 0.0139f : -0.0139f, l.frame();
        };
        draw(1.25f);
        draw(1.7f);
        for (int i = 0; i < 100; i++) l.frame();
        CHECK(l.st.clambers == c, "a moment at the ledge and down again: no clamber (%ld)", l.st.clambers - c);
        const double back = g_test_time;  // (a third of a second from here to the ledge)
        draw(1.25f);
        for (int i = 0; i < 100 && l.st.clambers == c; i++) l.frame();
        const double took = g_test_time - back;
        CHECK(l.st.clambers > c && took > 0.7 && took < 1.2, "back at it: the port's own clamber %.2f s after", took);
    }
    {  // from his feet: a hold drawn down takes him up (the game's jump, then the hand)
        reset(13, {2.5f, 0, 0}, {0, 0, 0});
        for (int i = 0; i < 3; i++) g.touch();
        Lead l;
        l.hold(0);
        for (int i = 0; i < 20; i++) l.frame();
        CHECK(g.type == 13, "a hold alone leaves him on his feet (type %d)", g.type);
        for (int i = 0; i < 40; i++) l.hand[0].z -= 0.6f / 40, l.frame(), say("feet", l);
        for (int i = 0; i < 30; i++) l.frame();
        CHECK(l.st.climbing && std::fabs(g.at.z - 0.6f) < 0.05f, "drawn down 0.6 m: %.2f m up, type %d", g.at.z, g.type);
    }
    // 1.0.1 (item 55 c) THE PRAISED FLOW, kept line by line in the golden trace: swinging into a building, a hand catches
    // it, and the climb hand over hand (each hand in turn takes a hold higher on the wall and draws it down)
    const auto climb_up = [&](Lead& l, int reps, const char* tag) {
        int h = l.ask.hold[1].on && !l.ask.hold[0].on ? 1 : 0;
        for (int r = 0; r < reps; r++) {
            const int o = 1 - h;
            l.hand[o] = {g.wall_x - g.at.x, o ? 0.2f : -0.2f, 1.7f};
            l.hold(o);
            for (int i = 0; i < 6; i++) l.frame(), say(tag, l);
            l.let_go(h);
            h = o;
            for (int i = 0; i < 36; i++) l.hand[h].z -= 0.45f / 36, l.frame(), say(tag, l);
            for (int i = 0; i < 12; i++) l.frame(), say(tag, l);
        }
    };
    for (const float speed : {9.0f, 16.0f, 24.0f}) {  // G1: a hand catches the wall in the swing, before he touches it
        s_gold.next = "G1 swing " + std::to_string(static_cast<int>(speed)) + " m/s, a hand catches the wall";
        reset(19, {2.65f - 0.15f * speed * 0.8f, 0, 14}, {0.8f * speed, 0.6f * speed, 0});
        Lead l;
        l.swings = true;
        l.web(1, {1, 4, 34});
        int i = 0;
        for (; i < 160 && g.at.x <= g.wall_x - kRadius - 0.45f; i++) l.frame(), say("G1 swing", l);
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.4f};
        l.hold(0);
        l.drive.hold[1].on = false;  // (a hold taken stands the webs down: climb_stand_webs)
        for (int k = 0; k < 72; k++) l.frame(), say("G1 catch", l);
        CHECK(g.type == 26 && l.st.climbing && !l.st.running, "G1 a swing at %.0f m/s caught by a hand (after %d frames): type %d, "
              "climbing %d, running %d", speed, i, g.type, l.st.climbing, l.st.running);
        const float z0 = g.at.z;
        climb_up(l, 4, "G1 climb");
        CHECK(l.st.climbing && g.at.z > z0 + 1.0f, "G1 ... and climbed hand over hand %.2f m", g.at.z - z0);
    }
    {  // G2: the web let go 1.2 m out, no run: the game's own way onto the wall (not asked), then a hand on it and the climb
        s_gold.next = "G2 swing 16 m/s, the game's own onto the wall, then a hand";
        reset(19, {2.65f - 0.15f * 16 * 0.8f, 0, 14}, {0.8f * 16, 0.6f * 16, 0});
        Lead l;
        l.ask.wall_run = false;
        l.swings = true;
        l.web(1, {1, 4, 34});
        for (int i = 0; i < 160 && g.at.x <= g.wall_x - kRadius - 1.2f; i++) l.frame(), say("G2 swing", l);
        l.drive.hold[1].on = false;
        for (int i = 0; i < 60; i++) l.frame(), say("G2 fly", l);
        CHECK(g.type == 26 && !l.st.climbing, "G2 the game's own onto the wall: type %d", g.type);
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.5f};
        l.hold(0);
        for (int i = 0; i < 20; i++) l.frame(), say("G2 hold", l);
        const float z0 = g.at.z;
        climb_up(l, 4, "G2 climb");
        CHECK(l.st.climbing && g.at.z > z0 + 1.0f, "G2 ... climbed %.2f m", g.at.z - z0);
    }
    {  // G3: the swing's run on the wall, a hand takes hold 20 frames into it, then the climb
        s_gold.next = "G3 swing 16 m/s, the run, a hand 20 frames into it";
        reset(19, {2.65f - 0.15f * 16 * 0.8f, 0, 14}, {0.8f * 16, 0.6f * 16, 0});
        Lead l;
        l.swings = true;
        l.web(1, {1, 4, 34});
        int into = -1;
        for (int i = 0; i < 160 && into < 20; i++) {
            l.frame(), say("G3 swing", l);
            if (l.st.runs != l.was.runs) l.drive.hold[1].on = false, into = 0;
            else if (into >= 0) into++;
        }
        CHECK(into == 20 && l.st.running, "G3 the run (%d frames, running %d)", into, l.st.running);
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.5f};
        l.hold(0);
        for (int i = 0; i < 40; i++) l.frame(), say("G3 hold", l);
        const float z0 = g.at.z;
        climb_up(l, 4, "G3 climb");
        CHECK(l.st.climbing && g.at.z > z0 + 1.0f, "G3 ... climbed %.2f m", g.at.z - z0);
    }
    {  // G4: from his feet a hold drawn down takes him up, then the climb
        s_gold.next = "G4 from his feet, then the climb";
        reset(13, {2.5f, 0, 0}, {0, 0, 0});
        for (int i = 0; i < 3; i++) g.touch();
        Lead l;
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.3f};
        l.hold(0);
        for (int i = 0; i < 20; i++) l.frame(), say("G4 feet", l);
        for (int i = 0; i < 40; i++) l.hand[0].z -= 0.6f / 40, l.frame(), say("G4 feet", l);
        for (int i = 0; i < 30; i++) l.frame(), say("G4 up", l);
        const float z0 = g.at.z;
        climb_up(l, 4, "G4 climb");
        CHECK(l.st.climbing && g.at.z > z0 + 1.0f, "G4 from his feet, climbed %.2f m", g.at.z - z0);
    }
    // any hands, webs, A, sticks and options in any order: what must always hold (the golden trace: one case, its hash)
    gold_end();
    s_gold.held = true;
    for (int seed = 1; seed <= 3000; seed++) {
        std::srand(static_cast<unsigned>(seed));
        const auto r = [] { return static_cast<float>(std::rand() % 10000) / 9999.0f; };
        reset(r() < 0.8f ? 32 : 13, {r() < 0.5f ? 2.6f : 0.0f, 0, r() < 0.3f ? 28.5f : 0.1f + 12 * r()},
              {20 * r() - 4, 20 * r() - 10, 10 * r() - 8});
        if (g.type == 13) g.at.z = 0, g.put(), g.touch();
        Lead l;
        g.roof_found = r() < 0.5f;
        g.r2_swings = r() < 0.3f;
        int light = 0, odd = 0, asked = 0;
        const float step = 1.0f / (seed % 3 == 0 ? 36.0f : 72.0f);
        for (int i = 0; i < 500; i++) {
            const float p = r();
            const int h = r() < 0.5f ? 0 : 1;
            if (p < 0.03f) {
                if (g.at.x > g.wall_x - 1.0f && g.at.x < g.wall_x && g.at.z < g.top - 1) l.hand[h].z = 1.0f + 0.6f * r(), l.hold(h);
            } else if (p < 0.05f) {
                const bool last = l.ask.hold[h].on && !l.ask.hold[1 - h].on;
                if (last) l.fling(h, {-2 * r(), 2 * r() - 1, 6 * r() - 2});
                else l.let_go(h);
            } else if (p < 0.055f) {  // (A is the wall's as of the last step: MotionInput.climbing)
                if (l.st.climbing || l.st.running || l.st.clambering) l.jump();
            } else if (p < 0.07f) {
                l.web(h, {g.at.x - 5 + 10 * r(), g.at.y + 10 * r(), g.at.z + 20});
                if (l.st.climbing || l.st.running || g.type == 26) l.pulled();
            } else if (p < 0.10f) {
                l.drive.hold[h].on = false;
            } else if (p < 0.12f) {
                l.ask.steer[0] = 2 * r() - 1, l.ask.steer[1] = 2 * r() - 1;
            } else if (p < 0.125f) {
                l.ask.climbing = !l.ask.climbing;
            } else if (p < 0.13f) {
                l.ask.wall_run = !l.ask.wall_run;
            }
            for (int k = 0; k < 2; k++) {
                if (l.ask.hold[k].on) l.hand[k].z = std::clamp(l.hand[k].z + 0.04f * (r() - 0.6f), 0.5f, 2.0f);
            }
            if (l.st.runs != l.was.runs) l.drive.hold[0].on = l.drive.hold[1].on = false;  // (the lead stands them down)
            l.frame(seed % 5 == 0 ? step * (0.5f + r()) : step);
            if (argc > 2 && std::atoi(argv[2]) == seed) say("fuzz", l);
            const bool web = l.drive.hold[0].on || l.drive.hold[1].on;
            const bool has = l.st.climbing || l.st.running || l.st.clambering || web;
            light = (g.type == 32 || g.type == 20) && !has && g.weight() < 5 ? light + 1 : 0;
            odd = l.st.running && g.type == 13 ? odd + 1 : 0;
            asked = l.st.want_jump ? asked + 1 : 0;
            const float v = quest::length(g.v());
            // (30: Jump pressed on the wall before its state was told he is off it: he turns his back and waits)
            if (light > 2 || odd > 2 || asked * step > 0.9f || g.type == 30 || !(v < 70) ||
                !std::isfinite(g.at.x + g.at.y + g.at.z)) {
                CHECK(false, "seed %d frame %d: type %d, weight %.1f for %d frames, %.1f m/s, running on his feet %d, R2 asked %d",
                      seed, i, g.type, g.weight(), light, v, odd, asked);
                break;
            }
        }
        g_all++;
    }
    s_gold.held = false;

    // 1.0.1 (item 55 a, option climb_from_feet_direct; the owner's moment: his hands on a wall from his feet, drawn down):
    // F1-F3, with the game's jump start modelled (its 500 ms before it asks for the wall), outside the golden trace
    gold_end();
    s_gold.skip = true;
    struct Feet {
        bool r2 = false, through = false, wall = false, climbing = false;
        double pulled = -1, on_wall = -1;
        float up = 0;
        long presses = 0, lifts = 0, jumps = 0;
    };
    const auto from_feet = [&](bool direct, float x, bool stuck, const char* tag) {
        reset(13, {x, 0, 0}, {0, 0, 0});
        for (int i = 0; i < 3; i++) g.touch();
        g.jump_wait = 0.5;
        g.feet_stuck = stuck;
        Lead l;
        l.ask.feet_direct = direct;
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.3f};
        l.hold(0);
        Feet f;
        const long lifts0 = l.st.feet_lifts, jumps0 = l.st.feet_jumps;
        for (int i = 0; i < 20; i++) l.frame(), say(tag, l);
        climb_drive_stats();
        f.pulled = g_test_time;
        for (int i = 0; i < 100; i++) {
            if (i < 40) l.hand[0].z -= 0.6f / 40;
            l.frame(), say(tag, l);
            f.r2 = f.r2 || l.st.want_jump || g.r2;
            f.through = f.through || g.type == 31;
            if (g.type == 26 && f.on_wall < 0) f.on_wall = g_test_time - f.pulled;
        }
        f.presses = climb_drive_stats().presses;
        f.wall = g.type == 26;
        f.climbing = l.st.climbing;
        f.up = g.at.z;
        f.lifts = l.st.feet_lifts - lifts0, f.jumps = l.st.feet_jumps - jumps0;
        return f;
    };
    {  // F1: the owner's moment. Off: 1.0.0's (R2, the game's jump, its half second, then the wall); On: straight on
        const Feet off = from_feet(false, 2.6f, false, "F1 off");
        const Feet on = from_feet(true, 2.6f, false, "F1 on");
        CHECK(off.r2 && off.presses == 1 && off.lifts == 0 && off.through && off.wall && off.on_wall > 0.6,
              "F1 Off (as 1.0.0): R2 %d (presses %ld), the jump, then AirToWall %d, on the wall %d after %.2f s", off.r2,
              off.presses, off.through, off.wall, off.on_wall);
        CHECK(!on.r2 && on.presses == 0 && on.lifts == 1 && on.jumps == 0, "F1 On: no R2 (%d, presses %ld), lifted %ld, the jump "
              "after it %ld", on.r2, on.presses, on.lifts, on.jumps);
        CHECK(on.through && on.wall && on.climbing && on.on_wall > 0 && on.on_wall < 0.35 && on.on_wall < off.on_wall - 0.3,
              "F1 On: straight onto the wall (AirToWall %d, its 100 ms kept) %.2f s after the pull began (Off %.2f s)", on.through,
              on.on_wall, off.on_wall);
        CHECK(std::fabs(on.up - 0.6f) < 0.05f && std::fabs(off.up - 0.6f) < 0.05f,
              "F1 his body where his hands hold: drawn down 0.6 m, %.2f m up (Off %.2f)", on.up, off.up);
        const Feet far = from_feet(true, 2.5f, false, "F1 far");  // (G4's place: 14 cm from the wall, drawn to it)
        CHECK(!far.r2 && far.through && far.wall && far.on_wall < 0.5 && far.on_wall < off.on_wall - 0.2,
              "F1 On, 14 cm from the wall: drawn to it, on it after %.2f s, no R2 (%d)", far.on_wall, far.r2);
        printf("F1 from his feet, the pull to OnWall: Off (R2, the game's jump, its 500 ms) %.2f s; On (no R2, lifted) %.2f s; "
               "On 14 cm from the wall %.2f s\n", off.on_wall, on.on_wall, far.on_wall);
    }
    {  // F2: a game that keeps him on his feet: the lift for kFeetLiftWait, then its jump as before: he is still on the wall
        const Feet f = from_feet(true, 2.6f, true, "F2 stuck");
        CHECK(f.lifts == 1 && f.jumps == 1 && f.r2 && f.presses == 1 && f.wall && f.climbing && std::fabs(f.up - 0.6f) < 0.05f,
              "F2 kept on his feet: lifts %ld, then the jump as before %ld (R2 %d), on the wall %d after %.2f s, %.2f m up",
              f.lifts, f.jumps, f.r2, f.wall, f.on_wall, f.up);
    }
    {  // F3: let go while the lift has him still on his feet: his weight his own again, no R2
        reset(13, {2.6f, 0, 0}, {0, 0, 0});
        for (int i = 0; i < 3; i++) g.touch();
        g.feet_stuck = true;
        const float w0 = g.weight();
        Lead l;
        l.ask.feet_direct = true;
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.3f};
        l.hold(0);
        for (int i = 0; i < 20; i++) l.frame();
        int lifted = 0;
        for (int i = 0; i < 40 && lifted < 3; i++) l.hand[0].z -= 0.6f / 40, l.frame(), lifted += l.st.feet_lift ? 1 : 0;
        const float w_lift = g.weight();
        l.both_off();
        for (int i = 0; i < 3; i++) l.frame();
        CHECK(lifted == 3 && w_lift < 1 && g.type == 13 && std::fabs(g.weight() - w0) < 1e-3f && !l.st.want_jump,
              "F3 let go on his feet: weight %.1f in the lift, then %.1f (his own %.1f), type %d, R2 %d", w_lift, g.weight(), w0,
              g.type, l.st.want_jump);
    }
    {  // F4: on his feet in the game's Run (its auto edge jump comes before "Falling"): no lift, the jump as before
        reset(15, {2.6f, 0, 0}, {0, 0, 0});
        for (int i = 0; i < 3; i++) g.touch();
        Lead l;
        l.ask.feet_direct = true;
        l.hand[0] = {g.wall_x - g.at.x, -0.2f, 1.3f};
        l.hold(0);
        const long lifts0 = l.st.feet_lifts;
        bool r2 = false, lift = false;
        for (int i = 0; i < 20; i++) l.frame();
        for (int i = 0; i < 20; i++) l.hand[0].z -= 0.3f / 20, l.frame(), r2 = r2 || l.st.want_jump, lift = lift || l.st.feet_lift;
        CHECK(r2 && !lift && l.st.feet_lifts == lifts0 && g.weight() > 10, "F4 from Run: R2 %d (the jump as before), lifted %d, "
              "weight %.1f", r2, lift, g.weight());
    }
    // 1.0.1 (move87) M1: a snap turn while a hand holds the wall: the hand goes round his head in one step; the hold stays, he
    // follows it (up to 1.0.0 a 90 degree one stretched it past kClimbSlip and he fell). Without a turn the slip is as it was
    for (const bool told : {true, false}) {
        for (const float deg : {45.0f, 60.0f, 90.0f, -90.0f}) {
            reset(32, {2.4f, 0, 10}, {0, 0, -3});
            Lead l;
            l.hold(0);
            for (int i = 0; i < 72; i++) l.frame();
            const long slips = l.st.slips[0];
            const Vec3 h = l.hand[0];
            const float c = std::cos(deg * 0.0174533f), s = std::sin(deg * 0.0174533f);
            l.hand[0] = {h.x * c - h.y * s, h.x * s + h.y * c, h.z};
            l.ask.turned = told;
            float fast = 0;
            for (int i = 0; i < 22; i++) l.frame(), fast = std::max(fast, l.st.climb_speed);
            l.ask.turned = false;
            for (int i = 0; i < 36; i++) l.frame();
            if (told) {
                CHECK(l.st.slips[0] == slips && l.st.climbing && l.st.stretch[0] < 0.03f && fast <= kClimbFastest + 0.01f,
                      "M1 a snap turn of %.0f: slips %ld, holds %d, the arm %.2f m off after it, %.1f m/s", deg,
                      l.st.slips[0] - slips, l.st.climbing, l.st.stretch[0], fast);
            } else if (deg > 80) {  // (to the other side the hand goes only 0.2 m along the wall)
                CHECK(l.st.slips[0] > slips, "M1 a hand 0.6 m off its hold with no turn: it slips as before");
            }
        }
    }
    // 1.0.1 (rev_move) M2: a snap turn as he pulls himself up to the edge of a roof: over it all the same, and he stands on it
    for (const bool game_finds : {true, false}) {
        for (const float deg : {45.0f, 90.0f, -90.0f}) {
            reset(32, {2.4f, 0, 28.0f}, {0, 0, -1});
            g.roof_found = game_finds;
            Lead l;
            l.hold(0);
            for (int i = 0; i < 30; i++) l.frame();
            const long c = l.st.clambers, slips = l.st.slips[0];
            int since = -1;
            for (int i = 0; i < 500 && l.st.clambers == c; i++) {
                if (since < 0 && g.at.z > g.top - 1.9f) {
                    const Vec3 h = l.hand[0];
                    const float co = std::cos(deg * 0.0174533f), si = std::sin(deg * 0.0174533f);
                    l.hand[0] = {h.x * co - h.y * si, h.x * si + h.y * co, h.z};
                    since = 0;
                }
                l.ask.turned = since >= 0 && since++ < 22;
                if (l.hand[0].z > 1.0f) l.hand[0].z -= 0.01f;
                l.frame();
                if (l.hand[0].z <= 1.0f && l.ask.hold[0].on && g.at.z < g.top - 0.9f) l.hand[0] = {0.4f, -0.2f, 1.6f}, l.hold(0);  // (hand over hand, at the wall again)
            }
            CHECK(since > 0 && l.st.clambers > c && l.st.slips[0] == slips, "M2 a snap turn of %.0f under the edge (%s way): turned %d, "
                  "%ld clambers, %ld slips, at %.1f", deg, game_finds ? "the game's" : "the port's", since, l.st.clambers - c,
                  l.st.slips[0] - slips, g.at.z);
            l.ask.turned = false;
            for (int i = 0; i < 150; i++) l.frame();
            CHECK(g.at.z >= g.top - 0.05f && g.at.x > g.wall_x - 0.4f && g.type == 13, "M2 ... he stands on it: (%.2f, %.2f), type %d",
                  g.at.x, g.at.z, g.type);
        }
    }
    gold_check();
    printf("climb_drive_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
