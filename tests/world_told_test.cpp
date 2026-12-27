// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59 D): vr/world_told.h and hud_ray.h's rule for fights, frame by frame (tools/test_world_told.py).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>

#include "vr/hud_ray.h"
#include "vr/web_taps.h"
#include "vr/world_told.h"

namespace {
int g_failed = 0, g_checks = 0;
void check(bool ok, const char* what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAIL %s\n", what);
}

// The hint's own steps (tasm2vr.cpp pad_asks_told): shown at the sign's first frame, gone as the sign goes.
struct Told {
    bool was = false, up = false;
    int shown = 0;
    void now_rule(bool gift, std::uint32_t buttons) {
        const bool sign = tvr::someone_falls(gift, buttons);
        if (sign && !was) shown++, up = true;
        if (!sign) up = false;
        was = sign;
    }
    void old_rule(bool gift, std::uint32_t buttons) {  // up to here: any A button near him with the quests' bit set
        const bool sign = gift && buttons != 0;
        if (sign && !was) shown++, up = true;
        if (!gift) up = false;
        was = sign;
    }
};
}  // namespace

// 1.0.1 (item 53, session 91): a prompt's hint ends 0.6 s after the prompt, never for a blink of it; what he did is told once
static int prompt_and_once() {
    int bad = 0;
    tvr::PromptHint p;
    bool early = false, blink = false, end = false;
    for (int f = 0; f < 72 * 5; f++) {
        const double t = 100 + f / 72.0, s = t - 100;
        const bool up = s < 1 || (s >= 1.4 && s < 3);  // (a blink of 0.4 s, then gone for good at 3 s)
        const bool o = p.over(up, t);
        blink |= o && s < 3; early |= o && s >= 3 && s < 3.55; end |= o && s > 3.65;
    }
    if (blink || early || !end) std::printf("FAIL PromptHint: blink %d early %d end %d\n", blink, early, end), bad++;
    tvr::OnceSo o;
    int n = 0;
    for (const bool b : {false, false, true, true, false, true}) n += o.now(b);
    if (n != 1) std::printf("FAIL OnceSo: %d times\n", n), bad++;
    // (rev_rows) the big screen chosen in the middle of a fight: its hints come again once the blows are over
    web_taps::FightLatch f;
    for (int i = 0; i < 90; i++) f.step({true, 1, 0x27}, 100 + i / 90.0);
    const bool in_3d = tvr::hints_quiet(true, false, false, f.on, true) && tvr::hints_quiet(true, false, true, false, false);
    for (int i = 0; i < 90 * 60; i++) f.step({false, -1, -1}, 101 + i / 90.0);
    const bool there = tvr::hints_quiet(false, true, true, f.on, false) && tvr::hints_quiet(false, true, false, f.on, true);
    if (!in_3d || !there || tvr::hints_quiet(false, true, false, f.on, false) || tvr::hints_quiet(false, false, true, f.on, true))
        std::printf("FAIL hints_quiet: 3D %d, big screen %d, a minute later %d\n", in_3d, there, tvr::hints_quiet(false, true, false, f.on, false)), bad++;
    return bad;
}

int main() {
    // The logs' way (23 at 173.6 s, 30/31 at 151.5 s): the bit set from the first frame, no button, the Survey sign (0x4) for 2 s, none
    Told old, now;
    for (int f = 0; f < 3000; f++) {
        const std::uint32_t buttons = f >= 1000 && f < 1144 ? 0x4u : 0u;
        old.old_rule(true, buttons);
        now.now_rule(true, buttons);
        if (f == 1010) check(old.up && !now.up, "the Survey sign: the old rule says Falling!, now nothing");
    }
    check(old.shown == 1 && old.up, "the old rule: shown at the Survey sign and never ended by its moment");
    check(now.shown == 0, "now: no Falling! without a fall");
    // every other button of A's alone: none is a fall
    for (int b : {0, 1, 2, 4, 6, 9, 14, 17, 18}) check(!tvr::someone_falls(true, 1u << b), "another button of A's is no fall");
    check(!tvr::someone_falls(false, 1u << 3), "button 3 with no gift of the web (a stone, a manual) is no fall");
    // a real fall: button 3 for 3 s, twice; another button beside it changes nothing
    Told fall;
    for (int f = 0; f < 2000; f++) {
        const bool on = (f >= 300 && f < 516) || (f >= 1200 && f < 1416);
        fall.now_rule(true, (on ? 0x8u : 0u) | (f >= 200 && f < 1500 ? 0x4u : 0u));
        if (f == 300 || f == 1200) check(fall.up, "a fall: told in its first frame");
        if (f == 516 || f == 1416) check(!fall.up, "a fall over: the hint gone in that frame");
    }
    check(fall.shown == 2, "two falls: told at each (the first-time gate is the menu's)");

    // The button's object: the falling one's (the point's entity), or something he lifts with a web point near him
    std::map<std::uint32_t, std::uint32_t> mem;
    const std::uint32_t kB = 0x1000000, player = 0x50000000, list = 0x51000000, map = 0x52000000, node = 0x53000000, point = 0x54000000;
    const auto rd = [&](std::uint32_t at, std::uint32_t& v) {
        const auto it = mem.find(at);
        if (it == mem.end()) return false;
        v = it->second;
        return true;
    };
    check(tvr::fall_point(rd, kB) == -1, "no player: unreadable (the hint as the button says)");
    mem[0x134f4b0 + kB] = player, mem[player + 0x30c] = 8, mem[player + 0x4cc] = 777, mem[player + 0x3e4] = 31;
    mem[0x134f9f4 + kB] = list, mem[list] = map, mem[map + 8] = node;
    mem[node + 8] = 0, mem[node + 0xc] = 0, mem[node + 0x10] = 31, mem[node + 0x14] = point, mem[point + 0x44] = 777;
    check(tvr::fall_point(rd, kB) == 1, "someone falls: the button is up for the point's own entity");
    mem[player + 0x4cc] = 900;
    check(tvr::fall_point(rd, kB) == 0, "a car to lift with a web point near: no fall");
    mem[player + 0x3e4] = 0xffffffffu, mem[player + 0x4cc] = 777;
    check(tvr::fall_point(rd, kB) == 0, "no point found: no fall");
    mem[player + 0x3e4] = 32;
    check(tvr::fall_point(rd, kB) == 0, "a point that is gone: no fall");
    mem[player + 0x3e4] = 31, mem[player + 0x30c] = 0x200;
    check(tvr::fall_point(rd, kB) == 0, "no such button's state: no fall");
    mem[player + 0x30c] = 0x208;
    check(tvr::fall_point(rd, kB) == 1, "... among others: a fall");

    // item 8: the pointer's ray in a fight
    check(tvr::HudRayGate::fight_hides_ray(true, false), "a fight: no ray");
    check(!tvr::HudRayGate::fight_hides_ray(true, true), "a cutscene's Skip keeps its ray");
    check(!tvr::HudRayGate::fight_hides_ray(false, false), "no fight: the ray as before");

    tvr::FightLines l;
    check(!l.any(), "nothing drawn: no line in the log");
    const bool none[tvr::FightLines::kKinds] = {};
    for (int i = 0; i < 100; i++) l.frame(none, false);
    check(l.frames == 100 && !l.any(), "a fight without a line: no line in the log");
    const bool web[tvr::FightLines::kKinds] = {true, false, false, false, false};
    const bool ray[tvr::FightLines::kKinds] = {false, false, true, false, false};
    for (int i = 0; i < 30; i++) l.frame(web, false);
    for (int i = 0; i < 7; i++) l.frame(ray, false);
    for (int i = 0; i < 5; i++) l.frame(none, true);
    char text[400];
    l.text(text, sizeof text);
    check(l.any() && std::strstr(text, "his own webs in 30 of 142 frames") && std::strstr(text, "the HUD pointer's ray 7 (left out 5)"),
          "each named with its frames");
    std::printf("world_told_test: %d checks, %d failed\n", g_checks, g_failed);
    g_failed += prompt_and_once();
    return g_failed == 0 ? 0 : 1;
}
