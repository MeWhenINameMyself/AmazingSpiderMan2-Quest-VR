// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.6: what the game waits for from its pad outside its quick-time events (vr/pad_asks.h), played through the
// port's input path on the PC: the car chase of MainMission001 (four cars, then the enemy's: LandOnCarA..D), a boss's target,
// SideMission030's van, someone who falls (RandomQuest_CityFire, SideMission017, 029, 040), the cards that wait for A, the
// quest's skill button, the photo mode, the mail, the quick items. The game's side is written
// out from its code (notes: session 38, cov38 report; file addresses there): its pad reads codes 1 L2, 2 R2, 9 the D-pad's
// left, 11 L1, 12 R1, 14 A, 16 B by their edges (0x3e7438, 0x3b32e8, 0x3d328c, 0x3c5d08).
// Build and run: python -I tools/test_pad_asks.py. Exit 0 when every case holds.
// -DPAD_ON_BASE builds it against the tree before this work (no vr/pad_asks.h: the port is not told what is up): the chase, the
// photo, the skill button and the cards must fail there.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <map>
#include <vector>

#include "vr/motion.h"
#ifndef PAD_ON_BASE
#include "vr/pad_asks.h"
#endif

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

namespace {

int g_failed = 0;
void say(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_failed++;
}

// What the game has up (its side, as it is), and the pad's edges as it takes them.
struct Game {
    bool card = false, photo = false, photo_wanted = false, skill = false, chase = false, boss = false, items = false, mail = false;
    bool falling = false, finisher = false;  // the quest's gift of the web to a moving point; HUD button 3 or the finisher's shown
    bool button3 = false;
    std::uint32_t line = 0;                  // a dialog's line
    Vec3 way;                                // from his hands to the point (tracking; zero: not told)
    int point = 0, side = 0;  // +0x248 == 2: a car; +0x24a: 1 the left half (L1), 2 the right (R1)
    double v[22] = {};
    int l1 = 0, r1 = 0, r2 = 0, a = 0, b = 0, left = 0, l2 = 0, both = 0;  // down edges
    std::function<void(int code)> down;
    void step(const double* now) {
        const auto edge = [&](int code, int& n) {
            if (now[code] > 0.5 && !(v[code] > 0.5)) {
                n++;
                if (down) down(code);
            }
        };
        if (now[11] > 0.5 && now[12] > 0.5) both++;
        edge(11, l1), edge(12, r1), edge(2, r2), edge(14, a), edge(16, b), edge(9, left), edge(1, l2);
        std::copy(now, now + 22, v);
    }
};

struct Way {
    bool first = true;
    int style = 0;     // 0 Physics, 1 the game's own
    int every = 2;     // frames of the headset a step of the game
    bool gestures = true;
};

struct Session {
    Motion m;
    Game g;
    Way w;
    quest::Controls c;
    bool air = false, fight = false, menus = false, pointer = false;
    bool climb[2] = {false, false};  // (phot43) a hand that holds a wall (climb_physics.h)
    double now = 5000;
    int f = 0;
    MotionEvents last;
    int took = 0, shots = 0, punches = 0, flips = 0;
    double max_l2 = 0, max_r2 = 0, v5 = 0, v6 = 0, v3 = 0, v4 = 0;
    explicit Session(const Way& way) : w(way) {
        MotionSettings s;
        s.gestures = way.gestures;
        s.swing_style = way.style;
        m.configure(s);
        run(0.5);
    }
    void frame() {
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, quest::yaw_quat(0)};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true;
            fi.hand_grip[h].position = Vec3{h == 0 ? -0.2f : 0.2f, 1.25f, -0.35f};
            fi.hand_grip[h].orientation = quest::yaw_quat(0);
            fi.hand_aim[h] = fi.hand_grip[h];
        }
        fi.controls = c;
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = in.pose_dt = 1.0f / 72.0f;
        in.play = !menus;
        in.menus = menus;
        in.pointer_trigger = pointer;
        in.in_air = air;
        in.combat = in.fighting = fight;
        in.climb_hand[0] = climb[0], in.climb_hand[1] = climb[1];
        in.climbing = climb[0] || climb[1];
        in.camera_yaw_known = true;
        in.own_turn = in.move_by_head = w.first;
        in.own_minus_camera = w.first ? m.own_yaw() : 0.0f;
        in.a_prompt = g.button3 || g.finisher;
        in.finisher_prompt = g.finisher;
#ifndef PAD_ON_BASE
        in.asks.falling = g.falling;
        in.point_way[0] = in.point_way[1] = g.way;
        in.asks.card = g.card;
        in.asks.card_id = g.line;
        in.asks.photo = g.photo;
        in.asks.photo_wanted = g.photo_wanted;
        in.asks.skill = g.skill;
        in.asks.chase = g.chase;
        in.asks.boss_target = g.boss;
        in.asks.boss_fight = g.boss ? 1 : 0;  // (1.0.1: Electro's; Aleksei's, through a whole fight, is tests/boss_test.cpp's)
        in.asks.items = g.items;
        in.asks.point = g.point == 2 ? kPointCar : g.point == 11 ? kPointStill : kPointNone;  // (1.0.1: 11 a helicopter's "Sight")
        in.asks.point_left = g.point == 2 && g.side == 1;
        in.mail = g.mail;
#endif
        PadOut out;
        last = m.update(in, out);
#ifndef PAD_ON_BASE
        took += last.point_taken[0] || last.point_taken[1];
#endif
        shots += last.web_shot[0] + last.web_shot[1] + last.thwipped[0] + last.thwipped[1];
        punches += last.punched[0] + last.punched[1];
        flips += last.flip != 0;
        max_l2 = std::max(max_l2, out.value[1]);
        max_r2 = std::max(max_r2, out.value[2]);
        v3 = out.value[3], v4 = out.value[4], v5 = out.value[5], v6 = out.value[6];
        if (f % w.every == 0) g.step(out.value);
        now += 1.0 / 72.0;
        f++;
    }
    void run(double seconds) {
        for (int k = 0; k < static_cast<int>(seconds * 72 + 0.5); k++) frame();
    }
    void clear() {
        g.l1 = g.r1 = g.r2 = g.a = g.b = g.left = g.l2 = g.both = took = shots = punches = flips = 0;
        max_l2 = max_r2 = 0;
    }
    void press(bool quest::Controls::*b, double seconds = 0.15) {
        c.*b = true;
        run(seconds);
        c.*b = false;
        run(0.15);
    }
    void trigger(int h, double seconds = 0.15) {
        (h == 0 ? c.left_trigger : c.right_trigger) = 1.0f;
        run(seconds);
        (h == 0 ? c.left_trigger : c.right_trigger) = 0.0f;
        run(0.15);
    }
    // (phot43) a trigger pulled as a real one is: a frame at each value of `way` (0.4, 0.7: one frame between 0.3 and 0.55 on
    // its way, as most real pulls show at 33 to 72 frames a second), then held full, then let go the same way back
    void ramp(int h, std::initializer_list<float> way, double held = 0.2) {
        float& t = h == 0 ? c.left_trigger : c.right_trigger;
        for (const float v : way) t = v, frame();
        t = 1.0f;
        run(held);
        for (const float v : {0.7f, 0.4f}) t = v, frame();
        t = 0.0f;
        run(0.15);
    }
};

// ---- the chase --------------------------------------------------------------------------------------------------------
// The quest's graph: a car comes into reach (the point up: a side of the screen), he presses, flies 1.1 s (state 23), stands on
// it (24): LandOnCarA; then the next, B, C, D and the enemy's. A car is in reach for 4 s, then it has gone by: on the street,
// failed. `how`: 0 the left hand's trigger, 1 the right's, 2 the hand on its side, 3 the other one, 4 A, 5 the right stick's
// click, 6 a pull a little before the car is in reach.
struct Chase {
    int landed = 0, wrong = 0, swings = 0;
    bool failed = false;
};
Chase chase(const Way& way, int how, const int (&sides)[5]) {
    Session s(way);
    Chase r;
    s.g.chase = true;
    bool flew = false;
    s.g.down = [&](int code) {
        if (code == 2) r.swings++;  // (R2: the game's HUD button 11, with no test of whether it is shown: 0x3b2628)
        if (code != 11 && code != 12) return;
        if (s.g.point == 2 && code == (s.g.side == 1 ? 11 : 12)) flew = true;
        else r.wrong++;
    };
    s.run(1.0);
    for (int car = 0; car < 5; car++) {
        const int side = sides[car];
        const auto act = [&] {
            if (how <= 3) s.trigger(how == 0 ? 0 : how == 1 ? 1 : how == 2 ? (side == 1 ? 0 : 1) : (side == 1 ? 1 : 0));
            else if (how == 4) s.press(&quest::Controls::a);
            else s.press(&quest::Controls::right_click, 0.35);
        };
        flew = false;
        if (how == 6) {  // he is early: the pull, then the car 0.2 s later
            s.c.right_trigger = 1.0f;
            s.run(0.2);
            s.g.point = 2, s.g.side = side;
            // (1.0.1: out of reach as he flies, as the game has it: 0.1 s in a player's log)
            for (int k = 0; k < 29 && !flew; k++) {
                if (k == 14) s.c.right_trigger = 0.0f;
                s.frame();
            }
            if (flew) s.g.point = 0, s.g.side = 0;
            s.c.right_trigger = 0.0f;
            s.run(0.2);
        } else {
            s.g.point = 2, s.g.side = side;
            s.run(0.5);
            for (int k = 0; k < 6 && !flew; k++) act();  // (4 s: some six tries)
        }
        s.g.point = 0, s.g.side = 0;
        if (!flew) {
            r.failed = true;
            return r;
        }
        s.run(1.1);
        r.landed++;
        s.run(0.8);
    }
    return r;
}

// 1.0.1 the chase as two players met it (their logs): a car is in reach for 2 s, the game takes no press in its first `deaf`
// seconds, then the next car comes 1 s after he flew. One pull a car. `how`: 0 an open hand's, 1 a fist's real pull (a frame
// between 0.3 and 0.55), 2 a pull a second before the car is in reach (as he flies), 3 A, 4 one long held pull.
struct Hard {
    int landed = 0, wrong = 0, takes = 0;
};
Hard hard_chase(const Way& way, int how, double deaf, bool idle = false) {
    Session s(way);
    Hard r;
    s.g.chase = true;
    bool flew = false;
    double since = 0;
    s.g.down = [&](int code) {
        if (code != 11 && code != 12) return;
        if (s.g.point != 2) r.wrong++;
        else if (code == (s.g.side == 1 ? 11 : 12) && s.now - since >= deaf) flew = true;
    };
    s.run(0.6);
    for (int car = 0; car < 5; car++) {
        if (how == 1) s.c.right_grip = 1.0f;
        const auto pull = [&] {
            if (idle) return;
            if (how == 1) s.ramp(1, {0.4f, 0.7f});
            else if (how == 3) s.press(&quest::Controls::a);
            else if (how == 4) s.trigger(1, 1.5);
            else s.trigger(car & 1);
        };
        if (how == 2) pull();
        s.run(how == 2 ? 0.7 : 1.0);
        flew = false;
        s.g.point = 2, s.g.side = 1 + (car * 7 + 1) % 3 % 2, since = s.now;
        s.took = 0;
        if (how != 2) {
            s.run(0.1);
            const double from = s.now;
            s.c.left_trigger = s.c.right_trigger = 0.0f;
            // (he flies the moment the game takes it: the car is out of reach then)
            const auto was = s.g.down;
            s.g.down = [&](int code) {
                was(code);
                if (flew) s.g.point = 0, s.g.side = 0;
            };
            pull();
            while (!flew && s.now - from < 1.9) s.run(1.0 / 72);
            s.g.down = was;
        } else {
            const double from = s.now;
            while (!flew && s.now - from < 2.0) s.run(1.0 / 72);
        }
        s.g.point = 0, s.g.side = 0;
        r.takes += s.took;
        if (!flew) return r;
        r.landed++;
    }
    s.run(3.0);  // (nothing is pressed on after the last)
    return r;
}

#ifndef PAD_ON_BASE
// ---- the reader -------------------------------------------------------------------------------------------------------
struct Mem {
    std::map<std::uint32_t, std::uint8_t> b;
    void w(std::uint32_t at, std::uint32_t v) {
        for (int i = 0; i < 4; i++) b[at + static_cast<std::uint32_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
    }
    PadAsks read() const {
        return read_pad_asks(
            [&](std::uint32_t at, std::uint32_t& v) {
                v = 0;
                for (int i = 3; i >= 0; i--) {
                    const auto it = b.find(at + static_cast<std::uint32_t>(i));
                    if (it == b.end()) return false;
                    v = v << 8 | it->second;
                }
                return true;
            },
            [&](std::uint32_t at, std::uint8_t& v) {
                const auto it = b.find(at);
                if (it == b.end()) return false;
                v = it->second;
                return true;
            },
            0x1000000);
    }
};
constexpr std::uint32_t kBias = 0x1000000, kMgr = 0x40000000, kList = 0x40001000, kPlayer = 0x41000000, kPad = 0x42000000,
                        kQuests = 0x43000000, kTutorial = 0x44000000;
std::uint32_t widget(Mem& m, int i, bool shown) {
    const std::uint32_t at = 0x50000000u + static_cast<std::uint32_t>(i) * 0x1000u;
    m.w(kList + static_cast<std::uint32_t>(i) * 4u, at);
    m.b[at + 0x2c] = shown;
    return at;
}
// a HUD button of the game's (its state manager's list): shown and enabled, or neither
std::uint32_t hud_button(Mem& m, int i, bool up) {
    const std::uint32_t mgr = 0x46000000, state = 0x46001000, hud = 0x46002000, list = 0x46003000;
    m.w(0x134edb8 + kBias, mgr), m.w(mgr + 0x64, 2), m.w(mgr + (2 + 0xc) * 4, state), m.w(state + 0x24, hud), m.w(hud + 0xc, list);
    const std::uint32_t at = 0x46010000u + static_cast<std::uint32_t>(i) * 0x100u;
    m.w(list + static_cast<std::uint32_t>(i) * 4u, at);
    m.b[at + 0x10] = up, m.b[at + 0x11] = up;
    return at;
}
Mem game(bool) {
    Mem m;
    m.w(0x134fa98 + kBias, kMgr), m.w(kMgr, kList);
    m.w(0x134f4b0 + kBias, kPlayer), m.w(0x1350bb8 + kBias, kPad), m.w(0x134fa94 + kBias, kQuests), m.w(0x134fa7c + kBias, kTutorial);
    for (int i = 0; i < 70; i++) m.w(kList + static_cast<std::uint32_t>(i) * 4u, 0);
    m.b[kPlayer + 0x498] = 0, m.b[kPlayer + 0x3f6] = 0, m.w(kPlayer + 0x48c, 0xffffffffu);
    m.w(kQuests + 0x78, 0), m.w(kQuests + 0x15c, 0), m.w(kQuests + 0x158, 0);
    m.w(kPad + 0x248, 0), m.b[kPad + 0x71e] = 0, m.b[0x1350631 + kBias] = 0;
    m.b[kTutorial + 8] = 0, m.w(kTutorial + 0xc, 0);
    return m;
}
bool none(const PadAsks& a) {
    return !a.card && !a.photo && !a.photo_wanted && !a.skill && !a.chase && !a.boss_target && !a.items && !a.falling && !a.at_known && a.point == kPointNone && !a.point_left;
}
void reader() {
    say(none(Mem{}.read()), "the reader: no game there, nothing asked");
    say(none(game(true).read()), "the reader: nothing up, nothing asked");
    {
        Mem m = game(true);
        widget(m, 1, false);
        bool ok = none(m.read());
        const std::uint32_t tips = widget(m, 1, true);
        m.w(tips + 0x38, 0x60001000), m.b[tips + 0x68] = 0;
        ok = ok && m.read().card && m.read().card_id == 0x60001000 && !m.read().dialog;
        m.b[tips + 0x68] = 1;
        ok = ok && m.read().card && m.read().dialog;
        Mem n = game(true);
        const std::uint32_t w = widget(n, 55, true);
        n.w(w + 0x34, 0), n.w(w + 0x38, 0x60000000), n.b[0x60000010] = 1, n.b[0x60000011] = 0;
        ok = ok && none(n.read());
        n.b[0x60000011] = 1;
        ok = ok && n.read().card;
        Mem e = game(true);
        const std::uint32_t v = widget(e, 53, true);
        e.w(v + 0x78, 0x60000000), e.b[0x60000010] = 1, e.b[0x60000011] = 1;
        ok = ok && e.read().card;
        e.b[v + 0x2c] = 0;
        ok = ok && none(e.read());
        say(ok, "the reader: Tips (widget 1), the cards with a button (55), the evidence (53), each only while it is up");
        // the shoot bar (24) is the QTE work's alone: not read a second time here
        Mem q = game(true);
        const std::uint32_t s = widget(q, 24, true);
        q.w(s + 0x114, 0x60000000), q.b[0x60000010] = 1, q.b[0x60000011] = 1;
        say(none(q.read()), "the reader: the shoot bar (widget 24) is left to qte.h");
    }
    {
        Mem m = game(true);
        m.b[kPlayer + 0x3f6] = 1;
        bool ok = !m.read().chase;  // (the byte alone: a chase that was left)
        m.w(kQuests + 0x78, 1), m.w(kQuests + 0x15c, 1064);
        ok = ok && m.read().chase;
        // 1.0.1: the byte a failed chase left, in a fight whose quest takes the jump away (248, 156: not the blows): no chase
        // (up to 1.0.0 it was, and no trigger was a web in that fight)
        bool fights = true;
        for (const std::uint32_t taken : {248u, 249u, 156u, 152u, 8u, 1024u, 96u, 536u}) {
            m.w(kQuests + 0x15c, taken);
            fights = fights && !m.read().chase;
        }
        say(fights, "1.0.1 the reader: the byte of a chase that was lost is no chase in a fight (its quest's 248), nor elsewhere");
        m.w(kQuests + 0x15c, 1064);
        m.w(kPad + 0x248, 2u | 1u << 16);
        ok = ok && m.read().point == kPointCar && m.read().point_left;
        m.w(kPad + 0x248, 2u | 2u << 16);
        ok = ok && m.read().point == kPointCar && !m.read().point_left;
        m.b[0x1350631 + kBias] = 1;
        ok = ok && m.read().boss_target;
        Mem n = game(true);
        n.w(kQuests + 0x78, 1), n.w(kQuests + 0x158, 0x40);
        // 1.0.1 (item 60): the gift alone is no fall (every log has it set the whole run): the game's sign for one is HUD button 3
        // up (the state manager's list) for the point it has found (his +0x3e4); another A button (2, Survey) is none
        bool fall = none(n.read());
        hud_button(n, 2, true);
        fall = fall && none(n.read());
        n.w(kPlayer + 0x3e4, 77);
        fall = fall && none(n.read());
        const std::uint32_t b3 = hud_button(n, 3, true);
        fall = fall && n.read().falling;  // (whose button it is cannot be read: as it says)
        // ... the point 77 in the game's map, its entity the button's object (world_told.h fall_point)
        const std::uint32_t at77 = 0x7a000000, faller = at77 + 0x900;
        n.w(0x134f9f4 + kBias, at77), n.w(at77, at77 + 0x100), n.w(at77 + 0x100 + minimap::kMapRoot, at77 + 0x200);
        n.w(at77 + 0x200 + minimap::kNodeLeft, 0), n.w(at77 + 0x200 + minimap::kNodeRight, 0);
        n.w(at77 + 0x200 + minimap::kNodeKey, 77), n.w(at77 + 0x200 + minimap::kNodeValue, at77 + 0x300), n.w(at77 + 0x300 + 0x44, faller);
        n.w(kPlayer + 0x30c, 8), n.w(kPlayer + 0x4cc, faller);
        fall = fall && n.read().falling && !n.read().chase;
        n.w(kPlayer + 0x4cc, faller + 0x40);  // (a car to lift beside that point: its trigger is a web)
        fall = fall && none(n.read());
        n.w(kPlayer + 0x4cc, faller);
        n.w(kPlayer + 0x3e4, 0xffffffffu);
        fall = fall && none(n.read());
        n.w(kPlayer + 0x3e4, 77), n.b[b3 + 0x11] = 0;
        fall = fall && none(n.read());
        n.b[b3 + 0x11] = 1;
        fall = fall && n.read().falling;
        say(fall, "1.0.1 the reader: someone falls while the game's own sign for it is up (HUD button 3, a point found), not by the gift alone");
        n.w(kQuests + 0x158, 24);
        ok = ok && none(n.read());
        say(ok, "the reader: the chase (the player's byte and the quest's jump taken away), a car's side, a boss's target");
    }
    {  // the point's place: its id in the map of points (two nodes), its object's +0x20
        Mem m = game(true);
        const std::uint32_t holder = 0x45000000, map = 0x45001000, root = 0x45002000, right = 0x45003000, object = 0x45004000;
        m.w(kPad + 0x248, 2u | 2u << 16), m.w(kPlayer + 0x3e4, 77);
        m.w(0x134f9f4 + kBias, holder), m.w(holder, map);
        m.w(map + minimap::kMapRoot, root);
        m.w(root + minimap::kNodeKey, 50), m.w(root + minimap::kNodeLeft, 0), m.w(root + minimap::kNodeRight, right);
        m.w(right + minimap::kNodeKey, 77), m.w(right + minimap::kNodeLeft, 0), m.w(right + minimap::kNodeRight, 0);
        m.w(right + minimap::kNodeValue, object);
        const float place[3] = {1200.5f, -340.0f, 88.0f};
        for (int i = 0; i < 3; i++) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &place[i], 4);
            m.w(object + 0x20 + 4u * static_cast<std::uint32_t>(i), bits);
        }
        const PadAsks a = m.read();
        bool ok = a.at_known && a.at[0] == place[0] && a.at[1] == place[1] && a.at[2] == place[2];
        m.w(kPad + 0x248, 11);  // (1.0.1 item 48: a helicopter's "Sight", a still point, has its place read the same way)
        const PadAsks still = m.read();
        ok = ok && still.point == kPointStill && !still.point_left && still.at_known && still.at[0] == place[0] && still.at[2] == place[2];
        m.w(kPad + 0x248, 2u | 2u << 16);
        m.w(kPlayer + 0x3e4, 78);
        ok = ok && !m.read().at_known;
        m.w(kPlayer + 0x3e4, 0xffffffffu);
        ok = ok && !m.read().at_known;
        say(ok, "the reader: where the point is, from the game's map of points; not known for an id that is not there");
    }
    {
        Mem m = game(true);
        m.b[kPlayer + 0x498] = 1;
        bool ok = m.read().photo;
        Mem n = game(true);
        widget(n, 47, true);
        ok = ok && none(n.read());
        n.w(kPlayer + 0x48c, 1234);
        ok = ok && n.read().photo_wanted;
        Mem s = game(true);
        const std::uint32_t w = widget(s, 37, true);
        s.w(w + 0x30, 0);
        ok = ok && none(s.read());
        s.w(w + 0x30, 0x60000000);
        ok = ok && s.read().skill;
        Mem i = game(true);
        widget(i, 65, true);
        ok = ok && none(i.read());
        i.b[kPad + 0x71e] = 1;
        ok = ok && i.read().items;
        say(ok, "the reader: the photo mode, a photo wanted, the quest's skill button, a quick item (L2 held)");
    }
}

// The hold flag over a card: the frames of the owner's log (a card; he plays on at 79.653; the flag up again at 79.849, he is
// falling; down; the next card): the next card must be a hold again.
void hold() {
    HoldTrust t;
    bool ok = true;
    for (int i = 0; i < 100; i++) ok = ok && t.step(true, i == 0);  // the first frame may have moved him
    say(!ok, "the hold flag: the frame that raises it, moving, is no hold");
    ok = true;
    HoldTrust u;
    u.step(true, true);
    for (int i = 0; i < 100; i++) ok = ok && u.step(true, false);
    say(ok, "the hold flag: ... and every still frame after it is");
    for (int i = 0; i < 14; i++) u.step(true, true);
    ok = !u.step(true, false);
    u.step(false, true);
    ok = ok && u.step(true, false);
    say(ok, "the hold flag: up while he falls it says nothing until it has been down; the next card holds again");
}
#endif

// ---- (phot43: revt43's P3) the photo mode's shutter and a real pull -----------------------------------------------------------
// Either trigger is the shutter (0.6.6). A real pull shows a frame or more between 0.3 and 0.55 on its way; a fist's trigger is
// spent there (it is nothing outside the photo mode), and up to 0.6.6 the shutter wanted it unspent at 0.55: a fist's real pull
// took no picture (nor ended the tutorial's photo steps, tutorial_test.cpp). In first person and third, both styles, both hands.
int photo_runs_shown = 0;
void photo_said(const Session& s, const char* what) {
    if (photo_runs_shown++ < 6) {
        std::printf("  %s: A %d, R2 %d, B %d, L1 %d, R1 %d, webs %d, punches %d, flips %d\n", what, s.g.a, s.g.r2, s.g.b, s.g.l1,
                    s.g.r1, s.shots, s.punches, s.flips);
    }
}
void photo_pulls(bool first) {
    char what[300];
    const char* v = first ? "first person" : "third person";
    // the photo mode up: a real pull (quick: one frame at 0.4; slow: five between 0.3 and 0.55), a fist's or an open hand's:
    // the shutter, once (A), nothing else
    for (const bool fist : {false, true}) {
        int runs = 0, ok = 0;
        photo_runs_shown = 0;
        for (const int style : {0, 1})
            for (const int every : {1, 2, 4})
                for (int h = 0; h < 2; h++)
                    for (const bool slow : {false, true}) {
                        Session s(Way{first, style, every, true});
                        s.g.photo = true;
                        (h == 0 ? s.c.left_grip : s.c.right_grip) = fist ? 1.0f : 0.0f;
                        s.run(0.5), s.clear();
                        if (slow) s.ramp(h, {0.32f, 0.38f, 0.45f, 0.5f, 0.54f, 0.6f, 0.8f});
                        else s.ramp(h, {0.4f, 0.7f});
                        s.run(0.3);
                        runs++;
                        if (s.g.a == 1 && s.g.r2 + s.g.b + s.g.l1 + s.g.r1 + s.shots + s.punches + s.flips == 0) {
                            ok++;
                        } else {
                            std::snprintf(what, sizeof what, "%s, style %d, a game step every %d, the %s hand, %s pull", v, style, every,
                                          h == 0 ? "left" : "right", slow ? "a slow" : "a quick");
                            photo_said(s, what);
                        }
                    }
        std::snprintf(what, sizeof what, "the photo mode, %s, %s's real pull (a frame or more between 0.3 and 0.55), either hand, "
                      "both styles: the shutter once (A), nothing else: %d of %d", v, fist ? "a fist" : "an open hand", ok, runs);
        say(ok == runs, what);
    }
    // a trigger held as the photo mode comes (his web or R2, a fist's, one half pulled) is no picture, not even pulled on to the
    // full; let go and pulled again (a real pull) it is
    {
        int runs = 0, ok = 0;
        photo_runs_shown = 0;
        for (const int style : {0, 1})
            for (const bool fist : {false, true})
                for (const float held : {0.4f, 1.0f}) {
                    Session s(Way{first, style, 2, true});
                    s.c.right_grip = fist ? 1.0f : 0.0f;
                    s.run(0.3);
                    s.c.right_trigger = held;
                    s.run(0.5), s.clear();
                    s.g.photo = true;
                    s.run(0.6);
                    s.c.right_trigger = 1.0f;
                    s.run(0.4);
                    const int a_held = s.g.a, webs_held = s.shots;
                    s.c.right_trigger = 0.0f;
                    s.run(0.3);
                    s.ramp(1, {0.4f, 0.7f});
                    s.run(0.3);
                    runs++;
                    if (a_held == 0 && webs_held == 0 && s.g.a == 1 && s.shots == 0 && s.g.b == 0) {
                        ok++;
                    } else {
                        std::snprintf(what, sizeof what, "%s, style %d, %s's trigger held at %.1f as it came: A %d while held, then",
                                      v, style, fist ? "a fist" : "an open hand", held, a_held);
                        photo_said(s, what);
                    }
                }
        std::snprintf(what, sizeof what, "the photo mode, %s: a trigger held as it comes (an open hand's or a fist's, half or full, "
                      "both styles) is no picture, not even pulled on; let go and pulled again it is: %d of %d", v, ok, runs);
        say(ok == runs, what);
    }
    // with no photo mode up the same real pull is what it always was, never A: a fist's nothing (no web, no swing, no B); an
    // open hand's its web (Physics) or R2 (the game's style)
    for (const int style : {0, 1})
        for (const bool fist : {false, true}) {
            Session s(Way{first, style, 2, true});
            s.c.right_grip = fist ? 1.0f : 0.0f;
            s.run(0.5), s.clear();
            s.ramp(1, {0.4f, 0.7f});
            s.run(0.3);
            std::snprintf(what, sizeof what, "no photo mode, %s, %s, %s's real pull: %s, never A (A %d, R2 %d, B %d, webs %d)", v,
                          style == 0 ? "Physics" : "the game's style", fist ? "a fist" : "an open hand",
                          fist ? "nothing" : style == 0 ? "its web" : "R2", s.g.a, s.g.r2, s.g.b, s.shots);
            say(s.g.a == 0 && s.g.b == 0 &&
                    (fist ? s.shots == 0 && s.g.r2 == 0 : style == 0 ? s.shots == 1 && s.g.r2 == 0 : s.shots == 0 && s.g.r2 == 1),
                what);
        }
    // in a fight (no photo mode): a fist's real pull nothing; an open hand's B (its web shot, a thwip), once; never A
    for (const int style : {0, 1})
        for (const bool fist : {false, true}) {
            Session s(Way{first, style, 2, true});
            s.fight = true;
            s.c.right_grip = fist ? 1.0f : 0.0f;
            s.run(0.5), s.clear();
            s.ramp(1, {0.4f, 0.7f});
            s.run(0.3);
            std::snprintf(what, sizeof what, "a fight, %s, %s, %s's real pull: %s, never A (A %d, B %d, R2 %d, webs %d)", v,
                          style == 0 ? "Physics" : "the game's style", fist ? "a fist" : "an open hand",
                          fist ? "nothing" : "B and its thwip", s.g.a, s.g.b, s.g.r2, s.shots);
            say(s.g.a == 0 && s.g.r2 == 0 && s.g.b == (fist ? 0 : 1) && s.shots == (fist ? 0 : 1), what);
        }
    // a hand that holds a wall: its trigger is nothing, outside the photo mode and in it (as ever); the free hand's real pull,
    // a fist's or an open hand's, is the shutter
    for (const int style : {0, 1}) {
        Session s(Way{first, style, 2, true});
        s.climb[1] = true, s.c.right_grip = 1.0f;
        s.run(0.5), s.clear();
        s.ramp(1, {0.4f, 0.7f});
        s.run(0.3);
        const int wall = s.g.a + s.g.r2 + s.g.b + s.shots;
        s.g.photo = true;
        s.run(0.5), s.clear();
        s.ramp(1, {0.4f, 0.7f});
        s.run(0.3);
        const int wall_photo = s.g.a + s.g.r2 + s.g.b + s.shots;
        s.c.left_grip = 1.0f;
        s.run(0.3), s.clear();
        s.ramp(0, {0.4f, 0.7f});
        s.run(0.3);
        const int free_fist = s.g.a, fist_other = s.g.r2 + s.g.b + s.shots;
        s.c.left_grip = 0.0f;
        s.run(0.3), s.clear();
        s.ramp(0, {0.4f, 0.7f});
        s.run(0.3);
        std::snprintf(what, sizeof what, "climbing, %s, %s: the wall hand's real pull nothing (%d presses, in the photo mode %d); "
                      "the free hand's the shutter, a fist's (A %d) and an open hand's (A %d), nothing else (%d)", v,
                      style == 0 ? "Physics" : "the game's style", wall, wall_photo, free_fist, s.g.a,
                      fist_other + s.g.r2 + s.g.b + s.shots);
        say(wall == 0 && wall_photo == 0 && free_fist == 1 && s.g.a == 1 && fist_other + s.g.r2 + s.g.b + s.shots == 0, what);
    }
}

bool player_cases() {
    const int before = g_failed;
    char what[200];
    // ---- the chase, every way, every side
    {
        const int sides[4][5] = {{1, 2, 1, 2, 1}, {2, 2, 2, 2, 2}, {1, 1, 1, 1, 1}, {2, 1, 1, 2, 2}};
        const char* names[7] = {"the left trigger", "the right trigger", "the hand on its side", "the other hand", "A",
                                "the right stick's click", "a pull 0.2 s early"};
        for (int how = 0; how < 7; how++) {
            int runs = 0, done = 0, wrong = 0, swings = 0, least = 5;
            for (const auto& sd : sides)
                for (const bool first : {true, false})
                    for (const int style : {0, 1})
                        for (const int every : {1, 2, 4}) {
                            const Chase r = chase(Way{first, style, every, true}, how, sd);
                            runs++;
                            done += !r.failed && r.landed == 5;
                            wrong += r.wrong, swings += r.swings;
                            least = std::min(least, r.landed);
                        }
            std::snprintf(what, sizeof what, "the car chase by %s: %d of %d runs landed on every car (fewest %d of 5), %d presses on nothing, "
                          "%d jumps or swings", names[how], done, runs, least, wrong, swings);
            say(done == runs && wrong == 0 && swings == 0, what);
        }
    }
    // ---- 1.0.1 the chase made easy: one pull a car, a fist's too, a second early, pressed again until the game takes it
    {
        const char* names[5] = {"one pull", "one pull of a fist", "one pull a second early", "one press of A", "one long pull"};
        for (int how = 0; how < 5; how++) {
            int runs = 0, done = 0, wrong = 0, takes = 0;
            for (const double deaf : {0.0, 0.3, 0.9, 1.5})
                for (const bool first : {true, false})
                    for (const int style : {0, 1})
                        for (const int every : {1, 2, 4}) {
                            const Hard r = hard_chase(Way{first, style, every, true}, how, deaf);
                            runs++, done += r.landed == 5, wrong += r.wrong, takes += r.takes;
                        }
            std::snprintf(what, sizeof what, "1.0.1 the chase by %s a car (the game deaf for up to 1.5 s): %d of %d runs landed on all five, "
                          "%d presses on nothing, felt %d times", names[how], done, runs, wrong, takes);
            say(done == runs && wrong == 0 && (how == 2 || takes == 5 * runs), what);
        }
        const Hard none = hard_chase(Way{true, 0, 2, true}, 0, 0, true);
        say(none.landed == 0 && none.wrong == 0 && none.takes == 0, "... and with no pull nothing is pressed for him");
    }
    for (const bool first : {true, false}) {
        const char* v = first ? "first person" : "third person";
        // ---- someone falls: their button (3, A's) up in slow motion; a web shot at them is A, and no web of his own
        {
            Session s(Way{first, 0, 2, true});
            s.g.falling = s.g.button3 = true;
            s.run(0.3), s.clear();
            s.g.down = [&](int code) { if (code == 14) s.g.button3 = false; };
            s.trigger(0);
            std::snprintf(what, sizeof what, "someone falls, %s: the web shot is A (%d), R2 %d, webs %d", v, s.g.a, s.g.r2, s.shots);
            say(s.g.a == 1 && s.g.r2 == 0 && s.shots == 0 && !s.g.button3, what);
            s.g.falling = false, s.g.button3 = true, s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            say(s.g.a == 1 && s.g.r2 == 0, "... A does it too, as it did");
            s.g.button3 = true, s.run(0.3), s.clear();
            s.trigger(0);
            say(s.g.a == 0, "... and any other button of A's is not the trigger's");
        }
        // ---- SideMission030's van (a car outside the chase): a web aimed at it, or the right stick's click, on its side
        for (const int side : {1, 2}) {
            Session s(Way{first, 0, 2, true});
            s.g.point = 2, s.g.side = side;
            if (first) s.g.way = Vec3{0.6f, -0.4f, -9.0f};
            s.run(0.3), s.clear();
            s.trigger(1);
            const int hit = side == 1 ? s.g.l1 : s.g.r1, off = side == 1 ? s.g.r1 : s.g.l1;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::right_click, 0.35);
            const int click = side == 1 ? s.g.l1 : s.g.r1, wrong = side == 1 ? s.g.r1 : s.g.l1;
            s.run(0.3), s.clear();
            if (first) s.g.way = Vec3{9.0f, 1.0f, -2.0f};  // (he shoots past it)
            s.trigger(1);
            std::snprintf(what, sizeof what, "the van of SideMission030, %s, on the %s: a web at it %d, the stick's click %d, past it %d", v,
                          side == 1 ? "left" : "right", hit, click, s.g.l1 + s.g.r1);
            say(hit == (first ? 1 : 0) && off == 0 && click == 1 && wrong == 0 && s.g.l1 + s.g.r1 == 0, what);
        }
        // ---- 1.0.1 (item 48) a helicopter's "Sight" in free roam (+0x248 == 11, HUD widget 17; CanGoToDock 0x281ce0 takes it
        // by R1): a web aimed at it or the right stick's click is R1, once; a web past it is his own web; A stays the jump;
        // nothing of it in a fight
        {
            Session s(Way{first, 0, 2, true});
            s.g.point = 11;
            if (first) s.g.way = Vec3{0.6f, 1.0f, -9.0f};  // (up ahead in the sky)
            s.run(0.3), s.clear();
            s.trigger(1);
            const int hit = s.g.r1, hit_l1 = s.g.l1, hit_shots = s.shots, hit_r2 = s.g.r2;
            s.run(0.3), s.clear();
            s.trigger(0);
            const int left = s.g.r1;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::right_click, 0.35);
            const int click = s.g.r1, click_l1 = s.g.l1;
            s.run(0.3), s.clear();
            if (first) s.g.way = Vec3{9.0f, 1.0f, -2.0f};  // (he shoots past it)
            s.trigger(1);
            const int past = s.g.r1 + s.g.l1;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            const int a_r1 = s.g.r1, a_jump = s.g.r2;
            s.run(0.3), s.clear();
            if (first) s.g.way = Vec3{0.6f, 1.0f, -9.0f};
            s.fight = true;
            s.run(0.3), s.clear();
            s.trigger(1);
            const int in_fight = s.g.r1 + s.g.l1;
            std::snprintf(what, sizeof what, "a helicopter's sign, %s: a web at it R1 %d (L1 %d, webs %d, R2 %d), the left hand's %d, the stick's "
                          "click %d (L1 %d), past it %d, A: R1 %d jump %d, in a fight %d", v, hit, hit_l1, hit_shots, hit_r2, left, click, click_l1,
                          past, a_r1, a_jump, in_fight);
            say(hit == (first ? 1 : 0) && hit_l1 == 0 && (!first || (hit_shots == 0 && hit_r2 == 0)) && left == (first ? 1 : 0) &&
                    click == 1 && click_l1 == 0 && past == 0 && a_r1 == 0 && a_jump == 1 && in_fight == 0,
                what);
        }
        // ... a sign the game leaves up and takes none of (AskTrust): four pulls at it are R1, the fifth his own web, until it
        // has been down; the stick's click stays R1
        if (first) {
            Session s(Way{true, 0, 2, true});
            s.g.point = 11;
            s.g.way = Vec3{0.6f, 1.0f, -9.0f};
            s.run(0.3), s.clear();
            for (int k = 0; k < 4; k++) s.trigger(1), s.run(0.2);
            const int four = s.g.r1;
            s.clear();
            s.trigger(1);
            const int fifth_r1 = s.g.r1, fifth_web = s.shots;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::right_click, 0.35);
            const int click = s.g.r1;
            s.g.point = 0;
            s.run(0.3);
            s.g.point = 11;
            s.run(0.3), s.clear();
            s.trigger(1);
            const int again = s.g.r1;
            std::snprintf(what, sizeof what, "... a sign that takes none: four pulls R1 %d, the fifth R1 %d (webs %d), the stick's click %d, "
                          "down and up again R1 %d", four, fifth_r1, fifth_web, click, again);
            say(four == 4 && fifth_r1 == 0 && fifth_web >= 1 && click == 1 && again == 1, what);
        }
        // ---- a boss's target: the web shot at it is R1 and no B, once each
        {
            Session s(Way{first, 0, 2, true});
            s.fight = true, s.g.boss = true;
            s.run(0.3), s.clear();
            s.g.down = [&](int code) { if (code == 12) s.g.boss = false; };  // (1.0.1: the game takes the sign down as it is pressed)
            s.trigger(1), s.g.boss = true, s.run(0.3), s.trigger(0);
            std::snprintf(what, sizeof what, "a boss's target, %s: two pulls, R1 %d, L1 %d, B %d, R2 %d", v, s.g.r1, s.g.l1, s.g.b, s.g.r2);
            say(s.g.r1 == 2 && s.g.l1 == 0 && s.g.b == 0 && s.g.r2 == 0, what);
            s.g.boss = false;
            s.run(0.3), s.clear();
            s.trigger(1, 0.3);
            std::snprintf(what, sizeof what, "... and with it gone the web shot is the web shot (B %d, R1 %d)", s.g.b, s.g.r1);
            say(s.g.b == 1 && s.g.r1 == 0, what);
        }
        // ---- the cards, the evidence: A is the game's alone, on his feet and in the air
        for (const bool air : {false, true}) {
            Session s(Way{first, 0, 2, true});
            s.air = air, s.g.card = true;
            s.run(0.3), s.clear();
            s.g.down = [&](int code) { if (code == 14) s.g.card = false; };  // (it goes as it is pressed)
            s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "a card that waits for A, %s%s: A %d, jump or swing %d, flips %d", v, air ? " in the air" : "",
                          s.g.a, s.g.r2, s.flips);
            say(s.g.a == 1 && s.g.r2 == 0 && s.flips == 0 && !s.g.card, what);
            s.air = false;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "... and gone, A is the jump alone (R2 %d, A %d)", s.g.r2, s.g.a);
            say(s.g.r2 == 1 && s.g.a == 0, what);
        }
        // ---- a dialog of nine lines (StartQuestDialog), two presses a line (the first ends its writing): A alone, no jump
        {
            Session s(Way{first, 0, 2, true});
            s.g.card = true, s.g.line = 0x60001000;
            s.run(0.3), s.clear();
            int presses = 0;
            s.g.down = [&](int code) {
                if (code == 14 && ++presses % 2 == 0) s.g.line += 12, s.g.card = presses < 18;
            };
            for (int k = 0; k < 18; k++) s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "a dialog of nine lines, %s: A %d of 18, jump %d", v, s.g.a, s.g.r2);
            say(s.g.a == 18 && s.g.r2 == 0 && !s.g.card, what);
        }
        // ---- a sign left standing never costs him the jump
        {
            Session s(Way{first, 0, 2, true});
            s.g.card = true;
            s.run(0.3), s.clear();
            for (int k = 0; k < 8; k++) s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "a card's sign left standing, %s: of 8 presses of A the game has %d, the jump %d", v, s.g.a, s.g.r2);
            say(s.g.a == 8 && s.g.r2 >= 4, what);
        }
        // ---- the quest's skill button: the D-pad's left, nothing else
        {
            Session s(Way{first, 0, 2, true});
            s.g.skill = true;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "the quest's skill button, %s: the D-pad's left %d, jump %d, A %d", v, s.g.left, s.g.r2, s.g.a);
            say(s.g.left == 1 && s.g.r2 == 0 && s.g.a == 0, what);
            s.g.skill = false;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            say(s.g.left == 0 && s.g.r2 == 1, "... and gone, A is the jump again");
        }
        // ---- 0.6.8 (move46): in a fight A is never the skill button (its skills page is a menu popping up in the fight)
        {
            Session s(Way{first, 0, 2, true});
            s.g.skill = true;
            s.fight = true;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "the quest's skill button in a fight, %s: the D-pad's left %d (A: no skills page)", v,
                          s.g.left);
            say(s.g.left == 0, what);
            s.fight = false;
            s.run(0.3), s.clear();
            s.press(&quest::Controls::a);
            say(s.g.left == 1, "... and out of the fight A is the skill button again");
        }
        // ---- the photo mode: the shutter by each trigger and A; no web, no jump, no blow; B leaves
        {
            Session s(Way{first, 0, 2, true});
            s.g.photo = true;
            s.run(0.3), s.clear();
            s.trigger(0), s.trigger(1), s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "the photo mode, %s: the shutter %d of 3, R2 %d, B %d, webs %d", v, s.g.a, s.g.r2, s.g.b, s.shots);
            say(s.g.a == 3 && s.g.r2 == 0 && s.g.b == 0 && s.shots == 0, what);
            s.clear();
            s.press(&quest::Controls::b);
            say(s.g.b == 1 && s.g.a == 0, "... B leaves it");
            s.clear();
            s.c.left_y = 0.9f;
            s.run(0.3);
            const bool in_ok = first ? s.max_r2 == 0 : s.max_r2 == 1;
            s.c.left_y = 0, s.run(0.2), s.clear();
            s.c.left_y = -0.9f;
            s.run(0.3);
            const bool out_ok = (first ? s.max_l2 == 0 : s.max_l2 == 1) && s.max_r2 == 0;
            s.c.left_y = 0;
            s.run(0.2), s.clear();
            s.c.right_x = 0.8f, s.c.right_y = 0.7f;
            s.run(0.3);
            const bool aim_ok = first || (s.v5 > 0.5 && s.v6 < -0.4);
            say(in_ok && out_ok && aim_ok && s.v3 == 0 && s.v4 == 0,
                first ? "... in first person the sticks zoom nothing: he frames it with his head"
                      : "... in third person the left stick zooms (R2 in, L2 out), the right one aims both ways");
        }
        photo_pulls(first);  // (phot43) a real pull, a fist's too
        // ---- a quick item: L2 (the left stick's click held) and A takes it, no jump
        {
            Session s(Way{first, 0, 2, true});
            s.c.left_click = true;
            s.run(0.4);
            s.g.items = true;
            s.run(0.1), s.clear();
            s.press(&quest::Controls::a);
            std::snprintf(what, sizeof what, "a quick item with L2 held, %s: A %d, jump %d", v, s.g.a, s.g.r2);
            say(s.g.a == 1 && s.g.r2 == 0, what);
        }
        // ---- a fist's trigger, the pointer's trigger: nothing of this
        {
            Session s(Way{first, 0, 2, true});
            s.g.point = 2, s.g.side = 1;  // (1.0.1: outside the chase; in it a fist's pull is one, above)
            s.c.left_grip = 1.0f;
            s.run(0.3), s.clear();
            s.trigger(0);
            const bool fist = s.g.l1 == 0 && s.g.r1 == 0;
            s.g.chase = true, s.c.left_grip = 0.0f, s.pointer = true;
            s.run(0.3), s.clear();
            s.trigger(0);
            say(fist && s.g.l1 == 0 && s.g.r1 == 0, "a fist's trigger and the pointer's take no car");
        }
    }
    // ---- the mail: the right stick's flick is its previous, its next; one each
    {
        Session s(Way{true, 0, 2, true});
        s.menus = true, s.g.mail = true;
        s.run(0.3), s.clear();
        s.c.right_x = 1.0f, s.run(0.4), s.c.right_x = 0.0f, s.run(0.2);
        const bool next = s.g.r1 == 1 && s.g.l1 == 0;
        s.c.right_x = -1.0f, s.run(0.4), s.c.right_x = 0.0f, s.run(0.2);
        const bool prev = s.g.r1 == 1 && s.g.l1 == 1;
        s.g.mail = false;
        s.c.right_x = 1.0f, s.run(0.4), s.c.right_x = 0.0f, s.run(0.2);
        say(next && prev && s.g.r1 == 1, "the mail: the right stick to the right the next, to the left the one before; nowhere else");
    }
    return g_failed == before;
}

}  // namespace

int main() {
#ifndef PAD_ON_BASE
    reader();
    hold();
#endif
    player_cases();
#ifdef PAD_ON_BASE
    std::printf("pad_asks_test (before this work): %d case(s) fail\n", g_failed);
#else
    std::printf(g_failed == 0 ? "pad_asks_test: all hold\n" : "pad_asks_test: %d case(s) FAILED\n", g_failed);
#endif
    return g_failed == 0 ? 0 : 1;
}
