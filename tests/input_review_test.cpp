// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.6 (session 40, the independent review of the input): random hours of a player and of the game through
// Motion::update (motion.cpp), every button, stick, trigger, grip, hand and head movement, in play, fights, the air, swings,
// walls, climbs, menus and scenes, with every setting.
//  - mode "diff": with nothing of 0.6.6's up (no swipe arrow, tap widget, card, photo, chase, boss target, skill button, quick
//    item, falling person or mail) the game must get BIT FOR BIT what 0.6.5 gave it, and the lead every event: built twice
//    (-DMOTION_065 against tests/motion_065, 0.6.5's own motion.h/.cpp, frozen; and against today's), each prints a hash a block
//    of frames; tools/test_input_review.py compares them and shows the first frame that differs ("dump <run> <block>").
//    0.6.9 (fix15) changed two things of his on purpose, in both builds the same frames are left out of the hash (Deliberate069
//    below, from the inputs alone): A for the rest of a press that was in the air with nothing of the game's taking it (it is
//    kept from the game then: tests/motion_test.cpp), the move stick's click's L2 in its first 0.4 s (L2 at 0.4 s, or at once
//    with a face button: 0.2 s until 0.6.8), and the face buttons 0.05 s after one pressed in that time (held back 0.03 s).
//  - mode "guard" (today's only): the same player with 0.6.6's asks coming and going at random: the rules every press must keep
//    (no L1 or D-pad left where nothing takes it, nothing held on, A and the jump given back, the view not turned by an arrow ...).
// Build and run: python -I tools/test_input_review.py. Exit 0 when every case holds.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "vr/motion.h"

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

namespace {

constexpr double kStep = 1.0 / 72.0;
constexpr int kBlock = 72 * 10;  // frames a hash

struct Rng {
    std::uint32_t s;
    float u() {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>((s >> 8) & 0xffffff) / 16777215.0f;
    }
    float in(float a, float b) { return a + (b - a) * u(); }
    bool p(float q) { return u() < q; }
    int n(int k) { return std::min(k - 1, static_cast<int>(u() * static_cast<float>(k))); }
};

Vec3 ease(Vec3 a, Vec3 b, double t, double t0, double len) {
    const float k = static_cast<float>(std::clamp((t - t0) / std::max(len, 1e-3), 0.0, 1.0));
    const float s = k * k * (3 - 2 * k);
    return a + (b - a) * s;
}

// A button pressed now and then: short taps, presses, long holds.
struct Button {
    bool on = false;
    double until = 0;
    void step(Rng& r, double t, float often, float shorts = 0.4f) {
        if (t < until) return;
        on = !on;
        if (on) {
            const float k = r.u();
            until = t + (k < shorts ? r.in(0.02f, 0.19f) : k < 0.85f ? r.in(0.2f, 0.7f) : r.in(0.7f, 3.0f));
        } else {
            until = t + r.in(0.05f, 1.0f) / std::max(0.02f, often);
        }
    }
};

struct Stick {
    float x = 0, y = 0;
    double until = 0;
    void step(Rng& r, double t) {
        if (t < until) return;
        const float k = r.u();
        if (k < 0.4f) {
            x = y = 0;
            until = t + r.in(0.1f, 2.0f);
        } else if (k < 0.7f) {  // a flick to a side
            const int s = r.n(4);
            const float m = r.in(0.75f, 1.0f);
            x = s == 0 ? m : s == 1 ? -m : r.in(-0.2f, 0.2f);
            y = s == 2 ? m : s == 3 ? -m : r.in(-0.2f, 0.2f);
            until = t + r.in(0.06f, 0.5f);
        } else {
            const float a = r.in(0, 6.2832f), m = r.in(0.1f, 1.0f);
            x = m * std::cos(a), y = m * std::sin(a);
            until = t + r.in(0.1f, 2.5f);
        }
    }
};

struct Trigger {
    float v = 0, to = 0;
    double until = 0;
    void step(Rng& r, double t, float often) {
        if (t >= until) {
            if (to > 0.2f) {
                to = 0;
                until = t + r.in(0.05f, 1.5f) / std::max(0.05f, often);
            } else {
                const float k = r.u();
                to = k < 0.75f ? 1.0f : r.in(0.25f, 0.7f);
                until = t + (r.p(0.4f) ? r.in(0.03f, 0.2f) : r.in(0.2f, 3.0f));
            }
        }
        v += std::clamp(to - v, -0.25f, 0.25f);  // (a pull takes a few frames)
    }
};

// The player and the game around him (the inputs both builds get alike).
struct World {
    Rng r;
    MotionSettings set;
    bool first = true;
    bool move_by_head = true;  // (the option)
    // what is around him
    int scene = 0;  // 0 ground, 1 fight, 2 air, 3 swing, 4 wall, 5 climb, 6 the game's menus, 7 a scene (play off)
    double scene_until = 0;
    bool calm = false;  // on his feet, his hands free: a button of the game's up, nothing pressed (the reach's, the sling's)
    std::uint32_t calm_buttons = 0;
    bool prompt = false, finisher = false, pointer = false, cam_known = true;
    std::uint32_t buttons = 0;
    double prompt_until = 0, pointer_until = 0;
    bool web_held[2] = {false, false}, web_cut[2] = {false, false}, web_down[2] = {false, false};
    int grip_hand = -1;
    bool climb_hand[2] = {false, false}, climb_r2 = false;
    Vec3 web_dir[2];
    float cam_yaw = 0, anchor_yaw = 0;
    // him
    Button a, b, x, y, menu, lc, rc;
    Stick ls, rs;
    Trigger tr[2];
    float grip[2] = {0, 0};
    double grip_until[2] = {0, 0};
    Vec3 from[2], to[2];
    double t0[2] = {0, 0}, len[2] = {0.1, 0.1}, stay[2] = {0, 0};
    bool lost[2] = {false, false};
    // a reach or the slingshot: the hand's grip and trigger as the move wants them, until
    float force_grip[2] = {0, 0};
    double force_until[2] = {0, 0};
    int act = 0;  // the slingshot, both hands: near him, out together, drawn back, opened (4..1)
    bool act_fists = true;
    double lost_until[2] = {0, 0};
    Vec3 head_from{0, 1.6f, 0}, head_to{0, 1.6f, 0};
    double head_t0 = 0, head_len = 0.1, head_stay = 0;
    float yaw_from = 0, yaw_to = 0;
    double yaw_t0 = 0, yaw_len = 0.1, yaw_stay = 0.2;
    bool views = true;
    double views_until = 0;

    explicit World(std::uint32_t seed) : r{seed * 2654435761u + 12345u} {
        for (int k = 0; k < 4; k++) r.u();
        set.gestures = r.p(0.85f);
        set.head_dodge = r.p(0.85f);
        set.swing_steer = r.p(0.8f);
        set.palm_counter = r.p(0.85f);
        set.punch_speed = r.p(0.7f) ? 2.0f : r.in(1.4f, 3.0f);
        set.punch_early = r.p(0.8f);
        set.turn = r.p(0.7f) ? 1 : 0;
        set.snap_degrees = r.p(0.7f) ? 45.0f : 30.0f;
        set.turn_speed = r.in(0.5f, 2.0f);
        set.left_handed = r.p(0.2f);
        set.deadzone = r.p(0.8f) ? 0.15f : r.in(0.05f, 0.3f);
        set.reach_prompts = r.p(0.85f);
        set.slingshot = r.p(0.85f);
        set.air_flip = r.p(0.85f);
        set.swing_style = r.p(0.75f) ? 0 : 1;
        first = r.p(0.75f);
        move_by_head = r.p(0.85f);
        anchor_yaw = r.in(-3, 3);
        cam_yaw = r.in(-3, 3);
        for (int h = 0; h < 2; h++) from[h] = to[h] = Vec3{h == 0 ? -0.2f : 0.2f, 1.05f, -0.1f};
    }
    bool play() const { return scene <= 5; }
    bool menus() const { return scene == 6; }

    void step(double t) {
        if (t >= scene_until) {
            const float k = r.u();
            scene = k < 0.25f ? 0 : k < 0.5f ? 1 : k < 0.62f ? 2 : k < 0.72f ? 3 : k < 0.78f ? 4 : k < 0.86f ? 5 : k < 0.95f ? 6 : 7;
            scene_until = t + r.in(0.4f, 7.0f);
            calm = scene == 0 && r.p(0.35f);
            static const int kCalmBits[4] = {0, 2, 3, 6};
            calm_buttons = 1u << kCalmBits[r.n(4)];
            for (int h = 0; h < 2; h++) {
                web_held[h] = scene == 3 ? r.p(0.6f) : scene == 2 ? r.p(0.2f) : r.p(0.05f);
                climb_hand[h] = scene == 5 && r.p(0.6f);
                const float aa = r.in(0, 6.28f), ee = r.in(-0.3f, 1.2f);
                web_dir[h] = r.p(0.7f) ? Vec3{std::cos(aa) * std::cos(ee), std::sin(ee), std::sin(aa) * std::cos(ee)} : Vec3{0, 0, 0};
            }
            grip_hand = scene == 3 && r.p(0.15f) ? r.n(2) : -1;
            if (r.p(0.1f)) anchor_yaw = r.in(-3, 3);  // (a recentre)
        }
        if (t >= prompt_until) {
            prompt = r.p(0.3f);
            finisher = prompt && r.p(0.3f);
            static const int kBits[6] = {0, 2, 3, 6, 1, 5};
            buttons = 0;
            if (prompt) {
                buttons = finisher ? (1u << 18) : (1u << kBits[r.n(6)]);
                if (r.p(0.2f)) buttons |= 1u << kBits[r.n(6)];
            }
            prompt_until = t + r.in(0.2f, 4.0f);
        }
        if (t >= pointer_until) {
            pointer = r.p(0.08f);
            cam_known = r.p(0.93f);
            pointer_until = t + r.in(0.1f, 2.0f);
        }
        for (int h = 0; h < 2; h++) {
            web_cut[h] = r.p(0.01f);
            web_down[h] = r.p(0.008f);
        }
        climb_r2 = scene == 5 && r.p(0.03f);
        cam_yaw += r.in(-0.02f, 0.02f) + (rs.x != 0 ? 0.03f * rs.x : 0.0f);
        // him
        a.step(r, t, 0.35f);
        b.step(r, t, 0.15f);
        x.step(r, t, 0.15f);
        y.step(r, t, 0.12f);
        menu.step(r, t, 0.01f);
        lc.step(r, t, 0.08f, 0.6f);
        rc.step(r, t, 0.08f, 0.5f);
        ls.step(r, t);
        rs.step(r, t);
        const auto done = [&](int h) { return t > t0[h] + len[h] + stay[h]; };
        if (act > 0 || (done(0) && done(1) && r.p(calm && calm_buttons == (1u << 6) ? 0.3f : 0.03f))) {
            if (act == 0) act = 5, act_fists = r.p(0.8f);
            if (done(0) && done(1)) {
                act--;
                const float back = r.in(0.15f, 0.45f), apart = r.in(0.08f, 0.2f);
                const double l = act == 3 ? r.in(0.3f, 0.6f) : act == 2 ? r.in(0.15f, 0.7f) : 0.2;
                const double st = act == 3 ? r.in(0.2f, 1.0f) : act == 2 ? r.in(0.0f, 0.3f) : 0.3;
                for (int h = 0; h < 2; h++) {
                    const float side = h == 1 ? 1.0f : -1.0f;
                    const Vec3 was = to[h];
                    from[h] = was;
                    to[h] = act == 4   ? Vec3{side * 0.2f, 1.05f, 0.0f}
                            : act == 3 ? Vec3{side * apart, 1.28f, act_fists ? -0.30f : -0.40f}
                            : act == 2 ? was + Vec3{0, -0.03f, back}
                                       : was;
                    t0[h] = t, len[h] = l, stay[h] = st;
                    force_grip[h] = act_fists && act > 1 ? 1.0f : 0.0f;
                    force_until[h] = t + l + st;
                }
            }
        }
        for (int h = 0; h < 2; h++) {
            tr[h].step(r, t, 0.4f);
            if (t >= grip_until[h]) {
                grip[h] = grip[h] > 0.5f ? (r.p(0.2f) ? 0.4f : 0.0f) : (r.p(0.7f) ? 1.0f : 0.6f);
                grip_until[h] = t + r.in(0.1f, 3.0f);
            }
            if (t >= lost_until[h]) {
                lost[h] = r.p(0.01f);
                lost_until[h] = t + (lost[h] ? r.in(0.02f, 0.5f) : r.in(1.0f, 20.0f));
            }
            if (act == 0 && t > t0[h] + len[h] + stay[h]) {
                const Vec3 was = to[h];
                from[h] = was;
                const float side = h == 1 ? 1.0f : -1.0f, k = r.u();
                if (k < (calm ? 0.4f : 0.08f)) {  // a reach for a button: an open hand out ahead, held still
                    to[h] = Vec3{side * r.in(0.0f, 0.15f), r.in(1.25f, 1.42f), r.in(-0.62f, -0.5f)};
                    len[h] = r.in(0.2f, 0.6f);
                    stay[h] = r.in(0.3f, 1.5f);
                    force_grip[h] = 0;
                    force_until[h] = t + len[h] + stay[h];
                } else if (k < 0.3f) {  // a blow: out fast, any way
                    const Vec3 way = Vec3{r.in(-0.6f, 0.6f), r.in(-0.5f, 0.7f), -1.0f};
                    const float l = quest::length(way), d = r.in(0.15f, 0.45f);
                    to[h] = Vec3{side * 0.15f, 1.3f, -0.05f} + way * (d / l);
                    len[h] = d / r.in(1.5f, 4.5f) * 1.5;
                    stay[h] = r.in(0.0f, 0.3f);
                } else if (k < 0.45f) {  // a sweep to a side, up or down
                    const int s = r.n(4);
                    const Vec3 way = s == 0 ? Vec3{1, 0, 0} : s == 1 ? Vec3{-1, 0, 0} : s == 2 ? Vec3{0, 1, 0} : Vec3{0, -1, 0};
                    to[h] = was + way * r.in(0.15f, 0.5f);
                    len[h] = r.in(0.08f, 0.4f);
                    stay[h] = r.in(0.0f, 0.4f);
                } else if (k < 0.55f) {  // pulled back toward him
                    to[h] = was + Vec3{0, r.in(-0.1f, 0.05f), r.in(0.15f, 0.35f)};
                    len[h] = r.in(0.08f, 0.3f);
                    stay[h] = r.in(0.0f, 0.3f);
                } else {
                    to[h] = Vec3{side * r.in(0.05f, 0.5f), r.in(0.8f, 1.8f), r.in(-0.6f, 0.2f)};
                    len[h] = r.in(0.1f, 0.9f);
                    stay[h] = r.in(0.0f, 1.0f);
                }
                to[h].y = std::clamp(to[h].y, 0.6f, 2.1f);
                t0[h] = t;
            }
        }
        if (t > head_t0 + head_len + head_stay) {
            head_from = head_to;
            const float k = r.u();
            if (k < 0.2f) {  // a lean or a duck, quick
                const int s = r.n(3);
                head_to = Vec3{0, 1.6f, 0} + (s == 0 ? Vec3{0.3f, -0.05f, 0} : s == 1 ? Vec3{-0.3f, -0.05f, 0} : Vec3{0, -0.35f, 0});
                head_len = r.in(0.12f, 0.4f);
            } else {
                head_to = Vec3{r.in(-0.08f, 0.08f), r.in(1.5f, 1.65f), r.in(-0.08f, 0.08f)};
                head_len = r.in(0.2f, 1.0f);
            }
            head_stay = r.in(0.0f, 1.5f);
            head_t0 = t;
        }
        if (t > yaw_t0 + yaw_len + yaw_stay) {
            yaw_from = yaw_to;
            yaw_to = r.p(0.3f) ? r.in(-3.0f, 3.0f) : yaw_from + r.in(-0.4f, 0.4f);
            yaw_len = r.in(0.15f, 1.2f);
            yaw_stay = r.p(0.5f) ? r.in(1.0f, 6.0f) : 0.2;
            yaw_t0 = t;
        }
        if (t >= views_until) {
            views = !r.p(0.005f);
            views_until = t + (views ? r.in(2.0f, 30.0f) : r.in(0.02f, 0.3f));
        }
    }
    void put(double t, quest::FrameInfo& fi) const {
        fi.views_valid = views;
        const float yw = calm ? yaw_from
                              : yaw_from + (yaw_to - yaw_from) * static_cast<float>(std::clamp((t - yaw_t0) / yaw_len, 0.0, 1.0));
        const quest::Quat turn = quest::yaw_quat(yw);
        fi.head = quest::Pose{calm ? Vec3{0, 1.6f, 0} : ease(head_from, head_to, t, head_t0, head_len), turn};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = !lost[h];
            const bool aside = calm && act == 0 && t >= force_until[h];
            const Vec3 at = aside ? Vec3{h == 1 ? 0.25f : -0.25f, 0.95f, 0.05f} : ease(from[h], to[h], t, t0[h], len[h]);
            fi.hand_grip[h].position = quest::rotate(turn, at);
            const float pitch = 0.4f * std::sin(static_cast<float>(t) * (0.7f + 0.3f * static_cast<float>(h)));
            const quest::Quat tilt{std::sin(0.5f * pitch), 0, 0, std::cos(0.5f * pitch)};
            fi.hand_grip[h].orientation = turn * tilt;
            fi.hand_aim[h] = fi.hand_grip[h];
        }
        quest::Controls& c = fi.controls;
        c.a = a.on && !calm, c.b = b.on && !calm, c.x = x.on && !calm, c.y = y.on && !calm, c.menu = menu.on;
        c.left_click = lc.on, c.right_click = rc.on;
        c.left_x = ls.x, c.left_y = ls.y, c.right_x = rs.x, c.right_y = rs.y;
        const bool forced[2] = {t < force_until[0], t < force_until[1]};
        c.left_trigger = forced[0] ? 0.0f : tr[0].v, c.right_trigger = forced[1] ? 0.0f : tr[1].v;
        c.left_grip = forced[0] ? force_grip[0] : grip[0], c.right_grip = forced[1] ? force_grip[1] : grip[1];
        if (calm) {  // (his hands free: no trigger, the walk let go)
            c.left_x *= 0.3f, c.left_y *= 0.3f;
            c.left_trigger = c.right_trigger = 0;
        }
    }
    void input(MotionInput& in, const quest::FrameInfo& fi, double now, float own_yaw) const {
        in.fi = &fi;
        in.now = now;
        in.dt = static_cast<float>(kStep);
        in.play = play();
        in.menus = menus();
        in.pointer_trigger = pointer;
        in.chord = fi.controls.left_click && fi.controls.right_click;
        const bool fight = scene == 1;
        in.combat = fight || (play() && scene == 0 && prompt && finisher);
        in.fighting = fight;
        in.in_air = scene == 2 || scene == 3;
        in.swinging = scene == 3;
        in.on_wall = scene == 4;
        in.climbing = scene == 5;
        in.climb_r2 = climb_r2;
        in.a_prompt = play() && (prompt || calm);
        in.finisher_prompt = play() && finisher;
        in.a_buttons = play() && first ? (calm ? calm_buttons : buttons) : 0;
        for (int h = 0; h < 2; h++) {
            in.web_held[h] = play() && web_held[h];
            in.web_dir[h] = web_dir[h];
            in.web_cut[h] = web_cut[h];
            in.web_down[h] = web_down[h];
            in.climb_hand[h] = play() && climb_hand[h];
        }
        in.web_grip_hand = play() ? grip_hand : -1;
        in.anchor_yaw = anchor_yaw;
        in.camera_yaw_known = cam_known;
        in.camera_yaw = cam_yaw;
        in.own_turn = first;  // (as tasm2vr.cpp: first person, whatever the game shows)
        in.move_by_head = first && move_by_head;
        in.own_minus_camera = first && cam_known ? quest::wrap_angle(own_yaw - cam_yaw) : 0.0f;
        in.pose_dt = static_cast<float>(kStep);
    }
};

// ---- the record of a frame (what the game and the lead get)
struct Hash {
    std::uint64_t h = 1469598103934665603ull;
    void add(const void* p, std::size_t n) {
        const auto* b = static_cast<const unsigned char*>(p);
        for (std::size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    }
    void d(double v) { add(&v, sizeof v); }
    void f(float v) { add(&v, sizeof v); }
    void i(int v) { add(&v, sizeof v); }
    void b(bool v) { const unsigned char c = v ? 1 : 0; add(&c, 1); }
};

void record(const PadOut& out, const MotionEvents& ev, const Motion& m, Hash& hs, char* line, std::size_t n) {
    for (double v : out.value) hs.d(v);
    for (int h = 0; h < 2; h++) {
        hs.b(ev.punched[h]), hs.f(ev.punch_peak[h]), hs.f(ev.stroke_peak[h]), hs.b(ev.stroke_done[h]), hs.b(ev.countered[h]);
        hs.b(ev.thwipped[h]), hs.b(ev.web_shot[h]), hs.b(ev.web_pulled[h]), hs.f(ev.pull_speed[h]), hs.b(ev.web_let_go[h]);
        hs.i(ev.aim[h].kind);
        hs.f(ev.aim[h].dir.x), hs.f(ev.aim[h].dir.y), hs.f(ev.aim[h].dir.z);
        hs.i(ev.shot_line[h].kind);
        hs.b(ev.reach.reached[h]);
    }
    hs.b(ev.x_by_gesture), hs.b(ev.dodged), hs.b(ev.swing_started), hs.b(ev.swing_ended), hs.i(ev.swing_hand), hs.b(ev.snap_turn);
    hs.i(ev.flip), hs.b(ev.a_jumped), hs.b(ev.climb_jump), hs.b(ev.finisher_by_punch), hs.b(ev.reach.slung), hs.i(ev.reach.shown);
    hs.i(ev.reach.told), hs.b(ev.reach.sling_aimed), hs.b(ev.reach.sling_drawn), hs.f(ev.reach.sling_pull);
    hs.f(m.own_yaw()), hs.b(m.turning());
    if (line != nullptr) {
        int k = 0;
        for (int c = 0; c < 22; c++) k += std::snprintf(line + k, n - static_cast<std::size_t>(k), "%g ", out.value[c]);
        std::snprintf(line + k, n - static_cast<std::size_t>(k),
                      "| punch %d%d thwip %d%d shot %d%d pulled %d%d letgo %d%d dodge %d swing %d/%d/%d snap %d flip %d ajump %d "
                      "climbjump %d fin %d reach %d%d%d shown %d yaw %.6f",
                      ev.punched[0], ev.punched[1], ev.thwipped[0], ev.thwipped[1], ev.web_shot[0], ev.web_shot[1], ev.web_pulled[0],
                      ev.web_pulled[1], ev.web_let_go[0], ev.web_let_go[1], ev.dodged, ev.swing_started, ev.swing_ended, ev.swing_hand,
                      ev.snap_turn, ev.flip, ev.a_jumped, ev.climb_jump, ev.finisher_by_punch, ev.reach.reached[0], ev.reach.reached[1],
                      ev.reach.slung, ev.reach.shown, m.own_yaw());
    }
}

constexpr int kRuns = 40;
constexpr double kRunSeconds = 480;  // 40 runs of 8 minutes: 1,382,400 frames

// What the random hours made him do (both builds print it: the same, or the test says where they part).
struct Tally {
    long frames = 0, punches = 0, thwips = 0, shots = 0, pulls = 0, dodges = 0, counters = 0, jumps = 0, flips = 0, snaps = 0;
    long reaches = 0, climb_jumps = 0, finishers = 0, a_frames = 0, r1_frames = 0, l2_frames = 0, r2_frames = 0, x_frames = 0;
    long y_frames = 0, b_frames = 0;
    long shown = 0, slung = 0, why[6] = {0, 0, 0, 0, 0, 0};
    void add(const PadOut& out, const MotionEvents& ev) {
        frames++;
        for (int h = 0; h < 2; h++) {
            punches += ev.punched[h], thwips += ev.thwipped[h], shots += ev.web_shot[h], pulls += ev.web_pulled[h];
            counters += ev.countered[h];
        }
        shown += ev.reach.shown >= 0, slung += ev.reach.slung;
        for (int k = 0; k < 6; k++) why[k] += ((ev.reach.why[0] | ev.reach.why[1]) >> k) & 1;
        dodges += ev.dodged, flips += ev.flip != 0, snaps += ev.snap_turn, reaches += ev.reach.press(), climb_jumps += ev.climb_jump;
        finishers += ev.finisher_by_punch;
        a_frames += out.value[14] > 0.5, r1_frames += out.value[12] > 0.5, l2_frames += out.value[1] > 0.5, r2_frames += out.value[2] > 0.5;
        x_frames += out.value[15] > 0.5, y_frames += out.value[13] > 0.5, b_frames += out.value[16] > 0.5;
    }
};

// 0.6.9 (fix15): what 0.6.9 changed on purpose, left out of both builds' records alike (see the top; nothing new is up in the
// diff: a_prompt is the World's, no tutorial A). From the inputs alone, as motion.cpp swaps them for the left-handed.
struct Deliberate069 {
    bool a_air = false, face_was = false, face_once = false;
    double click_at = -1, face_until = -1;
    void mask(const MotionInput& in, const MotionSettings& set, PadOut& out) {
        quest::Controls c = in.fi->controls;
        if (set.left_handed) {
            std::swap(c.left_click, c.right_click);
            const bool a = c.a, b = c.b;
            c.a = c.x, c.b = c.y, c.x = a, c.y = b;
        }
        const double now = in.now;
        // A: the rest of a press that had a frame in play, in the air, with no prompt
        if (!c.a) a_air = false;
        if (c.a && in.play && !in.menus && in.in_air && !in.a_prompt) a_air = true;
        if (a_air) out.value[14] = 0;
        // the move stick's click: its first 0.4 s, and a face button's press in it
        const bool face = c.a || c.b || c.x || c.y;
        if (!c.left_click) click_at = -1, face_once = false;
        else if (click_at < 0) click_at = now;
        const bool early = c.left_click && now - click_at < 0.40 + 1e-6;
        if (early) out.value[1] = 0;
        if (early && face && !face_was && !face_once) face_once = true, face_until = now + 0.05;
        if (now < face_until) out.value[13] = out.value[14] = out.value[15] = out.value[16] = 0;
        face_was = face;
    }
};

// mode diff: "<run> <block> <hash>" lines; dump: every frame of one block
int diff(int dump_run, int dump_block) {
    Tally all;
    long jumps_was = 0;
    for (int run = 0; run < kRuns; run++) {
        if (dump_run >= 0 && run != dump_run) continue;
        World w(static_cast<std::uint32_t>(run) + 1);
#ifndef MOTION_065
        w.set.one_throw = false;  // 0.6.10: the same (a fist only carried along by the other's throw)
        w.set.settle = false;  // 0.6.9 (inputs): the tracking's settle is new on purpose (tests/motion_test.cpp): off in the diff
        w.set.flip_twice = false;  // 1.0.1 (M4): new on purpose (tests/claims_test.cpp, the flip by two taps)
        w.set.web_taps = false;  // 0.6.9 (inputs O): a fight's taps are new on purpose (tests/web_taps_test.cpp): Off is the old B
        // 1.0.1 (item 51): the finisher by a fitting motion, the counter by a blow toward the warned side, the fist's contact are
        // new on purpose (tests/combat51_test.cpp): Off is the old motion, bit for bit
        w.set.finisher_motion = false;
        w.set.counter_strike = false;
        w.set.fist_contact = false;
        w.set.hand_swipes = 0;      // 1.0.1 (item 89c): an open hand's swipe is new on purpose (tests/combat87_test.cpp)
        w.set.own_strokes = false;  // 1.0.1 (session 87): a fist the body carries is no stroke (tests/combat87_test.cpp)
#endif
        Motion m;
        m.configure(w.set);
        Deliberate069 deliberate;
        Hash hs;
        double now = 1000.0 + 37.0 * run;
        const int frames = static_cast<int>(kRunSeconds * 72);
        for (int f = 0; f < frames; f++) {
            const double t = f * kStep;
            w.step(t);
            quest::FrameInfo fi;
            fi.display_time = static_cast<std::int64_t>(now * 1e9);
            w.put(t, fi);
            MotionInput in;
            w.input(in, fi, now, m.own_yaw());
            PadOut out;
            const MotionEvents ev = m.update(in, out);
            deliberate.mask(in, w.set, out);  // 0.6.9 (fix15)
            all.add(out, ev);
            all.jumps += ev.a_jumped && !jumps_was;
            jumps_was = ev.a_jumped;
            const int block = f / kBlock;
            char line[1024];
            const bool show = dump_run == run && block == dump_block;
            record(out, ev, m, hs, show ? line : nullptr, sizeof line);
            if (show) std::printf("%d %s\n", f, line);
            if (f % kBlock == kBlock - 1 || f == frames - 1) {
                if (dump_run < 0) std::printf("%d %d %016llx\n", run, block, static_cast<unsigned long long>(hs.h));
                hs = Hash{};
            }
            now += kStep;
        }
    }
    if (dump_run < 0) {
        std::printf("tally %ld frames: %ld punches, %ld web shots in fights, %ld webs shot, %ld pulled, %ld dodges, %ld counters, %ld "
                    "jumps by A, %ld flips, %ld snap turns, %ld reaches, %ld jumps off a wall, %ld finishers by a punch; frames down: "
                    "A %ld, R1 %ld, L2 %ld, R2 %ld, X %ld, Y %ld, B %ld\n",
                    all.frames, all.punches, all.thwips, all.shots, all.pulls, all.dodges, all.counters, all.jumps, all.flips, all.snaps,
                    all.reaches, all.climb_jumps, all.finishers, all.a_frames, all.r1_frames, all.l2_frames, all.r2_frames, all.x_frames,
                    all.y_frames, all.b_frames);
        std::printf("tally the game's buttons a reach or the sling answers, up and calm: %ld frames; %ld slung; a hand out that did "
                    "not count: height %ld, aside %ld, aim %ld, moving %ld, not from the body %ld, the other hand %ld\n",
                    all.shown, all.slung, all.why[0], all.why[1], all.why[2], all.why[3], all.why[4], all.why[5]);
    }
    return 0;
}

#ifndef MOTION_065
// ---- mode guard: 0.6.6's asks, arrows and widgets come and go at random around the same player
struct Episode {
    bool on = false;
    double until = 0;
    // a mean time off, a shortest and longest time on
    bool step(Rng& r, double t, float off_mean, float on_min, float on_max, bool allowed = true) {
        if (!allowed) {
            if (on) on = false, until = t + r.in(0.2f, 2.0f) * off_mean;
            return false;
        }
        if (t < until) return on;
        on = !on;
        until = t + (on ? r.in(on_min, on_max) : r.in(0.1f, 2.0f) * off_mean);
        return on;
    }
};

struct GameAsks {
    Rng r;
    Episode card, photo, skill, car, chase, falling, boss, items, swipe, taps, mail, still;
    std::uint32_t card_id = 1;
    double card_next = 0, side_next = 0, arrow_next = 0;
    bool dialog = false, left = false, aimed = false;
    int arrow = kQteLeft, swipe_kind = kQteSwipe;
    // the tap widget
    int kind = kTapNone;
    std::uint32_t next_id = 100;
    struct Circle {
        bool due = false;
        std::uint32_t id = 0;
        double shown = 0;
        float x = -1;
        double next = 0;  // the next one of this side
    } circle[2];
    bool pull_full[2] = {false, false};
    int pulls[2] = {0, 0};
    bool shoot_due = false;
    double shoot_t0 = 0;
    explicit GameAsks(std::uint32_t seed) : r{seed * 747796405u + 2891336453u} {}

    void step(double t, const World& w, const PadOut& last, double dt, MotionInput& in, const quest::FrameInfo& fi) {
        const bool play = w.play(), fight = w.scene == 1;
        const bool cards = card.step(r, t, 25, 0.3f, 8, play);
        if (cards && t >= card_next) {
            card_id++;
            card_next = t + r.in(0.3f, 3.0f);
            dialog = r.p(0.6f);
        }
        in.asks.card = cards;
        in.asks.card_id = cards && dialog ? card_id : 0;
        in.asks.dialog = cards && dialog;
        in.asks.photo = photo.step(r, t, 60, 1, 15, play && !fight);
        in.asks.photo_wanted = !in.asks.photo && r.p(0.002f);
        in.asks.skill = skill.step(r, t, 40, 0.5f, 10, play && !fight);
        const bool chasing = chase.step(r, t, 90, 4, 30, play && !fight);
        in.asks.chase = chasing;
        const bool cars = car.step(r, t, 30, 0.3f, 6, play) || (chasing && r.p(0.9f));
        if (t >= side_next) {
            left = r.p(0.5f);
            aimed = r.p(0.5f);
            side_next = t + r.in(0.2f, 3.0f);
        }
        const bool still_point = !cars && still.step(r, t, 30, 0.3f, 4, play);
        in.asks.point = cars ? kPointCar : still_point ? kPointStill : kPointNone;
        in.asks.boss_target = boss.step(r, t, 25, 0.5f, 10, play && fight);
        in.asks.point_left = cars && left && !in.asks.boss_target;
        in.asks.at_known = cars && r.p(0.98f);
        for (int h = 0; h < 2; h++) {
            const Vec3 aim = quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1});
            in.point_way[h] = in.asks.at_known && w.first ? (aimed ? aim * 6.0f : Vec3{aim.z, 0.3f, -aim.x} * 6.0f) : Vec3{0, 0, 0};
        }
        in.asks.falling = falling.step(r, t, 60, 1, 5, play);
        in.asks.items = items.step(r, t, 3, 0.3f, 3, play && fi.controls.left_click);
        in.mail = mail.step(r, t, 6, 1, 10, w.menus());
        // the swipe arrow: in a fight, and in a scene around him
        const bool arrows = swipe.step(r, t, fight ? 12.0f : 40.0f, 0.4f, 8, (fight || w.scene == 7 || r.p(0.3f)) && !w.menus());
        if (arrows && t >= arrow_next) {
            swipe_kind = r.p(0.3f) ? kQteSwipes : kQteSwipe;
            arrow = swipe_kind == kQteSwipes ? (arrow == kQteLeft ? kQteRight : kQteLeft) : r.n(4);
            arrow_next = t + r.in(0.3f, 2.0f);
        }
        in.qte.swipe = arrows ? swipe_kind : 0;
        in.qte.side = arrows ? arrow : kQteNone;
        // the tap widget: circles one at a time, both, the group, the bars, the shoot bar
        const bool tapping = taps.step(r, t, 25, 1, 15, !w.menus());
        if (!tapping) {
            kind = kTapNone;
        } else if (kind == kTapNone) {
            static const int kKinds[5] = {kTapGroup, kTapShoot, kTapPull, kTapTurns, kTapBoth};
            kind = kKinds[r.n(5)];
            for (auto& c : circle) c = Circle{}, c.next = t + r.in(0.0f, 0.6f);
            pull_full[0] = pull_full[1] = false;
            pulls[0] = pulls[1] = 0;
            shoot_due = true;
            shoot_t0 = t;
        }
        in.taps = TapSeen{};
        in.taps.kind = kind;
        if (kind == kTapPull) {
            for (int s = 0; s < 2; s++) {
                if (last.value[11 + s] > 0.5 && !was[s]) pulls[s]++;
                pull_full[s] = pulls[s] >= 10;
                in.taps.side[s].due = !pull_full[s];
                in.taps.side[s].id = 1;
            }
            in.taps.done = pull_full[0] && pull_full[1];
        } else if (kind == kTapShoot) {
            if (last.value[14] > 0.5 && !a_was) shoot_due = false;
            in.taps.side[0].due = shoot_due;
            in.taps.side[0].id = 7;
            in.taps.done = !shoot_due;
            in.taps.shoot_in = std::fmod(t - shoot_t0, 2.0) > 1.2;
        } else if (kind != kTapNone) {
            for (int s = 0; s < 2; s++) {
                Circle& c = circle[s];
                const bool pressed = last.value[11 + s] > 0.5 && !was[s];
                if (c.due && (pressed || (t - c.shown) * 30.0 > 56)) {
                    c.due = false;
                    c.next = t + r.in(0.2f, 1.5f);
                }
                if (!c.due && t >= c.next && (kind != kTapTurns || !circle[1 - s].due)) {
                    c.due = true;
                    c.id = next_id++;
                    c.shown = t;
                    c.x = kind == kTapGroup ? r.in(100, 1036) : (s == 0 ? 300.0f : 836.0f);
                }
                TapTarget& g = in.taps.side[s];
                g.due = c.due;
                g.id = c.id;
                g.frame = c.due ? static_cast<int>((t - c.shown) * 30.0) : -1;
                g.x = c.x;
                g.busy = false;
            }
        }
        for (int s = 0; s < 2; s++) was[s] = last.value[11 + s] > 0.5;
        a_was = last.value[14] > 0.5;
        (void)dt;
    }
    bool was[2] = {false, false}, a_was = false;
};

struct Fault {
    long count = 0;
    char first[512] = {};
    void add(int run, double t, const char* what) {
        if (count++ == 0) std::snprintf(first, sizeof first, "run %d at %.3f s: %s", run, t, what);
    }
};

int guard(int runs, double seconds, int log_run = -1, double log_from = 0, double log_to = 0) {
    constexpr int kRules = 16;
    static const char* kName[kRules] = {
        "L1 pressed with nothing up that takes it (no tap widget, no car on the left, no mail)",
        "D-pad left without the skill button and a fresh A",
        "D-pad left held without A",
        "L1 or R1 held on (over 0.2 s) without the right stick's click",
        "A held on (over 0.25 s) without A",
        "L2 held without the left stick's click (or the photo's zoom)",
        "a web shot, a thwip or a punch while a tap widget is up",
        "a web shot by a trigger first pulled while a tap widget was up",
        "the view turned while the swipe arrow is up",
        "the game's right stick is not the swipe's push while the arrow is up",
        "a web shot, a thwip or a punch in the photo mode, or the walk",
        "A jumped while a card waits for it (believed: fewer than 4 presses)",
        "A did not jump on the ground with nothing up (not given back)",
        "a circle pressed outside its good window, or a bar or shoot bar with nothing due",
        "in a game menu: D-pad left, or L1/R1 by nothing but the mail or the stick's click",
        "a press taken by a fist's trigger",
    };
    Fault fault[kRules];
    long tested[kRules] = {};
    long shown_up[6] = {0, 0, 0, 0, 0, 0};  // frames with: a card, the photo, a tap widget, an arrow, a car, the mail
    long presses[4] = {0, 0, 0, 0};          // L1, R1, D-pad left, A edges
    for (int run = 0; run < runs; run++) {
        if (log_run >= 0 && run != log_run) continue;
        World w(static_cast<std::uint32_t>(run) + 1001);
        GameAsks g(static_cast<std::uint32_t>(run) + 77);
        Motion m;
        m.configure(w.set);
        double now = 500.0 + 11.0 * run;
        const int frames = static_cast<int>(seconds * 72);
        PadOut last;
        double l1_since = -1, r1_since = -1, a_since = -1, left_ok = -10;
        double click_r_since = -1, a_held_since = -1;
        bool tapped_trig[2] = {false, false};
        bool a_was = false, card_was = false;
        int card_presses = 0;
        std::uint32_t card_id_was = 0;
        bool quiet_was = false;
        double reach_at = -10;
        for (int f = 0; f < frames; f++) {
            const double t = f * kStep;
            w.step(t);
            quest::FrameInfo fi;
            fi.display_time = static_cast<std::int64_t>(now * 1e9);
            w.put(t, fi);
            MotionInput in;
            w.input(in, fi, now, m.own_yaw());
            g.step(t, w, last, kStep, in, fi);
            const float yaw_before = m.own_yaw();
            PadOut out;
            const MotionEvents ev = m.update(in, out);
            // the controls as the motion takes them (left-handed: swapped)
            quest::Controls c = fi.controls;
            if (w.set.left_handed) {
                std::swap(c.left_click, c.right_click);
                c.a = fi.controls.x;
            }
            const bool asked = in.play && !in.menus;
            const bool tap_up = ev.taps.up;
            const bool photo = asked && in.asks.photo;
            shown_up[0] += asked && in.asks.card, shown_up[1] += photo, shown_up[2] += tap_up, shown_up[3] += ev.swipe.up;
            shown_up[4] += asked && in.asks.point == kPointCar, shown_up[5] += in.menus && in.mail;
            const auto on = [&](int code) { return out.value[code] > 0.5; };
            const auto rose = [&](int code) { return out.value[code] > 0.5 && !(last.value[code] > 0.5); };
            presses[0] += rose(11), presses[1] += rose(12), presses[2] += rose(9), presses[3] += rose(14);
            click_r_since = c.right_click ? (click_r_since < 0 ? now : click_r_since) : -1;
            a_held_since = c.a ? (a_held_since < 0 ? now : a_held_since) : -1;
            if ((asked && !tap_up && in.asks.point_left) || (in.menus && in.mail)) left_ok = now;
            if (ev.reach.press()) reach_at = now;
            char why[160];
            // 0: L1
            tested[0] += rose(11);
            if (rose(11) && !tap_up && !(now - left_ok <= 0.15 + (click_r_since >= 0 ? now - click_r_since : 0.0))) {
                std::snprintf(why, sizeof why, "%s", kName[0]);
                fault[0].add(run, t, why);
            }
            // 1, 2: D-pad left
            tested[1] += rose(9), tested[2] += on(9);
            if (rose(9) && !(asked && in.asks.skill && c.a && !a_was)) fault[1].add(run, t, kName[1]);
            if (on(9) && !c.a) fault[2].add(run, t, kName[2]);
            // 3: L1 / R1 held on
            // (from the last frame the stick's click was down: a press that runs on from it is one press)
            l1_since = on(11) ? (l1_since < 0 || c.right_click ? now : l1_since) : -1;
            r1_since = on(12) ? (r1_since < 0 || c.right_click ? now : r1_since) : -1;
            tested[3] += on(11) || on(12);
            if (((l1_since >= 0 && now - l1_since > 0.2) || (r1_since >= 0 && now - r1_since > 0.2)) && !c.right_click) {
                fault[3].add(run, t, kName[3]);
            }
            // 4: A held on
            a_since = on(14) ? (a_since < 0 || c.a ? now : a_since) : -1;
            tested[4] += on(14);
            if (a_since >= 0 && now - a_since > 0.25 && !c.a) fault[4].add(run, t, kName[4]);
            // 5: L2
            tested[5] += on(1);
            if (on(1) && !c.left_click && !(photo && !in.own_turn)) fault[5].add(run, t, kName[5]);
            // 6, 7: the tap widget's triggers and hands
            for (int h = 0; h < 2; h++) {
                const float trig = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
                if (tap_up && trig > 0.3f) tapped_trig[h] = true;
                tested[6] += tap_up && trig > 0.55f, tested[7] += !tap_up && tapped_trig[h];
                if (trig < 0.3f) tapped_trig[h] = false;
                if (tap_up && (ev.web_shot[h] || ev.thwipped[h] || ev.punched[h])) fault[6].add(run, t, kName[6]);
                if (!tap_up && tapped_trig[h] && (ev.web_shot[h] || ev.thwipped[h])) fault[7].add(run, t, kName[7]);
            }
            // 8, 9: the swipe arrow
            tested[8] += ev.swipe.up && std::fabs(c.right_x) > 0.7f, tested[9] += ev.swipe.up && ev.swipe.push != kQteNone;
            if (ev.swipe.up && (ev.snap_turn || m.own_yaw() != yaw_before)) fault[8].add(run, t, kName[8]);
            if (ev.swipe.up && !(photo && !in.own_turn)) {  // (the photo mode's camera: no arrow is ever up in it)
                double x = 0, y = 0;
                qte_stick(ev.swipe.push, x, y);
                if (out.value[5] != x || out.value[6] != y) fault[9].add(run, t, kName[9]);
            }
            // 10: the photo mode
            if (photo) {
                tested[10]++;
                for (int h = 0; h < 2; h++) {
                    if (ev.web_shot[h] || ev.thwipped[h] || ev.punched[h]) fault[10].add(run, t, kName[10]);
                }
                if (out.value[3] != 0 || out.value[4] != 0) fault[10].add(run, t, kName[10]);
            }
            // 11: a card believed takes A from the jump
            const bool card_now = asked && in.asks.card;
            if (!card_now || in.asks.card_id != card_id_was) card_presses = 0;
            card_id_was = in.asks.card_id;
            if (c.a && !a_was) {
                tested[11] += card_now && card_was && card_presses < 4 && !in.a_prompt && !in.in_air;
                if (card_now && card_was && card_presses < 4 && !in.a_prompt && ev.a_jumped) fault[11].add(run, t, kName[11]);
                if (card_now && !in.a_prompt) card_presses++;
            }
            // 12: given back: a fresh A on the ground, nothing up now or the frame before, no reach a moment ago
            const bool nothing = !in.asks.card && !in.asks.photo && !in.asks.skill && !in.asks.items && !in.asks.chase && !tap_up &&
                                 !card_was && !quiet_was;
            if (c.a && !a_was && nothing && in.play && !in.menus && !in.in_air && !in.climbing && !in.a_prompt &&
                now - reach_at > 1.0 && (++tested[12], !ev.a_jumped)) {
                fault[12].add(run, t, kName[12]);
            }
            card_was = card_now;
            quiet_was = in.asks.card || in.asks.photo || in.asks.skill || in.asks.items || in.asks.chase || tap_up;
            // 13: the tap widget's presses land only where the game takes them
            if (tap_up) {
                for (int s = 0; s < 2 && in.taps.kind != kTapShoot; s++) {  // (the shoot bar's R1: the stick's click, as ever)
                    if (!rose(11 + s)) continue;
                    tested[13]++;
                    const TapTarget& tg = in.taps.side[s];
                    const bool circle = in.taps.kind != kTapPull && in.taps.kind != kTapShoot;
                    const bool fine = circle ? tg.due && tg.frame >= tg.open && tg.frame <= tg.close - kTapCloseMargin
                                             : in.taps.kind == kTapPull && tg.due;
                    if (!fine) fault[13].add(run, t, kName[13]);
                }
                if (in.taps.kind == kTapShoot && ev.taps.a && !g.a_was && !in.taps.side[0].due) fault[13].add(run, t, kName[13]);
            }
            // 14: the game's menus
            tested[14] += in.menus && (on(11) || on(12) || on(9));
            if (in.menus && (on(9) || ((rose(11) || rose(12)) && !in.mail && !c.right_click))) fault[14].add(run, t, kName[14]);
            // 15: a fist's trigger (gestures on, a closed hand) takes nothing
            for (int h = 0; h < 2; h++) {
                const float grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
                tested[15] += w.set.gestures && grip >= 0.95f && (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) > 0.55f &&
                              asked && (in.asks.point == kPointCar || in.asks.falling) && !in.asks.boss_target && !in.asks.chase;
                if (w.set.gestures && grip >= 0.95f && ev.point_taken[h] && !in.asks.boss_target && !in.asks.chase &&
                    !(c.a && !a_was) && !c.right_click && !photo) {
                    fault[15].add(run, t, kName[15]);
                }
            }
            if (run == log_run && t >= log_from && t <= log_to) {
                std::printf("%.3f scene %d play %d menus %d fight %d air %d | A %d rc %d lc %d trig %.2f %.2f grip %.1f %.1f rs %.2f %.2f "
                            "| asks card %d id %u photo %d skill %d point %d left %d chase %d fall %d boss %d items %d mail %d prompt %d "
                            "| qte %d side %d | taps %d L(%d id %u f %d) R(%d id %u f %d) | out L1 %g R1 %g A %g dl %g R2 %g rs %g %g "
                            "| ev tapup %d press %d%d a %d swipe %d push %d taken %d%d jumped %d\n",
                            t, w.scene, in.play, in.menus, in.fighting, in.in_air, c.a, c.right_click, c.left_click,
                            fi.controls.left_trigger, fi.controls.right_trigger, fi.controls.left_grip, fi.controls.right_grip,
                            fi.controls.right_x, fi.controls.right_y, in.asks.card, in.asks.card_id, in.asks.photo, in.asks.skill,
                            in.asks.point, in.asks.point_left, in.asks.chase, in.asks.falling, in.asks.boss_target, in.asks.items, in.mail,
                            in.a_prompt, in.qte.swipe, in.qte.side, in.taps.kind, in.taps.side[0].due, in.taps.side[0].id,
                            in.taps.side[0].frame, in.taps.side[1].due, in.taps.side[1].id, in.taps.side[1].frame, out.value[11],
                            out.value[12], out.value[14], out.value[9], out.value[2], out.value[5], out.value[6], ev.taps.up,
                            ev.taps.press[0], ev.taps.press[1], ev.taps.a, ev.swipe.up, ev.swipe.push, ev.point_taken[0],
                            ev.point_taken[1], ev.a_jumped);
            }
            a_was = c.a;
            last = out;
            now += kStep;
        }
    }
    int bad = 0;
    for (int k = 0; k < kRules; k++) {
        std::printf("  rule %2d tested %8ld times, broken %ld: %s\n", k, tested[k], fault[k].count, kName[k]);
        if (tested[k] < 20) {
            bad++;
            std::printf("FAIL guard: rule %d was hardly put to the test (%ld)\n", k, tested[k]);
        }
        if (fault[k].count == 0) continue;
        bad++;
        std::printf("FAIL guard: %s: %ld frames; first %s\n", kName[k], fault[k].count, fault[k].first);
    }
    std::printf("guard %d runs of %.0f s: frames with a card %ld, the photo %ld, a tap widget %ld, an arrow %ld, a car %ld, the mail %ld; "
                "presses L1 %ld, R1 %ld, D-pad left %ld, A %ld\n",
                runs, seconds, shown_up[0], shown_up[1], shown_up[2], shown_up[3], shown_up[4], shown_up[5], presses[0], presses[1],
                presses[2], presses[3]);
    if (bad == 0) std::printf("PASS guard: every rule held\n");
    return bad == 0 ? 0 : 1;
}
#endif

}  // namespace

int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "diff";
    if (std::strcmp(mode, "diff") == 0) return diff(-1, -1);
    if (std::strcmp(mode, "dump") == 0 && argc > 3) return diff(std::atoi(argv[2]), std::atoi(argv[3]));
#ifndef MOTION_065
    if (std::strcmp(mode, "guard") == 0) return guard(argc > 2 ? std::atoi(argv[2]) : 40, argc > 3 ? std::atof(argv[3]) : 480.0);
    if (std::strcmp(mode, "glog") == 0 && argc > 4) {  // glog <run> <from s> <to s>: every frame of that stretch
        return guard(std::atoi(argv[2]) + 1, 480.0, std::atoi(argv[2]), std::atof(argv[3]), std::atof(argv[4]));
    }
#endif
    std::printf("usage: input_review_test diff | dump <run> <block> | guard [runs] [seconds]\n");
    return 2;
}
