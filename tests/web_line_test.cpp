// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (regress64, the owner's point 5: "whenever I shoot a web for the first time, I see like a little clip of
// it"): the game's own web is left out of the picture from the very step it is shot in. On the PC: the REAL vr/engine_camera.cpp
// (its scene hook, its after-step, its 0.6.5 line hiding) against the game's memory as an array (tests/web_line_stub), laid out
// as the game has it (read in libtasm2arm32.so, session 65):
//   the pool [0x134fc8c] -> {+0 his left line, +4 his right line} (0x2eedfc: side 1 -> +0, stored at player+0x424; side 0 ->
//   +4, player+0x420; every one of its 10 callers stores the line there: they are all his webs);
//   a line W: vtable 0x12f9360, +0x310 its state (0 in the pool, 1 shot, 2 holds, 3 ends), +0x178 its model's root node (the
//   sync 0x28c684 sets its position, vtbl 0xb8, and scale, vtbl 0xa8, through it);
//   a node: +0xf4 its flags (bit 3 visible, setVisible 0x745f50), +0xd4 its children (a list through +4 of each child, its end
//   the list's head), +0xd0 its parent. The scene's culler (0x50e8c8) takes a node only with flags & 0x18 == 0x18 and skips
//   all that hangs under one it does not take.
// Build and run: python -I tools/test_web_line.py. Exit 0 when every case holds.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "vr/engine_camera.h"
#include "vr/player.h"

namespace tvr {
Host g_host;
unsigned char* g_stub_memory = nullptr;
std::vector<std::string> g_log;
void logf(int, const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_log.push_back(buf);
}
bool guest_read(std::uint32_t a, void* out, std::size_t n) {
    if (a < 0x1000 || a + n > kStubMemory) return false;
    std::memcpy(out, g_stub_memory + a, n);
    return true;
}
constexpr std::uint32_t kPlayer = 0x100000;
std::uint32_t player_object() { return kPlayer; }
std::uint32_t player_web_node(int) { return 0; }
HeadFix player_head_now(long) {  // his head where the game's camera is (first person: no far shot)
    HeadFix h;
    h.valid = true;
    return h;
}
void swing_anchor_line(std::uint32_t) {}
// 1.0.1 (item 76): the world's ray, as the game's: 1 and the place where it met the wall `g_wall` units along it, else 0
float g_wall = -1;
int g_rays = 0;
int swing_drive_world_ray(const float a[3], const float b[3], float hit[3]) {
    g_rays++;
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (g_wall < 0 || n < g_wall) return 0;
    for (int i = 0; i < 3; i++) hit[i] = a[i] + d[i] * g_wall / n;
    return 1;
}
}  // namespace tvr

using namespace tvr;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* fmt, ...) {
    g_checks++;
    if (!ok) g_failed++;
    va_list ap;
    va_start(ap, fmt);
    std::printf(ok ? "ok   " : "FAIL ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}

void put(std::uint32_t a, std::uint32_t v) { std::memcpy(g_stub_memory + a, &v, 4); }
std::uint32_t get(std::uint32_t a) {
    std::uint32_t v = 0;
    std::memcpy(&v, g_stub_memory + a, 4);
    return v;
}

// the game's places (file addresses + the load bias) and the objects of this made-up game
constexpr std::uint32_t kBias = kGameLoadBias;
constexpr std::uint32_t kCamSystem = 0x134f9c8, kPlayerGlobal = 0x134f4b0, kWebPool = 0x134fc8c, kWebLineVt = 0x12f9360;
constexpr std::uint32_t kCamSys = 0x110000, kCamNode = 0x120000, kMgr = 0x130000, kPool = 0x140000;
constexpr std::uint32_t kWeb[2] = {0x150000, 0x160000};               // his left line, his right line
constexpr std::uint32_t kRoot[2] = {0x170000, 0x180000};              // their models' roots
constexpr std::uint32_t kRibbon[2] = {0x171000, 0x181000};            // a child of each (the spiral's ribbons)
constexpr std::uint32_t kGlow[2] = {0x172000, 0x182000};              // ... and a child of that
constexpr std::uint32_t kOff = 0x173000;                              // a child of his left line the game itself keeps hidden
constexpr std::uint32_t kLoop = 0x174000;                             // (a node that lists itself among its children)
constexpr std::uint32_t kScene = 0x190000, kBuilding = 0x1a0000, kHisBody = 0x1b0000;
constexpr std::uint32_t kFlags = 0xf4, kKids = 0xd4, kParent = 0xd0, kShown = 0x18;

void node(std::uint32_t n, std::uint32_t flags) {
    put(n + kFlags, flags);
    put(n + kKids, n + kKids);  // no children: the list's head is its own end
}
void hang(std::uint32_t parent, std::uint32_t child) {  // the child at the list's front
    put(child + kParent, parent);
    put(child + 4, get(parent + kKids));
    put(parent + kKids, child + 4);
}

void world() {
    std::memset(g_stub_memory, 0, kStubMemory);
    put(kPlayerGlobal + kBias, kPlayer);
    put(kCamSystem + kBias, kCamSys);
    put(kCamSys + 0x38, kCamNode);    // the camera system's node
    put(kMgr + 0x104, kCamNode);      // the manager's active camera
    put(kCamNode + 0xe8, kMgr);       // the node's scene manager
    put(kWebPool + kBias, kPool);
    for (int i = 0; i < 2; i++) {
        put(kPool + 4 * i, kWeb[i]);
        put(kWeb[i], kWebLineVt + kBias);
        put(kWeb[i] + 0x178, kRoot[i]);
        put(kWeb[i] + 0x310, 0);  // in the pool, its model hidden by the game
        node(kRoot[i], 0x10);
        node(kRibbon[i], kShown);
        node(kGlow[i], kShown);
        hang(kRibbon[i], kGlow[i]);
        hang(kRoot[i], kRibbon[i]);
    }
    node(kOff, 0x10);
    hang(kRoot[0], kOff);
    node(kScene, kShown);
    node(kBuilding, kShown);
    node(kHisBody, kShown);
    for (std::uint32_t n : {kBuilding, kHisBody, kRoot[0], kRoot[1]}) hang(kScene, n);
}

bool has(const std::vector<std::uint32_t>& v, std::uint32_t n) {
    for (std::uint32_t x : v)
        if (x == n) return true;
    return false;
}

// The nodes the scene's culler takes (0x50e8c8: flags & 0x18 == 0x18, nothing under one it does not take)
std::vector<std::uint32_t> drawn() {
    std::vector<std::uint32_t> out, todo{kScene};
    while (!todo.empty()) {
        const std::uint32_t n = todo.back();
        todo.pop_back();
        if (has(out, n) || (get(n + kFlags) & kShown) != kShown) continue;
        out.push_back(n);
        int k = 0;  // (bounded: a list that loops is the made-up case below)
        for (std::uint32_t at = get(n + kKids); at != 0 && at != n + kKids && k < 16; at = get(at), k++) todo.push_back(at - 4);
    }
    return out;
}
int line_nodes(const std::vector<std::uint32_t>& v, int i) {
    return (has(v, kRoot[i]) ? 1 : 0) + (has(v, kRibbon[i]) ? 1 : 0) + (has(v, kGlow[i]) ? 1 : 0);
}
std::uint32_t all_flags() {
    std::uint32_t h = 0;
    for (std::uint32_t n : {kRoot[0], kRibbon[0], kGlow[0], kOff, kRoot[1], kRibbon[1], kGlow[1], kBuilding, kHisBody})
        h = h * 31 + get(n + kFlags);
    return h;
}

std::uint32_t g_calls = 0;  // (the game calls the port made: the camera build)
std::uint32_t cpu_call(std::uint32_t, const std::uint32_t*, unsigned long) {
    g_calls++;
    return 0;
}

struct Step {
    bool first_person = true;  // the frame's plan: his eyes (plan.own)
    bool hide = true;          // plan.hide_web_lines (tasm2vr.cpp: first person and not the eyes' test 4)
    bool cutscene = false;     // the view hung at the game's camera
    bool cull_from_eyes = true;
    int draws = 1;             // the scene drawn this many times in the step
};
long g_frame = 0;

// One game step: what the test changed in the game before its draw is in memory already; the scene's draw(s), what the culler
// takes at each, then the port's after-step
std::vector<std::vector<std::uint32_t>> step(const Step& s) {
    CamPlan plan;
    plan.own = s.first_person;
    plan.hide_web_lines = s.hide && s.first_person;
    plan.at_game_camera = s.cutscene;
    plan.cull_from_eyes = s.cull_from_eyes;
    engine_camera_plan(plan, ++g_frame);
    std::vector<std::vector<std::uint32_t>> seen;
    for (int d = 0; d < s.draws; d++) {
        Cpu cpu;
        cpu.r[0] = kMgr;
        cpu.r[2] = 0;  // the pass that culls
        engine_camera_scene_hook(cpu);
        seen.push_back(drawn());
    }
    engine_camera_after_step();
    engine_camera_plan(CamPlan{}, g_frame);
    return seen;
}

void shoot(int i) {  // the anim event "swing_web_shoot": the pool hands out his line (0x2eedfc: reset, state 1, shown)
    put(kWeb[i] + 0x310, 1);
    put(kRoot[i] + kFlags, get(kRoot[i] + kFlags) | 0x8);
    put(kPlayer + (i == 0 ? 0x424 : 0x420), kWeb[i]);
}

void spawn_step(bool culled) {
    g_host.cpu_call = culled ? &cpu_call : nullptr;
    std::printf("-- %s\n", culled ? "the scene culled from his eyes (the default)" : "the scene culled from the game's camera (no Cpu::call)");
    world();
    const std::uint32_t before = all_flags();
    auto quiet = step(Step{});
    check(line_nodes(quiet[0], 0) == 0 && line_nodes(quiet[0], 1) == 0 && has(quiet[0], kBuilding) && all_flags() == before,
          "both lines in the pool: nothing of them drawn (the game's own state), the rest drawn, nothing changed");
    // the step he shoots his left web in: drawn before any update of the line has run (0.6.9: full size, 1-2 frames)
    shoot(0);
    const std::uint32_t shot = all_flags();
    engine_camera_web_hide_stats();  // (counted from here)
    const std::uint32_t calls = g_calls;
    auto first = step(Step{});
    const WebHideStats st = engine_camera_web_hide_stats();
    check(culled == (g_calls > calls), "the scene's draw %s the camera from his eyes first (%u calls)", culled ? "builds" : "does not build", g_calls - calls);
    check(line_nodes(first[0], 0) == 0, "the step his web is shot in: none of the game's web is drawn (%d of its 3 nodes)", line_nodes(first[0], 0));
    check(has(first[0], kBuilding) && has(first[0], kHisBody), "... the city and his body are drawn as before");
    check(all_flags() == shot, "... after the step the game's own flags are back as it left them (its code never sees the change)");
    check((get(kOff + kFlags) & 0x8) == 0, "... a node of the line the game keeps hidden stays hidden");
    check(st.pictures == 1 && st.fresh == 1, "... counted for the 10 s line: %ld pictures, %ld lines from the step they were shot in", st.pictures, st.fresh);
    // it holds (2), then the right one is shot as well: both hidden; then it ends (3) and goes back to the pool (0)
    put(kWeb[0] + 0x310, 2);
    shoot(1);
    auto both = step(Step{});
    check(line_nodes(both[0], 0) == 0 && line_nodes(both[0], 1) == 0, "his left web holds and his right is shot: neither of the game's drawn");
    put(kWeb[0] + 0x310, 3);
    auto ending = step(Step{});
    check(line_nodes(ending[0], 0) == 0, "his left web ends (its 'end' clip): not drawn to its last step");
    put(kWeb[0] + 0x310, 0);
    put(kRoot[0] + kFlags, get(kRoot[0] + kFlags) & ~0x8u);  // (back in the pool the game hides it)
    const std::uint32_t pooled = all_flags();
    step(Step{});
    check(all_flags() == pooled, "back in the pool: left as the game has it");
    // two draws of the scene in one step: hidden in both, given back once
    shoot(0);
    const std::uint32_t two_before = all_flags();
    auto two = step(Step{true, true, false, true, 2});
    check(line_nodes(two[0], 0) == 0 && line_nodes(two[1], 0) == 0 && all_flags() == two_before,
          "the scene drawn twice in a step: hidden in both, every flag back after it");
    // back in the pool, then shot again: hidden again from the step it is shot in
    put(kWeb[0] + 0x310, 0);
    put(kRoot[0] + kFlags, get(kRoot[0] + kFlags) & ~0x8u);
    step(Step{});
    shoot(0);
    auto again = step(Step{});
    check(line_nodes(again[0], 0) == 0, "shot again: hidden from that step too");
}

void when_not() {
    std::printf("-- where his webs are not the port's\n");
    g_host.cpu_call = &cpu_call;
    world();
    shoot(0);
    auto third = step(Step{false});
    check(line_nodes(third[0], 0) == 3, "third person: the game's web drawn whole (%d of 3)", line_nodes(third[0], 0));
    auto test4 = step(Step{true, false});
    check(line_nodes(test4[0], 0) == 3, "the eyes' test 4 (the game's picture): the game's web drawn (%d of 3)", line_nodes(test4[0], 0));
    auto cut = step(Step{true, true, true});
    check(line_nodes(cut[0], 0) == 3, "a cutscene round him (the game's camera): the game's web drawn (%d of 3)", line_nodes(cut[0], 0));
    // not a web line (another vtable in the pool's place): left alone
    put(kWeb[0], 0x12f0000 + kBias);
    auto other = step(Step{});
    check(line_nodes(other[0], 0) == 3, "an object that is not a web line: left alone");
    put(kWeb[0], kWebLineVt + kBias);
    // the pool or the player not there (a load, the menus): nothing done, nothing read past
    put(kWebPool + kBias, 0);
    auto none = step(Step{});
    check(line_nodes(none[0], 0) == 3, "no pool yet: nothing done");
    put(kWebPool + kBias, kPool);
    put(kPlayerGlobal + kBias, 0);
    auto nobody = step(Step{});
    check(line_nodes(nobody[0], 0) == 3, "no player: nothing done");
    put(kPlayerGlobal + kBias, kPlayer);
    // a tree that loops back on itself (memory being freed): bounded, still nothing left hidden after the step
    node(kLoop, kShown);
    hang(kGlow[0], kLoop);
    put(kLoop + kKids, kLoop + 4);
    const std::uint32_t loop_before = all_flags() * 31 + get(kLoop + kFlags);
    auto loop = step(Step{});
    check(line_nodes(loop[0], 0) == 0 && !has(loop[0], kLoop) && all_flags() * 31 + get(kLoop + kFlags) == loop_before,
          "a node list that loops: the walk ends, the flags come back");
    bool told = false;
    for (const std::string& l : g_log) told = told || l.find("the game's own web is left out of the picture from the step it is shot in") != std::string::npos;
    check(told, "the log names what ran (once)");
}

// 1.0.1 (item 76): the player's own third-person camera, by the real hook: the game's camera at kAt looks along +x
void his_camera() {
    std::printf("-- third person: his own place of the camera\n");
    g_host.cpu_call = &cpu_call;
    world();
    const float kAt[3] = {1000, 2000, 300}, kTo[3] = {1500, 2000, 300}, kUp[3] = {0, 0, 1};
    const auto putf = [](std::uint32_t a, const float* v, int n) { std::memcpy(g_stub_memory + a, v, static_cast<std::size_t>(n) * 4); };
    CamPlan plan;
    plan.own = plan.at_game_camera = true;
    plan.scale = 100;
    plan.frame_dt = 1.0f / 72;
    for (int i = 0; i < 3; i++) plan.world_up[i] = kUp[i], plan.room_offset[i] = 0;
    // one frame: the game's step (the ray), then the camera built: how far the eyes are from the game's camera, back and up
    float back = 0, up = 0, side = 0;
    const auto frame = [&](const CamPlan& p) {
        engine_camera_plan(p, ++g_frame);
        engine_camera_room_step();
        putf(kCamNode + 0x40, kAt, 3), putf(kCamNode + 0x10c, kTo, 3), putf(kCamNode + 0x118, kUp, 3);
        const float lens[3] = {1.0f, 1.6f, 10.0f};
        putf(kCamNode + 0x128, lens, 3);
        Cpu cpu;
        cpu.r[0] = kCamNode;
        cpu.r[14] = 0x1000;
        engine_camera_hook(cpu);
        const OwnedView v = engine_camera_owned();
        back = kAt[0] - v.eye[0], side = v.eye[1] - kAt[1], up = v.eye[2] - kAt[2];
        return v.valid && v.frame == g_frame;
    };
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.05f; };
    g_wall = -1, g_rays = 0;
    bool built = frame(plan) && frame(plan);
    check(built && back == 0 && up == 0 && side == 0 && g_rays == 0, "nothing chosen: at the game's camera to the bit, no ray cast (%.2f back, %.2f up, %d rays)",
          back, up, g_rays);
    plan.cam_back_cm = 200, plan.cam_up_cm = 50;
    built = frame(plan) && frame(plan);
    check(built && near(back, 200) && near(up, 50) && near(side, 0) && g_rays > 0, "2 m farther back, 50 cm higher, the way free: there (%.1f, %.1f)", back, up);
    g_wall = 100;  // a wall 1 m behind the game's camera
    built = frame(plan);
    const float way = std::sqrt(back * back + up * up);
    check(built && near(way, 70), "a wall 1 m along the way: 30 cm in front of it in the same step (%.1f units)", way);
    g_wall = -1;
    frame(plan);
    const float first = std::sqrt(back * back + up * up);
    for (int i = 0; i < 72; i++) frame(plan);
    check(first > 70 && first < 80 && near(back, 200) && near(up, 50), "the wall gone: back out slowly, there within a second (%.1f, then %.1f)", first, back);
    plan.cam_back_cm = -200, plan.cam_up_cm = 0;
    frame(plan), frame(plan);
    check(near(back, -200), "nearer to him instead: 2 m ahead (%.1f)", back);
    plan.cam_back_cm = 0;
    built = frame(plan);
    check(built && back == 0 && up == 0, "nothing chosen again: the game's own at once");
    engine_camera_plan(CamPlan{}, g_frame);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    g_stub_memory = static_cast<unsigned char*>(std::calloc(kStubMemory, 1));
    if (g_stub_memory == nullptr) return 2;
    spawn_step(true);
    spawn_step(false);
    when_not();
    his_camera();
    std::printf("web_line_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
