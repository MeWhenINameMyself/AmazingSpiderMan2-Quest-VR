// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.6: the game's quick-time events played through the port's input path on the PC.
// The game's side is written out from its code (notes: session 35 qteaudit report, sections 1, 5 and 37.1; file addresses there):
// how its pad reads codes 5 and 6 (the right stick: 0x3e9410, 0x3b298c, 0x3b2804), 11 and 12 (L1, R1: 0x3e7438 -> 0x3d328c) and
// 14 (A: 0x3b32e8), which circle or bar a press lands on, and each widget's rule by its animation's frame (30 a second; labels
// level1..level4 = frames 1, 11, 41, 56 of 62): widget 30 (0x55446c), 31 (0x552d24, the second within 500 ms of real time), 25
// (0x563708), the tap group 15 (0x55e740, its circles 0x55019c) and the shoot bar 24 (0x5629ac). The player moves his hands, pulls
// triggers, clicks and pushes the stick; Motion::update (motion.cpp) makes of that the pad's values as the headset sends them,
// and the game takes them.
// Build and run: python -I tools/test_qte.py. Exit 0 when every case holds.
// -DQTE_ON_BASE builds it against 0.6.5's tree (no vr/qte.h: the port is not told what is up): the Electro chain must fail there.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "vr/motion.h"
#ifndef QTE_ON_BASE
#include "vr/qte.h"
#endif

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

namespace {

constexpr float kDt = 1.0f / 72.0f;
int g_failed = 0;

// ---- the game ---------------------------------------------------------------------------------------------------------
constexpr int kLv1 = 1, kLv2 = 11, kLv4 = 56, kLast = 61;  // a circle's labels (level3, 41, only grades it) and its last frame
constexpr double kFps = 30;
enum Widget : int { kNone = 0, kGroup = 15, kShoot = 24, kPull = 25, kArrow = 27, kTurns = 30, kBoth = 31, kArrows = 33 };
enum Side : int { kDown = 0, kUp = 1, kRight = 2, kLeft = 3, kNoSide = -1 };

struct Circle {
    double start = 0;      // its animation's frame 0 (real time: the HUD's clock)
    int side = 0;          // 0 left (L1), 1 right (R1)
    float x = 0;           // where (the stage, 1136 wide; the tap group)
    bool shown = true, success = false, failed = false, zone = true;
    double answered_at = -1;
    std::uint32_t id = 0;
};

struct Game {
    int kind = kNone;
    double since = 0;
    std::vector<Circle> c;
    int total = 0, turn = 0;            // widget 30: +0xd0, +0xd4
    int group_max = 0, group_shown = 0;  // widget 15: +0x98, +0x90
    double group_next = 0;
    std::array<float, 6> group_x{{180, 400, 568, 760, 980, 640}};
    double first_at = -1;               // widget 31: the first touch's real time (+0x150)
    int bars[2] = {0, 0};               // widget 25: +0x4c, +0x50
    double bar_press[2] = {0, 0};
    bool done = false, failed = false;
    int wrong = 0;                      // a press that lands on nothing of it (a wrong side: the game's Sight / Special then)
    int presses[3] = {0, 0, 0};         // L1, R1, A down edges while it was up
    std::uint32_t next_id = 1;
    // the right stick (codes 5, 6): the swipe arrows' reading (0x3b298c)
    int state = 0;
    double sx = 0, sy = 0;
    int arrow = kNoSide, arrows_left = 0;
    double arrow_until = 0;
    bool l1 = false, r1 = false, a = false;

    static int frame_at(const Circle& k, double t) { return std::min(kLast, static_cast<int>(std::floor((t - k.start) * kFps + 1e-9))); }
    float shoot_x(double t) const {  // the marker runs along the bar and back, 2 s a way
        const double u = std::fmod(t - since, 4.0);
        return static_cast<float>(u < 2 ? u / 2 : 2 - u / 2);
    }
    static bool shoot_blue(float x) { return x >= 0.45f && x <= 0.62f; }

    void show(int k, double t, int n = 0) {
        *this = Game{};
        kind = k;
        since = t;
        if (k == kTurns) {  // show 0x5542dc: +0xd4 = 1 (odd: the left one)
            total = n;
            turn = 1;
            c.push_back(Circle{t, 0, 296, true, false, false, true, -1, next_id++});
        } else if (k == kBoth) {
            c.push_back(Circle{t, 0, 296, true, false, false, true, -1, next_id++});
            c.push_back(Circle{t, 1, 856, true, false, false, true, -1, next_id++});
        } else if (k == kGroup) {
            group_max = n;
            group_next = t;
        } else if (k == kArrow) {
            arrow = kUp;
            arrow_until = t + 10.0;
        } else if (k == kArrows) {
            arrow = kRight;
            arrows_left = 10;
            arrow_until = t + 15.0;
        }
    }
    void fail() { failed = true; }
    // a press (a made-up touch) by 0x3d328c: L1 (left 0) or R1 (right 1)
    void press(int side, double t) {
        presses[side]++;
        if (kind == kPull) {  // (1) the pull bars first
            bars[side] = std::min(100, bars[side] + 10);
            bar_press[side] = t;
            return;
        }
        if (kind == kTurns) {  // (2) "QTE.QTE_16": its circle on that side, if that one is the one shown
            Circle& k = c.back();
            if (k.side != side || !k.shown) {
                wrong++;
                return;
            }
            const int f = frame_at(k, t);
            if (f >= kLv1 && f < kLv2) return fail();
            if (f >= kLv4) return fail();
            k.success = true, k.shown = false;
            if (turn == total) {
                done = true;
                return;
            }
            turn++;
            c.push_back(Circle{t, (turn & 1) != 0 ? 0 : 1, (turn & 1) != 0 ? 296.0f : 856.0f, true, false, false, true, -1, next_id++});
            return;
        }
        if (kind == kBoth) {
            Circle& k = c[side];
            if (!k.zone) {
                wrong++;
                return;
            }
            k.zone = false;
            const int f = frame_at(k, t);
            if (first_at < 0) {  // the first: kept, its time
                first_at = t;
                if ((f >= kLv1 && f < kLv2) || f >= kLv4) fail();
                return;
            }
            if (t - first_at > 0.5) return fail();
            if (f < kLv1) return;
            if (f < kLv2 || f >= kLv4) return fail();
            done = true;
            return;
        }
        if (kind == kGroup) {  // (4) the first circle shown on that half, answered or not
            for (Circle& k : c) {
                if (!k.shown || (side == 0) != (k.x < 568)) continue;
                if (k.success || k.failed) {
                    wrong++;
                    return;
                }
                const int f = frame_at(k, t);
                if (f < kLv1) return;
                if (f < kLv2 || f >= kLv4) {
                    k.failed = true;
                    fail();
                    return;
                }
                k.success = true;
                k.answered_at = t;
                return;
            }
            wrong++;
            return;
        }
        wrong++;
    }
    void press_a(double t) {
        presses[2]++;
        if (kind != kShoot) return;
        if (shoot_blue(shoot_x(t))) done = true;
        else fail();
    }
    // the pad's values as the game reads them (each step of the game)
    void step(const double* v, double t) {
        if (kind == kNone || done || failed) {
            l1 = v[11] > 0.5, r1 = v[12] > 0.5, a = v[14] > 0.5;
            stick(v[5], v[6], t, false);
            return;
        }
        const bool nl = v[11] > 0.5, nr = v[12] > 0.5, na = v[14] > 0.5;
        if (nl && !l1) press(0, t);
        if (nr && !r1 && !done && !failed) press(1, t);
        if (na && !a && !done && !failed) press_a(t);
        l1 = nl, r1 = nr, a = na;
        stick(v[5], v[6], t, true);
        update(t);
    }
    void stick(double x, double y, double t, bool live) {
        if (x != sx || y != sy) {  // the native 0x3e9410
            sx = x, sy = y;
            if (std::sqrt(x * x + y * y) > 0.006) {
                if (state == 0 || state == 3) state = 1;
            } else if (state == 1 || state == 2) {
                state = 3;
            }
        }
        if (!live || (kind != kArrow && kind != kArrows)) {
            state = state == 1 ? 2 : state == 3 ? 0 : state;
            return;
        }
        if (state == 1) {  // 0x3b298c (b), 0x3b2804
            const int s = x < -0.7 ? kLeft : x > 0.7 ? kRight : y < -0.7 ? kUp : y > 0.7 ? kDown : kNoSide;
            if (s == arrow) {
                state = 2;
                if (kind == kArrows && --arrows_left > 0) arrow = arrow == kRight ? kLeft : kRight;
                else done = true;
            }
        } else if (state == 3) {
            state = 0;
        }
        (void)t;
    }
    void update(double t) {
        if (done || failed) return;
        if (kind == kTurns && frame_at(c.back(), t) >= kLv4) fail();
        if (kind == kBoth && !done && (frame_at(c[0], t) >= kLv4 || frame_at(c[1], t) >= kLv4)) fail();
        if ((kind == kArrow || kind == kArrows) && t > arrow_until) fail();
        if (kind == kShoot && t - since > 12) fail();
        if (kind == kPull) {
            for (int s = 0; s < 2; s++) {
                if (t - bar_press[s] > 1.501 && bars[s] > 0 && t - since > 1.501) bars[s] = std::max(0, bars[s] - 1);
            }
            if (bars[0] >= 100 && bars[1] >= 100) done = true;
            else if (t - since > 5.0 && (bars[0] == 0 || bars[1] == 0)) fail();
        }
        if (kind == kGroup) {
            if (group_shown < group_max && t >= group_next) {  // one more a second, at a place of six
                const float x = group_x[static_cast<std::size_t>((group_shown * 5 + group_max) % 6)];
                c.push_back(Circle{t, x < 568 ? 0 : 1, x, true, false, false, true, -1, next_id++});
                group_shown++;
                group_next = t + 1.0;
            }
            bool all = group_shown == group_max;
            for (Circle& k : c) {
                if (k.shown && !k.success && !k.failed && frame_at(k, t) >= kLast - 1) {  // its time-out (count - 2)
                    k.failed = true;
                    fail();
                }
                if (k.success && t - k.answered_at > 0.4) k.shown = false;
                all = all && k.success;
            }
            if (all) done = true;
        }
    }
    bool up() const { return kind != kNone && !done && !failed; }
#ifndef QTE_ON_BASE
    // what the port reads of it (game_events.cpp hud_taps / hud_qte: the same fields)
    TapSeen seen_taps(double t) const {
        TapSeen q;
        if (kind == kNone || kind == kArrow || kind == kArrows) return q;
        q.kind = kind;
        q.done = done;
        q.failed = failed;
        const bool live = !done && !failed;
        const auto circle = [&](const Circle& k, TapTarget& g) {
            g.due = true;
            g.id = k.id;
            g.frame = frame_at(k, t);
            g.open = kLv2;
            g.close = kLv4;
            g.x = k.x;
        };
        if (kind == kTurns && live) circle(c.back(), q.side[c.back().side]);
        if (kind == kBoth && live) {
            for (int s = 0; s < 2; s++) {
                if (c[static_cast<std::size_t>(s)].zone) circle(c[static_cast<std::size_t>(s)], q.side[s]);
            }
        }
        if (kind == kPull) {
            for (int s = 0; s < 2; s++) {
                q.side[s].due = live && bars[s] < 100;
                q.side[s].id = 100u + static_cast<std::uint32_t>(s);
            }
        }
        if (kind == kGroup) {
            bool blocked[2] = {false, false};
            for (const Circle& k : c) {
                if (!k.shown) continue;
                const int s = k.x < 568 ? 0 : 1;
                if (q.side[s].due) continue;
                if (k.success || k.failed) {
                    blocked[s] = true;
                    continue;
                }
                if (!live) continue;
                circle(k, q.side[s]);
                q.side[s].busy = blocked[s];
            }
        }
        if (kind == kShoot) {
            q.side[0].due = live;
            q.side[0].id = 7;
            q.shoot_in = shoot_blue(shoot_x(t));
        }
        return q;
    }
    QteSeen seen_arrow() const {
        if ((kind != kArrow && kind != kArrows) || done || failed) return QteSeen{};
        return QteSeen{kind == kArrow ? kQteSwipe : kQteSwipes, arrow};
    }
#endif
};

// ---- the player -------------------------------------------------------------------------------------------------------
struct Seg {
    double t0 = 0, len = 0.01;
    Vec3 from, to;
};

struct Player {
    float yaw = 0;                       // he faces this way (radians, left positive)
    std::vector<Seg> hand[2];
    double trig_until[2] = {-1, -1}, trig_from[2] = {-1, -1};
    double click_from = -1, click_until = -1;
    std::array<float, 2> stick{{0, 0}};
    double stick_until = -1;
    float grip = 1;                      // fists (a fight)
    static Vec3 rest(int h) { return Vec3{h == 0 ? -0.2f : 0.2f, 1.15f, -0.3f}; }
    Vec3 fwd() const { return quest::rotate(quest::yaw_quat(yaw), Vec3{0, 0, -1}); }
    Vec3 local(int h, double t) const {
        if (hand[h].empty()) return rest(h);
        const Seg* s = &hand[h].front();
        for (const Seg& g : hand[h]) {
            if (g.t0 <= t) s = &g;
        }
        if (t < s->t0) return s->from;
        const float u = static_cast<float>(std::min(1.0, (t - s->t0) / s->len));
        return s->from + (s->to - s->from) * u;
    }
    void move(int h, double t, Vec3 to, double len) { hand[h].push_back(Seg{t, len, local(h, t), to}); }
    // a jab toward where he looks: 0.28 m at 2.5 m/s, back slowly
    void jab(int h, double t) {
        const Vec3 r = rest(h);
        move(h, t, r + Vec3{0, 0.05f, -0.28f}, 0.11);
        move(h, t + 0.21, r, 0.5);
    }
    // a hand pulled back toward him: 0.25 m at 2 m/s, out again slowly
    void pull(int h, double t) {
        const Vec3 r = rest(h);
        move(h, t, r + Vec3{0, 0, 0.25f}, 0.125);
        move(h, t + 0.15, r, 0.45);
    }
    void sweep(int h, double t, Vec3 way, float metres, float speed) {
        const Vec3 at = local(h, t);
        move(h, t, at + way * metres, metres / speed);
    }
    void trigger(int h, double t) { trig_from[h] = t, trig_until[h] = t + 0.15; }
    void click(double t) { click_from = t, click_until = t + 0.3; }
    void push(double t, float x, float y) { stick = {{x, y}}, stick_until = t + 0.25; }
    void put(quest::FrameInfo& fi, double t) const {
        const quest::Quat turn = quest::yaw_quat(yaw);
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, turn};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true;
            fi.hand_grip[h].position = quest::rotate(turn, local(h, t));
            fi.hand_grip[h].orientation = turn;
            fi.hand_aim[h] = fi.hand_grip[h];
        }
        fi.controls.left_grip = fi.controls.right_grip = grip;
        fi.controls.left_trigger = t >= trig_from[0] && t < trig_until[0] ? 1.0f : 0.0f;
        fi.controls.right_trigger = t >= trig_from[1] && t < trig_until[1] ? 1.0f : 0.0f;
        fi.controls.right_click = t >= click_from && t < click_until;
        if (t < stick_until) fi.controls.right_x = stick[0], fi.controls.right_y = stick[1];
    }
};

// what he does when a circle comes up on a side, a bar, the arrow: by hand, by trigger, by the old controls (0.6.5's: the
// right stick's click held, the stick pushed)
enum How : int { kByHand = 0, kByTrigger = 1, kByOld = 2 };

struct Run {
    bool first = true, play = true, fight = true;
    int every = 2;                    // frames of the headset a step of the game
    How how = kByHand;
    double react[8] = {0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5};  // how long after a circle comes up he taps it (each in turn)
    double both_gap = 0.0;            // two circles: the second hand this much after the first
    bool gestures = true;
    bool wrong_hand = false;          // he taps with the other hand
};

struct Out {
    bool done = false;
    int fails = 0, wrong = 0, punches = 0, shots = 0, b_frames = 0, l1_outside = 0, r1_outside = 0, early = 0;
    double took = -1;
    int opened = 0, taken = 0, came = 0;
};

// One player against the game over `seconds`; `script` puts the widgets up (and again after a fail: the fight's Restart).
struct Session {
    Motion m;
    Player p;
    Game g;
    Run r;
    Out o;
    double now = 5000, t = 0;
    int f = 0;
    std::vector<double> plan;         // (the player's taps waiting: time, side)
    int seen_turn = -1;
    std::uint32_t seen_id[2] = {0, 0};
    int arrow_seen = kNoSide;
    int arrows_seen = 0;
    double bar_next[2] = {0, 0};
    bool shoot_tried = false;
    int nth = 0;

    explicit Session(const Run& run) : r(run) {
        MotionSettings s;
        s.gestures = run.gestures;
        m.configure(s);
    }
    // he answers what he sees
    void act() {
        const int hand_of[2] = {r.wrong_hand ? 1 : 0, r.wrong_hand ? 0 : 1};
        const auto tap = [&](int side, double at) {
            const int h = hand_of[side];
            if (r.how == kByHand) p.jab(h, at);
            else if (r.how == kByTrigger) p.trigger(h, at);
            else if (side == 1) p.click(at);  // 0.6.5: R1 was the right stick's click held 0.2 s; L1 was nothing
        };
        if (!g.up()) return;
        if (g.kind == kTurns || g.kind == kGroup || g.kind == kBoth) {
            for (const Circle& k : g.c) {
                if (!k.shown || k.success || k.failed) continue;
                if (seen_id[k.side] == k.id) continue;
                seen_id[k.side] = k.id;
                double at = t + r.react[nth++ % 8];
                if (g.kind == kBoth && k.side == 1) at += r.both_gap;
                tap(k.side, at);
            }
        } else if (g.kind == kPull) {
            for (int s = 0; s < 2; s++) {
                if (t >= bar_next[s] && g.bars[s] < 100) {
                    const double at = t + (s == 0 ? 0.05 : 0.30);
                    if (r.how == kByHand) p.pull(hand_of[s], at);
                    else if (r.how == kByTrigger) p.trigger(hand_of[s], at);
                    else if (s == 1) p.click(at);
                    bar_next[s] = at + (r.how == kByOld ? 0.7 : 0.6);
                }
            }
        } else if (g.kind == kShoot) {
            if (!shoot_tried && Game::shoot_blue(g.shoot_x(t)) && t - g.since > 0.5) {
                shoot_tried = true;
                if (r.how == kByHand || r.how == kByTrigger) p.trigger(1, t + 0.05);
            }
        } else if (g.kind == kArrow || g.kind == kArrows) {
            if (g.arrow != arrow_seen || (g.kind == kArrows && 10 - g.arrows_left != arrows_seen)) {
                arrow_seen = g.arrow;
                arrows_seen = 10 - g.arrows_left;
                const double at = t + 0.3;
                const Vec3 way = g.arrow == kUp ? Vec3{0, 1, 0} : g.arrow == kDown ? Vec3{0, -1, 0} : g.arrow == kRight ? Vec3{1, 0, 0} : Vec3{-1, 0, 0};
                if (r.how == kByOld) {
                    p.push(at, way.x, way.y);
                } else if (g.kind == kArrow) {
                    p.sweep(1, at, way, 0.40f, 2.2f);
                    p.move(1, at + 0.5, Player::rest(1), 1.2);
                } else {
                    p.sweep(1, at, way, g.arrow == kRight ? 0.35f : 0.35f, 2.0f);
                }
            }
        }
    }
    void frame() {
        t = f * static_cast<double>(kDt);
        act();
        quest::FrameInfo fi;
        p.put(fi, t);
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = in.pose_dt = kDt;
        in.play = r.play;
        in.combat = in.fighting = r.fight && r.play;
        in.camera_yaw_known = true;
        in.camera_yaw = 0;
        in.own_turn = in.move_by_head = r.first;
        in.anchor_yaw = p.yaw;
        in.own_minus_camera = r.first ? m.own_yaw() : 0.0f;
#ifndef QTE_ON_BASE
        in.taps = g.seen_taps(t);
        in.qte = g.seen_arrow();
#endif
        PadOut out;
        const bool up = g.up();
        const MotionEvents ev = m.update(in, out);
        if (up) {
            o.punches += ev.punched[0] + ev.punched[1];
            o.shots += ev.thwipped[0] + ev.thwipped[1] + ev.web_shot[0] + ev.web_shot[1];
            o.b_frames += out.value[16] > 0.5 ? 1 : 0;
#ifndef QTE_ON_BASE
            o.opened += ev.taps.opened[0] + ev.taps.opened[1];
            o.came += ev.taps.came;
            for (int s = 0; s < 2; s++) {  // a press before a circle's window (the game would fail it)
                if (ev.taps.pressed[s] && (g.kind == kTurns || g.kind == kBoth || g.kind == kGroup)) {
                    const TapTarget& tt = in.taps.side[s];
                    if (tt.frame >= 0 && tt.frame < kLv2) o.early++;
                }
            }
#endif
        } else {
            o.l1_outside += out.value[11] > 0.5 && g.kind == kNone ? 1 : 0;
        }
#ifndef QTE_ON_BASE
        o.taken += ev.taps.took[0] + ev.taps.took[1];  // (its thump: the game took the press, up to its last)
#endif
        if (f % r.every == 0) g.step(out.value, t);
        now += kDt;
        f++;
    }
};

// Plays the Electro boss chain of MainMission002 (BossElectricMan_Passive: 624 ShowQte 30 with six taps, then the up arrow
// (widget 27), ten swipes (33), both circles (31)); a fail restarts that phase as the fight's graph does. Done: every phase
// answered with no fail at all.
Out electro(const Run& run, double seconds, int* phase_out = nullptr) {
    Session s(run);
    int phase = 0;
    double next = 1.0;
    int fails = 0;
    double hide = -1;
    const int widgets[4] = {kTurns, kArrow, kArrows, kBoth};
    while (s.t < seconds && (phase < 4 || hide >= 0)) {
        if (s.g.kind == kNone && s.t >= next) {
            s.g.show(widgets[phase], s.t, widgets[phase] == kTurns ? 6 : 0);
            s.seen_id[0] = s.seen_id[1] = 0;
            s.arrow_seen = kNoSide;
            s.arrows_seen = 0;
        }
        s.frame();
        // (the widget stays up a moment after it is answered or failed, as the game's do for their last animation)
        if (s.g.kind != kNone && (s.g.done || s.g.failed)) {
            if (hide < 0) {
                hide = s.t + 0.5;
                if (s.g.done) phase++;
                else fails++;
                s.o.wrong += s.g.wrong;
            } else if (s.t >= hide) {
                s.g = Game{};
                next = s.t + 0.5;
                hide = -1;
            }
        }
    }
    s.o.done = phase == 4 && fails == 0;
    s.o.fails = fails;
    s.o.took = s.t;
    if (phase_out) *phase_out = phase;
    return s.o;
}

// One widget, once.
Out once(int widget, int n, const Run& run, double seconds = 14) {
    Session s(run);
    bool shown = false;
    while (s.t < seconds) {
        if (!shown && s.t >= 1.0) {
            s.g.show(widget, s.t, n);
            shown = true;
        }
        s.frame();
        if (shown && (s.g.done || s.g.failed)) break;
    }
    s.o.done = s.g.done;
    s.o.fails = s.g.failed ? 1 : 0;
    s.o.wrong = s.g.wrong;
    s.o.took = s.t;
    // after it: a second more of nothing (L1 must stay up)
    const Game was = s.g;
    s.g = Game{};
    for (int k = 0; k < 72; k++) s.frame();
    s.g = was;
    return s.o;
}

void say(bool ok, const char* what, const Out& o) {
    std::printf("%s %s: %s at %.2f s, fails %d, wrong presses %d, early %d, punches %d, web shots %d, B frames %d, L1 outside %d, "
                "windows felt %d, taken %d\n",
                ok ? "PASS" : "FAIL", what, o.done ? "done" : "NOT done", o.took, o.fails, o.wrong, o.early, o.punches, o.shots,
                o.b_frames, o.l1_outside, o.opened, o.taken);
    if (!ok) g_failed++;
}

}  // namespace

int main() {
#ifdef QTE_ON_BASE
    // 0.6.5: the same player with every control it had (hands, triggers, the right stick's click and pushes)
    bool any = false;
    for (const How how : {kByHand, kByTrigger, kByOld}) {
        Run r;
        r.how = how;
        int phase = 0;
        const Out o = electro(r, 120, &phase);
        std::printf("on 0.6.5 (%s): the Electro chain %s, %d phase(s) of 4 passed, %d fails in 120 s\n",
                    how == kByHand ? "hands" : how == kByTrigger ? "triggers" : "the stick's click and pushes",
                    o.done ? "FINISHED" : "not finished", phase, o.fails);
        any = any || o.done;
    }
    std::printf(any ? "qte_test (base): the chain can be finished\n" : "qte_test (base): the Electro chain cannot be finished\n");
    g_failed = any ? 0 : 1;
    return g_failed;
#else
    // ---- the whole Electro chain, every way he may play it
    {
        bool ok = true;
        Out worst;
        int runs = 0;
        for (const How how : {kByHand, kByTrigger})
            for (const bool first : {true, false})
                for (const bool play : {true, false})
                    for (const int every : {1, 2, 4})
                        for (const int pace : {0, 1, 2}) {
                            Run r;
                            r.how = how, r.first = first, r.play = play, r.every = every;
                            // a quick player (taps before the circles are ready: held), a steady one, a late one
                            const double quick[8] = {0.10, 0.15, 0.05, 0.20, 0.12, 0.08, 0.10, 0.10};
                            const double late[8] = {1.20, 1.10, 1.30, 0.90, 1.25, 1.00, 1.20, 1.20};
                            for (int i = 0; i < 8; i++) r.react[i] = pace == 0 ? quick[i] : pace == 1 ? 0.55 : late[i];
                            r.both_gap = pace == 0 ? 0.0 : pace == 1 ? 0.35 : 0.45;
                            const Out o = electro(r, 120);
                            runs++;
                            const bool good = o.done && o.wrong == 0 && o.early == 0 && o.punches == 0 && o.shots == 0 && o.b_frames == 0 &&
                                              o.l1_outside == 0 && o.taken == 8;
                            if (!good) {
                                std::printf("     how %d first %d play %d every %d pace %d: ", how, first, play, every, pace);
                                say(false, "the Electro chain", o);
                                g_failed--;
                            }
                            ok = ok && good;
                            if (o.took > worst.took) worst = o;
                        }
        char what[96];
        std::snprintf(what, sizeof what, "the Electro chain of MainMission002, %d ways (the slowest shown)", runs);
        say(ok, what, worst);
    }
    {  // the two circles, the second hand well after the first (more than the game's 500 ms): the port gives both together
        Run r;
        r.react[0] = 0.10, r.react[1] = 0.10;
        r.both_gap = 0.85;
        const Out o = once(kBoth, 0, r);
        say(o.done && o.early == 0, "both circles, the right hand 0.85 s after the left", o);
        r.how = kByTrigger;
        const Out t = once(kBoth, 0, r);
        say(t.done && t.early == 0, "both circles by the triggers, 0.85 s apart", t);
        Run one;  // one hand only: the other circle is missed (as the game wants)
        one.react[0] = 0.5, one.react[1] = 99;
        const Out u = once(kBoth, 0, one);
        say(!u.done && u.fails == 1 && u.early == 0, "both circles with one hand only: not done", u);
    }
    // ---- every kind of them, first and third person, by hand, by trigger and by the gestures off (triggers then)
    {
        struct Case {
            int widget, n;
            const char* what;
        };
        const Case cases[] = {{kTurns, 4, "taps in turn (widget 30, four)"}, {kTurns, 6, "taps in turn (widget 30, six)"},
                              {kBoth, 0, "both circles (widget 31)"},          {kPull, 0, "the pull bars (widget 25)"},
                              {kShoot, 0, "the shoot bar (widget 24)"},        {kGroup, 1, "the tap group (widget 15), one circle"},
                              {kGroup, 2, "the tap group, two circles"},       {kGroup, 3, "the tap group, three circles"},
                              {kGroup, 4, "the tap group, four circles"},      {kArrow, 0, "the swipe arrow (widget 27)"},
                              {kArrows, 0, "ten swipes (widget 33)"}};
        for (const Case& c : cases) {
            bool ok = true;
            Out worst;
            for (const How how : {kByHand, kByTrigger})
                for (const bool gestures : {true, false})
                    for (const bool first : {true, false})
                        for (const int every : {1, 2, 4})
                            for (const float yaw : {0.0f, 2.2f}) {
                                if (how == kByHand && !gestures) continue;
                                if (how == kByTrigger && (c.widget == kArrow || c.widget == kArrows)) continue;
                                Run r;
                                r.how = how, r.gestures = gestures, r.first = first, r.every = every;
                                Out o;
                                {
                                    Session s(r);
                                    s.p.yaw = yaw;
                                    bool shown = false;
                                    while (s.t < 20) {
                                        if (!shown && s.t >= 1.0) {
                                            s.g.show(c.widget, s.t, c.n);
                                            shown = true;
                                        }
                                        s.frame();
                                        if (shown && (s.g.done || s.g.failed)) break;
                                    }
                                    o = s.o;
                                    o.done = s.g.done;
                                    o.fails = s.g.failed ? 1 : 0;
                                    o.wrong = s.g.wrong;
                                    o.took = s.t;
                                }
                                const bool good = o.done && o.wrong == 0 && o.early == 0 && o.punches == 0 && o.shots == 0 && o.b_frames == 0;
                                if (!good) {
                                    std::printf("     how %d gestures %d first %d every %d yaw %.1f: ", how, gestures, first, every, yaw);
                                    say(false, c.what, o);
                                    g_failed--;
                                }
                                ok = ok && good;
                                if (o.took > worst.took) worst = o;
                            }
            say(ok, c.what, worst);
        }
    }
    // ---- what must not happen
    {
        Run r;  // the wrong hand: the other side's circle never gets a press (the game would give it to Sight / the Special)
        r.wrong_hand = true;
        const Out o = once(kTurns, 4, r);
        say(!o.done && o.wrong == 0 && o.early == 0, "taps in turn with the wrong hand: nothing pressed", o);
        Run g;
        g.react[0] = 0.10;  // a tap early: held until the window opens, never pressed before it
        const Out e = once(kTurns, 1, g);
        say(e.done && e.early == 0, "a tap before the circle is ready: held, then given", e);
        Run old;  // the 0.6.5 way (the right stick's click held): a right circle still answers it, no left one does
        old.how = kByOld;
        const Out k = once(kTurns, 2, old);
        say(!k.done && k.wrong == 0, "taps in turn by the right stick's click alone: the left circle is not answered", k);
    }
    {  // no widget at all for a minute of jabs, pulls and triggers in a fight: L1 never, R1 only by the stick's click
        int l1 = 0, r1 = 0, punches = 0;
        Motion m;
        m.configure(MotionSettings{});
        Player p;
        double now = 9000;
        for (int i = 0; i < 72 * 60; i++) {
            const double t = i * static_cast<double>(kDt);
            if (i % 50 == 0) p.jab(i / 50 % 2, t + 0.01);
            if (i % 170 == 0) p.trigger(i / 170 % 2, t + 0.01);
            quest::FrameInfo fi;
            p.put(fi, t);
            MotionInput in;
            in.fi = &fi;
            in.now = now;
            in.dt = in.pose_dt = kDt;
            in.play = true;
            in.combat = in.fighting = true;
            in.own_turn = in.move_by_head = true;
            in.camera_yaw_known = true;
            PadOut out;
            const MotionEvents ev = m.update(in, out);
            l1 += out.value[11] > 0.5;
            r1 += out.value[12] > 0.5;
            punches += ev.punched[0] + ev.punched[1];
            now += kDt;
        }
        const bool ok = l1 == 0 && r1 == 0 && punches > 50;
        std::printf("%s no circle up, a minute of jabs and triggers in a fight: L1 %d frames, R1 %d, punches %d (as ever)\n",
                    ok ? "PASS" : "FAIL", l1, r1, punches);
        if (!ok) g_failed++;
    }
    std::printf(g_failed == 0 ? "qte_test: all cases hold\n" : "qte_test: %d case(s) failed\n", g_failed);
    return g_failed == 0 ? 0 : 1;
#endif
}
