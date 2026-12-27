// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 60, a player: "I'm stuck at the first actual boss fight, and it doesn't wanna register the buttons or
// joysticks and at one point the webs stopped working"): the boss fights played through the port's input path on the PC, from the
// game's memory (vr/pad_asks.h reads it) to the pad's values (vr/motion.cpp), against the game's own graphs (MC_BossFight_Electri,
// BossElectricMan_Passive; file addresses in notes/swarm/session89/boss88/report.md):
//  - Electro's fight: standing he reads the sign's press (with his special state 512) and B let go after a short tap; running, B
//    let go alone; the boss bound for a while, the attack on him kept up by the tap-fast gauges (+30 a press of X);
//  - a loss (SetQuestFailed) and the retry, twice: the sign, the circles and the gauges the game leaves shown;
//  - each quick-time widget that lives, is over but still shown, or stands still;
//  - the fall of a quest long over (its bit given for good).
// Build and run: python -I tools/test_boss.py. -DBOSS_ON_BASE builds it against the tree before this work (they fail there).
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>

#include "vr/motion.h"
#include "vr/pad_asks.h"
#include "vr/qte.h"
#ifndef BOSS_ON_BASE
#include "vr/boss_cards.h"
#endif

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

namespace {

int g_failed = 0;
void say(bool ok, const char* f, ...) {
    char text[400];
    va_list a;
    va_start(a, f);
    std::vsnprintf(text, sizeof text, f, a);
    va_end(a);
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", text);
    if (!ok) g_failed++;
}

// ---- the game's memory, as much of it as the port reads --------------------------------------------------------------------
constexpr std::uint32_t kBias = 0x1000000, kMgr = 0x40000000, kList = 0x40001000, kPlayer = 0x41000000, kPad = 0x42000000,
                        kQuests = 0x43000000, kTutorial = 0x44000000, kSign = 0x50013000, kButtons = 0x46003000;
struct Mem {
    std::map<std::uint32_t, std::uint32_t> m;  // (whole words)
    void w(std::uint32_t at, std::uint32_t v) { m[at] = v; }
    void byte(std::uint32_t at, bool v) {
        const std::uint32_t s = (at & 3u) * 8;
        std::uint32_t& x = m[at & ~3u];
        x = (x & ~(0xffu << s)) | (v ? 1u : 0u) << s;
    }
    // a falling one at the point `id` (world_told.h fall_point): the game's map of points, its entity HUD button 3's object
    void faller(std::uint32_t id) {
        const std::uint32_t at = 0x7a000000;
        w(0x134f9f4 + kBias, at), w(at, at + 0x100), w(at + 0x100 + minimap::kMapRoot, at + 0x200);
        w(at + 0x200 + minimap::kNodeLeft, 0), w(at + 0x200 + minimap::kNodeRight, 0);
        w(at + 0x200 + minimap::kNodeKey, id), w(at + 0x200 + minimap::kNodeValue, at + 0x300), w(at + 0x344, at + 0x900);
        w(kPlayer + 0x3e4, id), w(kPlayer + 0x4cc, at + 0x900), w(kPlayer + 0x30c, m[kPlayer + 0x30c] | 8u);
    }
    void button(int i, bool up) {
        const std::uint32_t at = 0x46010000u + static_cast<std::uint32_t>(i) * 0x100u;
        w(kButtons + static_cast<std::uint32_t>(i) * 4u, at), byte(at + 0x10, up), byte(at + 0x11, up);
    }
    Mem() {
        w(0x134fa98 + kBias, kMgr), w(kMgr, kList), w(0x134f4b0 + kBias, kPlayer), w(0x1350bb8 + kBias, kPad);
        w(0x134fa94 + kBias, kQuests), w(0x134fa7c + kBias, kTutorial);
        for (std::uint32_t i = 0; i < 70; i++) w(kList + i * 4, 0);
        w(kList + 19 * 4, kSign), w(kSign + 0x2c, 0), w(kSign + 0x98, 0xffffffffu);
        w(0x134edb8 + kBias, 0x46000000), w(0x46000064, 2), w(0x46000038, 0x46001000), w(0x46001024, 0x46002000), w(0x4600200c, kButtons);
        w(kPlayer + 0x3e4, 0xffffffffu), w(kPlayer + 0x48c, 0xffffffffu);
        for (const std::uint32_t at : {0x498u, 0x3f4u, 0x4acu, 0x30cu}) w(kPlayer + at, 0);
        w(kQuests + 0x78, 1), w(kQuests + 0x15c, 0), w(kQuests + 0x158, 0), w(kPad + 0x248, 0), w(kPad + 0x71c, 0);
        w(kTutorial + 8, 0), w(kTutorial + 0xc, 0), w((0x1350631 + kBias) & ~3u, 0);
    }
    void sign(bool up) { byte(kSign + 0x2c, up), byte(0x1350631 + kBias, up); }
    PadAsks read() const {
        return read_pad_asks(
            [&](std::uint32_t at, std::uint32_t& v) {
                const auto it = m.find(at);
                if (it == m.end() || (at & 3u) != 0) return false;
                v = it->second;
                return true;
            },
            [&](std::uint32_t at, std::uint8_t& v) {
                const auto it = m.find(at & ~3u);
                if (it == m.end()) return false;
                v = static_cast<std::uint8_t>(it->second >> ((at & 3u) * 8));
                return true;
            },
            kBias);
    }
};

// ---- Electro's fight, as his graphs have it ------------------------------------------------------------------------------------
struct Electro {
    enum State { kIdle, kRun, kStop, kShoot, kRunShoot, kAttack, kOff };
    Mem* mem = nullptr;
    State st = kIdle;
    double st_at = 0;
    double v[22] = {};
    double b_down_at = -1;
    int balls = 0, binds = 0, attacks = 0, stage = 0, x_presses = 0, sign_presses = 0;  // (three stages: done)
    double bound_until = -1;   // the boss hangs in his webs
    bool sign = false, stuck = false;  // (stuck: a gauge that no press moves)
    int widget = 0, gauge = 0, step = 0;   // 12..14 up, how full; which blow of the attack
    double most_b = 0.30;      // a longer press of B is no tap (0x3452c8: +0x34 <= +0x4c)
    // (what the code does not tell: the game's data has it. vary() goes far to both sides of each)
    int to_bind = 6;           // balls that bind him
    double bind_s = 6, stop_s = 0.45, shoot_s = 0.35, run_shoot_s = 0.40, blow_s = 1.4;
    void show(int w) { widget = w, gauge = 0, stuck = false; }
    void hide_sign(bool state_too) {
        sign = false;
        mem->sign(false);
        if (state_too) mem->w(kPlayer + 0x30c, 0);
    }
    void go(State s, double t) { st = s, st_at = t; }
    void frame(const double* now, double t) {
        const bool stick = std::hypot(now[3], now[4]) > 0.3;
        bool shot = false;
        if (now[16] > 0.5 && !(v[16] > 0.5)) b_down_at = t;
        if (!(now[16] > 0.5) && v[16] > 0.5) shot = t - b_down_at <= most_b;
        const bool pressed = !(now[12] > 0.5) && v[12] > 0.5 && sign;  // (the sign's button let go: +0xf, one step)
        if (pressed) sign_presses++;
        if (now[15] > 0.5 && !(v[15] > 0.5)) {
            x_presses++;
            if (widget != 0 && !stuck) gauge += 30;
        }
        std::copy(now, now + 22, v);
        // the boss: every six balls he hangs bound for 6 s; 0.8 s before its end the sign and the state go (0x314444)
        if (balls >= to_bind && bound_until < 0 && st != kAttack) {
            balls = 0, binds++;
            bound_until = t + bind_s;
            sign = true, mem->sign(true), mem->w(kSign + 0x98, 450700), mem->w(kPlayer + 0x30c, 0x200);
        }
        if (bound_until > 0 && bound_until - t < 0.8 && sign) hide_sign(true);
        if (bound_until > 0 && t > bound_until && st != kAttack) bound_until = -1;
        const bool live = (mem->m[kPlayer + 0x30c] & 0x200u) != 0;
        switch (st) {
            case kIdle:
                if (live && pressed) {
                    hide_sign(false);
                    attacks++, step = 0;
                    show(stage == 0 ? 14 : stage == 1 ? 13 : 12);
                    go(kAttack, t);
                } else if (stick) go(kRun, t);
                else if (shot) balls++, go(kShoot, t);
                break;
            case kRun:
                if (!stick) go(kStop, t);
                else if (shot) balls++, go(kRunShoot, t);
                break;
            case kStop:
                if (t - st_at > stop_s) go(kIdle, t);
                break;
            case kRunShoot:
                if (!stick) go(kStop, t);
                else if (t - st_at > run_shoot_s) go(kRun, t);
                break;
            case kShoot:
                if (t - st_at > shoot_s) go(stick ? kRun : kIdle, t);
                break;
            case kAttack:  // the dash, then its blows: each asks the gauge so full at its end, or it breaks off
                if (t - st_at > blow_s) {
                    const int need[3][3] = {{99, 0, 0}, {65, 99, 0}, {32, 65, 99}};
                    if (gauge > need[stage][step]) {
                        if (++step > stage) stage++, bound_until = -1, show(0), mem->w(kPlayer + 0x30c, 0), go(stage == 3 ? kOff : kIdle, t);
                        else st_at = t;
                    } else {
                        bound_until = -1, show(0), mem->w(kPlayer + 0x30c, 0), go(kIdle, t);
                    }
                }
                break;
            case kOff: break;
        }
    }
};

struct Way {
    bool first = true, left = false, gestures = true;
    int fps = 72;
    int hand = -1;       // he plays with this hand alone (the other one holds his phone, or he has one free): -1 both
    int how = 0;         // the triggers: 0 open hands, quick taps over one another; 1 held long; 2 fists (blows, their triggers); 3 the buttons
    double every = 0;    // a pull of each hand every so many seconds (0: how's own beat) ...
    int beat = 0;        // ... 0 the hands a little apart, 1 in turn, 2 together
};

struct Session {
    Motion m;
    Mem mem;
    Electro e;
    Way w;
    quest::Controls c;
    TapSeen taps;
    QteSeen qte;
    int circle_frame = 0;
    bool fight = true, a_prompt = false, live = false;  // (live: the circle's clip runs)
    double now = 5000;
    int f = 0, webs = 0, blows = 0, a = 0, l1 = 0, r1 = 0, b = 0, y_turn = 0;
    int took[2] = {0, 0}, screens = 0, leans = 0;  // (each hand's tick of a sign's press; pulls that were the screen's; dodges)
    double r1_most = 0, r1_on = 0, hitch = 0;      // (R1's longest press; the next frame's seconds too many)
    bool menus = false, pointer = false;
    bool seen[2] = {true, true}, paused = false;   // (a controller asleep; the game's menu open, its fight standing still)
    double lag = 0;                                // ... for so long in all
    int web_of[2] = {0, 0};
    Vec3 head{0, 1.6f, 0}, point_way[2];
    double v[22] = {};
    Vec3 at[2]{{-0.2f, 1.25f, -0.35f}, {0.2f, 1.25f, -0.35f}};
#ifndef BOSS_ON_BASE
    QteAlone gate_taps, gate_arrow, gate_mash;
#endif
    std::function<void()> act;
    Vec3 way[2];         // from each hand to the one a boss's sign is on
    explicit Session(const Way& way) : w(way) {
        MotionSettings s;
        s.gestures = way.gestures;
        s.left_handed = way.left;
        m.configure(s);
        e.mem = &mem;
        run(0.5);
    }
    void frame() {
        const double dt = 1.0 / w.fps + hitch;
        hitch = 0;
        if (act) act();
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{head, quest::yaw_quat(0)};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = seen[h];
            fi.hand_grip[h].position = at[h];
            fi.hand_grip[h].orientation = quest::yaw_quat(0);
            fi.hand_aim[h] = fi.hand_grip[h];
        }
        fi.controls = c;
        if (live) taps.side[0].frame = static_cast<int>(circle_frame++ * 30.0 / w.fps) % 40;
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = in.pose_dt = static_cast<float>(dt);
        in.play = !paused;
        in.menus = menus || paused, in.pointer_trigger = pointer;
        in.point_way[0] = point_way[0], in.point_way[1] = point_way[1];
        in.combat = in.fighting = fight && !paused;
        in.camera_yaw_known = true;
        in.own_turn = in.move_by_head = w.first;
        in.own_minus_camera = w.first ? m.own_yaw() : 0.0f;
        in.asks = paused ? PadAsks{} : mem.read();
        in.a_prompt = a_prompt;
        in.taps = paused ? TapSeen{} : taps;
        in.qte = paused ? QteSeen{} : qte;
        const int widget = paused ? 0 : e.widget;
        in.tap_fast = widget != 0;
#ifndef BOSS_ON_BASE  // (as tasm2vr.cpp steps them)
        in.boss_way[0] = way[0], in.boss_way[1] = way[1];
        in.taps.alone = gate_taps.step(in.taps.kind, taps_seen(in.taps), in.taps.done || in.taps.failed, taps_still(in.taps.kind), now);
        in.qte.alone = gate_arrow.step(in.qte.swipe != 0 ? 27 : 0, arrow_seen(in.qte), in.qte.over, kQteStillArrow, now);
        in.tap_fast_alone = gate_mash.step(widget, static_cast<std::uint32_t>(e.gauge), e.gauge > 99, kQteStillTaps, now);
#endif
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        webs += ev.web_shot[0] + ev.web_shot[1] + ev.thwipped[0] + ev.thwipped[1];
        blows += ev.punched[0] + ev.punched[1];
        for (int h = 0; h < 2; h++) took[h] += ev.point_taken[h], screens += ev.web_no[h] == web_taps::kScreen;
        leans += ev.dodged;
        for (int h = 0; h < 2; h++) web_of[h] += ev.web_shot[h] || ev.thwipped[h];
        r1_on = out.value[12] > 0.5 ? r1_on + dt : 0, r1_most = std::max(r1_most, r1_on);
        if (f % (w.fps >= 72 ? 2 : 1) == 0) {
            const auto edge = [&](int code) { return out.value[code] > 0.5 && !(v[code] > 0.5) ? 1 : 0; };
            a += edge(14), l1 += edge(11), r1 += edge(12), b += edge(16);
            std::copy(out.value, out.value + 22, v);
            if (!paused) e.frame(out.value, now - lag);
        }
        if (paused) lag += dt;
        now += dt;
        f++;
    }
    void run(double s) {
        for (int k = 0; k < static_cast<int>(s * w.fps + 0.5); k++) frame();
    }
    void clear() { webs = blows = a = l1 = r1 = b = took[0] = took[1] = screens = leans = 0, r1_most = 0; }
    float& trig(int h) { return h == 0 ? c.left_trigger : c.right_trigger; }
    void pull(int h, double s = 0.15) {
        trig(h) = 0.45f, frame();
        trig(h) = 1.0f, run(s);
        trig(h) = 0.0f, run(0.15);
    }
    void punch(int h) {
        const Vec3 from = at[h];
        for (int k = 1; k <= w.fps / 9; k++) at[h] = from + Vec3{0, 0.04f, -0.32f} * (static_cast<float>(k) * 9.0f / static_cast<float>(w.fps)), frame();
        run(0.05);
        for (int k = 1; k <= w.fps / 5; k++) at[h] = from + Vec3{0, 0.04f, -0.32f} * (1.0f - static_cast<float>(k) * 5.0f / static_cast<float>(w.fps)), frame();
        at[h] = from;
        run(0.05);
    }
    void stick(float x, float y) {  // his move stick
        (w.left ? c.right_x : c.left_x) = x;
        (w.left ? c.right_y : c.left_y) = y;
    }
};

// He plays the fight: runs round the boss all the time, shoots webs, and as the sign comes goes for him; `seconds` at most. Whether
// the three attacks went through.
bool fight_electro(Session& s, double seconds) {
    const Way w = s.w;
    const double from = s.now;
    double next[2] = {s.now, s.now + (w.beat == 2 ? 0.0 : w.beat == 1 && w.every > 0 ? w.every / 2 : 0.11)};
    const auto hand_ok = [&](int h) { return w.hand < 0 || w.hand == h; };
    if (w.how == 2) s.c.left_grip = s.c.right_grip = 1;
    s.act = [&] {
        // the triggers of both hands, each on its own beat: 0.22 s down, 0.10 s up (held: 0.8 s down)
        double down = s.e.widget != 0 ? 0.10 : w.how == 1 ? 0.8 : 0.22, up = 0.10;  // (the gauge up: as fast as he can)
        if (w.every > 0 && (s.e.widget == 0 || w.every < 0.20)) down = std::max(1.5 / w.fps, std::min(0.22, w.every * 0.55)), up = w.every - down;
        for (int h = 0; h < 2; h++) {
            if (!hand_ok(h) || w.how >= 2) continue;
            const double t = std::fmod(std::max(0.0, s.now - next[h]), down + up);
            s.trig(h) = s.now < next[h] ? 0.0f : t < 0.02 ? 0.45f : t < down ? 1.0f : 0.0f;
        }
    };
    while (s.now - from < seconds && s.e.stage < 3) {
        s.stick(0.9f, 0.1f);  // (never let go: he dodges)
        if (w.how < 2) {
            s.frame();
        } else {
            const int h = w.hand >= 0 ? w.hand : s.f & 1;
            if (w.how == 2) {
                if (s.e.sign || s.e.widget != 0) s.punch(h);
                else {  // his webs want an open hand
                    s.c.left_grip = s.c.right_grip = 0, s.run(0.12), s.pull(h, 0.1);
                    s.c.left_grip = s.c.right_grip = 1;
                }
            } else {
                // the buttons alone: the sign by the turn stick's click, B, X
                bool& click = w.left ? s.c.left_click : s.c.right_click;
                bool& bb = w.left ? s.c.y : s.c.b;
                bool& bx = w.left ? s.c.a : s.c.x;
                if (s.e.sign && w.how >= 4) {
                    click = true, s.run(0.35);
                    for (int k = 0; w.how == 5 && s.e.sign && k < 25; k++) s.run(0.1);  // (until his attack comes, 2.5 s more at most)
                    click = false, s.run(w.how == 4 ? 0.3 : 0.1);
                }
                else if (s.e.sign) s.stick(0, 0), s.run(0.6), click = true, s.run(0.35), click = false, s.run(0.1);
                else if (s.e.widget != 0) bx = true, s.run(0.08), bx = false, s.run(0.08);
                else bb = true, s.run(0.12), bb = false, s.run(0.12);
            }
        }
    }
    s.act = nullptr;
    s.trig(0) = s.trig(1) = 0;
    s.c.left_grip = s.c.right_grip = 0;
    s.stick(0, 0);
    s.run(0.3);
    return s.e.stage == 3;
}

const char* const kHows[] = {"quick taps of the triggers", "triggers held long", "fists", "the buttons", "the buttons, never standing for the sign", "the stick's click held down long at the sign"};

void electro() {
    for (int how = 0; how < 6; how++) {
        int runs = 0, won = 0, tries = 0;
        double took = 0;
        for (const bool first : {true, false})
            for (const bool left : {false, true})
                for (const int hand : {-1, 0, 1})
                    for (const int fps : {72, 36}) {
                        Session s(Way{first, left, true, fps, hand, how});
                        s.mem.w(kPlayer + 0x4ac, 1);
                        const double from = s.now;
                        won += fight_electro(s, 90);
                        runs++, tries += s.e.attacks, took += s.now - from;
                    }
        say(won == runs, "Electro's fight, both views, right- and left-handed, both hands or one, 72 and 36 fps, always running, %s: %d of %d won "
            "(%d attacks, %.0f s a fight)", kHows[how], won, runs, tries, took / runs);
    }
    bool off = true;
    for (const int how : {3, 4}) {
        Session s(Way{true, false, false, 72, -1, how});
        s.mem.w(kPlayer + 0x4ac, 1);
        off = fight_electro(s, 90) && off;
    }
    say(off, "... with the gestures off, by the buttons, standing for the sign or not");
}

// Whether all that is his answers: a web from each hand, a blow, the turn stick, the move stick.
bool all_his(Session& s, char (&why)[120]) {
    int bad = 0;
    char* p = why;
    *p = 0;
    const auto miss = [&](const char* t) { p += std::snprintf(p, static_cast<std::size_t>(why + 118 - p), " %s", t), bad++; };
    for (int h = 0; h < 2; h++) {
        s.run(0.5), s.clear();
        s.pull(h);
        if (s.webs == 0) miss(h == 0 ? "left web" : "right web");
    }
    s.run(0.5), s.clear();
    const int x_was = s.e.x_presses;
    s.c.right_grip = 1, s.run(0.2), s.punch(1), s.c.right_grip = 0, s.run(0.3);
    if (s.blows == 0 && s.e.x_presses == x_was) miss("punch");
    const float yaw = s.m.own_yaw();
    (s.w.left ? s.c.left_x : s.c.right_x) = 1.0f, s.run(0.4), (s.w.left ? s.c.left_x : s.c.right_x) = 0.0f;
    if (std::fabs(quest::wrap_angle(s.m.own_yaw() - yaw)) < 0.1f && s.w.first) miss("turn stick");
    s.run(0.2), s.stick(0, 1), s.run(0.2);
    if (std::hypot(s.v[3], s.v[4]) < 0.5) miss("move stick");
    s.stick(0, 0), s.run(0.2);
    return bad == 0;
}

// The finish's circles failed (SetQuestFailed) with everything the game had shown left as it was, and the fight again, twice.
void retries() {
    for (const bool left : {false, true}) {
        Session s(Way{true, left, true, 72, -1, 0});
        s.mem.w(kPlayer + 0x4ac, 1);
        bool ok = true;
        char why[120] = "", told[260] = "";
        for (int life = 0; life < 3 && ok; life++) {
            s.e.stage = 0, s.e.balls = 0, s.e.bound_until = -1, s.e.go(Electro::kIdle, s.now);
            if (!fight_electro(s, 90)) std::snprintf(told, sizeof told, "life %d: the fight not won", life + 1), ok = false;
            if (life == 2 || !ok) break;
            // the finish: its circle fails; the HUD's clip is never stepped on: +0x2c and +0x2f stay. He dies bound: the sign too
            s.taps = TapSeen{}, s.taps.kind = kTapTurns, s.taps.side[0] = TapTarget{true, false, 7u + static_cast<std::uint32_t>(life), 0, 11, 56, 296};
            s.live = true, s.run(1.0), s.live = false;
            s.taps.failed = true, s.taps.side[0].due = false;
            s.mem.sign(true), s.mem.w(kSign + 0x98, 450700), s.mem.w(kPlayer + 0x30c, 0);
            s.run(2.0);
            if (!all_his(s, why)) std::snprintf(told, sizeof told, "after loss %d not his:%s", life + 1, why), ok = false;
        }
        say(ok, "Electro lost in the finish and begun again, twice, %s, the failed circles and the sign left standing: %s", left ? "left-handed" : "right-handed",
            ok ? "all his each time, and won each time" : told);
    }
}

void signs() {
    char why[120];
    {   // the game's object gone: its step makes the sign's id -1 and leaves the pad's flag
        Session s(Way{});
        s.e.balls = -1000;
        s.mem.w(kPlayer + 0x4ac, 1), s.mem.w(kPlayer + 0x30c, 0x200);  // (in Electro's own fight, where a sign has every pull)
        s.mem.sign(true), s.mem.w(kSign + 0x98, 0xffffffffu);
        const bool ok = all_his(s, why);
        say(ok, "a sign whose boss is gone (its id -1) takes nothing of his:%s", ok ? " none" : why);
    }
    {   // Electro's, live by the game's word, that never goes: his webs back within 5 s of asking, and it is still pressed
        Session s(Way{});
        s.mem.w(kPlayer + 0x4ac, 1), s.mem.w(kPlayer + 0x30c, 0x200);
        s.mem.sign(true), s.mem.w(kSign + 0x98, 450700);
        s.e.balls = -1000;  // (nothing binds or frees him)
        for (int k = 0; k < 40; k++) s.pull(k & 1, 0.1);
        s.clear();
        s.pull(1);
        say(s.webs == 1 && s.r1 >= 1, "a sign that never goes, pulled at again and again: the web is his again (%d), and R1 still pressed with it (%d)", s.webs, s.r1);
    }
}

// The finish begins with the sign (control type 20): a pull is its press, whether his special state is still up or not. Rhino's stone (HUD
// button 3 in the fight): A is the game's, and the triggers stay his webs.
void other() {
    for (const bool state : {true, false}) {
        Session s(Way{});
        s.e.balls = -1000;
        s.mem.w(kPlayer + 0x4ac, 1), s.mem.w(kPlayer + 0x228, 20), s.mem.w(kPlayer + 0x30c, state ? 0x200 : 0);
        s.mem.sign(true), s.mem.w(kSign + 0x98, 450700);
        s.run(0.3), s.clear();
        s.pull(1);
        say(s.r1 >= 1, "the finish's sign, his special state %s: a pull presses it (R1 %d)", state ? "up" : "gone", s.r1);
    }
    Session s(Way{});
    s.e.balls = -1000;
    s.mem.w(kQuests + 0x158, 0x40), s.mem.button(3, true), s.a_prompt = true;
    s.run(0.3), s.clear();
    s.c.a = true, s.run(0.12), s.c.a = false, s.run(0.2);
    const int a = s.a;
    s.clear(), s.pull(0);
    say(a == 1 && s.webs == 1 && s.a == 0, "Rhino's stone beside him in the fight: A is the game's (%d), a pull still a web (%d)", a, s.webs);
}

// MainMission003: a minute of Aleksei's men, his sign up all along; its press (R1) lets a web fly at him (control type 18 for a while) and
// buys 2 s. Pulls at his men are webs, a pull of a hand aimed at him is the sign's, however often.
void aleksei() {
    for (const bool first : {true, false}) {
        Session s(Way{first});
        s.e.balls = -1000;
        s.mem.sign(true), s.mem.w(kSign + 0x98, 130087), s.mem.w(kQuests + 0x15c, 536);
        int held = 0, wrong = 0, web = 0, pulls = 0, clicks = 0, taken = 0;
        double until = -1;
        s.act = [&] {
            const bool was = s.mem.m[kPlayer + 0x228] == 18;
            if (!was && s.r1 > held) taken++, until = s.now + 0.8;
            held = s.r1;
            s.mem.w(kPlayer + 0x228, s.now < until ? 18 : 0);
        };
        for (int k = 0; k < 40; k++) {
            const int before = taken, webs = s.webs;
#ifndef BOSS_ON_BASE
            s.way[0] = first ? Vec3{-6, 0, -8} : Vec3{}, s.way[1] = first ? Vec3{-7, 0, -8} : Vec3{};
#endif
            s.pull(k & 1, 0.12);
            pulls++, web += s.webs > webs, wrong += taken != before;
            if (k % 4 != 3) continue;
            const int b2 = taken;
#ifndef BOSS_ON_BASE
            if (first) s.way[k / 4 & 1] = Vec3{0.3f, 0.2f, -9};
#endif
            if (first) s.pull(k / 4 & 1, 0.12);
            else s.c.right_click = true, s.run(0.35), s.c.right_click = false;
            s.run(1.0);
            clicks += taken == b2 + 1;
        }
        s.act = nullptr;
        say(web == pulls && wrong == 0 && clicks == 10, "Aleksei's sign through his men's waves, %s: %d of %d pulls at them are webs, %d of them his sign's; %d of 10 %s "
            "hold him off", first ? "first person" : "third person", web, pulls, wrong, clicks, first ? "pulls aimed at him" : "clicks of the right stick");
    }
}

void widgets() {
    char why[120];
    for (const int kind : {kTapGroup, kTapShoot, kTapPull, kTapTurns, kTapBoth}) {
        // a live one first: a trigger is its answer alone, never a web
        Session s(Way{});
        s.taps.kind = kind, s.taps.shoot_in = true;
        s.taps.side[0] = TapTarget{true, false, 5, 12, 11, 56, 296};
        s.taps.side[1] = TapTarget{true, false, 6, 12, 11, 56, 856};
        s.run(0.3), s.clear();
        const auto answer = [&] {  // (both circles at once: both hands)
            if (kind == kTapBoth) s.c.right_trigger = 1.0f;
            s.pull(0);
            s.c.right_trigger = 0.0f, s.run(0.1);
        };
        answer();
        const int took = kind == kTapShoot ? s.a : s.l1, web = s.webs;
        // it stands still for a minute (a lost fight, a scene cut in)
        s.run(kind == kTapPull || kind == kTapShoot ? 14 : 6);
        const bool still = all_his(s, why);
        say(took == 1 && web == 0 && still, "widget %d: live, a pull is its press (%d) and no web (%d); standing still it takes nothing of his:%s", kind,
            took, web, still ? " none" : why);
        // over (answered, failed), still shown
        bool over = true;
        for (const bool failed : {false, true}) {
            Session o(Way{});
            o.taps.kind = kind, o.taps.done = !failed, o.taps.failed = failed;
            o.run(1.2);
            over = over && all_his(o, why);
        }
        say(over, "... over and still shown it takes nothing of his:%s", over ? " none" : why);
        // ... and another one up in its place is answered as the first was
        s.taps.side[0].id = 105, s.taps.side[1].id = 106, s.taps.done = s.taps.failed = false;
        s.run(0.3), s.clear();
        answer();
        say((kind == kTapShoot ? s.a : s.l1) == 1 && s.webs == 0, "... shown afresh it has them alone again (press %d, webs %d)", kind == kTapShoot ? s.a : s.l1, s.webs);
    }
    {   // the swipe arrow
        Session s(Way{});
        s.qte = QteSeen{};
        s.qte.swipe = kQteSwipe, s.qte.side = kQteUp;
        s.run(22);
        const bool ok = all_his(s, why);
        say(ok, "a swipe arrow that stands still for 22 s takes nothing of his:%s", ok ? " none" : why);
        s.c.right_y = 1.0f, s.run(0.3);
        const bool pushed = s.v[6] < -0.5;
        s.c.right_y = 0, s.run(0.2);
        say(pushed, "... and the stick pushed its way still answers it");
    }
    {   // the tap-fast gauge left up as an attack breaks off
        Session s(Way{});
        s.e.stuck = true, s.e.widget = 14, s.e.gauge = 30, s.e.go(Electro::kOff, s.now);
        s.run(5);
        const bool ok = all_his(s, why);
        say(ok, "a tap-fast gauge that stands still takes nothing of his:%s", ok ? " none" : why);
    }
}

void falls() {
    for (const bool first : {true, false}) {
        Session s(Way{first});
        s.fight = false;
        s.mem.w(kQuests + 0x158, 0x40), s.mem.button(2, true), s.a_prompt = true;  // (a quest long over; a Survey sign near him)
        s.run(0.3), s.clear();
        s.pull(1);
        const int web = s.webs, a = s.a;
        s.mem.button(2, false), s.mem.button(3, true), s.mem.faller(77);  // (someone falls now)
        s.run(0.5), s.clear();
        s.pull(0);
        say(web == 1 && a == 0 && s.a == 1 && s.webs == 0, "%s: the fall's bit left set beside a Survey sign: the pull is a web (%d), no A (%d); someone falling: "
            "A (%d), no web (%d)", first ? "first person" : "third person", web, a, s.a, s.webs);
    }
}

// The card that comes with Electro (tutorial step 0x21): time stands still until the left stick moves.
void card() {
    for (const int by : {0, 1, 2, 3}) {
        Session s(Way{});
        s.mem.byte(kTutorial + 8, true), s.mem.w(kTutorial + 0xc, 0x21);
        s.run(0.5);
        const bool rest = std::hypot(s.v[3], s.v[4]) < 0.01;
        if (by == 0) s.stick(0.3f, 0.6f), s.run(0.1);
        else if (by == 1) s.c.a = true, s.run(0.06);
        else s.trig(by - 2) = 1.0f, s.run(0.06);
        const char* const names[] = {"the stick", "A", "the left trigger", "the right trigger"};
        say(rest && std::hypot(s.v[3], s.v[4]) > 0.4, "Electro's card (it waits for the left stick): %s goes on", names[by]);
    }
}

// Venom's web round him (MCTiedState: the way the left stick's thumb makes tears it): the stick, or arms that thrash.
void tied() {
    for (const bool arms : {false, true}) {
        Session s(Way{});
        s.mem.w(kPlayer + 0x30c, 0x400);
        s.run(0.3);
        double way = 0, last[2] = {s.v[3], s.v[4]};
        for (int k = 0; k < 8; k++) {
            for (int i = 0; i < 9; i++) {
                if (arms) s.at[k & 1].z += i < 4 ? -0.05f : i < 8 ? 0.05f : 0.0f;
                else s.stick(k & 1 ? 1.0f : -1.0f, 0);
                s.frame();
                way += std::hypot(s.v[3] - last[0], s.v[4] - last[1]);
                last[0] = s.v[3], last[1] = s.v[4];
            }
        }
        say(way > 4, "Venom's web round him: %s move the game's left stick (%.1f of its radius in a second)", arms ? "arms that thrash" : "the stick's own pushes", way);
    }
}

}  // namespace

#ifndef BOSS_ON_BASE
// ---- the review's (rev_boss): what a widget let go, a wavering hand or a state left behind still took from him --------------------
// Blows upward of the right fist: how many went to the game, and the most the game's right stick was pushed by them.
int uppercuts(Session& s, int n, double& push) {
    push = 0;
    s.c.right_grip = 1, s.run(0.3), s.clear();
    const Vec3 from = s.at[1];
    for (int i = 0; i < n; i++) {
        for (int k = 1; k <= 8; k++) s.at[1] = from + Vec3{0, 0.40f, -0.12f} * (static_cast<float>(k) / 8.0f), s.frame(), push = std::max(push, std::fabs(s.v[6]));
        for (int k = 0; k < 6; k++) s.frame(), push = std::max(push, std::fabs(s.v[6]));
        for (int k = 1; k <= 24; k++) s.at[1] = from + Vec3{0, 0.40f, -0.12f} * (1.0f - static_cast<float>(k) / 24.0f), s.frame();
        s.run(0.35);
    }
    s.c.right_grip = 0, s.run(0.3);
    return s.blows;
}
// Palms pushed out and leans: how often the game had its Y.
int counters(Session& s) {
    int y = 0;
    const auto step = [&] {
        const bool was = s.v[13] > 0.5;
        s.frame(), s.frame();
        y += s.v[13] > 0.5 && !was ? 1 : 0;
    };
    for (int i = 0; i < 4; i++) {
        const int h = i & 1;
        const Vec3 from = s.at[h];
        for (int k = 1; k <= 5; k++) s.at[h] = from + Vec3{0, 0.05f, -0.34f} * (static_cast<float>(k) / 5.0f), step();
        for (int k = 1; k <= 20; k++) s.at[h] = from + Vec3{0, 0.05f, -0.34f} * (1.0f - static_cast<float>(k) / 20.0f), step();
        for (int k = 0; k < 30; k++) step();
    }
    return y;
}

void reviewed() {
    {   // the Quest menu open for a minute (no frames), a long hitch: a live widget is no still one
        QteAlone g;
        bool alone = true;
        double t = 100;
        for (int i = 0; i < 72; i++) alone = alone && g.step(27, 3, false, kQteStillArrow, t += 1.0 / 72);
        t += 60;
        for (int i = 0; i < 72 * 10; i++) alone = alone && g.step(27, 3, false, kQteStillArrow, t += 1.0 / 72);
        QteAlone o;
        for (int i = 0; i < 10; i++) o.step(12, 40, false, kQteStillTaps, t += 1.0 / 72);
        t += 5;
        alone = alone && o.step(12, 40, false, kQteStillTaps, t);
        for (int i = 0; i < 72 * 5; i++) o.step(12, 40, false, kQteStillTaps, t += 1.0 / 72);
        say(alone && o.let_go(), "a minute in the Quest menu, a hitch: a widget that lives keeps his hands; its own seconds of standing still let it go");
    }
    double push = 0, none_push = 0;
    {   // an arrow up left standing: the blows its way
        Session n(Way{}), s(Way{});
        const int want = uppercuts(n, 4, none_push);
        s.qte.swipe = kQteSwipe, s.qte.side = kQteUp;
        s.run(22);
        const int got = uppercuts(s, 4, push);
        say(want == 4 && got == want && push < 0.1, "an arrow left standing takes none of the blows its way (%d of %d), and they push no stick (%.1f)", got, want, push);
    }
    {   // a gauge left standing: webs are webs, his counters are his; and one that lives is had again by the first pull
        Session n(Way{}), s(Way{});
        const int y = counters(n);
        s.e.stuck = true, s.e.widget = 14, s.e.gauge = 30, s.e.go(Electro::kOff, s.now);
        s.run(5), s.clear();
        const int got = counters(s), x = s.e.x_presses;
        s.clear();
        for (int i = 0; i < 20; i++) s.pull(i & 1);
        say(y >= 3 && got == y, "a gauge left standing: his counters are his (%d of %d)", got, y);
        say(s.webs == 20 && s.e.x_presses - x <= kAskTries, "... and 20 webs are 20 webs (%d), not blows (%d of X)", s.webs, s.e.x_presses - x);
        Session l(Way{});
        l.e.widget = 14, l.e.go(Electro::kOff, l.now);
        l.run(5), l.clear();
        const int before = l.e.x_presses;
        for (int i = 0; i < 6; i++) l.pull(i & 1);
        say(l.e.x_presses - before == 6 && l.webs <= 1, "... one he only rested at has every pull again (%d of 6 taps, %d webs)", l.e.x_presses - before, l.webs);
    }
    for (const int kind : {kTapTurns, kTapPull, kTapShoot}) {  // circles, the pull bars, the shoot bar left standing; then one that lives, minutes later
        Session s(Way{});
        s.taps.kind = kind;
        for (int h = 0; h < 2; h++) s.taps.side[h] = TapTarget{true, false, 6, 12, 11, 56, 856};
        s.run(14), s.clear();
        const int x = s.e.x_presses;
        for (int i = 0; i < 20; i++) s.pull(1);
        say(s.webs == 20 && s.r1 + s.a <= kAskTries && s.e.x_presses == x, "widget %d left standing: 20 webs of the right hand (%d) are not the Special Action "
            "(%d of R1) nor A (%d)", kind, s.webs, s.r1, s.a);
        s.run(130);
        s.taps.side[0].id = s.taps.side[1].id = 7, s.taps.side[1].bar = 1, s.taps.shoot_in = true, s.run(0.3), s.clear();
        s.pull(1);
        say(s.r1 + s.a == 1 && s.webs == 0, "... the next one, 2 minutes on, has its press (%d, webs %d)", s.r1 + s.a, s.webs);
    }
    {   // the arrow so: a hand swept its way answers the next one
        Session s(Way{});
        s.qte.swipe = kQteSwipe, s.qte.side = kQteUp;
        s.run(115);
        s.c.right_y = 1.0f, s.run(0.3);
        const double late = std::fabs(s.v[6]);
        s.c.right_y = 0, s.run(0.2);
        say(late < 0.1, "an arrow left standing for 2 minutes: the stick up is his own (%.1f)", late);
        s.qte.side = kQteRight, s.run(0.3);
        double most = 0;
        for (int k = 1; k <= 24; k++) s.at[1].x += k <= 8 ? 0.05f : 0.0f, s.frame(), most = std::max(most, s.v[5]);
        say(most > 0.9, "an arrow left standing for 2 minutes: a hand swept the next one's way answers it (%.1f)", most);
    }
    {   // a hand that wavers over the edge of Aleksei's sign on its way down
        int lost = 0, both = 0, n = 0;
        for (int from = 0; from < 4; from++)
            for (const bool in_first : {true, false})
                for (int h = 0; h < 2; h++, n++) {
                    Session s(Way{});
                    s.e.balls = -1000;
                    s.mem.sign(true), s.mem.w(kSign + 0x98, 130087);
                    const Vec3 at{0.3f, 0.2f, -9}, off{-6, 0, -8};
                    s.way[h] = in_first ? at : off, s.way[1 - h] = off;
                    s.run(0.3), s.clear();
                    const float ramp[] = {0.1f, 0.32f, 0.45f, 0.52f, 0.9f, 1, 1, 1, 1, 1};
                    for (int i = 0; i < 10; i++) {
                        if (i > from) s.way[h] = in_first ? off : at;
                        s.trig(h) = ramp[i], s.frame();
                    }
                    s.trig(h) = 0, s.run(0.3);
                    lost += s.webs == 0 && s.r1 == 0, both += s.webs > 0 && s.r1 > 0;
                }
        say(lost == 0 && both == 0, "a pull as the hand wavers over the sign's edge is the sign's or a web, one of them: %d of %d lost, %d both", lost, n, both);
    }
    {   // Venom's web with the stick held over as the arms thrash; and the state left behind
        Session s(Way{});
        s.mem.w(kPlayer + 0x30c, 0x400);
        s.stick(0, 1), s.run(0.3);
        double way = 0, last = s.v[3];
        const auto thrash = [&](int beats) {
            for (int k = 0; k < beats; k++)
                for (int i = 0; i < 9; i++) s.at[k & 1].z += i < 4 ? -0.05f : i < 8 ? 0.05f : 0.0f, s.frame(), way += std::fabs(s.v[3] - last), last = s.v[3];
        };
        thrash(8);
        const double held = way;
        s.stick(0, 0);
        thrash(8 * 20);
        way = 0, thrash(8 * 5);
        say(held > 4 && way < 0.1, "Venom's web round him: arms that thrash tear it with the stick held over too (%.1f); a state left behind moves nothing (%.1f)", held, way);
        s.mem.w(kPlayer + 0x30c, 0), s.run(0.3), s.mem.w(kPlayer + 0x30c, 0x400);
        way = 0, thrash(8);
        say(way > 4, "... the next web is torn as the first was (%.1f)", way);
    }
    {   // pulls held through what comes and goes, let go and pulled again: one web a pull at most, no blow
        int twice = 0, blows = 0, n = 0;
        for (int what = 0; what < 4; what++)
            for (int at = 0; at < 10; at++, n++) {
                Session s(Way{});
                s.e.balls = -1000, s.e.go(Electro::kOff, s.now);
                if (what < 2) s.mem.w(kPlayer + 0x4ac, 1);
                const auto up = [&](bool on) {
                    if (what == 0) s.mem.w(kPlayer + 0x30c, on ? 0x200 : 0), s.mem.sign(on), s.mem.w(kSign + 0x98, on ? 450700 : -1);
                    if (what == 1 || what == 2) s.e.widget = on ? 14 : 0;
                    if (what == 3) s.taps.kind = on ? kTapTurns : 0, s.taps.side[1] = TapTarget{on, false, on ? 6u : 0u, 12, 11, 56, 856};
                };
                const int x = s.e.x_presses;
                s.trig(1) = 1, s.run(0.05 + at * 0.03), up(true), s.run(0.3), up(false), s.run(0.4);
                twice += s.webs > 1, blows += s.blows + s.e.x_presses - x;
                s.trig(1) = 0, s.run(0.1), s.clear();
                s.pull(1);
                twice += s.webs != 1, blows += s.blows + s.e.x_presses - x;
            }
        say(twice == 0 && blows == 0, "a trigger held as a sign, a gauge or a circle comes and goes: one web a pull (%d wrong of %d), no blow (%d)", twice, n, blows);
    }
    {   // the move stick rests for a boss's sign asked for alone, 2 s at most
        double other = 0, his = 0, most = 0;
        for (int what = 0; what < 6; what++) {
            Session s(Way{what != 5});
            s.e.balls = -1000;
            if (what == 0 || what == 3) s.mem.w(kPlayer + 0x4ac, 1);
            if (what >= 2) s.mem.sign(true), s.mem.w(kSign + 0x98, 130087);
            if (what == 3) s.mem.w(kPlayer + 0x30c, 0x200);
            if (what == 4) s.way[0] = s.way[1] = Vec3{0, 0, -9};
            s.stick(0.2f, 0.9f), s.run(0.3);
            double rest = 0;
            const int from = s.f;
            s.act = [&] {
                if (std::hypot(s.v[3], s.v[4]) < 0.5) rest += 1.0 / 72;
                s.trig(0) = (s.f - from) % 30 < 12 ? 1.0f : 0.0f, s.trig(1) = (s.f - from) % 44 < 20 ? 1.0f : 0.0f;
            };
            s.run(12);
            s.act = nullptr;
            (what == 3 ? his : other) += rest;
            if (what == 3) most = rest;
        }
        say(other < 0.01 && his > 0.3 && most <= 2.1, "the move stick rests for Electro's sign as it is asked for (%.1f s of 12 pulled through), else never (%.2f s)", his, other);
    }
}

// The owner's rule: nothing pops up in fights. The cards of what works in a boss's fight: on the retry screen alone.
void cards() {
    struct Phase { const char* what; int card; PadAsks a; bool fighting; };
    const auto asks = [](int bar, int fight, int control, bool target, bool live, std::uint32_t taken, bool tied) {
        PadAsks a;
        a.boss_bar = bar, a.boss_fight = fight, a.control = control, a.boss_target = target, a.boss_live = live, a.taken = taken, a.tied = tied;
        return a;
    };
    const Phase phases[] = {{"Electro's fight", kCardElectro, asks(1, 1, 0, false, false, 0, false), true},
                            {"Electro bound", kCardElectro, asks(1, 1, 0, true, true, 0, false), true},
                            {"Electro's finish", kCardElectroFinish, asks(1, 1, 20, true, true, 0, false), true},
                            {"Aleksei", kCardAleksei, asks(3, 0, 0, true, true, 0, false), true},
                            {"Venom's web", kCardVenomWeb, asks(2, 0, 0, false, true, 0, true), true},
                            {"Venom, no swing", kCardNoSwing, asks(2, 0, 0, false, true, 16, false), true},
                            {"Rhino", kCardStones, asks(8, 0, 0, false, true, 0, false), true}};
    long shown_in_fight = 0, tried = 0;
    for (const Phase& p : phases) {
        for (int bits = 0; bits < 1024; bits++) {  // every state after it, but the retry screen with the fight over
            const bool play = bits & 1, fighting = bits & 2, retry = bits & 4;
            const PadAsks a = asks((bits & 8) ? p.a.boss_bar : 0, (bits & 16) ? 1 : 0, (bits & 32) ? 20 : 0, bits & 64, bits & 128, (bits & 256) ? 16 : 0, bits & 512);
            if (retry && !play && !fighting && !a.boss_target && !a.tied) continue;
            BossCards c;
            double t = 100;
            for (int i = 0; i < 72; i++) c.step(p.a, true, p.fighting, false, true, t += 1.0 / 72);
            for (int i = 0; i < 40; i++, tried++) shown_in_fight += c.step(a, play, fighting, retry, true, t += 0.5) != kCardNone || c.up() ? 1 : 0;
        }
    }
    say(shown_in_fight == 0, "no card of a boss's fight in play, in a fight, with a boss's sign up or his web round him, nor on another screen (%ld of %ld)", shown_in_fight, tried);
    bool each = true, twice = true, gone = true, late = true;
    for (const Phase& p : phases) {
        BossCards c;
        double t = 100;
        int n = 0;
        for (int loss = 0; loss < 5; loss++) {
            for (int i = 0; i < 72; i++) c.step(p.a, true, p.fighting, false, true, t += 1.0 / 72);
            for (int i = 0; i < 300; i++) {  // the blow's last seconds, the retry screen 3 s later, then 20 s of it
                const int card = c.step(PadAsks{}, false, i < 30, i > 40, true, t += 1.0 / 15);
                if (card == kCardNone) continue;
                n++;
                each = each && card == p.card && i > 40 && c.up() && boss_card_text(card, true)[0] != 0 && std::strlen(boss_card_text(card, true)) <= 255;
            }
            c.step(PadAsks{}, true, false, false, true, t += 1.0 / 72);  // (he tries again)
            gone = gone && !c.up();
        }
        twice = twice && n == BossCards::kMost;
        BossCards d;
        for (int i = 0; i < 72; i++) d.step(p.a, true, p.fighting, false, true, t += 1.0 / 72);
        for (int i = 0; i < 72 * 25; i++) d.step(PadAsks{}, true, true, false, true, t += 1.0 / 72);  // (won; another fight, lost)
        for (int i = 0; i < 300; i++) late = late && d.step(PadAsks{}, false, false, true, true, t += 1.0 / 15) == kCardNone;
    }
    BossCards none;  // (no boss at all)
    for (int i = 0; i < 300; i++) late = late && none.step(PadAsks{}, i < 100, false, i >= 100, true, 100 + i / 15.0) == kCardNone;
    say(each, "each boss's own card on the retry screen after his fight was lost");
    say(twice, "... twice at most, however often he loses");
    say(gone, "... gone as he plays on");
    say(late, "... none after another fight lost later");
    BossCards v;  // (Venom: what tore him down last first, then the other)
    double t = 100;
    int got[5] = {};
    for (int& g : got) {
        for (int i = 0; i < 72; i++) v.step(asks(2, 0, 0, false, true, 16, i < 20), true, true, false, true, t += 1.0 / 72);
        for (int i = 0; i < 60; i++) g = std::max(g, v.step(PadAsks{}, false, false, true, true, t += 1.0 / 15));
    }
    say(got[0] == kCardVenomWeb && got[1] == kCardNoSwing && got[2] == kCardVenomWeb && got[3] == kCardNoSwing && got[4] == kCardNone,
        "two things to tell of one fight: in turn, one a loss (%d %d %d %d %d)", got[0], got[1], got[2], got[3], got[4]);
    say(retry_screen("_Ingame.Missionfailed") && !retry_screen("_Ingame.") && !retry_screen("_Igm.igm") && !retry_screen("") && !retry_screen(nullptr),
        "the retry screen by its name");
}

// ---- a case for each line of item 60 that could be broken unseen (the review's mutations, session 90) ------------------------------
void more_cards() {
    const auto lost = [](BossCards& c, const PadAsks& a, bool fighting, bool first, double after, double& t) {  // played so, `after` s of nothing, lost
        for (int i = 0; i < 72; i++) c.step(a, true, fighting, false, first, t += 1.0 / 72);
        for (double e = t + after; t < e;) c.step(PadAsks{}, true, false, false, first, t += 1.0 / 72);
        int card = kCardNone;
        for (int i = 0; i < 30; i++) card = std::max(card, c.step(PadAsks{}, false, false, i > 10, first, t += 0.1));
        return card;
    };
    const auto asks = [](int bar, int fight, int control, bool target, bool live, std::uint32_t taken, bool tied) {
        PadAsks a;
        a.boss_bar = bar, a.boss_fight = fight, a.control = control, a.boss_target = target, a.boss_live = live, a.taken = taken, a.tied = tied;
        return a;
    };
    struct { const char* what; PadAsks a; bool fighting; double after; int card, then; } const w[] = {
        {"Electro's bar alone", asks(1, 0, 0, false, true, 0, false), false, 0, kCardElectro, kCardElectro},
        {"his fight, no bar", asks(0, 1, 0, false, false, 0, false), true, 0, kCardElectro, kCardElectro},
        {"his sign, out of the fight's states", asks(0, 1, 0, true, true, 0, false), false, 0, kCardElectro, kCardElectro},
        {"the chase after it (his +0x4ac still 1)", asks(0, 1, 0, false, false, 0, false), false, 0, kCardNone, kCardNone},
        {"... a dead sign of his left up", asks(0, 1, 0, true, false, 0, false), false, 0, kCardNone, kCardNone},
        {"lost 15 s after the fight's last sign", asks(1, 1, 0, false, false, 0, false), true, 15, kCardElectro, kCardElectro},
        {"... 25 s after", asks(1, 1, 0, false, false, 0, false), true, 25, kCardNone, kCardNone},
        {"Electro, the swing taken, no bar", asks(0, 1, 0, false, false, 16, false), true, 0, kCardElectro, kCardElectro},
        {"the finish, the swing taken", asks(1, 1, 20, true, true, 16, false), true, 0, kCardElectroFinish, kCardElectroFinish},
        {"Venom's web, no bar", asks(0, 0, 0, false, true, 0, true), true, 0, kCardVenomWeb, kCardVenomWeb},
        {"a street fight with the swing taken", asks(0, 0, 0, false, true, 16, false), true, 0, kCardNone, kCardNone}};
    char bad[200] = "";
    for (const auto& c : w) {
        BossCards k;
        double t = 100;
        const int one = lost(k, c.a, c.fighting, true, c.after, t), two = lost(k, c.a, c.fighting, true, c.after, t);
        if (one != c.card || two != c.then) std::snprintf(bad, sizeof bad, " %s: %d %d", c.what, one, two);
    }
    say(bad[0] == 0, "whose fight was lost, eleven of them, twice each:%s", bad[0] ? bad : " each its card");
    BossCards k;
    double t = 100;
    lost(k, asks(2, 0, 0, false, true, 16, true), true, true, 0, t);
    const bool up = k.up();
    k.step(PadAsks{}, false, false, false, true, t += 0.1);
    const bool left = k.up();
    int again = 0;
    for (int i = 0; i < 3; i++) again = std::max(again, lost(k, PadAsks{}, false, true, 0, t));
    BossCards e;
    lost(e, asks(1, 1, 0, false, false, 0, false), true, true, 0, t);
    for (int i = 0; i < 3; i++) again = std::max(again, lost(e, PadAsks{}, false, true, 0, t));
    say(up && !left && again == kCardNone, "a card goes with the retry screen, whatever comes after it (up %d, then %d); lost again before the fight began: none (%d)", up, left, again);
    BossCards f, o;
    lost(f, asks(3, 0, 0, true, true, 0, false), true, true, 0, t), lost(o, asks(3, 0, 0, true, true, 0, false), true, false, 0, t);
    say(std::strstr(boss_card_text(kCardAleksei, f.first_person()), "point a hand") && std::strstr(boss_card_text(kCardAleksei, o.first_person()), "right stick"),
        "Aleksei's card: a hand pointed at him in first person, the right stick's click in third");
}

// What is read of the game's memory (pad_asks.h, qte.h), a word at a time.
void reader() {
    char bad[300] = "";
    const auto want = [&](bool ok, const char* what) { if (!ok) std::snprintf(bad + std::strlen(bad), sizeof bad - std::strlen(bad), " [%s]", what); };
    Mem m;
    want(m.read().boss_fight == 0 && m.read().boss_live && m.read().boss_bar == 0, "nothing");
    m.w(kPlayer + 0x4ac, 77), want(m.read().boss_fight == 0, "no boss's number");
    m.w(kPlayer + 0x4ac, 1), want(m.read().boss_fight == 1 && !m.read().boss_live && !m.read().tied, "Electro's");
    m.w(kPlayer + 0x30c, 0x400), want(!m.read().boss_live && m.read().tied, "tied");
    m.w(kPlayer + 0x30c, 0x200), want(m.read().boss_live && !m.read().tied, "his state");
    m.w(kList + 56 * 4, 0x50056000), m.byte(0x5005602c, false), m.w(0x50056078, 2), m.w(0x5005607c, 5), want(m.read().boss_bar == 0, "a hidden bar");
    m.byte(0x5005602c, true), want(m.read().boss_bar == 2, "the bar");
    m.w(0x50056078, 9), want(m.read().boss_bar == 0, "no boss's bar");
    m.w(kPlayer + 0x228, 20), m.w(kPlayer + 0x22c, 3), want(m.read().control == 20, "control");
    m.w(kQuests + 0x15c, 16), m.w(kQuests + 0x158, 8), want(m.read().taken == 16, "taken");
    m.w(kQuests + 0x78, 0), want(m.read().taken == 0, "no quest");
    m.w(kQuests + 0x78, 1), m.w(kQuests + 0x158, 0x40), m.button(3, true), m.w(kPlayer + 0x3e4, 0), want(!m.read().falling, "point 0");
    m.w(kPlayer + 0x3e4, 77), m.w(kPlayer + 0x4cc, 0x7b000000), want(!m.read().falling, "a thing to lift beside a point");
    m.faller(77), want(m.read().falling, "a fall");
    m.w(0x46000064, 65), m.w(0x46000000 + (65 + 0xc) * 4, 0x46001000), want(!m.read().falling, "no state of the game's");
    m.sign(true), m.w(kSign + 0x98, 450700), want(m.read().boss_target && m.read().boss_id == 450700, "the sign's");
    m.w(kSign + 0x98, 0xffffffffu), want(!m.read().boss_target, "its boss gone");
    m.w(kList + 19 * 4, 0x60000000), want(m.read().boss_target && m.read().boss_id == -1, "a sign not to be read");
    say(bad[0] == 0, "the boss's words as they are read:%s", bad[0] ? bad : " all right");
    Mem g;
    const auto word = [&](std::uint32_t at) { return g.m.count(at) ? g.m[at] : 0u; };
    const auto byte = [&](std::uint32_t at) { return static_cast<std::uint8_t>(word(at & ~3u) >> ((at & 3u) * 8)); };
    bad[0] = 0;
    for (std::uint32_t i = 12; i <= 14; i++) {
        const std::uint32_t at = 0x50000000u + i * 0x1000u;
        g.w(kList + i * 4, at), g.byte(at + 0x2c, false), g.w(at + 0x38, 40 + i), g.w(at + 0x3c, 7);
    }
    int full = -5;
    want(tap_fast_widget(word, byte, kBias, &full) == 0 && full == -5, "none up");
    for (std::uint32_t i = 14; i >= 12; i--) {
        g.byte(0x5000002c + i * 0x1000u, true);
        want(tap_fast_widget(word, byte, kBias, &full) == static_cast<int>(i) && full == static_cast<int>(40 + i) && tap_fast_widget(word, byte, kBias) == static_cast<int>(i), "a gauge");
    }
    say(bad[0] == 0, "the tap-fast gauges as they are read (which, how full):%s", bad[0] ? bad : " all right");
    const char* const names[] = {"no boss", "Electro", "Venom", "Aleksei", "Goblin", "Kraven", "Goblin (second", "Electro (second", "Rhino", "a boss"};
    bool named = std::strcmp(boss_name(-1), "a boss") == 0;
    for (int i = 0; i < 10; i++) named = named && std::strstr(boss_name(i), names[i]);
    say(named, "the bosses' names in the log, by their bars");
}

// Whether a widget has his hands alone (qte.h QteAlone), on its own seconds.
struct Gate {
    QteAlone g;
    double t = 100;
    bool run(int kind, std::uint32_t seen, bool over, double limit, double s) {  // alone all the while
        bool alone = true;
        for (int i = 0; i < static_cast<int>(s * 72 + 0.5); i++) alone = g.step(kind, seen, over, limit, t += 1.0 / 72) && alone;
        return alone;
    }
};
void alone() {
    Gate n;
    say(n.run(0, 0, false, kQteStillTaps, 60) && !n.g.let_go(), "no widget up for a minute: none stands still");
    Gate a;
    a.run(27, 3, false, kQteStillArrow, 25);
    const bool let = a.g.let_go();
    say(let && a.run(33, 3, false, kQteStillArrow, 10), "an arrow left standing, then another kind of arrow the same way: that one is alone");
    Gate o;
    o.run(27, 3, false, kQteStillArrow, 1);
    const bool kept = o.run(27, 3, true, kQteStillArrow, 0.6);
    o.run(27, 3, true, kQteStillArrow, 0.5);
    const bool gone = o.g.let_go() && o.g.over(), back = o.run(27, 3, false, kQteStillArrow, 1) && !o.g.over(), kept2 = o.run(27, 3, true, kQteStillArrow, 0.6);
    o.run(27, 3, true, kQteStillArrow, 0.5);
    const bool gone2 = o.g.let_go(), other = o.run(33, 3, true, kQteStillArrow, 0.6);
    say(kept && gone && back && kept2 && gone2 && other, "over (the same arrow, the same word): his hands back after 0.8 s, not before; again, and of another kind, the same");
    // the longest a live one stands still: a circle whose clip cannot be read 2.1 s, a pull bar 5 s of the game's clock, an arrow 15 s, the shoot
    // bar's marker (2 s a way) with the blue at one end and once unseen 8 s
    Gate c, p, w, s;
    say(c.run(15, 7, false, taps_still(kTapTurns), 2.1) && p.run(kTapPull, 7, false, taps_still(kTapPull), 5) && w.run(33, 3, false, kQteStillArrow, 15) &&
        s.run(kTapShoot, 7, false, taps_still(kTapShoot), 8), "the longest each kind stands still while it lives: his hands stay its");
    {   // Rhino's arrow (MainMission009): 10 s of the game's clock at 20 %: 50 s of his. A hand swept its way answers it at any time
        int answered = 0, turned = 0;
        for (const double at : {1.0, 19.0, 25.0, 48.0}) {
            Session r(Way{});
            r.qte.swipe = kQteSwipe, r.qte.side = kQteUp;
            r.act = [&] { r.qte.clock = static_cast<std::uint32_t>((r.now - 5000) * 200); };
            r.run(at);
            const float yaw = r.m.own_yaw();
            r.c.right_x = 1, r.run(0.3), r.c.right_x = 0, r.run(0.3);
            turned += std::fabs(quest::wrap_angle(r.m.own_yaw() - yaw)) > 0.05f;
            double most = 0;
            for (int k = 1; k <= 24; k++) r.at[1].y += k <= 8 ? 0.05f : 0.0f, r.frame(), most = std::max(most, -r.v[6]);
            answered += most > 0.9;
        }
        say(answered == 4 && turned == 0, "an arrow that lives 50 s in slow motion: a hand swept its way answers it early and late (%d of 4), the stick turns nothing (%d)", answered, turned);
        QteSeen a, b;
        a.side = b.side = kQteUp, b.clock = 5;
        QteSeen c2 = a;
        c2.side = kQteLeft;
        say(arrow_seen(a) != arrow_seen(b) && arrow_seen(a) != arrow_seen(c2), "... its clock and its side are its signs of life");
    }
    int same = 0;
    const TapSeen none;
    for (int i = 0; i < 8; i++)
        for (int h = 0; h < 2; h++) {
            TapSeen t;
            if (i == 0) t.done = true;
            if (i == 1) t.failed = true;
            if (i == 2) t.shoot_in = true;
            if (i == 3) t.side[h].due = true;
            if (i == 4) t.side[h].busy = true;
            if (i == 5) t.side[h].id = 9;
            if (i == 6) t.side[h].frame = 3;
            if (i == 7) t.side[h].bar = 3;
            same += taps_seen(t) == taps_seen(none);
        }
    say(same == 0, "each thing read of a circle or a bar that changes is a sign of life (%d of 16 unseen)", same);
}

Session& boss_up(Session& s, bool electro) {
    s.e.balls = -1000;
    if (electro) s.mem.w(kPlayer + 0x4ac, 1), s.mem.w(kPlayer + 0x30c, 0x200);
    s.mem.sign(true), s.mem.w(kSign + 0x98, electro ? 450700 : 130087);
    return s;
}

void signs_asked() {
    {   // one pull at a sign the game does not take: asked for 1.5 s, told by one tick of that hand; the next pull and a blow too
        Session s(Way{});
        boss_up(s, true).run(0.3), s.clear();
        s.pull(1), s.run(1.7);
        const int asked = s.r1, right = s.took[1], left = s.took[0], pulls = s.screens;
        s.clear(), s.run(2);
        const int later = s.r1;
        s.pull(0);
        const int left2 = s.took[0], right2 = s.took[1];
        s.run(2), s.clear();
        s.c.right_grip = 1, s.run(0.2), s.punch(1), s.c.right_grip = 0, s.run(0.3);
        const int blow = s.took[1], none = s.took[0];
        say(asked >= 4 && asked <= 9 && later == 0 && right == 1 && left == 0 && left2 == 1 && right2 == 0 && blow == 1 && none == 0 && pulls == 1,
            "one pull at Electro's sign: R1 again and again for 1.5 s (%d), then no more (%d); one tick, of the hand that asked (%d %d, %d %d, a blow %d %d)", asked, later,
            left, right, left2, right2, none, blow);
    }
    {   // the turn stick's click asks too, once a click, however long it is held, told in both hands; at Aleksei it is one press, as ever
        Session s(Way{}), a(Way{});
        boss_up(s, true).stick(0, 1), s.run(0.3);
        double rest = 0;
        s.act = [&] { rest += std::hypot(s.v[3], s.v[4]) < 0.5 ? 1.0 / 72 : 0.0; };
        s.c.right_click = true, s.run(3.0);
        const bool on = s.v[12] > 0.5;  // (held past the ask it is R1 held, as ever: the game counts it as he lets go)
        s.c.right_click = false, s.run(0.5);
        const int l = s.took[0], r = s.took[1], one = s.r1;
        const double first = rest;
        s.pull(1), s.run(2), s.clear(), s.c.right_click = true, s.run(0.4), s.c.right_click = false, s.run(1.5);
        const int l2 = s.took[0], r2 = s.took[1];
        s.act = nullptr;
        boss_up(a, false).run(0.3), a.clear();
        a.c.b = true, a.run(0.2), a.c.b = false, a.run(1.0);
        say(a.r1 == 0, "... B at Aleksei is a web at his men, never his sign's press (%d): the game's tip names the stick's click", a.r1);
        a.clear();
        a.c.right_click = true, a.run(0.4), a.c.right_click = false, a.run(1.5);
        say(first > 1.2 && first < 1.7 && one >= 8 && on && l == 1 && r == 1 && l2 == 1 && r2 == 1 && a.r1 == 1, "the turn stick's click at Electro's sign as he runs: he stands %.1f s, R1 %d times, "
            "a tick in both hands (%d %d, the next %d %d); at Aleksei one press (%d)", first, one, l, r, l2, r2, a.r1);
    }
    {   // ... with both hands as fast as they go: each press short enough to be let go in between; a web again after 5 s of asking
        Session s(Way{});
        boss_up(s, true).run(0.3), s.clear();
        double web = -1;
        const double from = s.now;
        s.act = [&] {
            for (int h = 0; h < 2; h++) s.trig(h) = std::fmod(s.now - from + 0.07 * h, 0.17) < 0.09 ? 1.0f : 0.0f;
            if (web < 0 && s.webs > 0) web = s.now - from;
        };
        s.run(4);
        const double most = s.r1_most;
        const int r1 = s.r1;
        s.run(4), s.act = nullptr;
        say(most < 0.12 && r1 >= 15 && web > 4.5 && web < 6, "both triggers as fast as they go at a sign that never goes: R1 %d times in 4 s, %.2f s down at most; webs again after %.1f s", r1,
            most, web);
        // no longer believed: a pull is a web, and one short press of R1 beside it
        s.trig(0) = s.trig(1) = 0, s.run(1), s.clear();
        s.trig(1) = 1, s.run(2), s.trig(1) = 0, s.run(0.3);
        const int held = s.r1, webs = s.webs;
        const double held_most = s.r1_most;
        s.clear();
        for (int i = 0; i < 6; i++) s.trig(1) = 0.6f, s.run(0.15), s.trig(1) = 0.45f, s.run(0.15);
        const int wobble = s.r1;
        s.trig(1) = 0, s.run(0.3), s.clear();
        s.pointer = true, s.pull(1), s.pointer = false, s.run(0.2);
        const int by_pointer = s.r1;
        s.taps.kind = kTapShoot, s.taps.side[1] = TapTarget{true, false, 6, 12, 11, 56, 856}, s.run(0.2), s.clear();
        s.pull(1);
        say(held == 1 && webs == 1 && held_most < 0.12 && wobble == 1 && by_pointer == 0 && s.r1 == 0,
            "... then a pull held on is one press (%d of R1, %.2f s, %d web), one that wavers one (%d), the pointer's none (%d), the shoot bar's none (%d)", held, held_most, webs,
            wobble, by_pointer, s.r1);
    }
    {   // a frame of 6 s (a hitch) in the middle of the asking is no 6 s of asking
        Session s(Way{});
        boss_up(s, true).run(0.3);
        s.pull(1), s.hitch = 6, s.frame(), s.clear();
        s.pull(1);
        say(s.r1 >= 1 && s.webs == 0, "a hitch as the sign is asked for: the next pull is still the sign's (R1 %d, webs %d)", s.r1, s.webs);
    }
    {   // a fist's trigger; the sign in a chase; the shoot bar as the asking goes on
        Session s(Way{});
        boss_up(s, true);
        s.c.right_grip = 1, s.run(0.3), s.clear();
        s.pull(1);
        const int fist = s.r1;
        Session c(Way{});
        boss_up(c, true);
        c.mem.w(kPlayer + 0x3f4, 0x00ff0000), c.mem.w(kQuests + 0x15c, 0x408), c.run(0.3), c.clear();
        const bool chase = c.mem.read().chase;
        c.pull(1);
        Session b(Way{});
        boss_up(b, true).run(0.3);
        b.pull(1);
        b.taps.kind = kTapShoot, b.taps.side[1] = TapTarget{true, false, 6, 12, 11, 56, 856}, b.run(0.15), b.clear(), b.run(1);
        say(fist >= 1 && chase && c.r1 >= 1 && b.r1 == 0, "a fist's trigger is the sign's (R1 %d), in a chase as well (%d); the shoot bar up: no more R1 (%d)", fist, c.r1, b.r1);
    }
    {   // Electro's fight with no sign: no R1 ever; his men's blows are not Aleksei's sign's
        Session s(Way{});
        s.mem.w(kPlayer + 0x4ac, 1), s.e.balls = -1000, s.run(0.3), s.clear();
        for (int i = 0; i < 20; i++) s.pull(i & 1);
        say(s.webs == 20 && s.r1 == 0, "Electro's fight, no sign up: 20 pulls are 20 webs (%d), no Special Action (%d)", s.webs, s.r1);
        Session a(Way{});
        boss_up(a, false);
        a.way[0] = a.way[1] = Vec3{0, 0, -9};
        a.c.left_grip = a.c.right_grip = 1, a.run(0.3), a.clear();
        for (int i = 0; i < 6; i++) a.punch(i & 1), a.run(0.3);
        const int blows = a.blows, r1 = a.r1;
        a.c.left_grip = a.c.right_grip = 0, a.run(0.3), a.clear();
        double from = a.now;
        while (a.now - from < 9) a.pull(1, 0.1);  // (his sign never takes one)
        a.clear();
        for (int i = 0; i < 6; i++) a.pull(i & 1);
        say(blows >= 5 && r1 == 0 && a.webs == 6 && a.r1 == 0, "Aleksei: %d blows at his men press no R1 (%d); a sign that never takes a web: pulls at him are webs again (%d of 6, R1 %d)",
            blows, r1, a.webs, a.r1);
    }
    {   // one hand at Aleksei, the other at a car's web point in the same fight: that one's pull is a web
        Session s(Way{});
        boss_up(s, false);
        s.mem.w(kPad + 0x248, 2), s.way[0] = Vec3{0, 0, -9}, s.way[1] = Vec3{-7, 0, -8}, s.point_way[1] = Vec3{0, 0, -9};
        s.run(0.3), s.clear();
        s.trig(0) = s.trig(1) = 0.45f, s.frame(), s.trig(0) = s.trig(1) = 1, s.run(0.2), s.trig(0) = s.trig(1) = 0, s.run(0.2);
        say(s.webs == 1 && s.r1 >= 1, "both hands at once, one at Aleksei, one at a car in the fight: R1 (%d) and one web (%d)", s.r1, s.webs);
    }
}

// What stays as ever beside them: the web button held, the sticks, the leans.
void his_own() {
    for (int what = 0; what < 3; what++) {  // an ordinary fight; the city after Electro's (+0x4ac still 1); a menu over his fight
        Session s(Way{});
        if (what) s.mem.w(kPlayer + 0x4ac, 1);
        s.fight = what != 1, s.e.balls = -1000;
        s.run(0.3);
        double up = 0, n = 0;
        if (what == 2) s.pull(0, 0.03), s.pull(1, 0.03), s.menus = true, s.frame(), s.frame();
        s.c.b = true, s.frame(), s.frame(), s.clear();
        for (int i = 0; i < 72; i++, n++) s.frame(), up += s.v[16] > 0.5;
        const char* const names[] = {"an ordinary fight", "the city after Electro's fight", "a menu over Electro's fight"};
        say(what == 2 ? up == 0 : up == n, "%s: B held for a second is %s (%.0f of %.0f frames down)", names[what], what == 2 ? "nothing" : "held", up, n);
    }
    {   // live circles: the stick's click presses nothing of theirs; the shoot bar: it is the Special Action, as ever
        Session s(Way{});
        s.taps.kind = kTapTurns, s.taps.side[1] = TapTarget{true, false, 6, 2, 11, 56, 856}, s.run(0.3), s.clear();  // (its window not open yet)
        s.c.right_click = true, s.run(0.4), s.c.right_click = false, s.run(0.2);
        const int circle = s.r1;
        Session b(Way{});
        b.taps.kind = kTapShoot, b.taps.side[1] = TapTarget{true, false, 6, 12, 11, 56, 856}, b.run(0.3), b.clear();
        b.c.right_click = true, b.run(0.4), b.c.right_click = false, b.run(0.2);
        say(circle == 0 && b.r1 == 1, "the right stick's click: no press of a circle before its time (%d, a fail); beside the shoot bar the Special Action (%d)", circle, b.r1);
    }
    for (const bool first : {true, false}) {  // an arrow left standing: the camera and the stick are his
        Session s(Way{first});
        s.c.right_x = 1, s.run(0.3), s.c.right_x = 0, s.run(0.3);
        s.qte.swipe = kQteSwipe, s.qte.side = kQteUp, s.run(0.5);
        const double live = std::fabs(s.v[5]);
        s.run(22);
        const double cam = std::fabs(s.v[5]);
        double stick = 0;
        s.c.right_x = 1;
        for (int i = 0; i < 14; i++) s.frame(), stick = std::max(stick, std::fabs(s.v[5]));
        s.c.right_x = 0, s.run(0.3), s.clear();
        s.qte.side = kQteRight, s.run(22), s.clear();
        double push = 0;
        for (int i = 0; i < 40; i++) s.head.x = i < 12 ? i * 0.025f : i < 24 ? (24 - i) * 0.025f : 0.0f, s.frame(), push = std::max(push, first ? 0.0 : std::fabs(s.v[5]));
        say(live < 0.05 && (first ? cam > 0.1 : stick > 0.3) && s.leans >= 1 && push < 0.1, "an arrow left standing, %s: %s (%.1f; live %.1f), a lean its way is a dodge (%d), no push (%.1f)",
            first ? "first person" : "third person", first ? "the game's camera follows his eyes" : "the stick turns", first ? cam : stick, live, s.leans, push);
    }
}

// Electro's web balls: a pull or a press of B, however long, is one tap of B.
void taps_of_b() {
    Session s(Way{});
    s.mem.w(kPlayer + 0x4ac, 1), s.e.balls = -1000, s.run(0.3), s.clear();
    s.trig(1) = 1, s.run(2), s.trig(1) = 0, s.run(0.3);
    const int held = s.b;
    s.clear();
    s.trig(0) = s.trig(1) = 1, s.c.b = true, s.run(0.05), s.trig(0) = s.trig(1) = 0, s.c.b = false, s.run(1);
    const int three = s.b;
    for (int i = 0; i < 12; i++) s.trig(i & 1) = 1, s.trig(1 - (i & 1)) = 0, s.run(0.045);
    s.trig(0) = s.trig(1) = 0, s.run(0.045), s.clear();
    s.run(2);
    const int after = s.b;
    say(held == 1 && three == 2 && after <= 2, "his web balls: a pull held for 2 s is one tap of B (%d), three at once two (%d), and at most two come after the last (%d)", held, three, after);
    s.trig(0) = s.trig(1) = 1, s.c.b = true, s.run(0.03), s.trig(0) = s.trig(1) = 0, s.c.b = false, s.fight = false, s.run(5);
    s.fight = true, s.clear(), s.run(1);
    say(s.b == 0, "... none left over for the next fight (%d)", s.b);
    Session o(Way{});
    MotionSettings no_taps;
    no_taps.web_taps = false;
    o.m.configure(no_taps);
    o.mem.w(kPlayer + 0x4ac, 1), o.e.balls = -1000, o.run(0.3), o.clear();
    for (int i = 0; i < 6; i++) o.pull(i & 1), o.run(0.1);
    say(o.b == 6, "... with the web taps off too: 6 pulls, %d taps of B", o.b);
}

// A gauge, a circle or a bar let go: four presses each time one is left standing, no more.
void let_go() {
    Session s(Way{});
    s.e.stuck = true, s.e.widget = 14, s.e.gauge = 30, s.e.go(Electro::kOff, s.now);
    const auto pulls = [&] {
        const int x = s.e.x_presses;
        for (int i = 0; i < 10; i++) s.pull(i & 1);
        return s.e.x_presses - x;
    };
    s.run(5);
    const int one = pulls();
    s.e.gauge = 60, s.run(5);  // (it moved, then stood)
    const int two = pulls();
    s.e.widget = 0, s.run(1), s.e.widget = 12, s.run(5);
    const int three = pulls();
    say(one == kAskTries && two == kAskTries && three == kAskTries, "a gauge left standing, moved and left, another one left: %d, %d, %d of 10 pulls each press X", one, two, three);
    int left = 0, shoot = 0, late = 0, late_webs = 0;
    for (const int kind : {kTapPull, kTapShoot}) {
        Session t(Way{});
        t.taps.kind = kind;
        for (int h = 0; h < 2; h++) t.taps.side[h] = TapTarget{true, false, 6, 12, 11, 56, 296};
        t.taps.shoot_in = true, t.run(14), t.clear();
        for (int i = 0; i < 10; i++) t.pull(0);
        (kind == kTapPull ? left : shoot) = kind == kTapPull ? t.l1 : t.a;
        Session u(Way{});
        u.taps = t.taps, u.run(130), u.clear();
        for (int i = 0; i < 4; i++) u.pull(i & 1);
        late += u.l1 + u.r1 + u.a, late_webs += u.webs;
    }
    say(left == kAskTries && shoot == kAskTries, "a pull bar left standing: %d of the left hand's 10 pulls press L1; the shoot bar: %d press A", left, shoot);
    say(late == 0 && late_webs == 8, "... after 2 minutes none does (%d of 8), all webs (%d)", late, late_webs);
}

// Venom's web round him, the card that comes with Electro: whose the left stick is.
void webs_and_cards() {
    const auto arms = [](Session& s, double seconds, float reach, double beat) {  // both arms to and fro, as arms go; the way the stick's thumb makes
        const Vec3 from[2] = {s.at[0], s.at[1]};
        double way = 0, x = s.v[3], y = s.v[4];
        for (int i = 0; i < seconds * s.w.fps; i++) {
            const float d = reach * static_cast<float>(std::sin(6.2832 * beat * i / s.w.fps));
            s.at[0].z = from[0].z + d, s.at[1].z = from[1].z - d;
            s.frame();
            way += std::hypot(s.v[3] - x, s.v[4] - y), x = s.v[3], y = s.v[4];
        }
        s.at[0] = from[0], s.at[1] = from[1];
        return way;
    };
    Session s(Way{});
    s.mem.w(kPlayer + 0x30c, 0x400), s.stick(0, 1), s.run(0.3);
    const double gentle = arms(s, 1, 0.05f, 1.0), up = std::fabs(s.v[4]);
    s.run(8);
    const double late = arms(s, 1, 0.16f, 2.5), across = std::fabs(s.v[4]);
    s.run(0.4);
    const double back = s.v[4];
    Session o(Way{true, false, false});
    o.mem.w(kPlayer + 0x30c, 0x400), o.stick(0, 1), o.run(0.3);
    const double off = arms(o, 1, 0.16f, 2.5);
    say(gentle < 0.1 && up > 0.5 && late > 14 && across < 0.01 && back < -0.5 && off < 0.1, "Venom's web: arms that thrash 9 s into it tear it (%.1f, the stick's own way %.1f), arms that only "
        "move do not (%.1f), nor with the gestures off (%.1f); the stick is his again at once (%.1f)", late, across, gentle, off, back);
    const auto step = [](Session& c, int i, bool on) { c.mem.byte(kTutorial + 8, on), c.mem.w(kTutorial + 0xc, i); };
    const auto walked = [](Session& c, double seconds) {
        double most = 0;
        for (int i = 0; i < seconds * 72; i++) c.frame(), most = std::max(most, std::hypot(c.v[3], c.v[4]));
        return most;
    };
    Session h(Way{});  // a trigger held as the card comes; then let go and pulled
    h.trig(1) = 1, h.run(0.3), step(h, 0x21, true);
    const double held = walked(h, 1);
    h.trig(1) = 0, h.run(0.2), h.trig(1) = 1;
    const double again = walked(h, 0.2);
    Session e(Way{});  // pulled in the very frame it comes
    step(e, 0x21, true), e.trig(1) = 1;
    const double same = walked(e, 0.5);
    Session t(Way{});  // another card's step
    step(t, 0x20, true), t.run(0.3), t.trig(1) = 1;
    const double other = walked(t, 0.5);
    Session g(Way{});  // gone as he pushes
    step(g, 0x21, true), g.run(0.3), g.trig(1) = 1, g.frame(), g.frame(), step(g, 0x21, false), g.frame(), g.frame();
    const double after = walked(g, 0.3);
    Session k(Way{});  // his own stick, to the side
    step(k, 0x21, true), k.stick(0.9f, 0), k.run(0.05), k.trig(1) = 1;
    double fwd = 0;
    for (int i = 0; i < 20; i++) k.frame(), fwd = std::max(fwd, std::fabs(k.v[4]));
    say(held < 0.01 && again > 0.9 && same < 0.01 && other < 0.01 && after < 0.01 && fwd < 0.01, "Electro's card: a trigger held as it comes is no push (%.1f, pulled afresh %.1f; pulled that "
        "very frame %.1f), nor on another card (%.1f), nor after it (%.1f), nor over his own stick (%.1f)", held, again, same, other, after, fwd);
}
#endif

// The other fights, played whole on the game's own graphs (MCCombat, MC's avoid, the bosses' Passive ones; notes/swarm/session35/coverage): the Goblin
// (MainMission004: a talk's A first, he flies and only webs reach him, then he comes down; 007: his machines, and both circles in slow
// motion), Hammerhead, Kraven (twice, his chase between), Electro on his second visit, and a street's men. None of the port's boss code is to be in the way there.
struct Fight {
    Session& s;
    int foes, hp, flies;              // (flies: seconds in the air of every 12)
    double hint_every, hint_s, slow;  // his warnings; how slow the circles' time is (0: no circles)
    bool ask_a;
    int hits = 0, balls = 0, seals = 0, sealed_none = 0, hints = 0, met = 0, gauges = 0, full = 0, circles = 0, both = 0, talks = 0;
    double t0, hint_at = -10, dizzy = -10, b_at = -1, gauge_at = -1, circle_at = -1, clip = 0, last = 0;
    int life = 0, since = 0;
    double x[22] = {};
    explicit Fight(Session& at, int n, int life_each, int fly, double every, double hint, double slowed, bool a) : s(at), foes(n), hp(life_each), flies(fly), hint_every(every), hint_s(hint), slow(slowed), ask_a(a) {
        s.e.balls = -100000, s.e.go(Electro::kOff, s.now), s.a_prompt = ask_a;
        t0 = last = s.now, life = hp;
        s.act = [this] { step(); };
    }
    ~Fight() { s.act = nullptr, s.e.widget = 0, s.taps = TapSeen{}; }
    bool air() const { return flies > 0 && std::fmod(s.now - t0, 12) < flies; }
    bool warned() const { return s.now < hint_at + hint_s; }
    void hurt(int n) { if ((life -= n) <= 0) foes--, life = hp, dizzy = -10; }
    void step() {
        const double t = s.now, dt = t - last;
        last = t;
        const double* v = s.v;
        const auto down = [&](int c) { return v[c] > 0.5 && !(x[c] > 0.5); };
        const bool xb = down(15), y = down(13), bb = down(16), b_up = !(v[16] > 0.5) && x[16] > 0.5, a = down(14), both_down = v[11] > 0.5 && v[12] > 0.5;
        if (bb) b_at = t;
        if (ask_a) {
            if (a) talks++, ask_a = s.a_prompt = false;
        } else if (gauge_at >= 0) {                  // [14] ShowFinishQTE: 2.4 s of blows, the gauge full or not
            if (s.e.gauge > 99 || t - gauge_at > 2.4) full += s.e.gauge > 99, hurt(s.e.gauge > 99 ? 12 : 4), gauge_at = -1, s.e.show(0);
        } else if (circle_at >= 0) {                 // widget 31: both circles, the good window 11..56 of their clip's frames
            clip += dt * 30 * slow;
            for (auto& o : s.taps.side) o.frame = static_cast<int>(clip);
            if (both_down && clip >= 11 && clip < 56) both++, circle_at = -1, s.taps = TapSeen{};
            else if (clip >= 62) circle_at = -1, s.taps = TapSeen{};
        } else {
            if (y && warned()) met++, hint_at = t - hint_s;                                   // IsShouldEnterAvoid
            if (xb) hits++, since++, hurt(air() ? 0 : 1);                                    // IsCombatMeleeTriggered
            if (bb) balls++, hurt(1);                                                       // IsCombatRangeTriggered
            if (v[16] > 0.5 && t - b_at > 0.6 && t < dizzy) seals++, foes--, life = hp, dizzy = -10;   // IsShouldSuperSeal: B held on
            if (b_up && t < dizzy && t - b_at <= 0.6 && t - b_at > 0.25) sealed_none++;
            if (t - hint_at > hint_every + hint_s) hint_at = t, hints++;
            if (since >= 9 && t > dizzy + 3 && !air()) dizzy = t + 4, since = 0;
            if (foes > 0 && hits > 0 && hits % 15 == 0 && xb) gauge_at = t, gauges++, s.e.show(12 + gauges % 3);
            if (foes > 0 && slow > 0 && balls > 0 && balls % 12 == 0 && bb) {
                circle_at = t, clip = 0, circles++;
                s.taps = TapSeen{}, s.taps.kind = kTapBoth;
                for (int h = 0; h < 2; h++) s.taps.side[h] = TapTarget{true, false, static_cast<std::uint32_t>(circles * 2 + h), 0, 11, 56, h ? 856.0f : 296.0f};
            }
        }
        std::copy(v, v + 22, x);
    }
    // He plays: `how` 0 leans from a warning, 1 pushes a palm, 2 presses Y.
    bool play(double most, int how) {
        const auto fists = [&](float g) { s.c.left_grip = s.c.right_grip = g; };
        int n = 0, met_was = -1;
        while (foes > 0 && s.now - t0 < most) {
            if (ask_a) { (s.w.left ? s.c.x : s.c.a) = true, s.run(0.12), s.c.x = s.c.a = false, s.run(0.2); continue; }
            if (circle_at >= 0) {
                fists(0);
                if (clip < 13) { s.run(0.05); continue; }
                s.c.left_trigger = s.c.right_trigger = 1, s.run(0.2), s.c.left_trigger = s.c.right_trigger = 0, s.run(0.15);
                continue;
            }
            if (gauge_at >= 0) { fists(1), s.punch(n++ & 1); continue; }
            if (warned() && met_was != hints) {
                met_was = hints;
                if (how == 0) {
                    const float side = hints & 1 ? 0.34f : -0.34f;
                    for (int k = 1; k <= w4(); k++) s.head.x = side * static_cast<float>(k) / static_cast<float>(w4()), s.frame();
                    s.run(0.15);
                    for (int k = 1; k <= 2 * w4(); k++) s.head.x = side * (1.0f - static_cast<float>(k) / static_cast<float>(2 * w4())), s.frame();
                    s.run(0.1);
                } else if (how == 1) {
                    const int h = n++ & 1, out = std::max(2, s.w.fps / 14);
                    const Vec3 from = s.at[h];
                    fists(0), s.run(0.4);   // (a fist just opened pushes nothing for 0.35 s: motion.cpp kOpenedAfter)
                    for (int k = 1; k <= out; k++) s.at[h] = from + Vec3{0, 0.05f, -0.34f} * (static_cast<float>(k) / static_cast<float>(out)), s.frame();
                    for (int k = 1; k <= 4 * out; k++) s.at[h] = from + Vec3{0, 0.05f, -0.34f} * (1.0f - static_cast<float>(k) / static_cast<float>(4 * out)), s.frame();
                } else (s.w.left ? s.c.b : s.c.y) = true, s.run(0.12), s.c.b = s.c.y = false, s.run(0.1);
                continue;
            }
            if (s.now < dizzy - 1.6) { fists(0), s.run(0.1), s.trig(n & 1) = 1, s.run(1.0), s.trig(n & 1) = 0, s.run(0.2), n++; continue; }
            if (air() || n % 7 > 4) { fists(0), s.run(0.05), s.pull(n++ & 1); continue; }
            fists(1), s.run(0.03), s.punch(n++ & 1);
        }
        fists(0);
        return foes <= 0;
    }
    int w4() const { return std::max(2, s.w.fps / 8); }
};

void ordinary() {
    struct Of { const char* name; int foes, hp, flies; double every, hint, slow; bool a; };
    for (const Of& o : {Of{"the Goblin (mission 4)", 1, 70, 6, 3.0, 1.0, 0, true}, Of{"the Goblin and his machines (mission 7)", 3, 30, 5, 3.0, 1.0, 0.2, false}, Of{"Hammerhead", 4, 25, 0, 2.5, 0.8, 0, false},
                        Of{"Kraven (mission 5)", 3, 30, 0, 2.2, 0.8, 0, false}, Of{"Electro II (mission 8)", 2, 45, 3, 2.5, 0.9, 0.5, false}, Of{"a street's men", 8, 12, 0, 3.0, 0.9, 0, false}}) {
        int runs = 0, won = 0, hints = 0, met = 0, gauges = 0, full = 0, circles = 0, both = 0, talks = 0, seals = 0, r1 = 0;
        double secs = 0;
        for (int k = 0; k < 36; k++) {
            const int fps[] = {36, 72, 120};
            Session s(Way{k % 2 == 0, (k / 2) % 2 == 1, true, fps[(k / 4) % 3], -1, 0});
            s.mem.w(kPlayer + 0x30c, 1);  // (in a fight; no boss's own one: +0x4ac 0)
            Fight f(s, o.foes, o.hp, o.flies, o.every, o.hint, o.slow, o.a);
            s.clear();
            const double t = s.now;
            const bool ok = f.play(240, k / 12);
            runs++, won += ok, secs += s.now - t, hints += f.hints, met += f.met, gauges += f.gauges, full += f.full, circles += f.circles, both += f.both, talks += f.talks, seals += f.seals;
            r1 += o.slow > 0 ? 0 : s.r1;
            if (!ok) std::printf("  %s run %d: foes %d hits %d balls %d seals %d hints %d/%d gauges %d/%d circles %d/%d\n", o.name, k, f.foes, f.hits, f.balls, f.seals, f.met, f.hints, f.full, f.gauges, f.both, f.circles);
        }
        say(won == runs && both == circles && full == gauges && met * 10 >= hints * 7 && talks == (o.a ? runs : 0) && r1 == 0 && (o.slow == 0 || circles > 0),
            "%s: %d of %d won, %.0f s each; warnings met %d of %d, finishes %d of %d, both circles %d of %d, sealed %d, no sign's press (%d)", o.name, won, runs, secs / runs, met, hints, full, gauges, both, circles, seals, r1);
    }
}

int main() {
    electro();
    ordinary();
    retries();
    signs();
    other();
    aleksei();
    widgets();
    falls();
    card();
    tied();
#ifndef BOSS_ON_BASE
    reviewed();
    cards();
    more_cards();
    reader();
    alone();
    signs_asked();
    his_own();
    taps_of_b();
    let_go();
    webs_and_cards();
#endif
    std::printf(g_failed == 0 ? "boss_test: all hold\n" : "boss_test: %d case(s) FAILED\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
