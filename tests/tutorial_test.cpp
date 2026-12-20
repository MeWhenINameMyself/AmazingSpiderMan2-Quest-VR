// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.7 (session 41, tuto41): the game's tutorial steps that wait for its pad, played through the port's input
// path on the PC: what the headset reads of the tutorial manager (vr/pad_asks.h read_pad_asks, from a made-up memory laid out
// as the game's), the HUD pointer's rule while the game holds its play (as tasm2vr.cpp has it; tools/test_tutorial.py checks
// that it does), the motion (vr/motion.cpp), and the game's side written out from its code (pad_asks.h; the report
// S41/tuto41/report.md): the pad's edges press its HUD buttons (R2 Jump 11, B Combat 10 or Ranged 13, X Melee 12, Y Avoid 16,
// Menu the MiniMap 15, A a card's button, the D-pad's left the skill button) and each step ends on its own condition.
//
// Session 41: in 0.6.6 the owner stayed in Tutorial_Fly's fall (step 10, the game holding its play) to the end: the HUD pointer
// took every trigger aimed ahead, a Physics web could not catch while the game held (its rays wait for its step), and A in the
// air was the flip. Nothing he did was R2.
// Build and run: python -I tools/test_tutorial.py. Exit 0 when every case holds.
// -DTUTO_ON_BASE builds it against the tree before this work (pad_asks.h without the tutorial's wants, the pointer's rule of
// 0.6.6): Tutorial_Fly's cases and the fight steps' must fail there.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>

#include "vr/motion.h"
#include "vr/pad_asks.h"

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

constexpr std::uint32_t kBias = 0x1000000;

// ---- the game's memory, as much of it as read_pad_asks reads ----------------------------------------------------------------
struct Mem {
    std::map<std::uint32_t, std::uint32_t> words;
    std::map<std::uint32_t, std::uint8_t> bytes;
    std::uint32_t next = 0x20000000;
    std::uint32_t alloc(std::uint32_t size) {
        const std::uint32_t at = next;
        next += (size + 0xff) & ~0xffu;
        return at;
    }
    void w(std::uint32_t at, std::uint32_t v) { words[at] = v; }
    void b(std::uint32_t at, std::uint8_t v) { bytes[at] = v; }
    PadAsks read() const {
        return read_pad_asks(
            [&](std::uint32_t at, std::uint32_t& v) {
                const auto i = words.find(at);
                if (i == words.end()) return false;
                v = i->second;
                return true;
            },
            [&](std::uint32_t at, std::uint8_t& v) {
                const auto i = bytes.find(at);
                v = i == bytes.end() ? 0 : i->second;
                return true;
            },
            kBias);
    }
};

// The game as it stands at a tutorial step: the manager [0x134fa7c] (+8 on, +0xc the step), the level [0x134f4bc] (+0x1d: the
// game holds its play), the HUD's widgets list [[0x134fa98]] with widget 55 (the cards: +0x34 the kind shown, -1 none, +0x38
// its button) and 37 (the skill button).
// The kind of card each step shows (0x34f9fc(kind, 1) in its Do: session 42, S41/tuto41/report.md 42.2).
std::uint32_t card_kind(int step) {
    switch (step) {
        case 2: return 2;
        case 4: return 4;
        case 6: return 8;
        case 8: return 0x10;
        case 10: return 0x20;
        case 0xc: return 0x20000;
        case 0x10: return 0x40000;
        case 0x12: return 0x100;
        case 0x19: return 0x800;
        case 0x1f: return 0x1000;
        case 0x21: return 0x2000;
        case 0x23: return 0x4000;
        case 0x2b: return 0x40;
        case 0x33: return 0x80;
        case 0x3d: return 0x8000;
        case 0x3f: return 0x10000;
        default: return 0xffffffffu;
    }
}
bool holds(int step) {
    return step == 2 || step == 4 || step == 6 || step == 8 || step == 10 || step == 0xc || step == 0x10 || step == 0x23;
}
struct GameMem {
    Mem m;
    std::uint32_t tutorial = 0, list = 0, w55 = 0, w37 = 0, b55 = 0, level = 0;
    GameMem() {
        tutorial = m.alloc(0x40);
        m.w(0x134fa7c + kBias, tutorial);
        level = m.alloc(0x40);
        m.w(0x134f4bc + kBias, level);
        const std::uint32_t mgr = m.alloc(0x10);
        list = m.alloc(0x200);
        m.w(0x134fa98 + kBias, mgr);
        m.w(mgr, list);
        w55 = m.alloc(0x80), w37 = m.alloc(0x80), b55 = m.alloc(0x80);
        m.w(list + 55 * 4, w55);
        m.w(w55 + 0x34, 0xffffffffu);
        m.w(list + 37 * 4, w37);
        set(-1);
    }
    // what the step's Do() leaves (pad_asks.h): +8 and +0xc, the level's hold, its card's kind; a card of kind 0x1000 / 0x8000
    // makes the button +0x38; 0x2b's waits for widget 37's button. The next step (-1 here) clears them all.
    void set(int step) {
        m.b(tutorial + 8, step >= 0 ? 1 : 0);
        if (step >= 0) m.w(tutorial + 0xc, static_cast<std::uint32_t>(step));
        m.b(level + 0x1d, step >= 0 && holds(step));
        const bool button = step == 0x1f || step == 0x3d;
        m.w(w55 + 0x38, button ? b55 : 0);
        m.b(b55 + 0x10, button), m.b(b55 + 0x11, button);
        m.w(w55 + 0x34, step >= 0 ? card_kind(step) : 0xffffffffu);
        m.b(w37 + 0x2c, step == 0x2b);
        m.w(w37 + 0x30, step == 0x2b ? m.alloc(0x80) : 0);
    }
    // the manager's step left on with its hold and its card gone (a graph torn down mid-step): no wait any more
    void stale(int step) {
        set(step);
        m.b(level + 0x1d, 0);
        m.w(w55 + 0x34, 0xffffffffu);
        m.w(w55 + 0x38, 0);
        m.b(w37 + 0x2c, 0);
    }
    // (phot43) the photo mode (its steps 0x1a-0x1e): the player [0x134f4b0], its byte +0x498 (pad_asks.h)
    std::uint32_t player = 0;
    void photo(bool on) {
        if (player == 0) player = m.alloc(0x500), m.w(0x134f4b0 + kBias, player);
        m.b(player + 0x498, on);
    }
};

// ---- the game's tutorial: its step, its hold, what ends a step ---------------------------------------------------------------
// The pad's codes (motion.cpp out.value): 1 L2, 2 R2, 9 the D-pad's left, 13 Y, 14 A, 15 X, 16 B, 17 Menu.
// Each step's end as its code has it (pad_asks.h): 8, 10 IsBtnActive(11) (R2 down); 2 Combat let go (B up again); 4 Ranged or
// Melee active (B or X down); 0xc Combat active (the card: B down) or Combat / Melee let go (the graph); 6, 0x10 Avoid (Y down);
// 0x12, 0x23, 0x33 MiniMap 15 (Menu down: 0x3b2d10 -> 0x1e46f0); 0x1f, 0x3d the card's button, 0x14 Tips (A down); 0x2b the
// skill button (the D-pad's left down); 0x1b A down or R2 let go, 0x1d A down or L2 let go.
bool answered(int step, const double* now, const double* was) {
    const auto down = [&](int c) { return now[c] > 0.5; };
    const auto up = [&](int c) { return !(now[c] > 0.5) && was[c] > 0.5; };
    switch (step) {
        case 8: case 10: return down(2);
        case 2: return up(16);
        case 4: return down(16) || down(15);
        case 0xc: return down(16) || up(16) || up(15);
        case 6: case 0x10: return down(13);
        case 0x12: case 0x23: case 0x33: return down(17);
        case 0x1f: case 0x3d: case 0x14: return down(14);
        case 0x3f: return down(16) || up(16);  // (session 42: the seal's card, Ranged 13 pressed or let go: B)
        case 0x2b: return down(9);
        case 0x1b: return down(14) || up(2);
        case 0x1d: return down(14) || up(1);
        // (session 42) the walk's card: the V-pad (HUD button 8) dragged, which the pad's left stick does (0x3b20f4)
        case 0x21: return std::fabs(now[3]) > 0.05 || std::fabs(now[4]) > 0.05;
        default: return false;
    }
}

// What the HUD pointer does in play while the game holds its play (tasm2vr.cpp, the branch after the flat screen's): it runs on
// the HUD's panel, and a trigger pulled at the panel is its tap, nothing else's (motion.cpp: in.pointer_trigger).
bool pointer_runs(bool held, const PadAsks& a) {
#ifdef TUTO_ON_BASE
    return held && !a.photo;
#else
    return held && a.tutorial == kTutNone && !a.photo;
#endif
}

struct Way {
    int style = 0;           // 0 Physics, 1 the game's own
    bool at_panel = true;    // his triggers aimed at the HUD's panel (2.8 x 1.6 m, 2.1 m ahead: most of what is ahead)
    bool world_holds = true; // Physics: the world's rays find a building for his web (once the game plays again)
    bool first = true;       // (phot43) first person (its own turn), or third
};

struct Session {
    Motion m;
    Way w;
    GameMem gm;
    quest::Controls c;
    int step = -1;            // the tutorial's step up (-1 none)
    bool held = false;        // the level's +0x1d
    bool air = false, fighting = false, combat = false;
    bool deaf = false;        // (session 42) the game takes no answer: a card left up whatever he does
    int done = 0, last_done = -1;
    double now = 5000;
    int f = 0;
    Vec3 head{0, 1.6f, 0};
    Vec3 hand_off[2];
    double v[22] = {}, was[22] = {};
    // Physics: each hand's web (shot, caught, cut)
    double shot_at[2] = {-10, -10};
    bool web_out[2] = {false, false}, web_held[2] = {false, false};
    double unheld_at = -10;
    // what came out
    int r2_rises = 0, b_rises = 0, x_rises = 0, y_rises = 0, a_rises = 0, flips = 0, shots = 0, thwips = 0, pointer_taps = 0;
    int menu_rises = 0, dleft_rises = 0, taps = 0;  // (session 42) Menu, the D-pad's left; the cards' taps the motion told
    double r2_frames = 0;
    // after the step: the swing's R2 frames and its gaps
    explicit Session(const Way& way) : w(way) {
        MotionSettings s;
        s.swing_style = way.style;
        m.configure(s);
        run(0.4);
    }
    void begin(int s) {
        step = s;
        held = s >= 0 && holds(s);
        gm.set(s);
    }
    void frame() {
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{head, quest::yaw_quat(0)};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true;
            fi.hand_grip[h].position = Vec3{h == 0 ? -0.2f : 0.2f, 1.25f, -0.35f} + hand_off[h];
            fi.hand_grip[h].orientation = quest::yaw_quat(0);
            fi.hand_aim[h] = fi.hand_grip[h];
        }
        fi.controls = c;
        const PadAsks asks = gm.m.read();
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = in.pose_dt = 1.0f / 72.0f;
        in.play = true;
        in.in_air = air;
        in.fighting = fighting;
        in.combat = combat;
        in.camera_yaw_known = true;
        in.own_turn = in.move_by_head = w.first;
        in.own_minus_camera = w.first ? m.own_yaw() : 0.0f;
        in.asks = asks;
        const bool pulled = c.left_trigger > 0.3f || c.right_trigger > 0.3f;
        in.pointer_trigger = pointer_runs(held, asks) && w.at_panel && pulled;
        pointer_taps += in.pointer_trigger;
        // Physics: a web is decided only while the game plays (the port's rays run in its step hook, 0x331168, which the
        // hold skips); one not decided by its reach (50 m at 140 m/s) falls away
        for (int h = 0; h < 2; h++) {
            const bool catches = w.world_holds && !held && web_out[h] && now - shot_at[h] < 0.36 &&
                                 now - std::max(shot_at[h], unheld_at) >= 0.1;
            if (catches) web_held[h] = true;
            in.web_held[h] = web_held[h];
            in.web_cut[h] = web_out[h] && !web_held[h] && now - shot_at[h] >= 0.36;
        }
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        for (int h = 0; h < 2; h++) {
            if (ev.web_shot[h]) shot_at[h] = now, web_out[h] = true, web_held[h] = false, shots++;
            if (ev.web_let_go[h]) web_out[h] = web_held[h] = false;
            thwips += ev.thwipped[h];
        }
        flips += ev.flip != 0;
#ifndef TUTO_ON_BASE
        taps += ev.tutorial_tap_by >= 0;
#endif
        r2_frames += out.value[2] > 0.5;
        if (f % 2 == 0) game(out.value);  // a step of the game every second frame of the headset
        now += 1.0 / 72.0;
        f++;
    }
    void game(const double* out) {
        std::copy(v, v + 22, was);
        std::copy(out, out + 22, v);
        const auto rose = [&](int code) { return v[code] > 0.5 && !(was[code] > 0.5); };
        r2_rises += rose(2), b_rises += rose(16), x_rises += rose(15), y_rises += rose(13), a_rises += rose(14);
        menu_rises += rose(17), dleft_rises += rose(9);
        if (step >= 0 && !deaf && answered(step, v, was)) {
            last_done = step;
            done++;
            if (held) unheld_at = now;
            begin(-1);  // Do(step + 1): the card off, the hold let go, +8 = 0
        }
    }
    void run(double seconds) {
        for (int k = 0; k < static_cast<int>(seconds * 72 + 0.5); k++) frame();
    }
    float& trig(int h) { return h == 0 ? c.left_trigger : c.right_trigger; }
    float& grip(int h) { return h == 0 ? c.left_grip : c.right_grip; }
    void clear() {
        r2_rises = b_rises = x_rises = y_rises = a_rises = flips = shots = thwips = pointer_taps = 0, r2_frames = 0;
        menu_rises = dleft_rises = taps = 0;
    }
    // a punch of this hand: a fist driven out ahead at 3.5 m/s for 0.15 s, then still
    void punch(int h) {
        grip(h) = 1.0f;
        run(0.3);
        for (int k = 0; k < 11; k++) {
            hand_off[h].z -= 3.5f / 72.0f;
            frame();
        }
        run(0.4);
        grip(h) = 0.0f;
        hand_off[h] = Vec3{0, 0, 0};
        run(0.4);
    }
    // a lean to the side: the head 0.3 m sideways at 2 m/s
    void lean() {
        for (int k = 0; k < 11; k++) {
            head.x += 2.0f / 72.0f;
            frame();
        }
        run(0.5);
    }
    // a palm pushed out: an open hand, open a while, shoved ahead at 2.8 m/s for 0.2 s
    void palm(int h) {
        run(0.5);
        for (int k = 0; k < 15; k++) {
            hand_off[h].z -= 2.8f / 72.0f;
            frame();
        }
        run(0.4);
        hand_off[h] = Vec3{0, 0, 0};
        run(0.4);
    }
};

const char* style_name(int s) { return s == 0 ? "Physics" : "the game's style"; }

// ---- what the headset reads -------------------------------------------------------------------------------------------------
void reader() {
#ifndef TUTO_ON_BASE
    GameMem g;
    struct Want {
        int step, wants;
    } const cases[] = {{8, kTutJump}, {10, kTutJump}, {2, kTutWeb}, {4, kTutBlow}, {0xc, kTutBlow}, {6, kTutDodge},
                       {0x10, kTutDodge}, {9, kTutNone}, {0x12, kTutMap}, {0x23, kTutMap}, {0x33, kTutMap}, {0x14, kTutNone},
                       {0x1b, kTutNone}, {0x1f, kTutCard}, {0x2b, kTutCard}, {0x3d, kTutCard}, {0x3f, kTutWeb},
                       {0x19, kTutNone}, {0x21, kTutNone}, {0x16, kTutNone}, {0x25, kTutNone}, {0, kTutNone}};
    bool ok = true;
    for (const Want& c : cases) {
        g.set(c.step);
        const PadAsks a = g.m.read();
        if (a.tutorial != c.wants || a.tutorial_step != c.step) {
            std::printf("  step 0x%x: read wants %d step %d, want %d\n", c.step, a.tutorial, a.tutorial_step, c.wants);
            ok = false;
        }
    }
    say(ok, "the reader: each tutorial step up and what it waits for from the hands (the jump: 8, 10; the web: 2, 0x3f; a blow: "
            "4, 0xc; a dodge: 6, 0x10; a tap of its card: 0x1f, 0x2b, 0x3d; the minimap: 0x12, 0x23, 0x33; nothing of the hands "
            "for the rest)");
    // (session 42) a step left on in the manager with its hold (the held ones) or its card (the others) gone is no wait
    ok = true;
    for (const int step : {8, 10, 2, 4, 6, 0xc, 0x10, 0x23, 0x12, 0x33, 0x1f, 0x2b, 0x3d, 0x3f}) {
        g.stale(step);
        const PadAsks a = g.m.read();
        if (a.tutorial != kTutNone) {
            std::printf("  step 0x%x left on: read wants %d\n", step, a.tutorial);
            ok = false;
        }
    }
    g.set(8);
    g.m.w(g.w55 + 0x34, 0xffffffffu);  // (a held step: its hold alone counts)
    ok = ok && g.m.read().tutorial == kTutJump;
    g.set(0x3f);
    g.m.b(g.level + 0x1d, 1);  // (and the others: their card alone)
    g.m.w(g.w55 + 0x34, 0x20u);
    ok = ok && g.m.read().tutorial == kTutNone;
    say(ok, "the reader: a step left on in the manager without its hold (8, 10, 2, 4, 6, 0xc, 0x10, 0x23) or its card up (the "
            "others) waits for nothing of the hands");
    g.set(10);
    g.m.b(g.tutorial + 8, 0);
    const PadAsks off = g.m.read();
    say(off.tutorial == kTutNone && off.tutorial_step == -1, "the reader: the manager off (+8 clear, its +0xc left at 10): no step");
    g.set(0x14);
    say(g.m.read().card && g.m.read().tutorial == kTutNone, "the reader: step 0x14 (Tips) is a card for A, nothing of the triggers");
#endif
}

// ---- Tutorial_Fly ------------------------------------------------------------------------------------------------------------
// The fall (step 10, held in ReadySwing, frozen in the air): one trigger pull ends it, the swing goes on after as the style's.
void fly_fall(int style, bool at_panel, bool fist, bool world_holds) {
    Way w;
    w.style = style, w.at_panel = at_panel, w.world_holds = world_holds;
    Session s(w);
    s.air = true;
    s.begin(10);
    s.run(1.0);
    const int quiet = s.r2_rises + s.b_rises + s.flips;
    s.clear();
    if (fist) s.grip(1) = 1.0f;
    s.run(0.3);
    s.trig(1) = 1.0f;
    s.run(0.25);
    const bool done = s.done == 1 && s.last_done == 10;
    const double pulled = s.now;
    // then the swing as the style has it: held 1.5 s
    double r2_after = 0;
    int gaps = 0;
    bool was_on = true;
    for (int k = 0; k < 108; k++) {
        s.frame();
        const bool on = s.v[2] > 0.5;
        r2_after += on;
        gaps += was_on && !on && k < 100;
        was_on = on;
    }
    (void)pulled;
    s.trig(1) = 0.0f;
    s.run(0.3);
    const bool let_go = !(s.v[2] > 0.5);
    char what[300];
    std::snprintf(what, sizeof what,
                  "Tutorial_Fly's fall (step 10, held), %s, the trigger of %s aimed %s: R2, the step done (done %d, R2 rises %d, "
                  "the pointer's taps %d, nothing before it %d)",
                  style_name(style), fist ? "a fist" : "an open hand", at_panel ? "at the HUD's panel" : "off the panel", s.done,
                  s.r2_rises, s.pointer_taps, quiet);
    say(quiet == 0 && done && s.r2_rises == 1 && s.pointer_taps == 0, what);
    // the swing after: the game's style, R2 as long as the trigger; Physics, the web that held in the air bears him (R2 on,
    // no gap between the tutorial's R2 and the swing's); a web that missed: R2 gone soon after
    if (fist && style == 0) return;  // (a fist shoots no web: R2 ends with the step and the web's flight)
    if (style == 1 || world_holds) {
        std::snprintf(what, sizeof what, "  ... then the swing goes on as %s does: R2 on %.0f of 108 frames, %d gaps; let go: R2 up %d",
                      style_name(style), r2_after, gaps, let_go);
        say(r2_after >= 107 && gaps == 0 && let_go, what);
    } else {
        std::snprintf(what, sizeof what, "  ... Physics, the web missed (nothing to hold): R2 up again within 0.5 s (on %.0f frames)",
                      r2_after);
        say(r2_after <= 36 && let_go, what);
    }
}

// On the roof (step 8, held, on the ground): the trigger is the jump too; then the fall's step 10 with the same trigger held or
// a fresh pull: the whole tutorial through.
void fly_whole(int style, bool at_panel) {
    Way w;
    w.style = style, w.at_panel = at_panel;
    Session s(w);
    s.begin(8);
    s.run(0.8);
    s.trig(0) = 1.0f;
    s.run(0.15);
    const bool roof = s.done == 1 && s.last_done == 8;
    // Do(9): he jumps; in the air 0.1 s later; ReadySwing and Do(10) 0.27 s after the hold ended (the owner's 0.6.6 log)
    s.trig(0) = 0.0f;
    s.run(0.1);
    s.air = true;
    s.run(0.17);
    s.begin(10);
    s.run(0.8);
    s.trig(1) = 1.0f;
    s.run(0.3);
    char what[220];
    std::snprintf(what, sizeof what, "Tutorial_Fly whole, %s, triggers aimed %s: the roof's jump by the left trigger (%d), the fall's "
                  "swing by the right (steps done %d)", style_name(style), at_panel ? "at the HUD's panel" : "off it", roof, s.done);
    say(roof && s.done == 2 && s.last_done == 10, what);
}

// A in the fall: R2 (the card's RT, the port's jump button), never the flip; on the roof A was the jump already.
void fly_a(int style) {
    Way w;
    w.style = style;
    Session s(w);
    s.air = true;
    s.begin(10);
    s.run(0.6);
    s.c.a = true;
    s.run(0.6);
    s.c.a = false;
    s.run(0.3);
    char what[200];
    std::snprintf(what, sizeof what, "Tutorial_Fly's fall, %s, A: R2, the step done, no flip (done %d, flips %d, the game's A %d)",
                  style_name(style), s.done, s.flips, s.a_rises);
    say(s.done == 1 && s.flips == 0 && s.a_rises == 0, what);
}

// Nothing of his, nothing pressed: the step stays up, frozen, for 5 s; and with no step up, a trigger in the fall in Physics
// is a web and no R2 until it holds (as ever)
void fly_quiet() {
    for (int style = 0; style < 2; style++) {
        Way w;
        w.style = style;
        Session s(w);
        s.air = true;
        s.begin(10);
        s.run(5.0);
        char what[160];
        std::snprintf(what, sizeof what, "Tutorial_Fly's fall, %s, nothing done: nothing pressed (R2 %d, B %d, X %d, Y %d, A %d), "
                      "the step stays", style_name(style), s.r2_rises, s.b_rises, s.x_rises, s.y_rises, s.a_rises);
        say(s.r2_rises + s.b_rises + s.x_rises + s.y_rises + s.a_rises == 0 && s.step == 10, what);
    }
    Way w;
    w.world_holds = false;
    Session s(w);
    s.air = true;
    s.trig(1) = 1.0f;
    s.run(0.6);
    s.trig(1) = 0.0f;
    s.run(0.2);
    say(s.shots == 1 && s.r2_rises == 0, "no tutorial step, Physics, a web shot in the fall that never holds: no R2 (as in 0.6.6)");
}

// ---- Tutorial_Move and the sky fight: the steps that wait for a blow, the web, a dodge ------------------------------------------
// Step 2 ("Start battle", held, not fighting yet): an open hand's trigger is B (the fight's web shot), let go ends the step;
// never the jump, never a Physics web
void move_web(int style) {
    Way w;
    w.style = style, w.at_panel = true;
    Session s(w);
    s.begin(2);
    s.run(0.8);
    s.trig(1) = 1.0f;
    s.run(0.3);
    s.trig(1) = 0.0f;
    s.run(0.3);
    char what[200];
    std::snprintf(what, sizeof what, "Tutorial_Move's B (step 2, held, before the fight), %s: an open hand's trigger is B, let go "
                  "ends it (done %d, B %d, R2 %d, webs %d, pointer %d)", style_name(style), s.done, s.b_rises, s.r2_rises, s.shots,
                  s.pointer_taps);
    say(s.done == 1 && s.last_done == 2 && s.r2_rises == 0 && s.shots == 0 && s.pointer_taps == 0, what);
}

// Steps 4 (on the ground, in the fight) and 0xc (the sky fight, in the air): a punch is X, an open hand's trigger B
void blow(int step, bool air, bool fighting, bool by_punch, int style) {
    Way w;
    w.style = style;
    Session s(w);
    s.air = air, s.fighting = fighting, s.combat = fighting;
    s.begin(step);
    s.run(0.8);
    if (by_punch) {
        s.punch(1);
    } else {
        s.trig(0) = 1.0f;
        s.run(0.3);
        s.trig(0) = 0.0f;
        s.run(0.3);
    }
    char what[220];
    std::snprintf(what, sizeof what, "step 0x%x (%s, %s), %s, %s: done %d (X %d, B %d, R2 %d, webs %d)", step, air ? "in the air" : "on the ground",
                  fighting ? "in the fight" : "not in its states", style_name(style), by_punch ? "a punch" : "an open hand's trigger",
                  s.done, s.x_rises, s.b_rises, s.r2_rises, s.shots);
    say(s.done == 1 && s.last_done == step && s.r2_rises == 0 && s.shots == 0, what);
}

// Steps 6 (Tutorial_Move, in the fight) and 0x10 (the sky fight, in the air): a lean or a palm push is Y
void dodge(int step, bool air, bool fighting, bool by_palm) {
    Way w;
    Session s(w);
    s.air = air, s.fighting = fighting, s.combat = fighting;
    s.begin(step);
    s.run(0.8);
    if (by_palm) s.palm(1);
    else s.lean();
    char what[200];
    std::snprintf(what, sizeof what, "step 0x%x (%s, %s), %s: Y, done %d (Y %d)", step, air ? "in the air" : "on the ground",
                  fighting ? "in the fight" : "not in its states", by_palm ? "a palm pushed out" : "a lean", s.done, s.y_rises);
    say(s.done == 1 && s.last_done == step, what);
}

// ---- the steps answered by A, Menu, the skill button: as they were (cov38), the pointer still there for the held one ------------
void others() {
    struct Case {
        int step;
        bool quest::Controls::*button;
        const char* what;
    } const cases[] = {{0x1f, &quest::Controls::a, "the boss coming card (0x1f, button +0x38): A"},
                       {0x3d, &quest::Controls::a, "Tutorial_4's card (0x3d, button +0x38): A"},
                       {0x14, &quest::Controls::a, "Tips (0x14): A"},
                       {0x1b, &quest::Controls::a, "the photo tutorial (0x1b): A"},
                       {0x1d, &quest::Controls::a, "the photo tutorial (0x1d): A"},
                       {0x2b, &quest::Controls::a, "the skill button's card (0x2b, widget 37): A (the D-pad's left)"},
                       {0x12, &quest::Controls::menu, "Tutorial_Map (0x12): a tap of Menu (the MiniMap)"},
                       {0x23, &quest::Controls::menu, "the map's held step (0x23): a tap of Menu (the MiniMap)"},
                       {0x33, &quest::Controls::menu, "the map's step 0x33: a tap of Menu (the MiniMap)"}};
    for (const Case& k : cases) {
        Way w;
        Session s(w);
        s.begin(k.step);
        s.run(0.8);
        s.c.*k.button = true;
        s.run(0.15);
        s.c.*k.button = false;
        s.run(0.3);
        char what[200];
        std::snprintf(what, sizeof what, "%s: done %d, no jump (R2 %d), no web (%d)", k.what, s.done, s.r2_rises, s.shots);
        say(s.done == 1 && s.last_done == k.step && s.r2_rises == 0 && s.shots == 0, what);
    }
}

// ---- session 42: the cards a trigger taps, the seal, the walk; nothing pressed by itself -----------------------------------------
const char* step_name(int step) {
    switch (step) {
        case 0x1f: return "the boss coming card (0x1f)";
        case 0x3d: return "Tutorial_4's aim card (0x3d)";
        case 0x2b: return "the skill button's card (0x2b)";
        case 0x12: return "Tutorial_Map's card (0x12)";
        case 0x23: return "the shop's map card (0x23, held)";
        case 0x33: return "SideMission007's map card (0x33)";
        default: return "a step";
    }
}
// A card that stops the game's time and waits for a tap (of itself, the skill button or the minimap): one fresh trigger pull,
// open hand or fist, aimed at the HUD's panel or not, in either style, on the ground or in the air, is its tap (A, the D-pad's
// left, Menu as the game takes it); no web, no swing, no jump, no B; the pointer takes nothing
void card_tap(int step, int style, bool fist, bool at_panel, bool air) {
    Way w;
    w.style = style, w.at_panel = at_panel;
    Session s(w);
    s.air = air && step != 0x2b;  // (the skill button is a thing of the ground)
    s.begin(step);
    s.run(0.8);
    if (fist) s.grip(0) = 1.0f;
    s.run(0.3);
    s.trig(0) = 1.0f;
    s.run(0.25);
    s.trig(0) = 0.0f;
    s.grip(0) = 0.0f;
    s.run(0.3);
    char what[260];
    std::snprintf(what, sizeof what, "%s, %s, %s's trigger aimed %s%s: its tap, done %d (A %d, D-pad left %d, Menu %d; R2 %d, B %d, "
                  "webs %d, flips %d, the pointer %d)", step_name(step), style_name(style), fist ? "a fist" : "an open hand",
                  at_panel ? "at the HUD's panel" : "off it", s.air ? ", in the air" : "", s.done, s.a_rises, s.dleft_rises,
                  s.menu_rises, s.r2_rises, s.b_rises, s.shots, s.flips, s.pointer_taps);
    say(s.done == 1 && s.last_done == step && s.r2_rises == 0 && s.b_rises == 0 && s.shots == 0 && s.flips == 0 &&
            s.pointer_taps == 0 && s.a_rises + s.dleft_rises + s.menu_rises == 1,
        what);
}
// A trigger held as the card comes (from a swing, a fight) is not its tap: the card stays until it is let go and pulled again
void card_held(int step) {
    Way w;
    Session s(w);
    s.trig(1) = 1.0f;
    s.run(0.3);
    s.begin(step);
    s.run(1.5);
    const int before = s.done;
    s.trig(1) = 0.0f;
    s.run(0.3);
    s.trig(1) = 1.0f;
    s.run(0.25);
    s.trig(1) = 0.0f;
    s.run(0.3);
    char what[220];
    std::snprintf(what, sizeof what, "%s: a trigger held as it came is not its tap (done %d while held); let go and pulled: done %d",
                  step_name(step), before, s.done);
    say(before == 0 && s.done == 1 && s.last_done == step, what);
}
// Tutorial_4's card says to aim with the right stick: its push is the tap too (the game takes the left stick's or A alone);
// on the other cards the right stick is no tap (it turns, as ever)
void card_stick() {
    for (const int step : {0x3d, 0x1f}) {
        Way w;
        Session s(w);
        s.begin(step);
        s.run(0.8);
        s.c.right_x = 0.9f;
        s.run(0.4);
        s.c.right_x = 0.0f;
        s.run(0.3);
        char what[200];
        std::snprintf(what, sizeof what, "%s: the right stick pushed: %s (done %d, A %d)", step_name(step),
                      step == 0x3d ? "its tap" : "no tap", s.done, s.a_rises);
        say(step == 0x3d ? s.done == 1 && s.a_rises == 1 : s.done == 0 && s.a_rises == 0, what);
    }
}
// A minimap card the game never takes: four taps, then the triggers are his again (a web in Physics), until it is another
void card_trust() {
    Way w;
    Session s(w);
    s.deaf = true;
    s.begin(0x12);
    s.run(0.8);
    for (int k = 0; k < 4; k++) {
        s.trig(1) = 1.0f;
        s.run(0.2);
        s.trig(1) = 0.0f;
        s.run(0.3);
    }
    const int menus = s.menu_rises, shots = s.shots;
    s.trig(1) = 1.0f;
    s.run(0.3);
    s.trig(1) = 0.0f;
    s.run(0.3);
    char what[220];
    std::snprintf(what, sizeof what, "a minimap card the game does not take: 4 taps (Menu %d, webs %d), the 5th pull is his web "
                  "again (Menu %d, webs %d)", menus, shots, s.menu_rises, s.shots);
    say(menus == 4 && shots == 0 && s.menu_rises == 4 && s.shots == 1, what);
}
// The stunned enemy's seal (0x3f: time stopped, not held, he may be out of the game's combat states as it comes): an open
// hand's trigger is B, held as long as it is; a fist's trigger is nothing; never a web, never R2
void seal(int style, bool fighting, bool fist) {
    Way w;
    w.style = style;
    Session s(w);
    s.fighting = s.combat = fighting;
    s.begin(0x3f);
    s.run(0.8);
    if (fist) s.grip(1) = 1.0f;
    s.run(0.3);
    s.trig(1) = 1.0f;
    s.run(0.6);
    s.trig(1) = 0.0f;
    s.grip(1) = 0.0f;
    s.run(0.3);
    char what[220];
    std::snprintf(what, sizeof what, "the seal's card (0x3f), %s, %s, %s's trigger: %s (done %d, B %d, R2 %d, webs %d)",
                  style_name(style), fighting ? "in the fight's states" : "out of them", fist ? "a fist" : "an open hand",
                  fist ? "nothing" : "B, the step done", s.done, s.b_rises, s.r2_rises, s.shots);
    say(fist ? s.done == 0 && s.b_rises == 0 && s.r2_rises == 0 && s.shots == 0
             : s.done == 1 && s.last_done == 0x3f && s.b_rises == 1 && s.r2_rises == 0 && s.shots == 0,
        what);
}
// The walk's card (0x21): the left stick, as ever (the V-pad)
void walk() {
    Way w;
    Session s(w);
    s.begin(0x21);
    s.run(0.8);
    s.c.left_y = 0.8f;
    s.run(0.3);
    s.c.left_y = 0.0f;
    s.run(0.2);
    say(s.done == 1 && s.last_done == 0x21 && s.r2_rises == 0, "the walk's card (0x21): the left stick moves him, the step done");
}
// Nothing of his, nothing pressed: every step of the table up for 5 s, on the ground and in the air, in a fight's states and
// not, in both styles, his hands and head still, then swaying gently and the grips closed alone (fists, no trigger): no press
// of R2, A, B, X, Y, Menu or the D-pad's left, and the step stays
void quiet_all() {
    int bad = 0, tried = 0;
    for (const int step : {2, 4, 6, 8, 10, 0xc, 0x10, 0x12, 0x19, 0x1f, 0x21, 0x23, 0x2b, 0x33, 0x3d, 0x3f}) {
        for (int style = 0; style < 2; style++) {
            for (int where = 0; where < 4; where++) {
                Way w;
                w.style = style;
                Session s(w);
                s.air = where & 1;
                s.fighting = s.combat = (where & 2) != 0;
                s.begin(step);
                s.run(2.5);
                s.grip(0) = s.grip(1) = 1.0f;  // fists, no trigger
                for (int k = 0; k < 180; k++) {
                    const float t = static_cast<float>(k) / 72.0f;
                    s.hand_off[0] = Vec3{0.05f * std::sin(t * 2.0f), 0.04f * std::sin(t * 1.3f), 0};
                    s.hand_off[1] = Vec3{-0.05f * std::sin(t * 1.7f), 0.03f * std::sin(t * 2.1f), 0};
                    s.head.x = 0.03f * std::sin(t * 1.1f);
                    s.frame();
                }
                tried++;
                const int presses = s.r2_rises + s.a_rises + s.b_rises + s.x_rises + s.y_rises + s.menu_rises + s.dleft_rises;
                if (presses != 0 || s.step != step || s.flips != 0) {
                    if (bad < 6) {
                        std::printf("  step 0x%x %s %s%s: R2 %d A %d B %d X %d Y %d Menu %d D-left %d flips %d, step now 0x%x\n", step,
                                    style_name(style), s.air ? "in the air" : "on the ground", s.fighting ? " fighting" : "",
                                    s.r2_rises, s.a_rises, s.b_rises, s.x_rises, s.y_rises, s.menu_rises, s.dleft_rises, s.flips,
                                    s.step);
                    }
                    bad++;
                }
            }
        }
    }
    char what[200];
    std::snprintf(what, sizeof what, "nothing of his, nothing pressed: every step of the table, both styles, ground and air, fight "
                  "or not, still then swaying with fists (%d runs, %d pressed)", tried, bad);
    say(bad == 0 && tried == 128, what);
}
// A step left on in the manager without its hold or its card (a graph torn down mid-step): the triggers are his, as ever
void stale_trigger() {
    for (const int step : {10, 0x12, 0x1f, 0x3f}) {
        Way w;
        w.world_holds = false;
        Session s(w);
        s.air = true;
        s.gm.stale(step);
        s.run(0.5);
        s.trig(1) = 1.0f;
        s.run(0.3);
        s.trig(1) = 0.0f;
        s.run(0.3);
        char what[200];
        std::snprintf(what, sizeof what, "step 0x%x left on without its hold or card: a trigger is his web, as ever (webs %d; R2 %d "
                      "A %d B %d Menu %d)", step, s.shots, s.r2_rises, s.a_rises, s.b_rises, s.menu_rises);
        say(s.shots == 1 && s.r2_rises + s.a_rises + s.b_rises + s.menu_rises == 0, what);
    }
}

// ---- revt43 (the review of session 42) -----------------------------------------------------------------------------------------
// A real trigger is pulled over several frames: it shows at least one frame between 0.3 and 0.55 on its way down (at 72 frames
// a second a pull of 40 ms from rest to full passes that band in about 10 ms; at the 33 frames a second of the owner's logs
// often in a frame of its own). A card's tap must take such a pull as it takes one that jumps in a frame.
void ramp_pull(Session& s, int h) {
    s.trig(h) = 0.2f;
    s.frame();
    s.trig(h) = 0.45f;
    s.frame();
    s.trig(h) = 0.7f;
    s.frame();
    s.trig(h) = 1.0f;
}
void card_ramp(int step, int style, bool fist) {
    Way w;
    w.style = style, w.at_panel = false;
    Session s(w);
    s.begin(step);
    s.run(0.8);
    if (fist) s.grip(1) = 1.0f;
    s.run(0.3);
    ramp_pull(s, 1);
    s.run(0.25);
    s.trig(1) = 0.0f;
    s.grip(1) = 0.0f;
    s.run(0.3);
    char what[260];
    std::snprintf(what, sizeof what, "%s, %s, %s's trigger pulled as a real one is (a frame at 0.45 on its way): its tap, done %d "
                  "(A %d, D-pad left %d, Menu %d; R2 %d, B %d, webs %d)", step_name(step), style_name(style),
                  fist ? "a fist" : "an open hand", s.done, s.a_rises, s.dleft_rises, s.menu_rises, s.r2_rises, s.b_rises, s.shots);
    say(s.done == 1 && s.last_done == step && s.a_rises + s.dleft_rises + s.menu_rises == 1 && s.r2_rises == 0 &&
            s.b_rises == 0 && s.shots == 0,
        what);
}
// The same real pull on the steps that already took it (guards): the jump (R2) and the seal (B)
void ramp_others() {
    for (int style = 0; style < 2; style++) {
        Way w;
        w.style = style, w.at_panel = false;
        Session s(w);
        s.air = true;
        s.begin(10);
        s.run(0.8);
        ramp_pull(s, 1);
        s.run(0.3);
        char what[200];
        std::snprintf(what, sizeof what, "Tutorial_Fly's fall, %s, a real pull: R2, the step done (done %d, R2 %d)", style_name(style),
                      s.done, s.r2_rises);
        say(s.done == 1 && s.last_done == 10, what);
        Session t(w);
        t.begin(0x3f);
        t.run(0.8);
        ramp_pull(t, 1);
        t.run(0.4);
        t.trig(1) = 0.0f;
        t.run(0.3);
        std::snprintf(what, sizeof what, "the seal's card (0x3f), %s, a real pull of an open hand: B, done %d (B %d)", style_name(style),
                      t.done, t.b_rises);
        say(t.done == 1 && t.last_done == 0x3f && t.b_rises == 1, what);
    }
}
// Physics: a trigger already held (its web out: on the roof caught or not, in the fall one that missed) as a Jump or Web-swing card
// comes is not its answer (the Controls line: "let go and pull again"): no R2 while it stays held; let go and pulled again, it is
void jump_held(int step, bool world_holds) {
    Way w;
    w.style = 0, w.at_panel = false, w.world_holds = world_holds;
    Session s(w);
    s.air = step == 10;
    s.trig(1) = 1.0f;  // his web, before the card
    s.run(0.6);
    const int shots = s.shots;
    s.clear();
    s.begin(step);
    s.run(1.5);
    const int before = s.done, r2_before = s.r2_rises;
    s.trig(1) = 0.0f;
    s.run(0.3);
    s.trig(1) = 1.0f;
    s.run(0.3);
    char what[260];
    std::snprintf(what, sizeof what, "Physics, %s, a trigger held (its web out%s) as it came: not its answer (done %d, R2 %d while held); "
                  "let go and pulled again: done %d", step == 8 ? "Tutorial_Fly's Jump card (step 8, on the roof)"
                  : "Tutorial_Fly's Web-swing card (step 10, in the fall)", world_holds ? ", caught" : ", missed", before, r2_before,
                  s.done);
    say(shots == 1 && before == 0 && r2_before == 0 && s.done == 1 && s.last_done == step, what);
}

// ---- phot43 (revt43's P3) -------------------------------------------------------------------------------------------------------
// The tutorial's photo steps 0x1b and 0x1d (Tutorial_Photo, the photo mode up: A, the shutter, ends them; 0x347a40, 0x347b3c): a
// real pull of either trigger, a fist's or an open hand's, in first person and third, in both styles, is the shutter, the step
// done; no web, no jump, no B. Up to 0.6.6 a fist's was spent at 0.3 (a fist's trigger is nothing outside the photo mode) and the
// shutter wanted it unspent at 0.55: the step stayed.
void photo_step(int step, bool fist) {
    int runs = 0, ok = 0;
    for (int style = 0; style < 2; style++)
        for (const bool first : {true, false})
            for (int h = 0; h < 2; h++) {
                Way w;
                w.style = style, w.first = first, w.at_panel = false;
                Session s(w);
                s.begin(step);
                s.gm.photo(true);
                s.run(0.8);
                if (fist) s.grip(h) = 1.0f;
                s.run(0.3);
                s.clear();
                ramp_pull(s, h);
                s.run(0.25);
                s.trig(h) = 0.0f;
                s.grip(h) = 0.0f;
                s.run(0.3);
                runs++;
                if (s.done == 1 && s.last_done == step && s.a_rises == 1 && s.r2_rises == 0 && s.b_rises == 0 && s.shots == 0) {
                    ok++;
                } else if (runs - ok <= 2) {
                    std::printf("  step 0x%x %s %s, the %s hand: done %d (A %d; R2 %d, B %d, webs %d)\n", step, style_name(style),
                                first ? "first person" : "third person", h == 0 ? "left" : "right", s.done, s.a_rises, s.r2_rises,
                                s.b_rises, s.shots);
                }
            }
    char what[260];
    std::snprintf(what, sizeof what, "the photo tutorial (0x%x, the photo mode up), %s's trigger pulled as a real one is (a frame at "
                  "0.45 on its way), either hand, first and third person, both styles: the shutter, the step done: %d of %d", step,
                  fist ? "a fist" : "an open hand", ok, runs);
    say(ok == runs, what);
}

}  // namespace

int main() {
    reader();
    for (int style = 0; style < 2; style++) {
        for (int at = 0; at < 2; at++) fly_fall(style, at == 0, false, true);
        fly_fall(style, true, true, true);
        fly_whole(style, true);
        fly_whole(style, false);
        fly_a(style);
    }
    fly_fall(0, false, false, false);
    fly_quiet();
    for (int style = 0; style < 2; style++) move_web(style);
    blow(4, false, true, true, 0);
    blow(4, false, false, false, 0);
    blow(4, false, true, false, 1);
    blow(0xc, true, false, true, 0);
    blow(0xc, true, false, false, 0);
    blow(0xc, true, false, false, 1);
    dodge(6, false, true, false);
    dodge(6, false, true, true);
    dodge(0x10, true, false, false);
    dodge(0x10, true, false, true);
    others();
    // session 42
    for (const int step : {0x1f, 0x3d, 0x2b, 0x12, 0x23, 0x33}) {
        for (int style = 0; style < 2; style++) card_tap(step, style, false, true, false);
        card_tap(step, 0, true, false, false);
        card_tap(step, 1, false, false, true);
        card_held(step);
    }
    card_stick();
    card_trust();
    for (int style = 0; style < 2; style++) {
        seal(style, false, false);
        seal(style, true, false);
    }
    seal(0, false, true);
    walk();
    quiet_all();
    stale_trigger();
    // revt43
    for (const int step : {0x1f, 0x3d, 0x2b, 0x12, 0x23, 0x33}) {
        for (int style = 0; style < 2; style++) card_ramp(step, style, false);
        card_ramp(step, 0, true);
    }
    ramp_others();
    // (a web caught in the air is the swing itself, R2 held already: the game takes that as ever; not a case here)
    jump_held(8, true);
    jump_held(8, false);
    jump_held(10, false);
    // phot43
    for (const int step : {0x1b, 0x1d}) {
        for (const bool fist : {false, true}) photo_step(step, fist);
    }
    std::printf("%s\n", g_failed == 0 ? "tutorial_test: all hold" : "tutorial_test: FAILED");
    return g_failed == 0 ? 0 : 1;
}
