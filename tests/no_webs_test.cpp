// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 103): who has no webs. The rules (vr/no_webs.h), the game's side as it is (vr/no_webs_game.inl and web_button, cut out
// of game_events.cpp: web_button_cut.h) on a stand-in memory, and vr/motion.cpp itself: his web button, his open hand's trigger, the tutorial's
// web step; and of one WITH webs: not a thing is changed. What a trigger does in a whole frame: tests/fight_trigger_test.cpp (webless).
// Build and run: python -I tools/test_no_webs.py
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include "core/host.h"
#include "vr/motion.h"
#include "vr/no_webs.h"

static int g_all = 0, g_bad = 0;
static void check(bool ok, const char* fmt, ...) {
    g_all++;
    if (ok) return;
    g_bad++;
    std::printf("FAIL ");
    va_list a;
    va_start(a, fmt);
    std::vprintf(fmt, a);
    va_end(a);
    std::printf("\n");
}

// ---- the stand-in game: its memory, the runtime's registers, its clock
static std::vector<std::uint8_t> g_mem(0x2000000);
static std::uint8_t* g_mem_at = nullptr;
static std::uint32_t g_regs[16];
static double g_clock = 100;
static std::string g_said;
static std::uint32_t s_called = 0;
template <class T> static T& at(std::uint32_t a) { return *reinterpret_cast<T*>(g_mem_at + a); }

namespace tvr {
Host g_host;
std::uint32_t* guest_regs(Cpu&) { return g_regs; }
void logf(int, const char* fmt, ...) {
    char t[600];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(t, sizeof t, fmt, a);
    va_end(a);
    g_said += t, g_said += "\n";
}
double combat_clock() { return g_clock; }
constexpr std::uint32_t kBias = 0x10000;
std::uint32_t rd(std::uint32_t a) { return a != 0 && a + 4 <= g_mem.size() ? at<std::uint32_t>(a) : 0; }
namespace guest { float read_f32(std::uint32_t a) { return a + 4 <= g_mem.size() ? at<float>(a) : 0.0f; } }
#undef TVR_LOG_LIMITED
#define TVR_LOG_LIMITED(n, level, ...) logf(0, __VA_ARGS__)
constexpr int kInfo = 0, kWarn = 1;
static struct { std::mutex m; int skill = 0; } g_cd;
static struct {
    std::atomic<bool> on{true}, gesture_b{false};
    struct { void asked(int, double) {} } combo;
    struct { bool w = false; void tick(double) {} bool waiting() const { return w; } } taps;
    long answered = 0;
} g_wd;
namespace {
#include "no_webs_game_cut.h"
}  // namespace
}  // namespace tvr
using namespace tvr;
static Cpu* s_cpu = reinterpret_cast<Cpu*>(g_regs);

constexpr std::uint32_t kPl = 0x1800000, kFoe = 0x1801000, kMvP = 0x1802000, kMvF = 0x1803000, kName = 0x1804000, kGfx = 0x1805000;
static std::uint32_t text(const char* s) { return std::strcpy(reinterpret_cast<char*>(g_mem_at + kName), s), kName; }
static void regs(std::uint32_t a, std::uint32_t b = 0, std::uint32_t c = 0, std::uint32_t lr = 0) {
    for (int i = 0; i < 16; i++) g_regs[i] = 0x1000u + static_cast<std::uint32_t>(i);
    g_regs[0] = a, g_regs[1] = b, g_regs[2] = c, g_regs[14] = lr;
}
// the game's own handler of a clip's event, as the hook calls it: the enemy is given a speed toward the player
static float s_pull_speed = 5200;
static std::uint32_t cpu_call(std::uint32_t fn, const std::uint32_t* a, unsigned long) {
    s_called = fn;
    g_regs[0] = a[0], g_regs[1] = a[1];
    if (enemy_event_hook(*s_cpu)) return 1;  // (it must not take its own call)
    if (std::strcmp(reinterpret_cast<const char*>(g_mem_at + a[1]), "webpullstart") == 0) at<float>(kMvF + kMoverSpeed) = s_pull_speed;
    return 0;
}

static void rules() {
    using namespace no_webs;
    int n = 0;
    for (int s = -2; s < 120; s++) n += barred(s), check(!(barred(s) && (pulls_him(s) || unseen(s))) && (!barred(s) || skill_name(s)[0] != 0), "skill %d is one thing", s);
    check(n == 1 + 1 + 5 + 3 + 5, "%d of the game's skills are his webs' alone", n);
    for (const int s : {1, 4, 11, 12, 13, 29, 33, 35, 52, 53, 55, 60, 61, 62, 63, 64, 65, 66, 67, 71, 72, 73}) check(!barred(s), "his fists' skill %d goes on", s);
    check(web_sound("ev_mc_web_shot") && web_sound("ev_sfx_web_trap_01") && !web_sound("ev_mc_punch_01") && !web_sound("ev_sfx_venom_web") && !web_sound(nullptr), "a web's sound, and no other");
    check(web_effect("vfx_mccombat_web_fly.bdae") && !web_effect("vfx_hit_spark.bdae") && !web_effect(nullptr), "a web's picture, and no other");
    // the way to the one he counters
    Dash d;
    d.begin(5200, 10);
    float me[3] = {0, 0, 0}, way[3], go = 0;
    const float to[3] = {3000, 4000, 50};
    int k = 0;
    double t = 10;
    while (d.step(me, to, t, way, go) && k++ < 500) me[0] += way[0] * go / 72, me[1] += way[1] * go / 72, t += 1 / 72.0;
    const float left = std::hypot(to[0] - me[0], to[1] - me[1]);
    check(k > 50 && left <= Dash::kNear && left > 0, "he goes to him and stops before him (%d steps, %.0f units left)", k, static_cast<double>(left));
    d.begin(10, 20);
    check(d.step(me, me, 20.01, way, go) == false, "one who stands before him: no way to go");
    d.begin(50, 30);
    const float far[3] = {90000, 0, 0};
    check(d.step(me, far, 30.5, way, go) && !d.step(me, far, 31.3, way, go), "never longer than %.1f s", Dash::kLongest);
    d.begin(1e9f, 40), d.step(me, far, 40.1, way, go), check(go <= Dash::kMost, "whatever the game's sum says");
    d.begin(std::nanf(""), 50), check(!d.on, "no number, no dash");
    // what a mission lends
    for (int l = 1; l < kLents; l++) {
        Lender n2;
        Needs a;
        (l == kLentElectro ? a.electro : l == kLentPull ? a.pull : l == kLentChase ? a.chase : l == kLentFalls ? a.falls : a.lesson) = true;
        check(n2.step(Needs{}, 5) == kOwnWay && n2.step(a, 6) == l && n2.step(Needs{}, 6 + 0.9 * lent_for(l)) == l && n2.step(Needs{}, 6.1 + lent_for(l)) == kOwnWay, "lent for %s, and its own again", lent_name(l));
        check(lent_card(l)[0] != 0 && lent_name(l)[0] != 0, "... with a card (%d)", l);
    }
    // his hand
    Hand h;
    check(!h.step(true, true, 1.0), "a trigger that was down as it began is no blow");
    h.step(false, false, 1.1);
    check(h.step(true, true, 1.2) && !h.step(true, true, 1.21) && h.ours, "one pull, one blow");
    check(!h.closes(0.1f, 0.5f, 1.3) && h.closes(0.1f, 0.5f, 1.55) && h.closes(3.0f, 9.0f, 1.6), "held on it closes on him, and stays so");
    h.step(false, false, 1.7), check(!h.closes(0.1f, 0.1f, 1.8), "let go it is open");
    check(!h.step(true, false, 2.0) && !h.ours, "another move's pull is no blow");
    h.step(false, false, 2.1), h.step(true, true, 2.2), h.step(false, false, 2.24), check(!h.step(true, true, 2.28), "not two in a tenth of a second");
    check(web_hint("hint_travel_064") && web_hint("hint_people_yank_101") && !web_hint("hint_fall_066") && !web_hint(nullptr), "his hints");
}

static void game() {
    using namespace no_webs;
    g_mem_at = g_mem.data();
    g_host.mem_base = &g_mem_at, g_host.cpu_call = &cpu_call;
    at<std::uint32_t>(0x134f4b0 + kBias) = kPl, at<std::uint32_t>(kPl + 0x164) = kGfx, at<std::uint32_t>(kPl + kMoverOf) = kMvP, at<std::uint32_t>(kFoe + kMoverOf) = kMvF;
    const auto same = [] { for (int i = 3; i < 16; i++) if (i != 14 && g_regs[i] != 0x1000u + static_cast<std::uint32_t>(i)) return false; return true; };
    for (const bool on : {false, true}) {
        g_nw.on = on;
        for (std::uint32_t s = 0; s < 96; s++) {
            regs(kPl, s);
            const bool took = skill_may_hook(*s_cpu);
            check(took == (on && barred(static_cast<int>(s))) && g_regs[0] == (took ? 0 : kPl) && g_regs[1] == s && same(), "may he begin skill %u (without webs %d): taken %d", s, on, took);
            regs(kFoe, s);
            check(!skill_may_hook(*s_cpu) && g_regs[0] == kFoe, "somebody else's skill %u is his own", s);
        }
        at<std::uint32_t>(kPl + 0x520) = 3, regs(kPl);
        check(strap_hook(*s_cpu) == on && at<std::uint32_t>(kPl + 0x520) == (on ? 0u : 3u) && g_regs[0] == (on ? 0 : kPl), "the wrap after his third blow (without webs %d)", on);
        for (const char* f : {"vfx_mccombat_web_fly.bdae", "vfx_seal_shoot.bdae", "vfx_hit_spark.bdae"}) {
            regs(kGfx, 7, text(f)), check(his_effect_hook(*s_cpu) == (on && web_effect(f)) && same(), "%s hung on him (without webs %d)", f, on);
            regs(kFoe, 7, text(f)), check(!his_effect_hook(*s_cpu), "%s on somebody else", f);
        }
        check(no_webs_sound("ev_mc_web_shot") == on && !no_webs_sound("ev_mc_punch"), "his webs' sound (without webs %d)", on);
        // the web button as his graphs ask for it
        for (const std::uint32_t lr : {0x3071b4u, 0x308074u, 0x3070dcu, 0x3070fcu}) {
            g_wd.taps.w = true, regs(kPl, 13, 0, lr + kBias);
            const bool took = web_button(g_regs), web = lr != 0x3070fcu;
            check(took == web && (!took || g_regs[0] == (on ? 0u : 1u)), "the web button asked for at %x (without webs %d): %d, %u", lr, on, took, g_regs[0]);
        }
    }
    // the counter of one who shoots from afar
    g_said.clear(), g_nw.on = true, g_nw.dash = {}, g_nw.him = 0, g_nw.dashes = 0;
    at<float>(kFoe + 0x20) = 1000, at<float>(kFoe + 0x24) = 0, at<float>(kPl + 0x20) = at<float>(kPl + 0x24) = 0, at<float>(kMvF + kMoverSpeed) = 0, at<float>(kMvP + kMoverSpeed) = 0;
    regs(kFoe, text("webpullstart"));
    check(enemy_event_hook(*s_cpu) && s_called == 0x2fa980 + kBias && at<float>(kMvF + kMoverSpeed) == 0 && g_nw.dash.on && g_nw.dash.speed == s_pull_speed, "the enemy stays where he is, the speed is his now (%.0f)", static_cast<double>(g_nw.dash.speed));
    int n = 0;
    for (; n < 300 && g_nw.dash.on; n++) {
        no_webs_step(kPl);
        for (std::uint32_t i = 0; i < 3; i++) at<float>(kPl + 0x20 + 4 * i) += at<float>(kMvP + kMoverWay + 4 * i) * at<float>(kMvP + kMoverSpeed) / 72;
        g_clock += 1 / 72.0;
    }
    check(at<float>(kPl + 0x20) > 850 && at<float>(kPl + 0x20) < 1000 && at<float>(kMvP + kMoverSpeed) == 0 && n < 40, "he goes to him and stands (%.0f of 1000 units, %d steps)", static_cast<double>(at<float>(kPl + 0x20)), n);
    check(g_said.find("no web pulls him, he goes there himself") != std::string::npos, "... and the log says so");
    regs(kFoe, text("webpullstart")), enemy_event_hook(*s_cpu), regs(kFoe, text("webpullend"));
    check(!enemy_event_hook(*s_cpu) && !g_nw.dash.on, "its end ends it");
    g_nw.on = false, s_called = 0, regs(kFoe, text("webpullstart"));
    check(!enemy_event_hook(*s_cpu) && s_called == 0 && !g_nw.dash.on, "with webs: his web pulls him, as ever");
    g_nw.on = true, g_said.clear(), no_webs_began(70), no_webs_began(5), no_webs_began(78);
    check(g_nw.wrong[70] == 1 && g_nw.wrong[5] == 0 && g_said.find("WRONG: a web combo (skill 70)") != std::string::npos, "a web move that began all the same is said to be wrong");
}

// ---- vr/motion.cpp
struct Pad {
    quest::FrameInfo fi;
    Motion m;
    MotionInput in;
    PadOut out;
    MotionEvents ev;
    double now = 100;
    long x = 0, b = 0, shots = 0, taps = 0, strikes = 0;
    bool x_was = false, b_was = false;
    Pad() {
        fi.views_valid = true, fi.head = quest::Pose{quest::Vec3{0, 1.62f, 0}, quest::Quat{0, 0, 0, 1}};
        for (int h = 0; h < 2; h++) fi.hand_valid[h] = true, fi.hand_grip[h] = fi.hand_aim[h] = quest::Pose{quest::Vec3{h ? 0.25f : -0.25f, 1.3f, -0.35f}, quest::Quat{0, 0, 0, 1}};
        MotionSettings s;
        s.web_taps = true;
        m.configure(s);
        in.play = true;
    }
    void frame(bool strike0 = false, bool strike1 = false) {
        in.fi = &fi, in.now = now, in.dt = 1 / 72.0f, in.strike[0] = strike0, in.strike[1] = strike1;
        out = PadOut{};
        ev = m.update(in, out);
        const bool xd = out.value[15] != 0, bd = out.value[16] != 0;
        x += xd && !x_was, b += bd && !b_was, x_was = xd, b_was = bd;
        for (int h = 0; h < 2; h++) shots += ev.web_shot[h], taps += ev.web_tap[h], strikes += ev.strike[h];
        now += 1 / 72.0;
    }
    void run(int n) { while (n-- > 0) frame(); }
    void clear() { x = b = shots = taps = strikes = 0; }
};
static void pad() {
    for (const bool none : {true, false}) {
        Pad p;
        p.in.no_webs = none, p.in.fighting = p.in.combat = true;
        p.run(40), p.clear();
        p.fi.controls.b = true, p.run(10), p.fi.controls.b = false, p.run(40);
        check(none ? p.x == 1 && p.b == 0 : p.b == 1 && p.x == 0, "B in a fight, without webs %d: X %ld, B %ld", none, p.x, p.b);
        p.clear(), p.frame(false, true);
        check((p.strikes == 1) == none && p.ev.punched[1] == none, "his open hand's trigger as a blow, without webs %d: %ld", none, p.strikes);
        p.run(40), check(p.x == (none ? 1 : 0), "... and the game gets its X (%ld)", p.x);
        // out of a fight B is B
        p.in.fighting = p.in.combat = false, p.run(60), p.clear(), p.fi.controls.b = true, p.run(10), p.fi.controls.b = false, p.run(40);
        check(p.b == 1 && p.x == 0, "B out of a fight, without webs %d: X %ld, B %ld", none, p.x, p.b);
    }
    {  // two blows at once, each hand one
        Pad p;
        p.in.no_webs = p.in.fighting = p.in.combat = true, p.run(40), p.clear();
        p.frame(true, true), p.run(60);
        check(p.strikes == 2 && p.x == 2, "both hands at once: two blows (%ld, X %ld)", p.strikes, p.x);
        p.in.menus = true, p.clear(), p.frame(true, false), check(p.strikes == 0, "none in a menu");
    }
    {  // the tutorial's web button: a blow answers it, as one short tap (held, the game would wrap somebody)
        for (const int how : {0, 1}) {
            Pad p;
            p.in.no_webs = p.in.fighting = p.in.combat = true, p.in.asks.tutorial = kTutWeb, p.run(40), p.clear();
            int down = 0;
            if (how == 0) p.fi.controls.b = true;
            for (int i = 0; i < 72; i++) p.frame(how == 1 && i == 0, false), down += p.out.value[16] != 0;
            check(p.b == 1 && down < 20, "the tutorial's web step, by %s: B %ld times, %d frames of 72", how ? "a blow" : "B kept down", p.b, down);
        }
    }
    {  // with webs: the web's own words given to the motion change nothing of it
        std::mt19937 g(7);
        const auto u = [&](float a, float c) { return a + (c - a) * static_cast<float>(g() >> 8) / 16777216.0f; };
        Pad a, c;
        long differ = 0, used = 0;
        for (int i = 0; i < 60000; i++) {
            if (i % 40 == 0) {
                for (Pad* p : {&a, &c}) p->in.fighting = p->in.combat = (i / 400) % 2 != 0;
                const quest::Pose q{quest::Vec3{u(-0.5f, 0.5f), u(0.9f, 1.7f), u(-0.7f, 0)}, quest::Quat{0, 0, 0, 1}};
                const int h = static_cast<int>(g() % 2);
                const float t = u(0, 1) < 0.5f ? 1.0f : 0.0f, gr = u(0, 1) < 0.3f ? 1.0f : 0.0f;
                const bool b = u(0, 1) < 0.2f, x = u(0, 1) < 0.2f;
                for (Pad* p : {&a, &c}) {
                    p->fi.hand_grip[h] = p->fi.hand_aim[h] = q, p->fi.controls.b = b, p->fi.controls.x = x;
                    (h ? p->fi.controls.right_trigger : p->fi.controls.left_trigger) = t, (h ? p->fi.controls.right_grip : p->fi.controls.left_grip) = gr;
                }
            }
            a.frame(), c.frame(i % 7 == 0, i % 11 == 0);
            used += a.x_was || a.b_was || a.ev.web_tap[0] || a.ev.web_shot[1];
            differ += std::memcmp(a.out.value, c.out.value, sizeof a.out.value) != 0 || a.shots != c.shots || a.taps != c.taps || c.strikes != 0;
        }
        check(differ == 0 && used > 500 && a.shots + a.taps > 100, "with webs the motion is what it was: %ld of 60000 frames differ (%ld with something in them, %ld webs)", differ, used, a.shots + a.taps);
    }
}

int main() {
    rules();
    game();
    pad();
    std::printf("no_webs_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
