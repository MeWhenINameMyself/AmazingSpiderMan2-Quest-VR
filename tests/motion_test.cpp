// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the body's gestures (src/native/vr/motion.cpp) driven with made-up controller paths on the PC.
// Build and run: python -I tools/test_motion.py (clang++ from LLVM for Windows). Exit 0 when every case holds.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <vector>
#include <cstdio>
#include <functional>
#include <string>

#include "vr/engage.h"
#include "vr/motion.h"

namespace tvr {
void logf(int, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

namespace {

float kDt = 1.0f / 72.0f;                       // run()'s frame
std::function<void(MotionInput&)> g_tweak;      // what else the game says this frame
std::function<void(const PadOut&)> g_game;      // 1.0.1 (item 39): the game's own steps reading the pad, after each frame
bool g_left_click = false, g_right_click = false;
int g_failed = 0;
bool g_b_button = false;  // the B button held in run()'s frames
bool g_a_button = false;  // 0.6.4: the A button held in run()'s frames
bool g_x_button = false;  // 0.6.9: the X button held in run()'s frames
float g_stick_x = 0, g_stick_y = 0;  // 0.6.4: the left stick in run()'s frames
double g_lost_from = -1, g_lost_to = -1;  // 0.6.9: the right controller lost by the tracking between these (run()'s time)

struct HandPose {
    Vec3 pos{0.2f, 1.3f, -0.2f};
    float grip = 0, trigger = 0;
    bool finger = false;  // first finger on the trigger
    quest::Quat aim{0, 0, 0, 1};  // the aim pose's turn (identity: pointing along -z, the room's forward)
};

struct Result {
    int punches[2] = {0, 0};
    int thwips[2] = {0, 0};
    int counters[2] = {0, 0};
    int dodges = 0;
    int kept[3] = {0, 0, 0};  // 1.0.1 frames of a lean that was no dodge, by why (MotionEvents.lean_kept: 1, 2)
    int x_frames = 0, y_frames = 0, b_frames = 0;
    int l2_frames = 0, r1_frames = 0, r2_frames = 0, x_presses = 0;
    bool x_was = false;
    // 0.6.4 Physics swinging
    int shots[2] = {0, 0}, pulled[2] = {0, 0}, let_go[2] = {0, 0};
    double pulled_at = -1, r2_first = -1, r2_last = -1;
    Vec3 shot_dir;
    int flips[8] = {};                  // 0.6.4: flips begun of each kind (MotionEvents.flip)
    double first_flip_at = -1;
    double first_punch_at = -1;
    // 0.6.5 punch_early: when X first went down, the frames X was down for a gesture alone, the punches' strokes
    // finished (MotionEvents.stroke_done) and their peak then, and the peak each press was sent with
    double x_first = -1;
    int xg_frames = 0, done[2] = {0, 0};
    float done_peak = 0, press_peak = 0, running_most = 0;
    float peak = 0;
    // 0.6.5 the reach and the slingshot (vr/reach_prompts.h): A's presses, their hands, the faint ticks, the pull
    int a_presses = 0, a_frames = 0, reached[2] = {0, 0}, slung = 0, told = 0;
    double a_first = -1;
    bool a_was = false, pull_rose = false;
    float pull_most = 0;
    // the hands' lines for the game's target
    int aim_frames[2][3] = {};          // frames each hand had a line of each kind
    int punch_aim_before_x[2] = {0, 0}; // frames with a punch line before the game's X was first pressed
    AimLine last_aim[2];                // the last line each hand had
    int mash_taps = 0;                  // 1.0.1 (item 39): taps given to the game's tap-fast mash (MotionEvents.mash_tap)
};

const quest::Pose kStillHead{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};

// A run: `frames` frames; `at(t, hand)` gives each hand's pose at time t, `head(t)` the head's (still, if none).
Result run(Motion& m, int frames, const std::function<HandPose(double, int)>& at, bool combat, double& clock,
           const std::function<quest::Pose(double)>& head = {}) {
    Result r;
    bool x_seen = false;
    for (int f = 0; f < frames; f++) {
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = head ? head(f * kDt) : kStillHead;
        for (int h = 0; h < 2; h++) {
            const HandPose p = at(f * kDt, h);
            fi.hand_valid[h] = !(h == 1 && f * kDt >= g_lost_from && f * kDt < g_lost_to);
            fi.hand_grip[h].position = p.pos;
            fi.hand_grip[h].orientation = quest::Quat{0, 0, 0, 1};
            fi.hand_aim[h] = quest::Pose{p.pos, p.aim};
            (h == 0 ? fi.controls.left_grip : fi.controls.right_grip) = p.grip;
            (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) = p.trigger;
            (h == 0 ? fi.controls.left_first_touch : fi.controls.right_first_touch) = p.finger;
        }
        fi.controls.b = g_b_button;
        fi.controls.a = g_a_button;
        fi.controls.x = g_x_button;
        fi.controls.left_x = g_stick_x;
        fi.controls.left_y = g_stick_y;
        fi.controls.left_click = g_left_click;
        fi.controls.right_click = g_right_click;
        MotionInput in;
        in.fi = &fi;
        in.now = clock;
        in.dt = kDt;
        in.play = true;
        in.combat = combat;
        in.pose_dt = kDt;
        if (g_tweak) g_tweak(in);
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        if (g_game) g_game(out);
#ifndef MASH_ON_BASE
        r.mash_taps += (ev.mash_tap[0] ? 1 : 0) + (ev.mash_tap[1] ? 1 : 0);
#endif
        if (out.value[15] > 0) x_seen = true;
        for (int h = 0; h < 2; h++) {
            if (ev.punched[h]) {
                r.punches[h]++;
                if (r.first_punch_at < 0) r.first_punch_at = f * kDt;
                r.peak = std::max(r.peak, ev.punch_peak[h]);
                r.press_peak = std::max(r.press_peak, ev.punch_peak[h]);
            }
            if (ev.thwipped[h]) r.thwips[h]++;
            if (ev.countered[h]) r.counters[h]++;
            if (ev.web_shot[h]) r.shots[h]++, r.shot_dir = ev.shot_line[h].dir;
            if (ev.web_pulled[h]) r.pulled[h]++, r.pulled_at = f * kDt;
            if (ev.web_let_go[h]) r.let_go[h]++;
            const int k = ev.aim[h].kind;
            if (k > 0 && k < 3) {
                r.aim_frames[h][k]++;
                r.last_aim[h] = ev.aim[h];
                if (k == kAimPunch && !x_seen) r.punch_aim_before_x[h]++;
            }
        }
        if (ev.dodged) r.dodges++;
#ifndef MASH_ON_BASE
        if (ev.lean_kept > 0 && ev.lean_kept < 3) r.kept[ev.lean_kept]++;
#endif
        if (ev.flip > 0 && ev.flip < 8) {
            r.flips[ev.flip]++;
            if (r.first_flip_at < 0) r.first_flip_at = f * kDt;
        }
        if (out.value[15] > 0) r.x_frames++;
        if (out.value[13] > 0) r.y_frames++;
        if (out.value[16] > 0) r.b_frames++;
        if (out.value[1] > 0) r.l2_frames++;
        if (out.value[12] > 0) r.r1_frames++;
        if (out.value[2] > 0) {
            r.r2_frames++;
            if (r.r2_first < 0) r.r2_first = f * kDt;
            r.r2_last = f * kDt;
        }
        if (out.value[15] > 0 && !r.x_was) r.x_presses++;
        if (out.value[15] > 0 && r.x_first < 0) r.x_first = f * kDt;
        if (ev.x_by_gesture) r.xg_frames++;
        for (int h = 0; h < 2; h++) {
            r.running_most = std::max(r.running_most, ev.stroke_peak[h]);
            if (ev.stroke_done[h]) r.done[h]++, r.done_peak = std::max(r.done_peak, ev.stroke_peak[h]);
        }
        r.x_was = out.value[15] > 0;
        if (out.value[14] > 0) {
            r.a_frames++;
            if (!r.a_was) r.a_presses++;
            if (r.a_first < 0) r.a_first = f * kDt;
        }
        r.a_was = out.value[14] > 0;
        for (int h = 0; h < 2; h++) r.reached[h] += ev.reach.reached[h] ? 1 : 0;
        r.slung += ev.reach.slung ? 1 : 0;
        r.told += ev.reach.told >= 0 ? 1 : 0;
        if (r.pull_most > 0.05f && ev.reach.sling_pull > r.pull_most) r.pull_rose = true;
        r.pull_most = std::max(r.pull_most, ev.reach.sling_pull);
        clock += kDt;
    }
    return r;
}

// The head with its neck at `neck`, turned `yaw` radians about the vertical (the neck stays put: quest::neck_of).
quest::Pose head_about_neck(Vec3 neck, float yaw) {
    const quest::Quat q = quest::yaw_quat(yaw);
    return quest::Pose{neck - quest::rotate(q, Vec3{0.0f, -0.12f, 0.15f}), q};
}
const Vec3 kNeck{0.0f, 1.48f, 0.15f};  // kStillHead's neck

// smoothstep from a to b between t0 and t0 + len (peak speed 1.5 * distance / len)
Vec3 ease(Vec3 a, Vec3 b, double t, double t0, double len) {
    double u = (t - t0) / len;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    const float s = static_cast<float>(u * u * (3 - 2 * u));
    return a + (b - a) * s;
}

HandPose fist(Vec3 p) { return HandPose{p, 1.0f, 0.0f, false}; }  // the grip alone
HandPose open(Vec3 p) { return HandPose{p, 0.0f, 0.0f, false}; }
HandPose shot(Vec3 p) { return HandPose{p, 0.0f, 1.0f, true}; }   // an open hand, its trigger pulled
const Vec3 kRest{0.22f, 1.0f, 0.0f};  // a hand hanging at the side, still (the head at 1.6 m)
const Vec3 kRestL{-0.22f, 1.0f, 0.0f};

void expect(bool ok, const char* what, const Result& r) {
    std::printf("%s %s (punches %d/%d, thwips %d/%d, counters %d/%d, X frames %d, Y frames %d, B frames %d, "
                "first punch %.3f s, peak %.2f m/s)\n",
                ok ? "PASS" : "FAIL", what, r.punches[0], r.punches[1], r.thwips[0], r.thwips[1], r.counters[0],
                r.counters[1], r.x_frames, r.y_frames, r.b_frames, r.first_punch_at, r.peak);
    if (!ok) g_failed++;
}

}  // namespace

int main(int argc, char** argv) {
    double clock = 10.0;
    MotionSettings s;  // the defaults: punch speed 2.0 m/s, the palm counter on
    s.swing_style = argc > 1 && argv[1][0] == '1' ? 1 : 0;  // 0.6.4: every case in both swing styles (test_motion.py)
    // 0.6.5: and with punch_early on (the default: option combat_speed above 0) and off (test_motion.py runs both)
    s.punch_early = !(argc > 2 && argv[2][0] == '0');
    std::printf("swing style: %s, punches go to the game %s\n", s.swing_style == 0 ? "Physics" : "The game's own",
                s.punch_early ? "as they count (punch_early)" : "as the fist stops");
    // Each case starts from a still pose held 0.5 s (the hands armed).
    auto still = [](double, int h) { return fist(h == 0 ? kRestL : kRest); };
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        const Vec3 a{0.15f, 1.45f, -0.15f}, b{0.15f, 1.45f, -0.65f};
        Result r = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(a, b, t, 0.1, 0.14)) : fist(kRestL);
        }, false, clock);
        expect(r.punches[1] == 1 && r.punches[0] == 0 && r.x_frames >= 5 && r.x_frames <= 8 &&
                   r.first_punch_at > 0.1 && r.first_punch_at < 0.1 + 0.14 + 0.13,
               "a jab: one punch, X pressed as the fist stops", r);
        // pulled back fast: never a punch
        Result back = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(b, a, t, 0.1, 0.12)) : fist(kRestL);
        }, false, clock);
        expect(back.punches[1] == 0 && back.x_frames == 0, "the fist pulled back fast: no punch", back);
    }
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        Result r = run(m, 100, [&](double t, int h) {
            return h == 1 ? fist(ease(Vec3{0.15f, 1.45f, -0.15f}, Vec3{0.15f, 1.45f, -0.65f}, t, 0.1, 0.6))
                          : fist(kRestL);
        }, false, clock);
        expect(r.punches[1] == 0, "a slow push of the fist (1.25 m/s): no punch", r);
    }
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        Result r = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(Vec3{0.15f, 1.45f, -0.3f}, Vec3{0.15f, 1.45f, -0.38f}, t, 0.1, 0.05))
                          : fist(kRestL);
        }, false, clock);
        expect(r.punches[1] == 0, "a twitch (8 cm, fast): no punch (under 15 cm of stroke)", r);
    }
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        // a hook: from the right side round to the front
        Result r = run(m, 72, [&](double t, int h) {
            if (h == 0) return fist(kRestL);
            const double u = std::clamp((t - 0.1) / 0.18, 0.0, 1.0);
            const double e = u * u * (3 - 2 * u);
            const double ang = 0.2 + e * 1.2;  // radians round the neck, from the right side towards the front
            return fist(Vec3{static_cast<float>(0.45 * std::cos(ang)), 1.45f,
                             static_cast<float>(0.15 - 0.45 * std::sin(ang) - 0.1)});
        }, false, clock);
        expect(r.punches[1] == 1, "a hook: one punch", r);
    }
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        Result r = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(Vec3{0.15f, 1.05f, -0.30f}, Vec3{0.12f, 1.55f, -0.42f}, t, 0.1, 0.15))
                          : fist(kRestL);
        }, false, clock);
        expect(r.punches[1] == 1, "an uppercut: one punch", r);
    }
    {
        // the palm push: Y in a fight, nothing outside one
        for (int fight = 1; fight >= 0; fight--) {
            Motion m;
            m.configure(s);
            run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, fight != 0, clock);
            Result r = run(m, 72, [&](double t, int h) {
                return h == 1 ? open(ease(Vec3{0.15f, 1.4f, -0.2f}, Vec3{0.15f, 1.45f, -0.62f}, t, 0.1, 0.15))
                              : open(kRestL);
            }, fight != 0, clock);
            if (fight) expect(r.counters[1] == 1 && r.y_frames >= 5 && r.punches[1] == 0, "a palm push in a fight: Y", r);
            else expect(r.counters[1] == 0 && r.y_frames == 0, "a palm push outside a fight: nothing", r);
        }
    }
    {
        // the web shot: in a fight an open hand's trigger is B for as long as it is held, along the hand, never a swing
        Motion m;
        m.configure(s);
        g_tweak = [](MotionInput& in) { in.fighting = true; };
        auto held = [](double t, int h) { return h == 1 && t > 0.1 ? shot(Vec3{0.15f, 1.4f, -0.4f}) : open(kRestL); };
        run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, true, clock);
        Result r = run(m, 36, held, true, clock);
        expect(r.thwips[1] == 1 && r.b_frames >= 26 && r.b_frames <= 30 && r.r2_frames == 0 && r.x_frames == 0 &&
                   r.y_frames == 0 && r.aim_frames[1][kAimWeb] > 20 && r.last_aim[1].dir.z < -0.95f,
               "a fight, an open hand's trigger held: B held along the hand, no swing", r);
        // the fight ends with the trigger still held: no jump or swing until it is let go and pulled afresh
        g_tweak = nullptr;
        Result end = run(m, 36, [](double, int h) { return h == 1 ? shot(Vec3{0.15f, 1.4f, -0.4f}) : open(kRestL); },
                         false, clock);
        expect(end.r2_frames == 0 && end.b_frames == 0, "... the fight over, the trigger still held: nothing", end);
        run(m, 10, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        Result sw = run(m, 36, [](double, int h) { return h == 1 ? shot(Vec3{0.15f, 1.4f, -0.4f}) : open(kRestL); },
                        false, clock);
        // (0.6.4: the swing style: the game's own jumps and swings on R2 at once; Physics shoots a web and no R2)
        expect((s.swing_style == 1 ? sw.r2_frames == 36 && sw.shots[1] == 0 : sw.r2_frames == 0 && sw.shots[1] == 1) &&
                   sw.b_frames == 0 && sw.thwips[1] == 0,
               "... pulled afresh outside a fight: the swing",
               sw);
        // in a fight a fist's trigger is nothing: no web, no swing
        Motion m2;
        m2.configure(s);
        g_tweak = [](MotionInput& in) { in.fighting = true; };
        Result f = run(m2, 72, [](double t, int h) {
            return HandPose{h == 0 ? kRestL : kRest, 1.0f, t > 0.2 ? 1.0f : 0.0f, true};
        }, true, clock);
        g_tweak = nullptr;
        Result o = run(m2, 36, [](double, int h) { return HandPose{h == 0 ? kRestL : kRest, 0.0f, 1.0f, true}; }, false,
                       clock);
        expect(f.b_frames == 0 && f.r2_frames == 0 && f.x_frames == 0 && o.r2_frames == 0,
               "a fist's trigger: nothing, not even when the hand opens with it held", f);
    }
    {
        // 0.6.4: in a fight the web shot comes however slowly the trigger is pulled (up to 0.6.3 a pull with one frame
        // between 0.30 and 0.55 was spent there and shot nothing), once a pull
        for (const double ms : {0.0, 40.0, 80.0, 150.0, 400.0, 900.0}) {
            Motion m;
            m.configure(s);
            g_tweak = [](MotionInput& in) { in.fighting = true; };
            run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, true, clock);
            Result r = run(m, 100, [&](double t, int h) {
                if (h == 0) return open(kRestL);
                const double k = ms > 0 ? (t - 0.1) * 1000.0 / ms : (t > 0.1 ? 1.0 : 0.0);
                return HandPose{Vec3{0.15f, 1.4f, -0.4f}, 0.0f, static_cast<float>(std::min(1.0, std::max(0.0, k))), true};
            }, true, clock);
            expect(r.thwips[1] == 1 && r.b_frames > 10 && r.r2_frames == 0 && r.shots[1] == 0,
                   "a fight, a trigger pulled slowly: one web shot", r);
            g_tweak = nullptr;
        }
        // a trigger resting half pulled as the fight ends, then pulled on: no swing and no web until it is let go
        Motion m;
        m.configure(s);
        const auto half = [](double, int h) {
            return h == 1 ? HandPose{Vec3{0.15f, 1.4f, -0.4f}, 0.0f, 0.45f, true} : open(kRestL);
        };
        g_tweak = [](MotionInput& in) { in.fighting = true; };
        run(m, 36, half, true, clock);
        g_tweak = nullptr;
        run(m, 10, half, false, clock);
        Result r = run(m, 36, [](double, int h) { return h == 1 ? shot(Vec3{0.15f, 1.4f, -0.4f}) : open(kRestL); }, false,
                       clock);
        expect(r.r2_frames == 0 && r.shots[1] == 0 && r.b_frames == 0,
               "a trigger half pulled as the fight ends, pulled on after it: nothing", r);
    }
    {
        // the web hand: a trigger pulled with the hand open holds the swing; closing the hand and waving it is no punch
        Motion m;
        m.configure(s);
        run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        run(m, 10, [](double, int h) {
            return h == 1 ? HandPose{kRest, 0.0f, 1.0f, true} : open(kRestL);
        }, false, clock);
        Result r = run(m, 72, [&](double t, int h) {
            if (h == 0) return open(kRestL);
            return HandPose{ease(Vec3{0.15f, 1.45f, -0.15f}, Vec3{0.15f, 1.45f, -0.65f}, t, 0.1, 0.14), 1.0f, 1.0f, true};
        }, false, clock);
        expect(r.punches[1] == 0, "the hand holding a swing, closed and thrown: no punch", r);
    }
    {
        // both hands alternating jabs every 0.2 s for 2 s: each lands; never two from one hand within 0.25 s
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        Result r = run(m, 144, [&](double t, int h) {
            const double period = 0.4, offset = h == 0 ? 0.0 : 0.2;
            const double ph = std::fmod(t + 10 - offset, period);
            const Vec3 a = h == 0 ? Vec3{-0.15f, 1.45f, -0.15f} : Vec3{0.15f, 1.45f, -0.15f};
            const Vec3 b = h == 0 ? Vec3{-0.15f, 1.45f, -0.6f} : Vec3{0.15f, 1.45f, -0.6f};
            return fist(ph < 0.13 ? ease(a, b, ph, 0.0, 0.13) : ease(b, a, ph, 0.18, 0.2));
        }, false, clock);
        expect(r.punches[0] >= 4 && r.punches[1] >= 4 && r.punches[0] <= 6 && r.punches[1] <= 6,
               "both hands jabbing in turn (2.5 a second each): every one lands", r);
    }
    // ---- 0.6.5 punch_early (option combat_speed above 0): a plainly level blow goes to the game as it counts; any other
    // as its fist stops, as before. Each case with it on and off, side by side.
    {
        MotionSettings on = s, off = s;
        on.punch_early = true;
        off.punch_early = false;
        // the same strokes for both: `a` to `b` in `len` seconds from 0.1 s, the right hand
        const auto both = [&](Vec3 a, Vec3 b, double len, Result& ron, Result& roff) {
            for (int k = 0; k < 2; k++) {
                Motion m;
                m.configure(k == 0 ? on : off);
                run(m, 36, [&](double, int h) { return fist(h == 0 ? kRestL : a); }, true, clock);
                (k == 0 ? ron : roff) = run(m, 72, [&](double t, int h) {
                    return h == 1 ? fist(ease(a, b, t, 0.1, len)) : fist(kRestL);
                }, true, clock);
            }
        };
        Result ron, roff;
        both(Vec3{0.15f, 1.45f, -0.15f}, Vec3{0.15f, 1.45f, -0.65f}, 0.14, ron, roff);
        expect(ron.punches[1] == 1 && ron.x_presses == 1 && roff.punches[1] == 1 && roff.x_presses == 1 &&
                   ron.x_first >= 0 && roff.x_first >= 0 && ron.x_first <= roff.x_first - 2 * kDt + 1e-6,
               "punch_early: a jab's X goes as it counts, 2 frames or more before its fist stops", ron);
        std::printf("     X at %.3f s as it counts, %.3f s as the fist stops\n", ron.x_first, roff.x_first);
        expect(ron.done[1] == 1 && roff.done[1] == 1 && std::fabs(ron.done_peak - roff.done_peak) < 1e-4f &&
                   ron.press_peak <= ron.done_peak && ron.running_most <= ron.done_peak + 1e-4f &&
                   ron.xg_frames == ron.x_frames && roff.xg_frames == roff.x_frames,
               "punch_early: its stroke still ends with its whole peak; X is down for the gesture alone", ron);
        // a long, moderately hard blow: sent before its peak; the peak felt (3.2 m/s or more is a hard blow) is its own
        both(Vec3{0.15f, 1.40f, 0.05f}, Vec3{0.15f, 1.45f, -0.60f}, 0.26, ron, roff);
        expect(ron.punches[1] == 1 && ron.press_peak < ron.done_peak && ron.done_peak >= 3.2f &&
                   std::fabs(ron.done_peak - roff.done_peak) < 1e-4f && std::fabs(roff.press_peak - roff.done_peak) < 1e-4f,
               "punch_early: a long hard blow is sent before its peak, and its stroke's peak comes after it", ron);
        std::printf("     sent at %.2f m/s, its peak %.2f m/s (as the fist stops: sent at %.2f)\n", ron.press_peak,
                    ron.done_peak, roff.press_peak);
        // up or down, or from low at the hip: as the fist stops, as before (and the same punches)
        struct Case {
            const char* what;
            Vec3 a, b;
            double len;
            int want;  // punches
        };
        const Case cases[] = {
            {"punch_early: an uppercut goes as its fist stops", {0.15f, 1.05f, -0.30f}, {0.12f, 1.55f, -0.42f}, 0.15, 1},
            {"punch_early: a fist thrown from the hip goes as it stops", {0.2f, 0.85f, -0.05f}, {0.2f, 0.92f, -0.55f}, 0.14, 1},
            {"punch_early: a blow down goes as its fist stops", {0.15f, 1.6f, -0.40f}, {0.15f, 1.1f, -0.45f}, 0.15, 1},
            {"punch_early: a fist raised to the face: none", {0.15f, 1.0f, -0.05f}, {0.12f, 1.55f, -0.02f}, 0.18, 0},
            {"punch_early: a fist dropped to the side: none", {0.15f, 1.45f, -0.05f}, {0.25f, 0.95f, 0.1f}, 0.2, 0},
        };
        for (const Case& k : cases) {
            both(k.a, k.b, k.len, ron, roff);
            expect(ron.punches[1] == k.want && roff.punches[1] == k.want && ron.x_presses == k.want &&
                       std::fabs(ron.x_first - roff.x_first) < 1e-6,
                   k.what, ron);
        }
        // both hands in turn, as fast as the game takes blows (one every 0.15 s): each its own press, each as it counts
        Result fast[2];
        for (int k = 0; k < 2; k++) {
            Motion m;
            m.configure(k == 0 ? on : off);
            run(m, 36, still, true, clock);
            fast[k] = run(m, 144, [&](double t, int h) {
                const double period = 0.3, offset = h == 0 ? 0.0 : 0.15;
                const double ph = std::fmod(t + 10 - offset, period);
                const Vec3 a = h == 0 ? Vec3{-0.15f, 1.45f, -0.15f} : Vec3{0.15f, 1.45f, -0.15f};
                const Vec3 b = h == 0 ? Vec3{-0.15f, 1.45f, -0.6f} : Vec3{0.15f, 1.45f, -0.6f};
                return fist(ph < 0.11 ? ease(a, b, ph, 0.0, 0.11) : ease(b, a, ph, 0.13, 0.15));
            }, true, clock);
        }
        const int blows = fast[0].punches[0] + fast[0].punches[1];
        expect(fast[0].punches[0] >= 5 && fast[0].punches[1] >= 5 && fast[0].x_presses == blows &&
                   fast[0].done[0] + fast[0].done[1] >= blows - 1 && fast[0].xg_frames == fast[0].x_frames &&
                   blows == fast[1].punches[0] + fast[1].punches[1] && fast[0].x_first < fast[1].x_first,
               "punch_early: both hands in turn, a blow every 0.15 s: each its own X, each sooner", fast[0]);
        std::printf("     %d blows, %d presses (as the fist stops: %d blows, %d presses)\n", blows, fast[0].x_presses,
                    fast[1].punches[0] + fast[1].punches[1], fast[1].x_presses);
    }
    // ---- 0.6.10 (the owner: "I do one throw of a fist, it does two punches"): one throw, one punch: the other fist only
    // carried along is none; two real throws are two
    {
        const auto go = [&](const std::function<HandPose(double, int)>& at, const std::function<quest::Pose(double)>& head = {}) {
            Motion m;
            m.configure(s);
            run(m, 36, [&](double, int h) { return at(0, h); }, true, clock, head ? [&](double) { return head(0); } : head);
            return run(m, 60, at, true, clock, head);
        };
        const Vec3 la{-0.15f, 1.40f, -0.20f}, ra{0.15f, 1.40f, -0.20f};
        // both fists shoved out together, the left 30 ms behind: long enough that it still goes 0.12 s after the right's counted
        Result r = go([&](double t, int h) {
            const Vec3 a = h == 0 ? la : ra;
            return fist(ease(a, a + Vec3{0, 0.05f, -0.70f}, t, h == 0 ? 0.13 : 0.10, 0.30));
        });
        expect(r.punches[0] + r.punches[1] == 1 && r.x_presses == 1, "one throw: both fists shoved out together are one punch", r);
        // a cross with a lunge: the left fist at guard goes with the body (0.28 m) and a little by itself
        const auto lunge = [](double t) { return ease(Vec3{0, 0, 0}, Vec3{0, 0, -0.28f}, t, 0.12, 0.28); };
        r = go([&](double t, int h) {
            return h == 1 ? fist(ease(ra, ra + Vec3{-0.05f, 0.05f, -0.75f}, t, 0.10, 0.20))
                          : fist(ease(la, la + Vec3{0.0f, 0.0f, -0.22f}, t, 0.14, 0.28) + lunge(t));
        }, [&](double t) { return quest::Pose{kStillHead.position + lunge(t), kStillHead.orientation}; });
        expect(r.punches[1] == 1 && r.punches[0] == 0 && r.x_presses == 1, "one throw: the guard a lunge carries along is no punch", r);
        // a cross that turns the shoulders: the left fist at guard swings round the neck, as far from it as before
        r = go([&](double t, int h) {
            if (h == 1) return fist(ease(ra, ra + Vec3{-0.05f, 0.05f, -0.50f}, t, 0.10, 0.14));
            const float a = ease(Vec3{0, 0, 0}, Vec3{1.2f, 0, 0}, t, 0.14, 0.25).x;
            return fist(kNeck + Vec3{-0.15f - 0.42f * std::sin(a), -0.06f, -0.42f * std::cos(a)});
        });
        expect(r.punches[1] == 1 && r.punches[0] == 0 && r.x_presses == 1, "one throw: a guard turned with the shoulders is no punch", r);
        // two real throws: a jab and a cross 0.13 s apart; a jab and a hook 0.2 s apart; a jab and an uppercut
        r = go([&](double t, int h) {
            const Vec3 a = h == 0 ? la : ra;
            const double t0 = h == 0 ? 0.10 : 0.23;
            return fist(t < t0 + 0.14 ? ease(a, a + Vec3{0, 0.05f, -0.48f}, t, t0, 0.12) : ease(a + Vec3{0, 0.05f, -0.48f}, a, t, t0 + 0.14, 0.2));
        });
        expect(r.punches[0] == 1 && r.punches[1] == 1 && r.x_presses == 2, "two throws: a jab and a cross 0.13 s apart are two punches", r);
        r = go([&](double t, int h) {
            return h == 0 ? fist(ease(la, la + Vec3{0, 0.05f, -0.48f}, t, 0.10, 0.14))
                          : fist(ease(Vec3{0.30f, 1.40f, -0.12f}, Vec3{-0.05f, 1.45f, -0.45f}, t, 0.30, 0.14));
        });
        expect(r.punches[0] == 1 && r.punches[1] == 1, "two throws: a jab and a hook are two punches", r);
        r = go([&](double t, int h) {
            return h == 0 ? fist(ease(la, la + Vec3{0, 0.05f, -0.48f}, t, 0.10, 0.14))
                          : fist(ease(Vec3{0.15f, 1.10f, -0.20f}, Vec3{0.10f, 1.55f, -0.48f}, t, 0.30, 0.16));
        });
        expect(r.punches[0] == 1 && r.punches[1] == 1, "two throws: a jab and an uppercut are two punches", r);
        // the X button: a throw as it goes down, once a press (with the move stick's click held it is the serum's: none)
        for (bool serum : {false, true}) {
            Motion m;
            m.configure(s);
            int throws = 0, down = 0, first = -1, first_down = -1;
            for (int f = 0; f < 72; f++) {
                quest::FrameInfo fi;
                fi.views_valid = true;
                fi.head = kStillHead;
                fi.controls.x = (f >= 20 && f < 30) || (f >= 40 && f < 43);
                fi.controls.left_click = serum;
                MotionInput in;
                in.fi = &fi;
                in.now = clock;
                in.dt = in.pose_dt = kDt;
                in.play = in.combat = true;
                PadOut out;
                const MotionEvents ev = m.update(in, out);
                if (ev.x_button && first < 0) first = f;
                if (ev.x_down && first_down < 0) first_down = f;
                throws += ev.x_button;
                down += ev.x_down;
                clock += kDt;
            }
            expect(serum ? throws == 0 && down > 0 : throws == 2 && first == 20 && first_down == 20 && down == 13,
                   serum ? "the X button with the move stick's click (a serum) is no throw" : "the X button: one throw a press, as it goes down",
                   r);
        }
    }
    // ---- 0.6.3: the grip alone is the fist whatever the finger does, at the frame rates the headset really has
    for (int fps : {72, 36, 30, 24}) {
        kDt = 1.0f / static_cast<float>(fps);
        for (int finger = 0; finger < 3; finger++) {  // off the trigger, resting on it, pulling it
            Motion m;
            m.configure(s);
            auto g = [&](Vec3 p) { return HandPose{p, 0.6f, finger == 2 ? 1.0f : 0.0f, finger > 0}; };
            run(m, fps / 2, [&](double, int h) { return g(h == 0 ? kRestL : kRest); }, false, clock);
            const Vec3 a{0.15f, 1.45f, -0.15f}, b{0.15f, 1.45f, -0.65f};
            Result r = run(m, fps, [&](double t, int h) { return g(h == 1 ? ease(a, b, t, 0.1, 0.14) : kRestL); }, false,
                           clock);
            char what[128];
            std::snprintf(what, sizeof what, "%d frames a second, the grip alone, the finger %s: a jab is one X, nothing else",
                          fps, finger == 0 ? "off the trigger" : finger == 1 ? "on it" : "pulling it");
            expect(r.punches[1] == 1 && r.x_presses == 1 && r.b_frames == 0 && r.y_frames == 0 && r.r2_frames == 0 &&
                       r.l2_frames == 0, what, r);
        }
        // a hard blow (peak 7 m/s: 19 cm between two frames at 36 a second) is a blow, not a lost controller
        Motion m;
        m.configure(s);
        run(m, fps / 2, still, false, clock);
        Result hard = run(m, fps, [&](double t, int h) {
            return h == 1 ? fist(ease(Vec3{0.18f, 1.4f, 0.0f}, Vec3{0.1f, 1.45f, -0.7f}, t, 0.1, 0.15)) : fist(kRestL);
        }, false, clock);
        expect(hard.punches[1] == 1 && hard.x_presses == 1, "... a hard blow (7 m/s) lands", hard);
        // both hands in turn, as fast as anyone: every blow a press of its own
        Motion m2;
        m2.configure(s);
        run(m2, fps / 2, still, false, clock);
        Result fast = run(m2, fps * 2, [&](double t, int h) {
            const double period = 0.4, offset = h == 0 ? 0.0 : 0.2;
            const double ph = std::fmod(t + 10 - offset, period);
            const Vec3 a = h == 0 ? Vec3{-0.15f, 1.45f, -0.15f} : Vec3{0.15f, 1.45f, -0.15f};
            const Vec3 b = h == 0 ? Vec3{-0.15f, 1.45f, -0.6f} : Vec3{0.15f, 1.45f, -0.6f};
            return fist(ph < 0.13 ? ease(a, b, ph, 0.0, 0.13) : ease(b, a, ph, 0.18, 0.2));
        }, false, clock);
        expect(fast.punches[0] >= 4 && fast.punches[1] >= 4 && fast.x_presses >= fast.punches[0] + fast.punches[1] - 1 &&
                   fast.x_presses <= fast.punches[0] + fast.punches[1],
               "... both hands in turn: every blow is its own press of X", fast);
        std::printf("     %d blows, %d presses\n", fast.punches[0] + fast.punches[1], fast.x_presses);
    }
    kDt = 1.0f / 72.0f;
    {
        // nothing by accident: a guard raised, arms dropped, walking arms, both fists thrown about: never the items (L2)
        struct Case {
            const char* what;
            Vec3 a, b;
            double len;
        };
        const Case cases[] = {
            {"both fists raised to guard", {0.2f, 1.0f, -0.1f}, {0.12f, 1.45f, -0.02f}, 0.25},
            {"both arms dropped to the sides", {0.15f, 1.45f, -0.05f}, {0.25f, 0.95f, 0.1f}, 0.25},
            {"arms swinging as in a walk", {0.25f, 0.95f, 0.15f}, {0.25f, 0.95f, -0.2f}, 0.4},
        };
        for (const Case& k : cases) {
            Motion m;
            m.configure(s);
            run(m, 36, [&](double, int h) { return fist(Vec3{h == 0 ? -k.a.x : k.a.x, k.a.y, k.a.z}); }, true, clock);
            Result r = run(m, 72, [&](double t, int h) {
                Vec3 p = ease(k.a, k.b, t, 0.1, k.len);
                if (h == 0) p.x = -p.x;
                return fist(p);
            }, true, clock);
            expect(r.x_frames == 0 && r.y_frames == 0 && r.b_frames == 0 && r.l2_frames == 0, k.what, r);
        }
        Motion m;
        m.configure(s);
        run(m, 36, [](double, int h) { return fist(Vec3{h == 0 ? -0.2f : 0.2f, 1.5f, -0.35f}); }, true, clock);
        Result slam = run(m, 72, [](double t, int h) {
            return fist(ease(Vec3{h == 0 ? -0.2f : 0.2f, 1.5f, -0.35f}, Vec3{h == 0 ? -0.2f : 0.2f, 1.0f, -0.35f}, t, 0.1,
                             0.15));
        }, true, clock);
        expect(slam.l2_frames == 0 && slam.y_frames == 0 && slam.b_frames == 0 && slam.x_presses >= 1,
               "both fists slammed down: the attack, never the items (L2)", slam);
    }
    {
        // nothing while he swings, is on a wall or flies outside a fight, nor just after
        const char* names[] = {"swinging (the game's word)", "on a wall", "in the air, no fight", "the other hand's swing"};
        for (int k = 0; k < 4; k++) {
            Motion m;
            m.configure(s);
            run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
            g_tweak = [k](MotionInput& in) {
                in.swinging = k == 0;
                in.on_wall = k == 1;
                in.in_air = k == 2;
            };
            Result r = run(m, 144, [&](double t, int h) {
                const Vec3 a{0.15f, 1.45f, -0.15f}, b{0.15f, 1.45f, -0.65f};
                if (h == 0) return k == 3 ? shot(Vec3{-0.2f, 1.7f, -0.3f}) : open(ease(kRestL, Vec3{-0.2f, 1.5f, -0.6f}, t, 0.9, 0.15));
                return fist(t < 0.5 ? ease(a, b, t, 0.1, 0.14) : ease(b, a, t, 0.6, 0.14));
            }, k == 0, clock, [&](double t) {
                return quest::Pose{ease(Vec3{0, 1.6f, 0}, Vec3{0.25f, 1.6f, 0}, t, 1.4, 0.15), quest::Quat{0, 0, 0, 1}};
            });
            g_tweak = nullptr;
            expect(r.x_frames == 0 && r.y_frames == 0 && r.b_frames == 0 && r.l2_frames == 0, names[k], r);
            // landed: after a moment a blow counts again
            run(m, 36, still, false, clock);
            Result land = run(m, 72, [&](double t, int h) {
                return h == 1 ? fist(ease(Vec3{0.15f, 1.45f, -0.15f}, Vec3{0.15f, 1.45f, -0.65f}, t, 0.1, 0.14))
                              : fist(kRestL);
            }, false, clock);
            expect(land.x_presses == 1, "... and once down, a blow counts again", land);
        }
    }
    {
        // 0.6.4 flips (the owner: hold A, then a stick movement flips that way; side flips and a twirl too): in the air,
        // A held, a flick 0.25 s later picks the kind; no flick: a front flip at 0.45 s; on the ground A is the jump
        struct FlipCase {
            const char* what;
            float x, y;
            bool air;
            int want;  // the kind, 0 none
        };
        const FlipCase cases[] = {
            {"forward: a front flip", 0.0f, 1.0f, true, 1},     {"back: a back flip", 0.0f, -1.0f, true, 2},
            {"left: a side flip left", -1.0f, 0.0f, true, 3},  {"right: a side flip right", 1.0f, 0.0f, true, 4},
            {"forward-left: a twirl left", -0.7f, 0.7f, true, 5}, {"back-right: a twirl right", 0.7f, -0.7f, true, 6},
            {"no flick: a front flip", 0.0f, 0.0f, true, 1},   {"on the ground: no flip (A jumps)", 1.0f, 0.0f, false, 0},
        };
        for (const FlipCase& k : cases) {
            Motion m;
            m.configure(s);
            run(m, 10, still, false, clock);
            g_tweak = [&k](MotionInput& in) { in.in_air = k.air; };
            g_a_button = true;
            Result before = run(m, 9, still, false, clock);  // 0.125 s held, the stick still at the centre
            g_stick_x = k.x;
            g_stick_y = k.y;
            Result after = run(m, 27, still, false, clock);
            g_a_button = false;
            g_stick_x = g_stick_y = 0;
            g_tweak = nullptr;
            int got = 0, total = 0;
            for (int i = 1; i < 8; i++) {
                total += before.flips[i] + after.flips[i];
                if (before.flips[i] + after.flips[i] > 0) got = i;
            }
            const bool ok = k.want == 0 ? total == 0 && after.r2_frames > 0 : total == 1 && got == k.want;
            std::printf("%s flip: %s (got kind %d, %d flips)\n", ok ? "PASS" : "FAIL", k.what, got, total);
            if (!ok) g_failed++;
        }
        // chaining: A still held, the stick back at the centre and the flip done, a second flick flips again
        Motion m;
        m.configure(s);
        run(m, 10, still, false, clock);
        g_tweak = [](MotionInput& in) { in.in_air = true; };
        g_a_button = true;
        run(m, 9, still, false, clock);
        g_stick_x = 1.0f;
        Result a = run(m, 6, still, false, clock);
        g_stick_x = 0.0f;
        Result b = run(m, 72, still, false, clock);  // 1 s back at the centre (72 frames a second)
        g_stick_x = -1.0f;
        Result c = run(m, 6, still, false, clock);
        g_a_button = false;
        g_stick_x = 0;
        g_tweak = nullptr;
        const bool ok = a.flips[4] == 1 && b.flips[1] == 0 && c.flips[3] == 1;
        std::printf("%s flip: chained, right then left with A held (got %d, %d, %d)\n", ok ? "PASS" : "FAIL", a.flips[4],
                    b.flips[1], c.flips[3]);
        if (!ok) g_failed++;
    }
    {
        // 0.6.9 (fix15; logs_15 118.400, 212.687: "the game's pause menu opened: by the game itself" just as he landed): in play
        // the game's A is pressed only while something of its HUD takes A. A press begun in the air (a flip, or a jump a
        // moment before touching down) and still held as he lands is never the game's A (with nothing up that A is a tap on
        // the HUD's minimap: the pause), not even when a prompt comes while it is still held; a fresh press there is.
        const auto air_then_land = [&](double air_s, double land_s, const std::function<void(MotionInput&, bool)>& more) {
            Motion m;
            m.configure(s);
            run(m, 10, still, false, clock);
            bool air = true;
            g_tweak = [&](MotionInput& in) {
                in.in_air = air;
                if (more) more(in, air);
            };
            g_a_button = true;
            Result a = run(m, static_cast<int>(air_s * 72), still, false, clock);
            air = false;  // he lands, A still held
            Result b = run(m, static_cast<int>(land_s * 72), still, false, clock);
            g_a_button = false;
            Result c = run(m, 10, still, false, clock);
            g_tweak = nullptr;
            return std::array<Result, 3>{a, b, c};
        };
        {
            const auto r = air_then_land(0.9, 1.5, nullptr);  // a front flip (A held 0.45 s), held on 1.5 s past the landing
            expect(r[0].flips[1] == 1 && r[0].a_frames + r[1].a_frames + r[2].a_frames == 0 && r[1].r2_frames == 0,
                   "A held from a flip into the landing: never the game's A (the pause by accident), no jump either", r[1]);
        }
        {
            const auto r = air_then_land(0.08, 0.4, nullptr);  // a jump pressed just before touching down
            expect(r[0].a_frames + r[1].a_frames + r[2].a_frames == 0, "A pressed a moment before landing, held on: not the "
                   "game's A", r[1]);
        }
        {
            // ... onto a wall (the game's own OnWall, or a hand that holds: in_air off, climbing)
            const auto r = air_then_land(0.2, 0.6, [](MotionInput& in, bool air) { in.on_wall = !air; });
            expect(r[0].a_frames + r[1].a_frames + r[2].a_frames == 0, "A held from the air onto a wall: not the game's A", r[1]);
        }
        {
            // a prompt comes while that press is still held: still not the game's
            bool prompt = false;
            const auto r = air_then_land(0.2, 0.3, [&](MotionInput& in, bool air) {
                if (!air) prompt = true;
                in.a_prompt = prompt && !air;
            });
            expect(r[1].a_frames == 0, "... nor when a prompt comes while it is held", r[1]);
        }
        {
            // the game's A prompt up as A is pressed in the air: A is the game's (a quick-time event in the air), and stays
            // down as he lands
            const auto r = air_then_land(0.2, 0.3, [](MotionInput& in, bool) { in.a_prompt = true; });
            // (run() counts a press on a segment's first frame: down through the whole landing = the one press held)
            expect(r[0].a_presses == 1 && r[1].a_frames == static_cast<int>(0.3 * 72) && r[0].flips[1] == 0,
                   "A pressed in the air with the game's A prompt up: the game's A (one press), held through the landing", r[1]);
        }
        {
            // a fresh press on his feet with a prompt up is the game's; with none, the jump (as ever)
            Motion m;
            m.configure(s);
            run(m, 10, still, false, clock);
            g_tweak = [](MotionInput& in) { in.a_prompt = true; };
            g_a_button = true;
            Result p = run(m, 20, still, false, clock);
            g_a_button = false;
            run(m, 10, still, false, clock);
            g_tweak = nullptr;
            g_a_button = true;
            Result j = run(m, 20, still, false, clock);
            g_a_button = false;
            run(m, 10, still, false, clock);
            expect(p.a_presses == 1 && p.r2_frames == 0 && j.a_frames == 0 && j.r2_frames > 0,
                   "on his feet: A with a prompt is the game's A, with none the jump", j);
        }
        {
            // a menu (the game's play flag off): A is the game's; the menu closing under a held A presses nothing again
            Motion m;
            m.configure(s);
            run(m, 10, still, false, clock);
            bool menus = true;
            g_tweak = [&](MotionInput& in) { in.menus = menus; };
            g_a_button = true;
            Result a = run(m, 10, still, false, clock);
            menus = false;
            Result b = run(m, 30, still, false, clock);
            g_a_button = false;
            run(m, 10, still, false, clock);
            g_tweak = nullptr;
            expect(a.a_presses == 1 && a.a_frames == 10 && b.a_frames == 30, "A in a menu is the game's; the menu gone under it, "
                   "it stays that one press (no let go and press again)", b);
        }
    }
    {
        // the sticks' clicks: both (recentring, one 60 ms before the other) reach the game as nothing; one alone, held
        Motion m;
        m.configure(s);
        run(m, 10, still, false, clock);
        g_right_click = true;
        Result a = run(m, 4, still, false, clock);
        g_left_click = true;
        g_tweak = [](MotionInput& in) { in.chord = true; };
        Result b = run(m, 30, still, false, clock);
        g_tweak = nullptr;
        g_left_click = false;
        Result c = run(m, 30, still, false, clock);
        g_right_click = false;
        run(m, 5, still, false, clock);
        g_left_click = true;
        Result d = run(m, 58, still, false, clock);  // (0.6.9: the move stick's L2 after 0.4 s alone: 0.2 until 0.6.8)
        g_left_click = false;
        expect(a.r1_frames + b.r1_frames + c.r1_frames + a.l2_frames + b.l2_frames + c.l2_frames == 0 && d.l2_frames >= 27 &&
                   d.l2_frames <= 31, "both sticks clicked: nothing for the game; one held alone: its button", d);
    }
    {
        // 0.6.9 (fix15; logs_15: 10 of the owner's 30 Spider-Sense clicks held past 0.2 s went to the serums' L2): the move
        // stick's click alone is L2 only after 0.4 s (a shorter one is the Spider-Sense's, spidey_sense.h kSenseClickMost);
        // with a face button pressed while it is held it is L2 at once, that button a moment behind it (a serum: the game
        // must have L2 first), every frame of it after
        Motion m;
        m.configure(s);
        run(m, 10, still, false, clock);
        g_left_click = true;
        Result a = run(m, 27, still, false, clock);  // 0.375 s
        g_left_click = false;
        run(m, 20, still, false, clock);
        g_left_click = true;
        Result b = run(m, 7, still, false, clock);  // 0.1 s, then X with it
        g_x_button = true;
        Result c = run(m, 30, still, false, clock);
        g_x_button = false;
        Result d = run(m, 10, still, false, clock);
        g_left_click = false;
        run(m, 10, still, false, clock);
        int c_l2_first = -1, c_x_first = -1;
        {
            // the order inside c: L2 at its first frame, X 2-3 frames (kL2Lead) behind it
            Motion m2;
            m2.configure(s);
            run(m2, 10, still, false, clock);
            g_left_click = true;
            run(m2, 7, still, false, clock);
            g_x_button = true;
            for (int f = 0; f < 10; f++) {
                const Result one = run(m2, 1, still, false, clock);
                if (one.l2_frames > 0 && c_l2_first < 0) c_l2_first = f;
                if (one.x_frames > 0 && c_x_first < 0) c_x_first = f;
            }
            g_x_button = false;
            g_left_click = false;
            run(m2, 10, still, false, clock);
        }
        std::printf("     0.6.9 the move click: alone 0.375 s L2 %d frames; X after 0.1 s: L2 frames %d (first %d), X frames %d "
                    "(first %d), then %d L2 frames\n", a.l2_frames, c.l2_frames, c_l2_first, c.x_frames, c_x_first, d.l2_frames);
        expect(a.l2_frames == 0 && b.l2_frames == 0 && c.l2_frames == 30 && d.l2_frames == 10 && c_l2_first == 0 &&
                   c_x_first >= 2 && c_x_first <= 3 && c.x_frames >= 27 && c.x_presses == 1,
               "the move stick's click: alone under 0.4 s no L2; with X pressed: L2 at once, X a moment behind (a serum)", c);
    }
    // ---- 0.6.0: the hands' lines for the game's target pick (game_events.cpp's SelectTarget hook)
    auto aim_line = [](const char* what, const AimLine& a) {
        std::printf("     %s: kind %d, origin (%.2f %.2f %.2f), dir (%.2f %.2f %.2f)\n", what, a.kind, a.origin.x,
                    a.origin.y, a.origin.z, a.dir.x, a.dir.y, a.dir.z);
    };
    {
        // a jab: a punch line BEFORE X (the game takes its target as the attack begins), from the neck, straight ahead
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        const Vec3 a{0.15f, 1.45f, -0.15f}, b{0.15f, 1.45f, -0.65f};
        Result r = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(a, b, t, 0.1, 0.14)) : fist(kRestL);
        }, false, clock);
        const AimLine& l = r.last_aim[1];
        const bool ok = r.punches[1] == 1 && r.punch_aim_before_x[1] >= 2 && l.kind == kAimPunch &&
                        quest::length(l.origin - kNeck) < 0.01f && l.dir.z < -0.85f && std::fabs(l.dir.y) < 0.3f &&
                        r.aim_frames[0][kAimPunch] == 0;
        expect(ok, "a jab's line: there before X, from the neck, straight ahead, the other hand none", r);
        aim_line("the jab's line", l);
        std::printf("     punch-line frames before X: %d, in all %d\n", r.punch_aim_before_x[1], r.aim_frames[1][1]);
        // pulled back: no line
        Result back = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(b, a, t, 0.1, 0.12)) : fist(kRestL);
        }, false, clock);
        expect(back.aim_frames[1][kAimPunch] == 0, "the fist pulled back: no punch line", back);
    }
    {
        // a hook from the right side round to the front: its line ahead and across to the left (the way it swings)
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        float min_x = 1;
        int lines = 0;
        AimLine last;
        for (int f = 0; f < 72; f++) {
            const double t = f * kDt;
            Result r = run(m, 1, [&](double, int h) {
                if (h == 0) return fist(kRestL);
                const double u = std::clamp((t - 0.1) / 0.18, 0.0, 1.0);
                const double e = u * u * (3 - 2 * u);
                const double ang = 0.2 + e * 1.2;
                return fist(Vec3{static_cast<float>(0.45 * std::cos(ang)), 1.45f,
                                 static_cast<float>(0.15 - 0.45 * std::sin(ang) - 0.1)});
            }, false, clock);
            if (r.last_aim[1].kind == kAimPunch) {
                lines++;
                last = r.last_aim[1];
                min_x = std::min(min_x, r.last_aim[1].dir.x);
            }
        }
        const bool ok = lines >= 3 && last.dir.z < -0.4f && min_x < 0.6f;
        std::printf("%s a hook's line: ahead, swinging across (frames %d, least x %.2f)\n", ok ? "PASS" : "FAIL", lines,
                    min_x);
        aim_line("the hook's last line", last);
        if (!ok) g_failed++;
    }
    {
        // the B button: the right hand's line while it is held and 0.4 s after; none when it points at the floor
        Motion m;
        m.configure(s);
        run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        g_b_button = true;
        Result held = run(m, 10, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        g_b_button = false;
        Result after = run(m, 72, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        const int frames = held.aim_frames[1][kAimWeb] + after.aim_frames[1][kAimWeb];
        const bool ok = held.aim_frames[1][kAimWeb] == 10 && frames >= 36 && frames <= 42 && held.b_frames == 10 &&
                        held.aim_frames[0][kAimWeb] == 0 && held.last_aim[1].dir.z < -0.95f;
        std::printf("%s the B button: the right hand's web line, held and 0.4 s after (frames %d of 10 + 72)\n",
                    ok ? "PASS" : "FAIL", frames);
        if (!ok) g_failed++;
        Motion m2;
        m2.configure(s);
        const float a80 = -80.0f * quest::kPi / 180.0f;
        const quest::Quat floor{std::sin(a80 / 2), 0, 0, std::cos(a80 / 2)};
        auto at_floor = [&](double, int h) {
            HandPose p = open(h == 0 ? kRestL : kRest);
            p.aim = floor;
            return p;
        };
        run(m2, 36, at_floor, false, clock);
        g_b_button = true;
        Result f = run(m2, 10, at_floor, false, clock);
        g_b_button = false;
        expect(f.aim_frames[1][kAimWeb] == 0 && f.b_frames == 10, "the B button, the hand pointing at the floor: B, no line",
               f);
    }
    // ---- the dodge: the body leaning, never the head turning
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        auto leaning = [&](double t) {
            return quest::Pose{ease(Vec3{0, 1.6f, 0}, Vec3{0.25f, 1.6f, 0}, t, 0.1, 0.15), quest::Quat{0, 0, 0, 1}};
        };
        Result calm = run(m, 72, still, false, clock, leaning);
        expect(calm.dodges == 0 && calm.y_frames == 0, "a quick lean outside a fight: nothing", calm);
        run(m, 36, still, true, clock);
        Result lean = run(m, 72, still, true, clock, leaning);
        expect(lean.dodges == 1 && lean.y_frames >= 5, "a quick lean to the side: a dodge (Y)", lean);
        // 1.0.1 (rev_move, item 59): why a lean was no dodge, for the log alone: none of those above; 2 as it comes with a
        // blow, 1 as the body comes back from it, and still no dodge
        expect(calm.kept[1] + calm.kept[2] + lean.kept[1] + lean.kept[2] == 0, "... neither told as a lean kept back", lean);
        for (int back = 0; back < 2; back++) {
            Motion m3;
            m3.configure(s);
            run(m3, 36, still, true, clock);
            Result r = run(m3, 72, [&](double t, int h) {
                return h == 1 ? fist(ease(Vec3{0.15f, 1.45f, -0.15f}, Vec3{0.15f, 1.45f, -0.65f}, t, 0.1, 0.14)) : fist(kRestL);
            }, true, clock, [&](double t) {
                const Vec3 out = ease(Vec3{0, 1.6f, 0}, Vec3{0.25f, 1.6f, 0}, t, 0.20, back ? 0.30 : 0.15);
                return quest::Pose{back && t > 0.51 ? ease(Vec3{0.25f, 1.6f, 0}, Vec3{0, 1.6f, 0}, t, 0.52, 0.30) : out,
                                   quest::Quat{0, 0, 0, 1}};
            });
            expect(r.punches[1] == 1 && r.dodges == 0 && (back ? r.kept[1] > 0 : r.kept[2] > 0 && r.kept[1] == 0),
                   back ? "the body coming back from a punch: no dodge, told so" : "a lean with a punch: no dodge, told so", r);
        }
        Motion m2;
        m2.configure(s);
        run(m2, 72, still, false, clock, [&](double) { return head_about_neck(kNeck, 0.0f); });
        Result turn = run(m2, 72, still, true, clock, [&](double t) {
            const double u = std::clamp((t - 0.1) / 0.15, 0.0, 1.0);
            return head_about_neck(kNeck, static_cast<float>(1.4 * u * u * (3 - 2 * u)));
        });
        expect(turn.dodges == 0 && turn.y_frames == 0, "a quick look round (the neck still): no dodge", turn);
    }
    // ---- pick_along_line: the game's world (units, z up), he looks along -y from (0, 0, 150)
    {
        const float o[3] = {0, 0, 150}, d[3] = {0, -1, 0};
        struct Case {
            const char* what;
            std::vector<std::array<float, 3>> pts;
            float cone, max;
            int want;
        };
        const Case cases[] = {
            {"the one on the line, not the one 37 degrees off", {{300, -400, 100}, {0, -400, 100}}, 0.45f, 1000, 1},
            {"one 37 degrees off alone: none (cone 0.45 rad)", {{300, -400, 100}}, 0.45f, 1000, -1},
            {"behind: none", {{0, 400, 100}}, 0.45f, 1000, -1},
            {"past the farthest: none", {{0, -1200, 100}}, 0.45f, 1000, -1},
            {"1.5 m lower at 3 m: still picked (up and down count half)", {{0, -300, 0}}, 0.30f, 3000, 0},
            {"the near one just off the line before the far one on it", {{0, -900, 100}, {40, -200, 100}}, 0.45f, 1000,
             1},
            {"none at all: none", {}, 0.45f, 1000, -1},
        };
        for (const Case& c : cases) {
            float pts[8][3];
            for (size_t i = 0; i < c.pts.size(); i++) {
                for (int k = 0; k < 3; k++) pts[i][k] = c.pts[i][k];
            }
            const int got = pick_along_line(o, d, pts, static_cast<int>(c.pts.size()), c.cone, c.max, 45.0f);
            const bool ok = got == c.want;
            std::printf("%s pick_along_line: %s (got %d, want %d)\n", ok ? "PASS" : "FAIL", c.what, got, c.want);
            if (!ok) g_failed++;
        }
    }
    {
        // 0.6.4 Physics swinging: a trigger shoots a web and never jumps; a pull on one that holds swings
        MotionSettings ps;
        ps.swing_style = 0;
        const auto yes = [&](bool ok, const char* what, const Result& r) {
            std::printf("%s %s (shots %d/%d, pulls %d/%d, let go %d/%d, R2 %d frames from %.2f to %.2f s, punches %d/%d)\n",
                        ok ? "PASS" : "FAIL", what, r.shots[0], r.shots[1], r.pulled[0], r.pulled[1], r.let_go[0],
                        r.let_go[1], r.r2_frames, r.r2_first, r.r2_last, r.punches[0], r.punches[1]);
            if (!ok) g_failed++;
        };
        const Vec3 reach{0.25f, 1.5f, -0.55f}, body{0.22f, 1.2f, -0.2f};
        const Vec3 way = Vec3{0, 0.6f, -0.8f};
        const auto held = [&](bool on) {
            return [=](MotionInput& in) {
                in.web_held[0] = in.web_held[1] = on;
                in.web_dir[0] = in.web_dir[1] = way;
            };
        };
        double clk = 100;
        {
            Motion m;
            m.configure(ps);
            run(m, 20, [&](double, int h) { return open(h == 1 ? reach : kRestL); }, false, clk);
            g_tweak = held(false);
            Result r = run(m, 72, [&](double, int h) { return h == 1 ? shot(reach) : open(kRestL); }, false, clk);
            yes(r.shots[1] == 1 && r.shots[0] == 0 && r.r2_frames == 0 && r.b_frames == 0 && r.pulled[1] == 0,
                "a trigger held: one web, no jump, no swing", r);
            g_tweak = held(true);  // it caught: still nothing until the hand pulls
            r = run(m, 72, [&](double, int h) { return h == 1 ? shot(reach) : open(kRestL); }, false, clk);
            yes(r.r2_frames == 0 && r.pulled[1] == 0, "it holds, the hand still: no swing", r);
            r = run(m, 72, [&](double t, int h) {
                return h == 1 ? HandPose{ease(reach, body, t, 0.2, 0.25), 0.0f, 1.0f, true} : open(kRestL);
            }, false, clk);
            yes(r.pulled[1] == 1 && r.r2_first >= 0.2 && r.r2_first < 0.42 && r.r2_last > 0.97 && r.punches[1] == 0 &&
                    r.let_go[1] == 0,
                "the hand pulled in: the swing, from the pull on", r);
            r = run(m, 36, [&](double, int h) { return h == 1 ? open(body) : open(kRestL); }, false, clk);
            yes(r.let_go[1] == 1 && r.r2_frames == 0, "the trigger let go: off the web at once", r);
        }
        {
            Motion m;  // pulled before it holds: nothing; a web that fell away: nothing
            m.configure(ps);
            run(m, 20, [&](double, int h) { return open(h == 1 ? reach : kRestL); }, false, clk);
            g_tweak = held(false);
            Result r = run(m, 72, [&](double t, int h) {
                return h == 1 ? HandPose{ease(reach, body, t, 0.2, 0.25), 0.0f, 1.0f, true} : open(kRestL);
            }, false, clk);
            yes(r.shots[1] == 1 && r.pulled[1] == 0 && r.r2_frames == 0, "a pull on a web that does not hold: nothing", r);
        }
        {
            Motion m;  // the other hand's web takes the swing over
            m.configure(ps);
            g_tweak = held(true);
            run(m, 20, [&](double, int h) { return open(h == 1 ? reach : kRestL); }, false, clk);
            run(m, 40, [&](double t, int h) {
                return h == 1 ? HandPose{ease(reach, body, t, 0.2, 0.25), 0.0f, 1.0f, true} : open(kRestL);
            }, false, clk);
            const Vec3 reachL{-0.25f, 1.5f, -0.55f}, bodyL{-0.22f, 1.2f, -0.2f};
            Result r = run(m, 90, [&](double t, int h) {
                return h == 1 ? shot(body) : HandPose{ease(reachL, bodyL, t, 0.4, 0.25), 0.0f, t > 0.1 ? 1.0f : 0.0f, true};
            }, false, clk);
            yes(r.shots[0] == 1 && r.pulled[0] == 1 && r.let_go[1] == 0 && r.r2_frames == 90,
                "the other hand's web, pulled: both bear him, the swing goes on", r);
            r = run(m, 40, [&](double, int h) { return h == 1 ? open(body) : shot(bodyL); }, false, clk);
            yes(r.let_go[1] == 1 && r.let_go[0] == 0 && r.r2_frames == 40, "the first let go: the swing goes on on the other", r);
        }
        {
            Motion m;  // in the air a web bears him as it holds, no pull; down on his feet it is only in his hand
            m.configure(ps);
            g_tweak = {};
            run(m, 20, [&](double, int h) { return open(h == 1 ? reach : kRestL); }, false, clk);
            int n = 0;
            g_tweak = [&](MotionInput& in) {
                in.in_air = true;
                in.web_held[1] = n++ >= 10;
                in.web_dir[1] = Vec3{0, 0.6f, -0.8f};
            };
            Result r = run(m, 60, [&](double, int h) { return h == 1 ? shot(reach) : open(kRestL); }, false, clk);
            yes(r.shots[1] == 1 && r.pulled[1] == 1 && r.r2_frames >= 48 && r.r2_frames <= 51, "in the air: it holds, he swings", r);
            n = 0;
            g_tweak = [&](MotionInput& in) {
                in.in_air = n < 5;
                in.web_held[1] = true;
                in.web_down[1] = n++ == 0;
                in.web_dir[1] = Vec3{0, 0.6f, -0.8f};
            };
            r = run(m, 60, [&](double, int h) { return h == 1 ? shot(reach) : open(kRestL); }, false, clk);
            yes(r.let_go[1] == 0 && r.pulled[1] == 0 && r.r2_frames == 0, "he stands again: the web in his hand, no jump", r);
        }
        {
            Motion m;  // a web held by the other hand's grip alone
            m.configure(ps);
            g_tweak = [](MotionInput& in) { in.web_grip_hand = 0; };
            Result r = run(m, 40, [&](double, int h) {
                return h == 1 ? open(kRest) : HandPose{kRestL, 1.0f, 0.0f, true};
            }, false, clk);
            yes(r.r2_frames == 40 && r.punches[0] == 0, "held by a grip: the swing goes on", r);
            g_tweak = {};
            r = run(m, 20, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            yes(r.r2_frames == 0, "... and ends with it", r);
        }
        {
            Motion m;  // the lead lets the web go (the swing over): R2 up, and the trigger still held shoots nothing
            m.configure(ps);
            g_tweak = held(true);
            run(m, 20, [&](double, int h) { return open(h == 1 ? reach : kRestL); }, false, clk);
            run(m, 60, [&](double t, int h) {
                return h == 1 ? HandPose{ease(reach, body, t, 0.2, 0.25), 0.0f, 1.0f, true} : open(kRestL);
            }, false, clk);
            int n = 0;
            g_tweak = [&](MotionInput& in) { in.web_cut[1] = n++ == 0; };
            Result r = run(m, 60, [&](double, int h) { return h == 1 ? shot(body) : open(kRestL); }, false, clk);
            yes(r.let_go[1] == 1 && r.r2_frames == 0 && r.shots[1] == 0, "the swing over: R2 up, no new web by itself", r);
        }
        {
            Motion m;  // in the game's combat states the trigger is the web shot (B), as ever
            m.configure(ps);
            g_tweak = [](MotionInput& in) { in.fighting = true; };
            run(m, 20, [&](double, int h) { return open(h == 1 ? reach : kRestL); }, true, clk);
            Result r = run(m, 36, [&](double, int h) { return h == 1 ? shot(reach) : open(kRestL); }, true, clk);
            yes(r.shots[1] == 0 && r.b_frames > 30 && r.r2_frames == 0, "in a fight: B, no swing web", r);
        }
        {
            Motion m;  // A: the jump, a press of R2; held on it is not a swing
            m.configure(ps);
            g_tweak = {};
            run(m, 20, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            g_a_button = true;
            Result r = run(m, 72, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            g_a_button = false;
            yes(r.r2_first == 0 && r.r2_frames >= 18 && r.r2_frames <= 23, "A: a jump, never a swing", r);
            run(m, 10, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            MotionSettings own = ps;
            own.swing_style = 1;
            m.configure(own);
            run(m, 10, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            g_a_button = true;
            r = run(m, 72, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            g_a_button = false;
            yes(r.r2_frames == 72, "The game's own: A held is R2 held, as before", r);
            run(m, 10, [&](double, int h) { return open(h == 1 ? kRest : kRestL); }, false, clk);
            r = run(m, 36, [&](double, int h) { return h == 1 ? shot(reach) : open(kRestL); }, false, clk);
            yes(r.shots[1] == 0 && r.r2_frames == 36, "The game's own: a trigger is R2 at once, as before", r);
        }
        g_tweak = {};
    }
    // ---------- 0.6.5 the reach for the game's buttons and the Web Catapult's slingshot (vr/reach_prompts.h), both on by
    // default: the gestures as they are meant, and every wrong one
    {
        const auto yes = [&](bool ok, const char* what, const Result& r) {
            std::printf("%s %s (A pressed %d times, first %.3f s, down %d frames; hands %d/%d, slingshot %d; X %d, Y %d, B %d, R2 %d "
                        "frames, webs %d/%d, punches %d/%d)\n", ok ? "PASS" : "FAIL", what, r.a_presses, r.a_first, r.a_frames,
                        r.reached[0], r.reached[1], r.slung, r.x_frames, r.y_frames, r.b_frames, r.r2_frames, r.shots[0], r.shots[1],
                        r.punches[0], r.punches[1]);
            if (!ok) g_failed++;
        };
        const auto bit = [](int i) { return std::uint32_t{1} << i; };
        const std::uint32_t kTalk = bit(0), kLook = bit(2), kLift = bit(3), kLaunch = bit(6);
        const auto quiet = [](const Result& r) {  // nothing else of the game's was pressed
            return r.x_frames == 0 && r.y_frames == 0 && r.b_frames == 0 && r.r2_frames == 0 && r.shots[0] == 0 && r.shots[1] == 0 &&
                   r.punches[0] == 0 && r.punches[1] == 0 && r.counters[0] == 0 && r.counters[1] == 0;
        };
        const Vec3 out_r{0.12f, 1.28f, -0.37f}, out_l{-0.12f, 1.28f, -0.37f};  // 0.52 m ahead of the neck, 0.20 under it
        // a hand from the side out ahead at `t0` in 0.4 s, and there
        const auto out_at = [&](double t, int h, double t0) {
            return h == 1 ? ease(kRest, out_r, t, t0, 0.4) : ease(kRestL, out_l, t, t0, 0.4);
        };
        const auto shown = [](std::uint32_t buttons) {
            return [buttons](MotionInput& in) {
                in.a_buttons = buttons;
                in.a_prompt = buttons != 0;
                in.finisher_prompt = ((buttons >> 18) & 1u) != 0;
            };
        };
        struct Case {
            const char* what;
            std::uint32_t buttons;
            double seconds;
            std::function<HandPose(double, int)> at;
            int presses;                                 // A, from a reach
            std::function<void(MotionInput&)> tweak;     // more the game says
        };
        const auto rest = [](double, int h) { return open(h == 1 ? kRest : kRestL); };
        const auto one = [&](double t, int h) { return open(h == 1 ? out_at(t, 1, 0.2) : kRestL); };
        const auto both = [&](double t, int h) { return open(out_at(t, h, 0.2)); };
        const auto other = [](Vec3 v) {  // the right hand eased out to `v` instead, the left one hanging
            return [v](double t, int h) { return open(h == 1 ? ease(kRest, v, t, 0.2, 0.4) : kRestL); };
        };
        const Vec3 kNan{std::nanf(""), 1.28f, -0.37f};
        const quest::Quat up45{std::sin(quest::kPi / 8), 0, 0, std::cos(quest::kPi / 8)};  // the aim 45 degrees up
        const quest::Quat in90 = quest::yaw_quat(quest::kPi / 2);                          // ... 90 to the left
        const std::vector<Case> cases = {
            {"Talk: one open hand held out: A, once", kTalk, 2.5, one, 1, {}},
            {"Talk: the left hand does as well", kTalk, 1.5, [&](double t, int h) {
                return open(h == 0 ? out_at(t, 0, 0.2) : kRest); }, 1, {}},
            {"Talk: the other hand resting, its elbow bent", kTalk, 1.5, [&](double t, int h) {
                return open(h == 1 ? out_at(t, 1, 0.2) : Vec3{-0.16f, 1.08f, -0.24f}); }, 1, {}},
            {"Look: the same", kLook, 1.5, one, 1, {}},
            {"Lift: both open hands held out: A, once", kLift, 2.5, both, 1, {}},
            {"Lift: one hand is not enough", kLift, 2.5, one, 0, {}},
            {"Talk: both hands held out is no reach of one", kTalk, 2.5, both, 0, {}},
            {"Talk and Lift shown: A is Lift (the game's order): one hand does nothing", kTalk | kLift, 2.5, one, 0, {}},
            {"Talk and Lift shown: both hands do it", kTalk | kLift, 2.5, both, 1, {}},
            {"no button: nothing", 0, 2.5, one, 0, {}},
            {"no button, both hands: nothing", 0, 2.5, both, 0, {}},
            {"Next: no reach answers it", bit(1), 2.5, one, 0, {}},
            {"Avoid: none", bit(4), 2.5, one, 0, {}},
            {"Action (the launch): no open hand answers it", kLaunch, 2.5, one, 0, {}},
            {"... nor both", kLaunch, 2.5, both, 0, {}},
            {"Grapple, Super, Time: none", bit(9) | bit(14) | bit(17), 2.5, one, 0, {}},
            {"the finisher over Talk: none", bit(18) | kTalk, 2.5, one, 0, {}},
            {"held out too short (0.3 s there)", kTalk, 2.0, [&](double t, int h) {
                return open(h == 1 ? (t < 0.8 ? out_at(t, 1, 0.2) : ease(out_r, kRest, t, 0.8, 0.2)) : kRestL); }, 0, {}},
            {"a fist held out", kTalk, 2.5, [&](double t, int h) {
                return h == 1 ? fist(out_at(t, 1, 0.2)) : open(kRestL); }, 0, {}},
            {"both fists held out to lift", kLift, 2.5, [&](double t, int h) { return fist(out_at(t, h, 0.2)); }, 0, {}},
            {"a fist held out, then opened there", kTalk, 2.5, [&](double t, int h) {
                return h == 1 ? HandPose{out_at(t, 1, 0.2), t < 1.2 ? 1.0f : 0.0f, 0, false} : open(kRestL); }, 0, {}},
            {"a grip half let go is still a fist", kTalk, 2.5, [&](double t, int h) {
                return h == 1 ? HandPose{out_at(t, 1, 0.2), t < 0.1 ? 1.0f : 0.4f, 0, false} : open(kRestL); }, 0, {}},
            {"the hand moving up and down there (0.8 m/s)", kTalk, 2.5, [&](double t, int h) {
                Vec3 p = out_at(t, 1, 0.2);
                p.y += 0.08f * static_cast<float>(std::sin(t * 10.0));
                return open(h == 1 ? p : kRestL); }, 0, {}},
            {"the hand low ahead (in the lap, 0.42 under the neck)", kTalk, 2.5, other({0.15f, 1.06f, -0.37f}), 0, {}},
            {"elbows bent, the hand 0.40 ahead", kTalk, 2.5, other({0.15f, 1.15f, -0.25f}), 0, {}},
            {"both hands resting ahead like that: no lift", kLift, 2.5, [&](double, int h) {
                return open(Vec3{h == 1 ? 0.15f : -0.15f, 1.13f, -0.25f}); }, 0, {}},
            {"a hand raised to greet (over the neck)", kTalk, 2.5, other({0.15f, 1.55f, -0.37f}), 0, {}},
            {"a hand at the temple (the Spider-Sense)", kTalk, 2.5, other({0.12f, 1.60f, 0.02f}), 0, {}},
            {"a hand held out behind", kTalk, 2.5, other({0.15f, 1.28f, 0.65f}), 0, {}},
            {"a hand held out to the side", kTalk, 2.5, other({0.62f, 1.28f, -0.10f}), 0, {}},
            {"a hand far off the middle", kTalk, 2.5, other({0.45f, 1.28f, -0.37f}), 0, {}},
            {"the hand aimed up at a roof (a web)", kTalk, 2.5, [&](double t, int h) {
                return h == 1 ? HandPose{out_at(t, 1, 0.2), 0, 0, false, up45} : open(kRestL); }, 0, {}},
            {"the wrist turned in (a look at it)", kTalk, 2.5, [&](double t, int h) {
                return h == 1 ? HandPose{out_at(t, 1, 0.2), 0, 0, false, in90} : open(kRestL); }, 0, {}},
            {"to lift: the hands too far apart", kLift, 2.5, [&](double t, int h) {
                Vec3 p = out_at(t, h, 0.2);
                p.x *= 3.6f;
                return open(p); }, 0, {}},
            {"to lift: one hand much lower", kLift, 2.5, [&](double t, int h) {
                Vec3 p = out_at(t, h, 0.2);
                p.y += h == 1 ? 0.12f : -0.14f;
                return open(p); }, 0, {}},
            {"to lift: one hand a fist", kLift, 2.5, [&](double t, int h) {
                return h == 1 ? open(out_at(t, 1, 0.2)) : fist(out_at(t, 0, 0.2)); }, 0, {}},
            {"a hand lost (not finite)", kTalk, 2.5, [&](double t, int h) {
                return open(h == 1 ? (t > 0.6 ? kNan : out_at(t, 1, 0.2)) : kRestL); }, 0, {}},
            {"a hand lost for a moment, back out there", kTalk, 2.5, [&](double t, int h) {
                return open(h == 1 ? (t > 0.6 && t < 0.8 ? kNan : out_at(t, 1, 0.2)) : kRestL); }, 0, {}},
            {"an aim that is not finite", kTalk, 2.5, [&](double t, int h) {
                return h == 1 ? HandPose{out_at(t, 1, 0.2), 0, 0, false, quest::Quat{std::nanf(""), 0, 0, 1}} : open(kRestL); },
                0, {}},
            {"a fight (blows lately)", kTalk, 2.5, one, 0, [](MotionInput& in) { in.combat = true; }},
            {"the game's combat states", kTalk, 2.5, one, 0, [](MotionInput& in) { in.fighting = true; }},
            {"in the air", kTalk, 2.5, one, 0, [](MotionInput& in) { in.in_air = true; }},
            {"swinging", kTalk, 2.5, one, 0, [](MotionInput& in) { in.swinging = true; }},
            {"on a wall", kTalk, 2.5, one, 0, [](MotionInput& in) { in.on_wall = true; }},
            {"climbing", kTalk, 2.5, one, 0, [](MotionInput& in) { in.climbing = true; }},
            {"the other hand holds a wall", kTalk, 2.5, one, 0, [](MotionInput& in) { in.climb_hand[0] = true; }},
            {"that very hand does", kTalk, 2.5, one, 0, [](MotionInput& in) { in.climb_hand[1] = true; }},
            {"a web holds", kTalk, 2.5, one, 0, [](MotionInput& in) { in.web_held[0] = true; }},
            {"in a menu", kTalk, 2.5, one, 0, [](MotionInput& in) { in.menus = true; }},
            {"not in play (a cutscene)", kTalk, 2.5, one, 0, [](MotionInput& in) { in.play = false; }},
            {"the pointer at the screen", kTalk, 2.5, one, 0, [](MotionInput& in) { in.pointer_trigger = true; }},
            {"both sticks clicked (recentring)", kTalk, 2.5, one, 0, [](MotionInput& in) { in.chord = true; }},
            {"lifting in a fight", kLift, 2.5, both, 0, [](MotionInput& in) { in.combat = true; }},
        };
        double clk = 300;
        for (const Case& c : cases) {
            for (const bool on : {true, false}) {  // and with the option off: never
                Motion m;
                MotionSettings o = s;
                o.reach_prompts = on;
                m.configure(o);
                g_tweak = {};
                run(m, 36, rest, false, clk);
                g_tweak = [&](MotionInput& in) {
                    shown(c.buttons)(in);
                    if (c.tweak) c.tweak(in);
                };
                const Result r = run(m, static_cast<int>(c.seconds / kDt), c.at, false, clk);
                const int want = on ? c.presses : 0;
                yes(r.a_presses == want && (want == 0 || (r.a_first >= 0.45 && r.a_frames >= 6 && r.a_frames <= 8)) && quiet(r) &&
                        r.reached[0] + r.reached[1] == (want == 0 ? 0 : (c.buttons & kLift) != 0 ? 2 : 1),
                    (std::string(on ? "reach: " : "reach, its option off: ") + c.what).c_str(), r);
            }
        }
        {
            Motion m;  // how long: at rest there at 0.6 s, the press 0.35 s after it keeps still
            m.configure(s);
            g_tweak = shown(kTalk);
            run(m, 36, rest, false, clk);
            Result r = run(m, 144, one, false, clk);
            yes(r.a_presses == 1 && r.a_first > 0.80 && r.a_first < 1.05, "reach: A 0.35 s after the hand keeps still there", r);
            // still out, 3 s: no other press; its wobble neither; drawn back 12 cm and out again: the second
            r = run(m, 216, [&](double t, int h) {
                Vec3 p = out_r;
                p.z += 0.02f * static_cast<float>(std::sin(t * 3.0));
                return open(h == 1 ? p : kRestL);
            }, false, clk);
            yes(r.a_presses == 0, "reach: the hand left out there: no second press", r);
            r = run(m, 144, [&](double t, int h) {
                const Vec3 back{0.12f, 1.28f, -0.21f};
                return open(h == 1 ? (t < 0.5 ? ease(out_r, back, t, 0.1, 0.25) : ease(back, out_r, t, 0.5, 0.25)) : kRestL);
            }, false, clk);
            yes(r.a_presses == 1, "reach: drawn back and held out again: the second press", r);
        }
        {
            Motion m;  // the hand out long before the button comes up (aiming, greeting, after a swing): nothing
            m.configure(s);
            g_tweak = {};
            run(m, 36, rest, false, clk);
            run(m, 90, one, false, clk);
            g_tweak = shown(kTalk);
            Result r = run(m, 144, [&](double, int h) { return open(h == 1 ? out_r : kRestL); }, false, clk);
            yes(r.a_presses == 0 && r.told == 1, "reach: the hand was out before the button came: nothing", r);
            // ... but a hand just on its way as it comes up counts
            Motion n;
            n.configure(s);
            g_tweak = {};
            run(n, 36, rest, false, clk);
            int f = 0;
            g_tweak = [&](MotionInput& in) { if (f++ > 20) shown(kTalk)(in); };
            r = run(n, 144, one, false, clk);
            yes(r.a_presses == 1, "reach: the button comes up as the hand goes out: A", r);
        }
        {
            // session 34 (the hour of hands anywhere below found it): Look is shown, the hand reaches out for it, and the
            // game puts up Talk in its place while the hand waits there (it is still from about 0.6 s, its wait would
            // be over at 0.97 s). A for Talk only once Talk itself has been there a whole wait, and only for a hand that
            // left the body at most 0.5 s before Talk came (it is last 8 cm short of the place at 0.417 s: Talk at 0.958 s
            // is 0.54 s after, nothing)
            for (const int change : {50, 60, 64, 69}) {
                Motion m;
                m.configure(s);
                g_tweak = {};
                run(m, 36, rest, false, clk);
                int f = 0;
                g_tweak = [&](MotionInput& in) { shown(f++ < change ? kLook : kTalk)(in); };
                const Result r = run(m, 216, one, false, clk);
                const bool late = change == 69;
                yes(late ? r.a_presses == 0 : r.a_presses == 1 && r.a_first >= change * kDt + 0.34 && r.reached[1] == 1,
                    late ? "reach: Talk in Look's place as the wait ends: nothing (the hand was out before Talk came)"
                         : "reach: Look, then Talk under the waiting hand: A once Talk has been there a whole wait", r);
            }
            Motion m;  // the other way round, and Survey to Interact with both hands out for neither
            m.configure(s);
            g_tweak = {};
            run(m, 36, rest, false, clk);
            int f = 0;
            g_tweak = [&](MotionInput& in) { shown(f++ < 60 ? kTalk : kLook)(in); };
            const Result r = run(m, 216, one, false, clk);
            yes(r.a_presses == 1 && r.a_first >= 60 * kDt + 0.34, "reach: Talk, then Look under the waiting hand: the same", r);
        }
        {
            for (const int gone : {45, 50, 60}) {  // the button gone before the wait is over, and back 0.3 s later
                Motion m;
                m.configure(s);
                g_tweak = {};
                run(m, 36, rest, false, clk);
                int f = 0;
                g_tweak = [&](MotionInput& in) { if (f < gone || f > gone + 22) shown(kTalk)(in); f++; };
                const Result r = run(m, 180, one, false, clk);
                yes(r.a_presses == 0, "reach: the button goes before the wait is over: nothing, nor as it comes back", r);
            }
            Motion m;  // a flicker of two frames only starts the wait again
            m.configure(s);
            g_tweak = {};
            run(m, 36, rest, false, clk);
            int f = 0;
            g_tweak = [&](MotionInput& in) { if (f != 55 && f != 56) shown(kTalk)(in); f++; };
            const Result r = run(m, 180, one, false, clk);
            yes(r.a_presses == 1 && r.a_first > 57 * kDt + 0.33 && r.told == 1, "reach: a flicker of the button: the wait begins again", r);
        }
        {
            Motion m;  // a state that forbids it, over in the middle of the reach: the hand must come back first
            m.configure(s);
            g_tweak = {};
            run(m, 36, rest, false, clk);
            int f = 0;
            g_tweak = [&](MotionInput& in) { shown(kTalk)(in); in.in_air = f++ < 60; };
            Result r = run(m, 216, one, false, clk);
            yes(r.a_presses == 0, "reach: the hand out as he lands: nothing", r);
            g_tweak = shown(kTalk);
            r = run(m, 144, [&](double t, int h) {
                return open(h == 1 ? (t < 0.6 ? ease(out_r, kRest, t, 0.1, 0.3) : ease(kRest, out_r, t, 0.6, 0.3)) : kRestL);
            }, false, clk);
            yes(r.a_presses == 1, "reach: ... back and out again: A", r);
        }
        {
            Motion m;  // running past: the wait counts only once the stick is let go
            m.configure(s);
            g_tweak = shown(kTalk);
            run(m, 36, rest, false, clk);
            g_stick_y = 1.0f;
            Result r = run(m, 144, one, false, clk);
            yes(r.a_presses == 0, "reach: running past with the arm out: nothing", r);
            g_stick_y = 0;
            r = run(m, 72, [&](double, int h) { return open(h == 1 ? out_r : kRestL); }, false, clk);
            yes(r.a_presses == 1 && r.a_first > 0.30, "reach: ... and stopped there: A", r);
        }
        {
            Motion m;  // frames that take 0.2 s: two of them are no proof of a hand held still
            m.configure(s);
            g_tweak = shown(kTalk);
            run(m, 36, rest, false, clk);
            run(m, 46, one, false, clk);  // the hand just there
            const float was = kDt;
            kDt = 0.2f;
            Result r = run(m, 4, [&](double, int h) { return open(h == 1 ? out_r : kRestL); }, false, clk);
            kDt = was;
            yes(r.a_presses == 0, "reach: the picture hangs (4 frames in 0.8 s): not yet", r);
            r = run(m, 72, [&](double, int h) { return open(h == 1 ? out_r : kRestL); }, false, clk);
            yes(r.a_presses == 1, "reach: ... and goes on: A", r);
        }
        {
            Motion m;  // a web shot of the reaching hand is neither lost nor a press; in the game's own style it is R2
            m.configure(s);
            g_tweak = shown(kTalk);
            run(m, 36, rest, false, clk);
            Result r = run(m, 144, [&](double t, int h) {
                return h == 1 ? HandPose{out_at(t, 1, 0.2), 0, t > 0.8 && t < 1.4 ? 1.0f : 0.0f, true} : open(kRestL);
            }, false, clk);
            yes(r.a_presses == 0 && (s.swing_style == 0 ? r.shots[1] == 1 : r.r2_frames > 30), "reach: a web shot on the way: the web, no A", r);
            Motion n;  // a punch thrown where a button shows is the punch it was
            n.configure(s);
            run(n, 36, still, false, clk);
            const Vec3 a{0.15f, 1.45f, -0.15f}, b{0.15f, 1.35f, -0.60f};
            r = run(n, 72, [&](double t, int h) { return h == 1 ? fist(ease(a, b, t, 0.1, 0.14)) : fist(kRestL); }, false, clk);
            yes(r.punches[1] == 1 && r.x_presses == 1 && r.a_presses == 0, "reach: a punch there is a punch", r);
            g_tweak = shown(kLaunch);
            Motion l;
            l.configure(s);
            run(l, 36, still, false, clk);
            r = run(l, 72, [&](double t, int h) { return h == 1 ? fist(ease(a, b, t, 0.1, 0.14)) : fist(kRestL); }, false, clk);
            yes(r.punches[1] == 1 && r.x_presses == 1 && r.a_presses == 0, "slingshot: a punch at a launch point is a punch", r);
            const auto guard = [](int h) { return Vec3{h == 1 ? 0.13f : -0.13f, 1.40f, -0.20f}; };  // both fists up before him
            int blows[2] = {}, blows_off[2] = {};
            for (const bool on : {true, false}) {
                MotionSettings o = s;
                o.slingshot = on;
                Motion q;
                q.configure(o);
                run(q, 36, [&](double, int h) { return fist(guard(h)); }, false, clk);
                r = run(q, 144, [&](double t, int h) {  // left, right, left, right out of the guard
                    Vec3 p = guard(h);
                    for (int i = 0; i < 4; i++) {
                        if (i % 2 != h) continue;
                        const double at = 0.1 + i * 0.4;
                        const Vec3 to{p.x * 0.6f, 1.40f, -0.65f};
                        if (t >= at && t < at + 0.4) p = t < at + 0.16 ? ease(p, to, t, at, 0.14) : ease(to, p, t, at + 0.16, 0.2);
                    }
                    return fist(p);
                }, false, clk);
                for (int h = 0; h < 2; h++) (on ? blows : blows_off)[h] = r.punches[h];
                yes(r.punches[0] == 2 && r.punches[1] == 2 && r.a_presses == 0,
                    on ? "slingshot: one-two punches out of the guard there: all four" : "... as with its option off", r);
            }
            if (blows[0] != blows_off[0] || blows[1] != blows_off[1]) g_failed++;
        }
        {
            // session 35 (the review): the hand stays where it is and HE moves: his head turns to it, ducks, leans back from it.
            // A hand that did not go out is no reach.
            struct Still {
                const char* what;
                Vec3 hand;
                quest::Quat aim;
                std::function<quest::Pose(double)> head;
            };
            const auto turned = [](float to) {
                return [to](double t) { return head_about_neck(kNeck, ease({}, {to, 0, 0}, t, 0.5, 0.4).x); };
            };
            const auto moved = [](Vec3 by) {
                return [by](double t) { return quest::Pose{ease(kStillHead.position, kStillHead.position + by, t, 0.5, 0.4), {0, 0, 0, 1}}; };
            };
            const quest::Quat ahead{0, 0, 0, 1};
            const std::vector<Still> stills = {
                {"an arm along the sofa's back, his head turned to it", {0.55f, 1.30f, 0.15f}, quest::yaw_quat(-1.4f), turned(-1.57f)},
                {"a hand on an armrest out to the side, his head turned to it", {0.50f, 1.25f, -0.10f}, quest::yaw_quat(-0.6f), turned(-0.8f)},
                {"a hand on a table ahead, he ducks 15 cm", {0.12f, 1.04f, -0.40f}, ahead, moved({0, -0.15f, 0})},
                {"a hand resting ahead, he leans back from it", {0.12f, 1.28f, -0.20f}, ahead, moved({0, 0, 0.15f})},
            };
            for (const Still& c : stills) {
                Motion m;
                m.configure(s);
                g_tweak = shown(kTalk);
                // (the hand moves a little on its rest: 2 cm round)
                const auto at = [&](double t, int h) {
                    const Vec3 sway{0.02f * static_cast<float>(std::sin(t * 2.0)), 0, 0.02f * static_cast<float>(std::cos(t * 2.0))};
                    return h == 1 ? HandPose{c.hand + sway, 0, 0, false, c.aim} : open(kRestL);
                };
                run(m, 36, at, false, clk);
                const Result r = run(m, 180, at, false, clk, c.head);
                yes(r.a_presses == 0 && quiet(r), (std::string("reach: ") + c.what + ": nothing").c_str(), r);
            }
            for (const bool before : {true, false}) {  // the arm laid there with the button shown already, his head turned to it later
                Motion n;
                n.configure(s);
                g_tweak = {};
                if (before) g_tweak = shown(kTalk);
                run(n, 36, rest, false, clk);
                const auto lay = [&](double t, int h) {
                    return h == 1 ? HandPose{ease(kRest, {0.55f, 1.30f, 0.15f}, t, 0.1, 0.5), 0, 0, false, quest::yaw_quat(-1.4f)} : open(kRestL);
                };
                run(n, 300, lay, false, clk);
                g_tweak = shown(kTalk);
                const Result r = run(n, 180, [&](double, int h) { return lay(9.0, h); }, false, clk, turned(-1.57f));
                yes(r.a_presses == 0 && quiet(r), "reach: an arm laid along the sofa's back, his head turned to it 4 s later: nothing", r);
            }
            Motion m;  // ... but a hand reached out to one side, and his head turned after it, is one (the hand went out)
            m.configure(s);
            g_tweak = shown(kTalk);
            run(m, 36, rest, false, clk);
            const Result r = run(m, 180, [&](double t, int h) {
                return h == 1 ? HandPose{ease(kRest, {0.55f, 1.30f, 0.15f}, t, 0.1, 0.4), 0, 0, false, quest::yaw_quat(-1.4f)} : open(kRestL);
            }, false, clk, turned(-1.57f));
            yes(r.a_presses == 1 && r.reached[1] == 1, "reach: out to the side, his head turned after it: A", r);
        }
        // session 35: his hand held out AND the pad's A pressed as he always did, a moment after the reach (or the slingshot) has
        // pressed it already: the one press, however soon the button goes with it, and never a jump on top of it
        for (const bool sling_too : {false, true}) {
            for (const double later : {0.02, 0.06, 0.12, 0.25, 0.38, 0.60}) {
                for (const bool gone : {false, true}) {
                    Motion m;
                    m.configure(s);
                    g_tweak = {};
                    run(m, 36, rest, false, clk);
                    double pressed = -1, t0 = clk;
                    bool was = false;
                    int presses = 0, r2 = 0;
                    for (int f = 0; f < 252; f++) {
                        const double t = clk - t0;
                        g_tweak = pressed >= 0 && gone ? shown(0) : shown(sling_too ? kLaunch : kTalk);
                        g_a_button = pressed >= 0 && t >= pressed + later && t < pressed + later + 0.15;
                        const Result r = run(m, 1, [&](double, int h) {
                            return sling_too ? HandPose{t < 1.0 ? ease(h == 1 ? kRest : kRestL, Vec3{h == 1 ? 0.12f : -0.12f, 1.30f, -0.27f}, t, 0.2, 0.5)
                                                                : ease(Vec3{h == 1 ? 0.12f : -0.12f, 1.30f, -0.27f}, Vec3{h == 1 ? 0.16f : -0.16f, 1.26f, 0.08f}, t, 1.0, 0.4),
                                                        t < 1.5 ? 1.0f : 0.0f, 0, false}
                                             : one(t, h);
                        }, false, clk);
                        if (r.a_frames > 0 && !was) presses++;
                        was = r.a_frames > 0;
                        r2 += r.r2_frames;
                        if (pressed < 0 && r.reached[0] + r.reached[1] + r.slung > 0) pressed = t;
                    }
                    g_a_button = false;
                    Result r;
                    r.a_presses = presses, r.r2_frames = r2, r.a_first = pressed;
                    // (0.6 s after it, it is a press of its own: the game's button if one is there, else the jump)
                    const bool own = later > 0.5;
                    yes(pressed > 0 && presses == (own && !gone ? 2 : 1) && (own && gone ? r2 > 0 : r2 == 0),
                        (std::string(sling_too ? "the slingshot" : "the reach") + ", and the pad's A " + std::to_string(later).substr(0, 4) +
                         " s after it" + (gone ? ", the button gone with it" : "") + (own ? ": two" : ": one press")).c_str(), r);
                }
            }
        }
        {   // ... but thrown up by the slingshot and in the air at once, A held 0.2 s after it is his flip (a front one, 0.45 s)
            Motion m;
            m.configure(s);
            g_tweak = shown(kLaunch);
            run(m, 36, rest, false, clk);
            double pressed = -1;
            const double t0 = clk;
            int flips = 0, presses = 0, r2 = 0;
            bool was = false;
            for (int f = 0; f < 252; f++) {
                const double t = clk - t0;
                const bool up = pressed >= 0 && t > pressed + 0.1;
                g_tweak = [&, up](MotionInput& in) { shown(up ? 0 : kLaunch)(in), in.in_air = up; };
                g_a_button = pressed >= 0 && t >= pressed + 0.2 && t < pressed + 0.9;
                const Result r = run(m, 1, [&](double, int h) {
                    const Vec3 out{h == 1 ? 0.12f : -0.12f, 1.30f, -0.27f}, in{h == 1 ? 0.16f : -0.16f, 1.26f, 0.08f};
                    return HandPose{t < 1.0 ? ease(h == 1 ? kRest : kRestL, out, t, 0.2, 0.5) : ease(out, in, t, 1.0, 0.4),
                                    t < 1.5 ? 1.0f : 0.0f, 0, false};
                }, false, clk);
                if (r.a_frames > 0 && !was) presses++;
                was = r.a_frames > 0;
                r2 += r.r2_frames;
                flips += r.flips[1];
                if (pressed < 0 && r.slung > 0) pressed = t;
            }
            g_a_button = false;
            g_tweak = {};
            Result r;
            r.a_presses = presses, r.r2_frames = r2;
            yes(pressed > 0 && flips == 1 && presses == 1 && r2 == 0, "the slingshot, then A held in the air 0.2 s after it: a flip", r);
        }
        // the pad's A, the options on and off alike: the game's button where one shows, the jump where none does
        for (const bool on : {true, false}) {
            MotionSettings o = s;
            o.reach_prompts = o.slingshot = on;
            for (const std::uint32_t b : {kTalk, kLift, kLaunch, std::uint32_t{0}}) {
                Motion m;
                m.configure(o);
                g_tweak = shown(b);
                run(m, 36, rest, false, clk);
                g_a_button = true;
                const Result r = run(m, 14, rest, false, clk);
                g_a_button = false;
                const Result after = run(m, 36, rest, false, clk);
                yes((b != 0 ? r.a_presses == 1 && r.a_frames == 14 && r.r2_frames == 0 : r.a_presses == 0 && r.r2_frames == 14) &&
                        after.a_frames == 0 && after.r2_frames == 0,
                    on ? "the pad's A, the options on" : "the pad's A, the options off", r);
            }
        }
        {
            Motion m;  // the pad's A held, and a hand reached out meanwhile: the one press that was there
            m.configure(s);
            g_tweak = shown(kTalk);
            run(m, 36, rest, false, clk);
            g_a_button = true;
            const Result r = run(m, 144, one, false, clk);
            g_a_button = false;
            yes(r.a_presses == 1 && r.a_frames == 144 && r.reached[1] == 0, "the pad's A held through a reach: one press", r);
        }

        // ---- the slingshot
        const Vec3 sr{0.12f, 1.30f, -0.27f}, sl{-0.12f, 1.30f, -0.27f};  // both fists 0.42 m ahead, 24 cm apart
        const auto drawn = [&](int h, float by) { return (h == 1 ? sr : sl) + Vec3{h == 1 ? 0.04f : -0.04f, -0.04f, by}; };
        struct Sling {
            const char* what;
            std::uint32_t buttons;
            std::function<HandPose(double, int)> at;
            int presses;
            std::function<void(MotionInput&)> tweak;
        };
        // out in 0.5 s, held, drawn back `by` in `len` from 1.0 s, opened `open_after` later
        const auto sling = [&](float by, double len, double open_after) -> std::function<HandPose(double, int)> {
            return [=](double t, int h) {
                const Vec3 side = h == 1 ? kRest : kRestL, from = h == 1 ? sr : sl;
                const Vec3 p = t < 1.0 ? ease(side, from, t, 0.2, 0.5) : ease(from, drawn(h, by), t, 1.0, len);
                return HandPose{p, t < 1.0 + len + open_after ? 1.0f : 0.0f, 0, false};
            };
        };
        const auto hands = [](const std::function<HandPose(double, int)>& right, const std::function<HandPose(double, int)>& left)
            -> std::function<HandPose(double, int)> {
            return [right, left](double t, int h) { return h == 1 ? right(t, h) : left(t, h); };
        };
        const std::function<HandPose(double, int)> good = sling(0.35f, 0.4, 0.1);
        // both fists from out ahead down to his sides (`up` higher) in `len`, opened `open_after` later
        const auto lowered = [&](double len, double open_after, float up = 0) -> std::function<HandPose(double, int)> {
            return [=](double t, int h) {
                const Vec3 side = h == 1 ? kRest : kRestL, from = h == 1 ? sr : sl;
                const Vec3 p = t < 1.0 ? ease(side, from, t, 0.2, 0.5) : ease(from, side + Vec3{0, up, 0.03f}, t, 1.0, len);
                return HandPose{p, t < 1.0 + len + open_after ? 1.0f : 0.0f, 0, false};
            };
        };
        const std::vector<Sling> slings = {
            {"both fists drawn back and opened: A, once", kLaunch, good, 1, {}},
            {"drawn hard (0.2 s)", kLaunch, sling(0.38f, 0.2, 0.1), 1, {}},
            {"drawn as far as the ribs, hard", kLaunch, sling(0.46f, 0.22, 0.1), 1, {}},
            {"held drawn for 0.4 s", kLaunch, sling(0.35f, 0.4, 0.4), 1, {}},
            {"the right hand opens 0.2 s after the left", kLaunch, hands(sling(0.35f, 0.4, 0.3), sling(0.35f, 0.4, 0.1)), 1, {}},
            {"the right hand opens 0.45 s after the left", kLaunch, hands(sling(0.35f, 0.4, 0.5), sling(0.35f, 0.4, 0.05)), 0, {}},
            {"the right hand never opens", kLaunch, hands(sling(0.35f, 0.4, 9.0), good), 0, {}},
            {"drawn slowly (1 s)", kLaunch, sling(0.35f, 1.0, 0.1), 0, {}},
            {"drawn very slowly (3 s)", kLaunch, sling(0.35f, 3.0, 0.1), 0, {}},
            {"drawn too little (0.2 m)", kLaunch, sling(0.20f, 0.3, 0.1), 0, {}},
            {"held drawn too long (1 s)", kLaunch, sling(0.35f, 0.4, 1.0), 0, {}},
            {"opened before the draw", kLaunch, sling(0.35f, 0.4, -0.45), 0, {}},
            {"opened half way", kLaunch, sling(0.35f, 0.4, -0.22), 0, {}},
            {"never opened", kLaunch, sling(0.35f, 0.4, 9.0), 0, {}},
            {"let forward again, then opened", kLaunch, [&](double t, int h) {
                const HandPose p = sling(0.35f, 0.3, 9.0)(t, h);
                return t < 1.4 ? p : HandPose{ease(p.pos, h == 1 ? sr : sl, t, 1.4, 0.2), t < 1.7 ? 1.0f : 0.0f, 0, false}; }, 0, {}},
            // session 35: the fists come down to his sides (a guard given up), and open there or on the way
            {"let down to his sides and opened", kLaunch, lowered(0.40, 0.15), 0, {}},
            {"let down to his sides fast and opened", kLaunch, lowered(0.28, 0.10), 0, {}},
            {"let down to his sides, opening on the way", kLaunch, lowered(0.40, -0.12), 0, {}},
            {"let down to his hips, opening on the way", kLaunch, lowered(0.35, -0.10, 0.10f), 0, {}},
            {"drawn down to the ribs from eye height", kLaunch, [&](double t, int h) {
                const float side = h == 1 ? 1.0f : -1.0f;
                const Vec3 top{side * 0.12f, 1.46f, -0.32f}, ribs{side * 0.17f, 1.22f, 0.06f};
                return HandPose{t < 1.0 ? ease(h == 1 ? kRest : kRestL, top, t, 0.2, 0.5) : ease(top, ribs, t, 1.0, 0.35),
                                t < 1.45 ? 1.0f : 0.0f, 0, false}; }, 1, {}},
            {"the right hand alone", kLaunch, hands(good, [](double, int) { return open(kRestL); }), 0, {}},
            {"the right hand alone, the left a fist at his side", kLaunch, hands(good, [](double, int) { return fist(kRestL); }),
                0, {}},
            {"a bow: the left stays out", kLaunch, hands(good, sling(0.0f, 0.4, 0.1)), 0, {}},
            {"open hands drawn back", kLaunch, [&](double t, int h) { return open(good(t, h).pos); }, 0, {}},
            {"the left hand open", kLaunch, hands(good, [&](double t, int h) { return open(good(t, h).pos); }), 0, {}},
            {"the fists far apart", kLaunch, [&](double t, int h) {
                HandPose p = good(t, h);
                p.pos.x *= 2.2f;
                return p; }, 0, {}},
            {"both fists at the chest, opened", kLaunch, [&](double t, int h) {
                return HandPose{drawn(h, 0.35f), t < 1.5 ? 1.0f : 0.0f, 0, false}; }, 0, {}},
            {"a hand lost in the draw", kLaunch, [&](double t, int h) {
                HandPose p = good(t, h);
                if (h == 1 && t > 1.1 && t < 1.2) p.pos = kNan;
                return p; }, 0, {}},
            {"hands that leap back (the tracking)", kLaunch, sling(0.35f, 0.005, 0.1), 0, {}},
            {"no button", 0, good, 0, {}},
            {"Talk shown", kTalk, good, 0, {}},
            {"Lift shown over it", kLift | kLaunch, good, 0, {}},
            {"in a fight", kLaunch, good, 0, [](MotionInput& in) { in.combat = true; }},
            {"in the air", kLaunch, good, 0, [](MotionInput& in) { in.in_air = true; }},
            {"on a wall", kLaunch, good, 0, [](MotionInput& in) { in.on_wall = true; }},
            {"a hand holding a wall", kLaunch, good, 0, [](MotionInput& in) { in.climb_hand[1] = true; }},
            {"a web held", kLaunch, good, 0, [](MotionInput& in) { in.web_held[1] = true; }},
            {"in a menu", kLaunch, good, 0, [](MotionInput& in) { in.menus = true; }},
            {"not in play", kLaunch, good, 0, [](MotionInput& in) { in.play = false; }},
        };
        for (const Sling& c : slings) {
            for (const bool on : {true, false}) {
                Motion m;
                MotionSettings o = s;
                o.slingshot = on;
                m.configure(o);
                g_tweak = {};
                run(m, 36, rest, false, clk);
                g_tweak = [&](MotionInput& in) {
                    shown(c.buttons)(in);
                    if (c.tweak) c.tweak(in);
                };
                const Result r = run(m, 252, c.at, false, clk);
                const int want = on ? c.presses : 0;
                // with the launch button there, not one blow of either fist, however it is drawn (with the option off, or where
                // it may not be, the fists are as they always were: the comparison below)
                const bool live = on && c.buttons == kLaunch && !c.tweak;
                yes(r.a_presses == want && r.slung == want && r.reached[0] + r.reached[1] == 0 && (!live || quiet(r)) &&
                        (want == 0 || (r.a_frames >= 6 && r.a_frames <= 8)),
                    (std::string(on ? "slingshot: " : "slingshot, its option off: ") + c.what).c_str(), r);
            }
        }
        {
            Motion m;  // both fists thrust out fast to take hold of it: no blow; its tension grows as it is drawn; twice in a row
            m.configure(s);
            g_tweak = shown(kLaunch);
            run(m, 36, still, false, clk);
            for (int i = 0; i < 2; i++) {
                const Result r = run(m, 180, [&](double t, int h) {
                    const Vec3 near = drawn(h, 0.30f), from = (h == 1 ? sr : sl) + Vec3{0, 0, -0.08f};
                    return HandPose{t < 0.8 ? ease(near, from, t, 0.1, 0.16) : ease(from, near, t, 0.8, 0.25),
                                    t < 1.2 ? 1.0f : 0.0f, 0, false};
                }, false, clk);
                yes(r.a_presses == 1 && r.slung == 1 && quiet(r) && r.pull_most > 0.8f && r.pull_rose,
                    "slingshot: thrust out, drawn, let go: no punch", r);
            }
        }
        // Hands that go anywhere (the two tests below): each on its own way from place to place
        struct Wander {
            unsigned seed;
            Vec3 from[2] = {kRestL, kRest}, to[2] = {kRestL, kRest};
            double t0[2] = {0, 0}, len[2] = {0.1, 0.1}, stay[2] = {0, 0};
            float grip[2] = {0, 0}, trig[2] = {0, 0};
            int act = 0;          // both hands together: near him, out, drawn back, opened (4..1), 0 each its own way
            bool act_fists = false;
            float rnd() {
                seed = seed * 1664525u + 1013904223u;
                return static_cast<float>((seed >> 8) & 0xffff) / 65535.0f;
            }
            // a third of the places near the body, `out` of them held out ahead, the rest anywhere; `pair` of the ways are
            // both hands' together, the moves of a lift and of the slingshot, well done or not
            void step(double t, float out, float fists, float shots, float pair) {
                const auto done = [&](int h) { return t > t0[h] + len[h] + stay[h]; };
                if (act > 0 || (done(0) && rnd() < pair)) {
                    if (act > 0 && !(done(0) && done(1))) return;
                    if (act == 0) act = 5, act_fists = rnd() < 0.6f;
                    act--;
                    const float back = 0.15f + rnd() * 0.3f, apart = 0.10f + rnd() * 0.1f;
                    const double l = act == 3 ? 0.3 + rnd() * 0.3 : act == 2 ? 0.15 + rnd() * 0.5 : 0.2;
                    const double st = act == 3 ? 0.2 + rnd() * 0.8 : act == 2 ? rnd() * 0.3 : 0.1;
                    for (int h = 0; h < 2; h++) {
                        const float side = h == 1 ? 1.0f : -1.0f;
                        const Vec3 was = ease(from[h], to[h], t, t0[h], len[h]);
                        from[h] = was;
                        to[h] = act == 4   ? Vec3{side * 0.2f, 1.05f, 0.0f}
                                : act == 3 ? Vec3{side * apart, 1.28f, act_fists ? -0.28f : -0.38f}
                                : act == 2 ? was + Vec3{0, -0.03f, back}
                                           : was;
                        t0[h] = t, len[h] = l, stay[h] = st;
                        grip[h] = act_fists && act > 1 ? 1.0f : 0.0f;
                        trig[h] = 0;
                    }
                    return;
                }
                for (int h = 0; h < 2; h++) {
                    if (!done(h)) continue;
                    const float side = h == 1 ? 1.0f : -1.0f, pick = rnd();
                    from[h] = to[h];
                    to[h] = pick < out              ? Vec3{side * 0.14f, 1.28f, -0.40f}
                            : pick < out + 0.33f    ? Vec3{side * 0.2f, 1.02f, 0.02f}
                                                    : Vec3{side * (rnd() * 0.7f - 0.1f), 1.0f + rnd() * 0.7f, 0.2f - rnd() * 0.8f};
                    t0[h] = t;
                    len[h] = 0.1 + rnd() * 0.6;
                    stay[h] = rnd() * 0.9;
                    grip[h] = rnd() < fists ? 1.0f : 0.0f;
                    trig[h] = rnd() < shots ? 1.0f : 0.0f;
                }
            }
            void put(quest::FrameInfo& fi, double t) const {
                fi.views_valid = true;
                fi.head = kStillHead;
                for (int h = 0; h < 2; h++) {
                    fi.hand_valid[h] = true;
                    fi.hand_grip[h].position = ease(from[h], to[h], t, t0[h], len[h]);
                    fi.hand_aim[h].position = fi.hand_grip[h].position;
                }
                fi.controls.left_grip = grip[0], fi.controls.right_grip = grip[1];
                fi.controls.left_trigger = trig[0], fi.controls.right_trigger = trig[1];
            }
        };
        // With the options on and no button they answer, every press is the same as with them off; and off, the same with the
        // buttons there as without: ten minutes each, compared bit for bit
        for (int kind = 0; kind < 3; kind++) {
            MotionSettings a = s, b = s;
            a.reach_prompts = a.slingshot = kind == 0;
            b.reach_prompts = b.slingshot = false;
            Motion ma, mb;
            ma.configure(a);
            mb.configure(b);
            Wander w{20261216u + static_cast<unsigned>(kind) * 7u + static_cast<unsigned>(s.swing_style)};
            long differ = 0, punches = 0;
            bool fight = false, air = false;
            std::uint32_t buttons = 0;
            for (int f = 0; f < 43200; f++) {
                const double t = f * kDt;
                w.step(t, 0.2f, 0.5f, 0.25f, 0.08f);
                quest::FrameInfo fi;
                w.put(fi, t);
                if (w.rnd() < 0.003f) fi.hand_valid[f & 1] = false;
                fi.controls.a = f % 97 < 6;
                if (f % 300 == 0) fight = w.rnd() < 0.3f, air = !fight && w.rnd() < 0.2f;
                if (f % 200 == 0) {
                    buttons = w.rnd() < 0.4f ? 0 : kind == 0 ? bit(1) | bit(4) : bit(static_cast<int>(w.rnd() * 6.99f));
                }
                MotionInput in;
                in.fi = &fi;
                in.now = clk;
                in.dt = in.pose_dt = kDt;
                in.play = true;
                in.combat = in.fighting = fight;
                in.in_air = air;
                in.a_prompt = buttons != 0;
                in.a_buttons = buttons;
                PadOut pa, pb;
                const MotionEvents ea = ma.update(in, pa);
                if (kind == 2) in.a_buttons = 0;
                const MotionEvents eb = mb.update(in, pb);
                for (int i = 0; i < 22; i++) differ += pa.value[i] != pb.value[i] ? 1 : 0;
                for (int h = 0; h < 2; h++) {
                    if (ea.punched[h] != eb.punched[h] || ea.web_shot[h] != eb.web_shot[h] || ea.countered[h] != eb.countered[h] ||
                        ea.thwipped[h] != eb.thwipped[h] || ea.aim[h].kind != eb.aim[h].kind ||
                        ea.punch_peak[h] != eb.punch_peak[h] || ea.stroke_peak[h] != eb.stroke_peak[h]) {
                        differ++;
                    }
                    punches += ea.punched[h] ? 1 : 0;
                }
                clk += kDt;
            }
            const bool ok = differ == 0 && punches > 60;
            std::printf("%s the reach and the slingshot %s: the same to the bit (%ld differences in 43200 frames, %ld punches)\n",
                        ok ? "PASS" : "FAIL", kind == 0 ? "on, no button of theirs there" : "off, whatever button shows", differ,
                        punches);
            if (!ok) g_failed++;
        }
        long all_reached = 0, all_lifted = 0, all_slung = 0;
        for (const unsigned seed : {77u, 78u, 79u}) {
            // An hour of hands that go anywhere, buttons, fights, jumps, walls and menus coming and going: every press of the
            // reach and the slingshot is looked at by the rules as the player is told them, kept here apart from the code's.
            // (session 34: three such hours, one a seed; seed 77 found the press for Talk 0.06 s after it took Look's place)
            Motion m;
            m.configure(s);
            Wander w{seed};
            std::uint32_t buttons = 0, before = 0;
            bool fight = false, air = false, wall = false, menu = false;
            double closed_at[2] = {0, 0}, aimed_at[2] = {-9, -9}, unrest_at = 0, shown_at = 0, last = -10, away_at[2] = {0, 0}, near_at[2] = {0, 0};
            long reached = 0, lifted = 0, slung = 0, wrong = 0;
            for (int f = 0; f < 72 * 3600; f++) {
                const double t = f * kDt;
                w.step(t, 0.4f, 0.3f, 0.1f, 0.3f);
                quest::FrameInfo fi;
                w.put(fi, t);
                if (f % 150 == 0) {
                    fight = w.rnd() < 0.15f, air = w.rnd() < 0.15f, wall = w.rnd() < 0.1f, menu = w.rnd() < 0.05f;
                }
                if (f % 250 == 0) {
                    const std::uint32_t had = buttons;
                    const float pick = w.rnd();
                    buttons = pick < 0.2f ? 0 : pick < 0.5f ? kTalk : pick < 0.7f ? kLift : pick < 0.8f ? kLook
                              : pick < 0.95f ? kLaunch : bit(18) | kTalk;
                    if (buttons != had) shown_at = t, before = had;
                }
                if (fight || air || wall || menu) unrest_at = t;
                for (int h = 0; h < 2; h++) {
                    const Vec3 p = fi.hand_grip[h].position;
                    if (w.grip[h] > 0 || w.trig[h] > 0) closed_at[h] = t;
                    const float ahead = kNeck.z - p.z, under = kNeck.y - p.y;
                    if (!(ahead > 0.419f && under > 0.019f && under < 0.381f)) away_at[h] = t;
                    if (ahead < 0.375f || under > 0.425f) near_at[h] = t;
                    if (ahead > 0.30f && w.grip[h] > 0) aimed_at[h] = t;
                }
                MotionInput in;
                in.fi = &fi;
                in.now = clk;
                in.dt = in.pose_dt = kDt;
                in.play = true;
                in.combat = fight;
                in.in_air = air;
                in.on_wall = wall;
                in.menus = menu;
                in.a_prompt = buttons != 0;
                in.a_buttons = buttons;
                PadOut out;
                const MotionEvents ev = m.update(in, out);
                if (ev.reach.press()) {
                    const bool l = ev.reach.reached[0], r = ev.reach.reached[1];
                    bool ok = t - unrest_at > 0.2 && t - last > 0.1 && !(ev.reach.slung && (l || r));
                    if (ev.reach.slung) {
                        ok = ok && buttons == kLaunch && closed_at[0] < t && closed_at[1] < t && t - closed_at[0] < 1.0 &&
                             t - closed_at[1] < 1.0;
                        // (both were out in fists a moment ago, and are back by him since)
                        for (int h = 0; h < 2; h++) {
                            ok = ok && t - aimed_at[h] < 1.6 && aimed_at[h] > unrest_at && aimed_at[h] > shown_at &&
                                 kNeck.z - fi.hand_grip[h].position.z < 0.35f;
                        }
                        slung++;
                    }
                    if (l || r) {
                        ok = ok && (l && r ? buttons == kLift : buttons == kTalk || buttons == kLook) && t - last > 0.59 &&
                             t - shown_at > 0.34;
                        for (int h = 0; h < 2; h++) {
                            if (!ev.reach.reached[h]) ok = ok && away_at[h] >= t - 0.01;  // the other one not held out
                            else ok = ok && t - closed_at[h] > 0.34 && t - away_at[h] > 0.34 &&  // open, there all the while ...
                                      near_at[h] > closed_at[h] && near_at[h] > unrest_at &&     // ... come from near him, open
                                      near_at[h] > shown_at - 0.52 && near_at[h] > last - 0.01;
                        }
                        (l && r ? lifted : reached)++;
                    }
                    if (!ok) {
                        wrong++;
                        std::printf("     against the rules at %.2f s: hands %d/%d, slingshot %d, button %x (there %.2f s, %x before it), unrest "
                                    "%.2f, the last press %.2f ago\n", t, l, r, ev.reach.slung, buttons, t - shown_at, before,
                                    t - unrest_at, t - last);
                        for (int h = 0; h < 2; h++) {
                            std::printf("       hand %d: closed %.2f ago, away %.2f, near %.2f, aimed %.2f, ahead %.2f\n", h,
                                        t - closed_at[h], t - away_at[h], t - near_at[h], t - aimed_at[h],
                                        kNeck.z - fi.hand_grip[h].position.z);
                        }
                    }
                    last = t;
                }
                if (out.value[14] > 0 && t - last > 0.1) wrong++;  // an A of nobody's
                clk += kDt;
            }
            const bool ok = wrong == 0 && reached > 0 && lifted > 0 && slung > 0;
            std::printf("%s an hour of hands anywhere (seed %u): %ld reaches, %ld lifts, %ld slingshots, %ld against the rules\n",
                        ok ? "PASS" : "FAIL", seed, reached, lifted, slung, wrong);
            if (!ok) g_failed++;
            all_reached += reached, all_lifted += lifted, all_slung += slung;
        }
        {  // that the three hours tried them all often (session 34, these seeds: 139 reaches, 90 lifts, 44 slingshots; fewer
           // than about 70 % of that would be a reach or a slingshot made harder than the player is told)
            const bool ok = all_reached >= 100 && all_lifted >= 60 && all_slung >= 30;
            std::printf("%s three hours of hands anywhere: %ld reaches, %ld lifts, %ld slingshots (each hour's own line: by the "
                        "rules)\n",
                        ok ? "PASS" : "FAIL", all_reached, all_lifted, all_slung);
            if (!ok) g_failed++;
        }
        {  // which button A presses: the game's own order (0x3b32e8)
            const int order[] = {2, 3, 18, 0, 1, 4, 6, 9, 14, 17};
            bool ok = a_target(0) == -1 && a_target(~0u) == 2 && a_target(bit(5) | bit(10) | bit(19)) == -1;
            std::uint32_t left = 0;
            for (int i = 9; i >= 0; i--) left |= bit(order[i]), ok = ok && a_target(left) == order[i];
            std::printf("%s the button A presses, in the game's order\n", ok ? "PASS" : "FAIL");
            if (!ok) g_failed++;
        }
        // ---- 0.6.6 the game's swipe arrow (vr/qte.h): its stick, the hands and the body answer it, nothing else does
        {
            g_tweak = {};
            MotionSettings s;
            // The game's own reading of the right stick, as its code has it (session 35 qteaudit: the native 0x3e9410, the frame
            // 0x3b298c, 0x3b2804, the enemies' dodge button 0x345aac and the player's check 0x2817d8), a step of it every `every`
            // frames: what the port sends is played through it.
            struct Pad {
                int state = 0;
                double x = 0, y = 0;
                int arrow = kQteNone, kind = 0, steps = 0;
                bool button = false;   // the dodge button is up too (an enemy's blow): the stick is a finger on it
                bool down = false, swiped = false;
                int swiped_to = 4;
                double fx = 0, fy = 0;
                bool done = false;
                void event(double nx, double ny) {  // codes 5 and 6 (sent as they change)
                    if (nx == x && ny == y) return;
                    x = nx, y = ny;
                    if (std::sqrt(x * x + y * y) > 0.006) {
                        if (state == 0 || state == 3) state = 1;
                    } else if (state == 1 || state == 2) {
                        state = 3;
                    }
                }
                static int side(double x, double y) {
                    return x < -0.7 ? kQteLeft : x > 0.7 ? kQteRight : y < -0.7 ? kQteUp : y > 0.7 ? kQteDown : kQteNone;
                }
                void step() {
                    if (arrow == kQteNone || done) {
                        state = state == 1 ? 2 : state == 3 ? 0 : state;
                        return;
                    }
                    if (button) {
                        if (state == 1 && !down) down = true, swiped = false, swiped_to = 4, fx = fy = 0, state = 2;
                        else if (state == 2 && down) fx = x * 360, fy = y * 360;
                        else if (state == 3) down = swiped = false, state = 0;
                        if (down && !swiped && fx * fx + fy * fy > 100) {  // its side, once for each touch
                            swiped = true;
                            swiped_to = std::fabs(fx) >= std::fabs(fy) ? (fx < 0 ? kQteLeft : kQteRight) : (fy < 0 ? kQteUp : kQteDown);
                        }
                        if (down && swiped && swiped_to == arrow) done = true;
                        return;
                    }
                    if (state == 1) {
                        if (side(x, y) == arrow) {
                            state = 2;
                            if (kind == kQteSwipes && ++steps < 10) arrow = arrow == kQteRight ? kQteLeft : kQteRight;
                            else done = true;
                        }
                    } else if (state == 3) {
                        state = 0;
                    }
                }
                QteSeen seen() const { return QteSeen{arrow != kQteNone && !done ? kind : 0, done ? +kQteNone : arrow}; }
            };
            struct Act {  // what the player does in a run
                std::function<Vec3(double, int)> hand;     // where each hand is
                std::function<std::array<float, 2>(double)> stick;
                std::function<Vec3(double)> head;          // the eyes
                float grip = 0;
                double head_yaw = 0;                       // he faces this way (radians, left positive)
                bool first = true, snap = false, fight = false;
                double from = 0.5;                         // the arrow comes up then
                float look = 0;                            // the view against the game's camera
                int every = 2;                             // frames for a step of the game
            };
            struct Got {
                bool done = false;
                double at = -1;                            // how long after the arrow
                int pushes = 0, swept[2] = {0, 0}, leans = 0, came = 0, counted = 0, punches = 0, dodges = 0;
                float turned = 0;                          // the view's own yaw, while it was up
                float turned_after = 0;                    // ... in the half second after it
                double before_x = 0, before_y = 0;         // the most the game's stick had before it
                bool side_wrong = false;                   // ... or to another side than the arrow's while it was up
                int snaps = 0;
            };
            double clk = 9000;
            const auto play = [&](int kind, int side, bool button, const Act& a, double seconds) {
                Motion m;
                MotionSettings ms = s;
                ms.turn = a.snap ? 1 : 0;
                m.configure(ms);
                m.set_own_yaw(a.look);
                Pad pad;
                Got g;
                float yaw_at = 0;
                double done_at = -1;
                for (int f = 0; f < static_cast<int>(seconds * 72); f++) {
                    const double t = f * kDt;
                    if (t >= a.from && pad.arrow == kQteNone && !pad.done) {
                        pad.arrow = side, pad.kind = kind, pad.button = button;
                        yaw_at = m.own_yaw();
                    }
                    quest::FrameInfo fi;
                    fi.views_valid = true;
                    const quest::Quat turn = quest::yaw_quat(static_cast<float>(a.head_yaw));
                    fi.head = quest::Pose{a.head ? a.head(t) : Vec3{0, 1.6f, 0}, turn};
                    for (int h = 0; h < 2; h++) {
                        fi.hand_valid[h] = true;
                        const Vec3 at = a.hand ? a.hand(t, h) : Vec3{h == 0 ? -0.2f : 0.2f, 1.0f, -0.15f};
                        fi.hand_grip[h].position = quest::rotate(turn, at);
                        fi.hand_aim[h] = quest::Pose{fi.hand_grip[h].position, turn};
                    }
                    fi.controls.left_grip = fi.controls.right_grip = a.grip;
                    if (a.stick) {
                        const auto st = a.stick(t);
                        fi.controls.right_x = st[0], fi.controls.right_y = st[1];
                    }
                    MotionInput in;
                    in.fi = &fi;
                    in.now = clk;
                    in.dt = in.pose_dt = kDt;
                    in.play = true;
                    in.combat = in.fighting = a.fight;
                    in.camera_yaw_known = true;
                    in.camera_yaw = 0;
                    in.own_turn = a.first;
                    in.move_by_head = a.first;
                    in.anchor_yaw = static_cast<float>(a.head_yaw);
                    in.own_minus_camera = a.first ? m.own_yaw() : 0.0f;
                    in.qte = pad.seen();
                    PadOut out;
                    const bool up = in.qte.swipe != 0;
                    const MotionEvents ev = m.update(in, out);
                    if (!up && !pad.done) {
                        g.before_x = std::max(g.before_x, std::fabs(out.value[5]));
                        g.before_y = std::max(g.before_y, std::fabs(out.value[6]));
                    }
                    if (up) {
                        const int s_now = Pad::side(out.value[5], out.value[6]);
                        if (s_now != kQteNone && s_now != in.qte.side) g.side_wrong = true;
                        g.snaps += ev.snap_turn ? 1 : 0;
                        g.turned = std::max(g.turned, std::fabs(quest::wrap_angle(m.own_yaw() - yaw_at)));
                    }
                    g.pushes += ev.swipe.pushed, g.leans += ev.swipe.leaned, g.came += ev.swipe.came, g.counted += ev.swipe.counted;
                    for (int h = 0; h < 2; h++) g.swept[h] += ev.swipe.swept[h], g.punches += ev.punched[h];
                    g.dodges += ev.dodged;
                    pad.event(out.value[5], out.value[6]);
                    if (f % a.every == 0) pad.step();
                    if (pad.done && done_at < 0) {
                        done_at = t;
                        g.done = true;
                        g.at = t - a.from;
                        yaw_at = m.own_yaw();
                    }
                    if (done_at >= 0 && t - done_at < 0.5) {
                        g.turned_after = std::max(g.turned_after, std::fabs(quest::wrap_angle(m.own_yaw() - yaw_at)));
                    }
                    clk += kDt;
                }
                clk += 5;
                return g;
            };
            const auto say = [&](bool ok, const char* what, const Got& g) {
                std::printf("%s %s: %s after %.2f s, pushes %d, swept %d/%d, leans %d, punches %d, dodges %d, counted %d, turned %.2f / %.2f\n",
                            ok ? "PASS" : "FAIL", what, g.done ? "done" : "not done", g.at, g.pushes, g.swept[0], g.swept[1], g.leans,
                            g.punches, g.dodges, g.counted, g.turned, g.turned_after);
                if (!ok) g_failed++;
            };
            static const char* kSide[4] = {"down", "up", "right", "left"};
            const std::array<float, 2> kTo[4] = {{{0.1f, -1.0f}}, {{-0.15f, 1.0f}}, {{1.0f, 0.2f}}, {{-1.0f, -0.1f}}};
            // the stick, every side, first and third person, smooth and snap, a script's arrow and an enemy's blow, at 72 and 36
            // steps a second and a slow 18: right at once, no turn by it, none by a stick held on afterwards
            {
                bool ok = true;
                Got worst, g;
                for (int side = 0; side < 4; side++)
                    for (const bool first : {true, false})
                        for (const bool snap : {true, false})
                            for (const bool button : {true, false})
                                for (const int every : {1, 2, 4}) {
                                    Act a;
                                    a.first = first, a.snap = snap, a.every = every, a.fight = button;
                                    a.look = first ? 1.2f : 0.0f;  // (the camera's follow would be pushing: 0.64 rad and more)
                                    a.stick = [&](double t) { return t > 0.8 && t < 1.8 ? kTo[side] : std::array<float, 2>{{0, 0}}; };
                                    g = play(kQteSwipe, side, button, a, 2.5);
                                    const bool good = g.done && g.at < 0.65 && g.turned == 0 && g.turned_after == 0 && g.snaps == 0 &&
                                                      g.came == 1 && g.counted == 1 && !g.side_wrong && g.punches == 0 && g.dodges == 0;
                                    if (!good) std::printf("     side %s first %d snap %d button %d every %d: done %d at %.2f\n", kSide[side],
                                                           first, snap, button, every, g.done, g.at);
                                    ok = ok && good;
                                    if (g.at > worst.at) worst = g;
                                }
                say(ok, "the swipe arrow by the right stick, every way (the slowest shown)", worst);
            }
            {  // the same stick with no arrow up: turns as ever, the game's up and down stay 0
                Act a;
                a.from = 99;
                a.stick = [&](double t) { return t > 0.8 && t < 1.0 ? std::array<float, 2>{{1, 1}} : std::array<float, 2>{{0, 0}}; };
                Got g = play(kQteSwipe, kQteUp, false, a, 2.0);
                say(!g.done && g.pushes == 0 && g.came == 0 && g.before_y == 0 && g.before_x > 0.05, "no arrow: the stick is the view's", g);
            }
            {  // turning right as a left arrow comes up: that push is not given to the game; let go and left is
                Act a;
                a.fight = true;
                a.stick = [&](double t) {
                    return t > 0.2 && t < 0.8 ? std::array<float, 2>{{1, 0}} : t > 1.0 && t < 1.3 ? std::array<float, 2>{{-1, 0}}
                                                                                               : std::array<float, 2>{{0, 0}};
                };
                Got g = play(kQteSwipe, kQteLeft, true, a, 2.0);
                say(g.done && g.at < 0.75 && !g.side_wrong && g.turned == 0, "turning the other way as it comes up", g);
                a.stick = [&](double t) { return t > 0.2 && t < 0.8 ? std::array<float, 2>{{-1, 0}} : std::array<float, 2>{{0, 0}}; };
                g = play(kQteSwipe, kQteLeft, true, a, 2.0);
                say(g.done && g.at < 0.3 && g.turned == 0, "turning its way as it comes up: that counts", g);
            }
            {  // ten in a row by the stick, and by one hand going right and left
                Act a;
                a.stick = [&](double t) {
                    const double u = std::fmod(t - 0.8, 0.6);
                    const int n = static_cast<int>((t - 0.8) / 0.6);
                    return t > 0.8 && u < 0.3 ? std::array<float, 2>{{n % 2 == 0 ? 1.0f : -1.0f, 0}} : std::array<float, 2>{{0, 0}};
                };
                Got g = play(kQteSwipes, kQteRight, false, a, 9.0);
                say(g.done && g.at < 6.5 && g.turned == 0 && g.counted >= 10, "ten swipes by the stick", g);
                a.stick = {};
                a.grip = 1;
                a.hand = [](double t, int h) {  // 0.5 m wide, once there and back each 0.8 s: 2 m/s at its middle
                    const float x = h == 1 && t > 0.8 ? 0.25f * static_cast<float>(-std::cos((t - 0.8) * 2 * 3.14159 / 0.8)) : 0.0f;
                    return Vec3{h == 0 ? -0.25f : 0.1f + x, 1.2f, -0.35f};
                };
                g = play(kQteSwipes, kQteRight, false, a, 9.0);
                say(g.done && g.at < 7.0 && g.swept[0] == 0 && g.swept[1] >= 10 && g.punches == 0, "ten swipes by one fist", g);
            }
            // a hand swept (open and a fist), each side, each hand, facing any way: the arrow's side only
            const Vec3 kWay[4] = {{0, -1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}};
            const auto sweep = [&](int way, int hand, float speed, float reach) {
                return [=](double t, int h) {
                    const Vec3 rest{h == 0 ? -0.2f : 0.2f, 1.15f, -0.35f};
                    if (h != hand || t < 0.8) return rest;
                    const float u = std::min(static_cast<float>(t - 0.8) * speed, reach);
                    return rest + kWay[way] * u;
                };
            };
            {
                bool ok = true, none = true;
                Got worst, g;
                for (int side = 0; side < 4; side++)
                    for (int way = 0; way < 4; way++)
                        for (int hand = 0; hand < 2; hand++)
                            for (const float grip : {0.0f, 1.0f})
                                for (const double yaw : {0.0, 1.9, -2.6})
                                    for (const bool button : {true, false}) {
                                        Act a;
                                        a.hand = sweep(way, hand, 2.2f, 0.45f);
                                        a.grip = grip, a.head_yaw = yaw, a.fight = button;
                                        g = play(kQteSwipe, side, button, a, 2.0);
                                        if (way == side) {
                                            const bool good = g.done && g.at < 0.65 && g.swept[hand] == 1 && g.swept[1 - hand] == 0 &&
                                                              g.punches == 0 && g.dodges == 0 && !g.side_wrong;
                                            if (!good) std::printf("     side %s hand %d grip %.0f yaw %.1f button %d: done %d at %.2f punches %d\n",
                                                                   kSide[side], hand, grip, yaw, button, g.done, g.at, g.punches);
                                            ok = ok && good;
                                            if (g.at > worst.at) worst = g;
                                        } else {
                                            none = none && !g.done && g.pushes == 0;
                                        }
                                    }
                say(ok, "a hand swept the arrow's way, every way (the slowest shown)", worst);
                say(none, "a hand swept another way: nothing (the last shown)", g);
                // too slow, too short, and with the gestures off
                Act a;
                a.hand = sweep(kQteLeft, 1, 0.8f, 0.45f);
                g = play(kQteSwipe, kQteLeft, false, a, 2.0);
                say(!g.done && g.pushes == 0, "a hand moved slowly the arrow's way", g);
                a.hand = sweep(kQteLeft, 1, 2.2f, 0.08f);
                g = play(kQteSwipe, kQteLeft, false, a, 2.0);
                say(!g.done && g.pushes == 0, "a hand twitched the arrow's way", g);
                s.gestures = false;
                a.hand = sweep(kQteLeft, 1, 2.2f, 0.45f);
                g = play(kQteSwipe, kQteLeft, false, a, 2.0);
                s.gestures = true;
                say(!g.done && g.pushes == 0, "a hand swept with the gestures off", g);
                // a straight jab in a fight, an arrow to the left up: a blow as ever
                a.hand = [](double t, int h) {
                    const float u = h == 1 && t > 0.8 ? std::min(static_cast<float>(t - 0.8) * 3.0f, 0.4f) : 0.0f;
                    return Vec3{h == 0 ? -0.2f : 0.2f, 1.35f, -0.2f - u};
                };
                a.grip = 1, a.fight = true;
                g = play(kQteSwipe, kQteLeft, true, a, 2.0);
                say(!g.done && g.pushes == 0 && g.punches == 1, "a jab while a left arrow is up: a punch, no swipe", g);
            }
            {  // the body thrown the arrow's way: a lean, a duck; the other way is the dodge as before
                for (const int side : {kQteLeft, kQteRight, kQteDown}) {
                    for (const bool with : {true, false}) {
                        Act a;
                        a.fight = true;
                        const Vec3 way = with ? kWay[side] : kWay[side == kQteLeft ? kQteRight : kQteLeft];
                        a.head = [=](double t) {
                            return Vec3{0, 1.6f, 0} + way * (t > 0.8 ? std::min(static_cast<float>(t - 0.8) * 1.6f, 0.35f) : 0.0f);
                        };
                        const Got g = play(kQteSwipe, side, true, a, 2.0);
                        char what[96];
                        std::snprintf(what, sizeof what, "%s with a blow from a side (arrow %s)", with ? "thrown out of the way" : "a lean the other way",
                                      kSide[side]);
                        say(with ? g.done && g.at < 0.65 && g.leans == 1 && g.dodges == 0 : !g.done && g.pushes == 0 && g.dodges == 1, what, g);
                    }
                }
            }
            {  // an hour of hands, sticks and leans anywhere, arrows coming and going: the game's stick is pushed only while one is up,
               // only to a side the stick itself has or the arrow's after a sweep or a lean that way; never a turn while it is up
                long wrong = 0, ups = 0, pushes = 0, won = 0, swept = 0, leaned = 0;
                Motion m;
                MotionSettings ms = s;
                ms.turn = 1;
                m.configure(ms);
                Wander w{91u};
                Pad pad;
                double gone = 1, sx = 0, sy = 0;
                float yaw_at = 0;
                bool was_up = false;
                std::array<double, 4> went{{-9, -9, -9, -9}};  // when a hand or the body last moved that way, fast
                Vec3 last[2], last_head;
                for (int f = 0; f < 72 * 3600; f++) {
                    const double t = f * kDt;
                    w.step(t, 0.4f, 0.3f, 0.1f, 0.3f);
                    quest::FrameInfo fi;
                    w.put(fi, t);
                    if (f % 40 == 0) {
                        const float p = w.rnd();
                        sx = p < 0.5f ? 0 : w.rnd() * 2 - 1, sy = p < 0.5f ? 0 : w.rnd() * 2 - 1;
                    }
                    fi.controls.right_x = static_cast<float>(sx), fi.controls.right_y = static_cast<float>(sy);
                    if (pad.arrow == kQteNone && t > gone) {
                        pad = Pad{};
                        pad.state = 0;
                        pad.kind = w.rnd() < 0.8f ? kQteSwipe : kQteSwipes;
                        pad.arrow = pad.kind == kQteSwipes ? +kQteRight : static_cast<int>(w.rnd() * 3.99f);
                        pad.button = pad.kind == kQteSwipe && w.rnd() < 0.5f;
                        gone = t + 2 + (pad.kind == kQteSwipes ? 13 : 0);
                        ups++;
                    } else if (pad.arrow != kQteNone && (pad.done || t > gone)) {
                        won += pad.done;
                        pad.arrow = kQteNone, pad.done = false;
                        gone = t + 1 + 3 * w.rnd();
                    }
                    const quest::Vec3 neck = quest::neck_of(fi.head);
                    const float hy = quest::tracking_yaw(fi.head.orientation);
                    const Vec3 right{std::cos(hy), 0, -std::sin(hy)};
                    for (int i = 0; i < 3; i++) {
                        const Vec3 at = i < 2 ? fi.hand_grip[i].position : neck;
                        const Vec3 v = f > 0 ? (at - (i < 2 ? last[i] : last_head)) * (1.0f / kDt) : Vec3{0, 0, 0};
                        const float side = v.x * right.x + v.z * right.z;
                        if (v.y < -0.6f) went[kQteDown] = t;
                        if (v.y > 0.6f) went[kQteUp] = t;
                        if (side > 0.6f) went[kQteRight] = t;
                        if (side < -0.6f) went[kQteLeft] = t;
                        (i < 2 ? last[i] : last_head) = at;
                    }
                    MotionInput in;
                    in.fi = &fi;
                    in.now = clk;
                    in.dt = in.pose_dt = kDt;
                    in.play = true;
                    in.own_turn = in.move_by_head = true;
                    in.camera_yaw_known = true;
                    in.combat = in.fighting = pad.button && pad.arrow != kQteNone;
                    in.own_minus_camera = m.own_yaw();
                    in.qte = pad.seen();
                    PadOut out;
                    const bool up = in.qte.swipe != 0;
                    if (up && !was_up) yaw_at = m.own_yaw();
                    const MotionEvents ev = m.update(in, out);
                    if (up && m.own_yaw() != yaw_at) wrong++;
                    const int side = Pad::side(out.value[5], out.value[6]);
                    if (up && side != kQteNone) {
                        const double dx = side == kQteRight ? sx : side == kQteLeft ? -sx : 0, dy = side == kQteUp ? sy : side == kQteDown ? -sy : 0;
                        if (!(std::max(dx, dy) > 0.35 || t - went[side] < 0.85)) {
                        wrong++;
                        if (wrong < 9) std::printf("     against the rules at %.2f: to %s, the arrow %s, the stick %.2f %.2f, moved that way %.2f s ago\n",
                                                   t, kSide[side], kSide[std::max(0, in.qte.side)], sx, sy, t - went[side]);
                    }
                    }
                    if (!up && out.value[6] != 0) wrong++;
                    pushes += ev.swipe.pushed, swept += ev.swipe.swept[0] + ev.swipe.swept[1], leaned += ev.swipe.leaned;
                    was_up = up;
                    pad.event(out.value[5], out.value[6]);
                    if (f % 2 == 0) pad.step();
                    clk += kDt;
                }
                const bool ok = wrong == 0 && ups > 500 && won > 50 && swept > 20;
                std::printf("%s an hour of hands and sticks anywhere with the arrow coming and going: %ld arrows, %ld answered, %ld pushes (%ld "
                            "hands, %ld leans), %ld against the rules\n",
                            ok ? "PASS" : "FAIL", ups, won, pushes, swept, leaned, wrong);
                if (!ok) g_failed++;
            }
        }
        g_tweak = {};
    }
    // 0.6.9 (inputs B; input_guard.h SceneKey): a trigger or A held across a change of the scene (a menu, a cutscene, the VR
    // options) does nothing until let go
    {
        Motion m;
        m.configure(s);
        run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        int frame = 0;
        g_tweak = [&frame](MotionInput& in) { in.scene_changed = frame++ == 0; };
        Result held = run(m, 72, [](double, int h) { return h == 1 ? shot(Vec3{0.15f, 1.4f, -0.4f}) : open(kRestL); }, false,
                          clock);
        g_tweak = nullptr;
        expect(held.shots[1] == 0 && held.r2_frames == 0 && held.b_frames == 0,
               "0.6.9: a trigger held across a change of the scene: no web, no jump, no swing while held", held);
        run(m, 10, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        Result fresh = run(m, 36, [](double, int h) { return h == 1 ? shot(Vec3{0.15f, 1.4f, -0.4f}) : open(kRestL); }, false,
                           clock);
        expect(s.swing_style == 1 ? fresh.r2_frames > 30 : fresh.shots[1] == 1,
               "0.6.9: ... let go and pulled again: the web (the game's own style: its swing)", fresh);
        // A held across it: no jump, nothing to the game; let go and pressed: the jump
        frame = 0;
        g_tweak = [&frame](MotionInput& in) { in.scene_changed = frame++ == 0; };
        g_a_button = true;
        Result a = run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        g_tweak = nullptr;
        g_a_button = false;
        run(m, 5, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        g_a_button = true;
        Result a2 = run(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); }, false, clock);
        g_a_button = false;
        expect(a.r2_frames == 0 && a.a_frames == 0 && a2.r2_frames > 0,
               "0.6.9: A held across a change of the scene: no jump, no A; pressed afresh: the jump", a);
    }
    // 0.6.9 (inputs B; Astra's review, taken): the right controller lost by the tracking and found again on a fast path: no
    // blow in its first kSettle (0.15 s); a real blow after it counts
    {
        Motion m;
        m.configure(s);
        run(m, 36, still, false, clock);
        g_lost_from = 0.10;
        g_lost_to = 0.30;
        // found at 0.30 already moving fast (6 m/s) 20 cm out, stopping 0.40: under kSettle from being found
        Result r = run(m, 72, [&](double t, int h) {
            if (h == 0) return fist(kRestL);
            return fist(ease(Vec3{0.15f, 1.45f, -0.10f}, Vec3{0.15f, 1.45f, -0.70f}, t, 0.25, 0.15));
        }, false, clock);
        g_lost_from = g_lost_to = -1;
        expect(r.punches[1] == 0, "0.6.9: a controller found again mid-move by the tracking: no blow in its first 0.15 s", r);
        run(m, 36, still, false, clock);
        Result ok = run(m, 72, [&](double t, int h) {
            return h == 1 ? fist(ease(Vec3{0.15f, 1.45f, -0.15f}, Vec3{0.15f, 1.45f, -0.65f}, t, 0.1, 0.14)) : fist(kRestL);
        }, false, clock);
        expect(ok.punches[1] == 1, "0.6.9: ... and a jab after it: one punch", ok);
    }
    // 1.0.1 (item 40, vr/engage.h; the owner: "whenever the B prompt shows up, if you do a punch ... engage in combat", "shooting
    // a web toward the enemies should start the combat"): the game's engage prompt (HUD button 10) as the game has it: up
    // with enemies near till the fight is on, pressed by the pad's B, the fight on as a tap of it is let go (0x32c8a0)
    {
        struct Prompt {
            bool up = true, starts = true, down = false, fight = false;
            int began = 0, taps = 0;
            double began_at = -1;
        } p;
        const std::vector<Vec3> thugs{{0.6f, 1.2f, -9.0f}, {-2.0f, 1.2f, -11.0f}};
        bool air = false;
        g_tweak = [&](MotionInput& in) {
            in.in_air = air;
            in.fighting = p.fight;
            in.engage = p.up && !p.fight;
            for (int h = 0; h < 2; h++) {
                in.engage_at[h] = in.engage && engage::toward(in.fi->hand_aim[h].position, quest::rotate(in.fi->hand_aim[h].orientation, Vec3{0, 0, -1}),
                                                              thugs.data(), static_cast<int>(thugs.size()));
            }
        };
        // (one run a frame at a time, so that the game sees B between)
        auto play = [&](Motion& m, int frames, const std::function<HandPose(double, int)>& at) {
            Result sum;
            for (int f = 0; f < frames; f++) {
                const double t0 = f * kDt;
                const Result r = run(m, 1, [&](double t, int h) { return at(t0 + t, h); }, p.fight, clock);
                for (int h = 0; h < 2; h++) {
                    sum.punches[h] += r.punches[h], sum.thwips[h] += r.thwips[h], sum.shots[h] += r.shots[h], sum.let_go[h] += r.let_go[h];
                }
                sum.b_frames += r.b_frames, sum.r2_frames += r.r2_frames, sum.x_frames += r.x_frames;
                const bool b = r.b_frames > 0;
                if (p.down && !b && p.up && !p.fight) {
                    p.taps++;
                    if (p.starts) p.fight = true, p.began++, p.began_at = t0;
                }
                p.down = b;
            }
            return sum;
        };
        auto fresh = [&](Motion& m) {
            m.configure(s);
            p = {};
            air = false;
            play(m, 36, [](double, int h) { return open(h == 0 ? kRestL : kRest); });
        };
        auto jab = [](Vec3 from, Vec3 to) {
            return [from, to](double t, int h) { return h == 1 ? fist(ease(from, to, t, 0.1, 0.14)) : open(kRestL); };
        };
        auto pull = [](float up, float side, bool closed) {  // the right hand out, turned `up` and `side`, its trigger from 0.1 to 0.5 s
            return [=](double t, int h) {
                if (h == 0) return open(kRestL);
                HandPose a = t > 0.1 && t < 0.5 ? shot(Vec3{0.15f, 1.35f, -0.45f}) : open(Vec3{0.15f, 1.35f, -0.45f});
                if (closed) a.grip = 1.0f;
                const Vec3 d{std::sin(side) * std::cos(up), std::sin(up), -std::cos(side) * std::cos(up)};
                const float w = 1 + -d.z;  // (the turn from -z to d)
                const float n = std::sqrt(d.y * d.y + d.x * d.x + w * w);
                a.aim = quest::Quat{d.y / n, -d.x / n, 0, w / n};
                return a;
            };
        };
        const Vec3 in_at{0.15f, 1.40f, -0.15f}, out_at{0.15f, 1.45f, -0.62f};
        {
            Motion m;
            fresh(m);
            Result r = play(m, 72, jab(in_at, out_at));
            expect(p.began == 1 && p.began_at < 0.45, "1.0.1 engage: a jab at the game's prompt starts the fight, at once", r);
        }
        {
            Motion m;
            fresh(m);
            Result r = play(m, 72, jab(Vec3{-0.10f, 1.35f, -0.30f}, Vec3{0.45f, 1.40f, -0.30f}));
            expect(p.began == 1, "1.0.1 engage: a punch that goes to the side does too (\"or just a punch\")", r);
        }
        {
            Motion m;
            fresh(m);
            p.up = false;
            Result r = play(m, 72, jab(in_at, out_at));
            Result w = play(m, 72, pull(0.0f, 0.0f, false));
            expect(r.punches[1] == 1 && r.b_frames == 0 && w.b_frames == 0 &&
                       (s.swing_style == 1 ? w.r2_frames > 0 : w.shots[1] == 1),
                   "1.0.1 engage: no prompt: a punch and a web press no B, the web is the web as ever", w);
        }
        {
            Motion m;
            fresh(m);
            Result r = play(m, 72, pull(0.05f, 0.1f, false));
            expect(p.began == 1 && r.r2_frames == 0 && (s.swing_style == 1 ? r.thwips[1] == 1 : r.shots[1] == 1 && r.let_go[1] == 1),
                   "1.0.1 engage: a web toward the enemies starts the fight (Physics: the web flies and is let go by it)", r);
        }
        {
            Motion m;
            fresh(m);
            Result r = play(m, 72, pull(0.75f, 0.0f, false));
            Result side = play(m, 72, pull(0.05f, 1.5f, false));
            expect(p.began == 0 && r.b_frames == 0 && side.b_frames == 0 &&
                       (s.swing_style == 1 ? r.r2_frames > 0 : r.shots[1] == 1 && side.shots[1] == 1),
                   "1.0.1 engage: a web to a roof over them, or away from them, is the web as ever, no fight", r);
        }
        {
            Motion m;
            fresh(m);
            Result r = play(m, 72, pull(0.0f, 0.0f, true));
            expect(p.began == 0 && r.b_frames == 0 && r.shots[1] == 0, "1.0.1 engage: a fist's trigger shoots nothing and starts nothing", r);
        }
        {
            Motion m;
            fresh(m);
            air = true;
            play(m, 10, [](double, int h) { return open(h == 0 ? kRestL : kRest); });
            Result r = play(m, 72, pull(0.0f, 0.0f, false));
            expect(p.began == 0 && r.b_frames == 0 && (s.swing_style == 1 || r.shots[1] == 1),
                   "1.0.1 engage: in the air nothing of this: his webs are the swing's", r);
        }
        {
            Motion m;
            fresh(m);
            p.starts = false;  // (the game starts nothing for it: the prompt stays)
            Result r = play(m, 72, jab(in_at, out_at));
            const int first = p.taps;
            p.starts = true;
            r = play(m, 72, jab(in_at, out_at));
            expect(first == 1 && p.taps == 2 && p.began == 1, "1.0.1 engage: the prompt still up: the next punch asks again", r);
        }
        {
            Motion m;
            fresh(m);
            g_b_button = true;
            play(m, 8, [](double, int h) { return open(h == 0 ? kRestL : kRest); });
            g_b_button = false;
            Result r = play(m, 8, [](double, int h) { return open(h == 0 ? kRestL : kRest); });
            expect(p.began == 1, "1.0.1 engage: the B button itself, as ever", r);
        }
        // the rule of "toward": the enemies' places, and without them level and ahead
        {
            auto way = [](double up, double side) {
                return Vec3{static_cast<float>(std::sin(side) * std::cos(up)), static_cast<float>(std::sin(up)),
                            static_cast<float>(-std::cos(side) * std::cos(up))};
            };
            const Vec3 hand{0.15f, 1.35f, -0.45f}, near[1] = {{0.2f, 1.1f, -1.8f}}, roof[1] = {{0.0f, 9.0f, -8.0f}};
            const bool ok = engage::toward(hand, way(0, 0), thugs.data(), 2) && engage::toward(hand, way(-0.3, 0.4), thugs.data(), 2) &&
                            !engage::toward(hand, way(0.6, 0), thugs.data(), 2) && !engage::toward(hand, way(0, 1.4), thugs.data(), 2) &&
                            !engage::toward(hand, way(0, 3.1), thugs.data(), 2) && engage::toward(hand, way(0.2, 0.5), near, 1) &&
                            !engage::toward(hand, way(1.3, 0), near, 1) && engage::toward(hand, way(0.8, 0), roof, 1) &&
                            !engage::toward(hand, way(0, 0), thugs.data(), 0) && engage::level_ahead(way(0, 0), Vec3{0, 0, -1}) &&
                            !engage::level_ahead(way(0.6, 0), Vec3{0, 0, -1}) && !engage::level_ahead(way(0, 2.0), Vec3{0, 0, -1});
            expect(ok, "1.0.1 engage: which lines go toward the enemies", Result{});
        }
        g_tweak = nullptr;
    }
    // ---- 1.0.1 (item 39, the owner: the first fight's takedown mash "must work properly by punching in VR"). The game's tap-
    // fast mash (FINISHMOVETAP, X_icon_TapFast; log (23) l.1432: up 2.34 s) fills its gauge by 30 a press of X (0x55af68: 100 =
    // done, so 4 presses). The game here steps at 24 fps with hitches (the 3S player's log (23): fps 24) and reads X at each
    // step: a press it sees = X down at a step after a step that saw it up.
    {
        struct Game {
            long steps = 0;
            double next = 0, clock = 0;
            int k = 0, seen = 0;
            bool was = false;
        };
        static const double kSteps[] = {0.042, 0.042, 0.070, 0.042, 0.055, 0.042, 0.065};  // its step times (s)
        const auto with_game = [&](Game& g, bool up) {
            g_tweak = [&g, up](MotionInput& in) {
                in.combat = true;
#ifndef MASH_ON_BASE
                in.tap_fast = up;
                in.game_steps = g.steps;
#else
                (void)up;
#endif
            };
            g_game = [&g](const PadOut& out) {
                g.clock += kDt;
                while (g.clock >= g.next) {
                    g.steps++;
                    g.next += kSteps[g.k++ % 7];
                    const bool x = out.value[15] > 0;
                    if (x && !g.was) g.seen++;
                    g.was = x;
                }
            };
        };
        // a wrist mash: both fists in turn, 10 cm strokes ahead of the chest (peak 2.1 m/s), 4 a second each = 8 in all
        const auto wrist = [](double t, int h) {
            const double period = 0.25, ph = std::fmod(t + 10 - (h == 0 ? 0.0 : 0.125), period);
            const float x = h == 0 ? -0.15f : 0.15f;
            const Vec3 a{x, 1.35f, -0.25f}, b{x, 1.35f, -0.35f};
            return fist(ph < 0.07 ? ease(a, b, ph, 0.0, 0.07) : ease(b, a, ph, 0.10, 0.08));
        };
        {
            Motion m;
            m.configure(s);
            run(m, 36, still, true, clock);
            Game g;
            with_game(g, true);
            const Result r = run(m, 166, wrist, true, clock);  // 2.3 s
            const bool ok = g.seen >= 6 && g.seen == r.x_presses && r.mash_taps >= 16 && r.punches[0] + r.punches[1] == 0;
            std::printf("%s 1.0.1: the takedown's mash up 2.3 s, a wrist mash of both fists (8 strokes a second), the game at 24 fps "
                        "with hitches: %d taps given, %d presses of X, %d the game saw (4 fill its gauge), %d blows\n",
                        ok ? "PASS" : "FAIL", r.mash_taps, r.x_presses, g.seen, r.punches[0] + r.punches[1]);
            if (!ok) g_failed++;
        }
        {   // the triggers: either one pulled fast, in turn (8 a second in all), the hands still
            Motion m;
            m.configure(s);
            run(m, 36, still, true, clock);
            Game g;
            with_game(g, true);
            const Result r = run(m, 166, [](double t, int h) {
                const double ph = std::fmod(t + 10 - (h == 0 ? 0.0 : 0.125), 0.25);
                HandPose p = open(h == 0 ? kRestL : kRest);
                p.trigger = ph < 0.08 ? 1.0f : 0.0f;
                p.finger = true;
                return p;
            }, true, clock);
            const bool ok = g.seen >= 6 && g.seen == r.x_presses && r.mash_taps >= 16 && r.shots[0] + r.shots[1] == 0;
            std::printf("%s 1.0.1: ... the triggers pulled in turn (8 a second): %d taps given, %d presses of X, %d the game saw, "
                        "%d web shots\n", ok ? "PASS" : "FAIL", r.mash_taps, r.x_presses, g.seen, r.shots[0] + r.shots[1]);
            if (!ok) g_failed++;
        }
#ifndef MASH_ON_BASE
        {   // the game stalled (no step for 0.3 s): X stays down until it has stepped (kMashMost 0.25 s at most), none lost
            Motion m;
            m.configure(s);
            run(m, 36, still, true, clock);
            Game g;
            with_game(g, true);
            g.next = 0.40;  // its first step at 0.40 s
            const Result r = run(m, 72, wrist, true, clock);
            const bool ok = r.mash_taps >= 4 && g.seen >= 2;
            std::printf("%s 1.0.1: ... the game stalled 0.4 s: %d taps given, %d presses seen once it stepped again\n",
                        ok ? "PASS" : "FAIL", r.mash_taps, g.seen);
            if (!ok) g_failed++;
        }
        {   // the mash over with taps still waiting: no X after it (no stray attack); the finisher's A prompt with it: X, not A
            Motion m;
            m.configure(s);
            run(m, 36, still, true, clock);
            Game g;
            with_game(g, true);
            g_tweak = [&g](MotionInput& in) {
                in.combat = true;
                in.tap_fast = true;
                in.game_steps = g.steps / 4;  // (a slow game: taps wait)
                in.finisher_prompt = true;
            };
            const Result r = run(m, 36, wrist, true, clock);
            with_game(g, false);
            const Result after = run(m, 36, still, true, clock);
            const bool ok = r.mash_taps >= 3 && r.x_frames > 0 && r.a_frames == 0 && after.x_frames <= 1 &&
                            after.punches[0] + after.punches[1] == 0;
            std::printf("%s 1.0.1: ... with the finisher's A prompt too: X frames %d, A frames %d; the mash over with taps "
                        "waiting: X frames after it %d\n", ok ? "PASS" : "FAIL", r.x_frames, r.a_frames, after.x_frames);
            if (!ok) g_failed++;
        }
#endif
        {   // not up: the same wrist mash in a fight is no blow at all (short strokes), as ever: never spammy
            Motion m;
            m.configure(s);
            run(m, 36, still, true, clock);
            Game g;
            with_game(g, false);
            const Result r = run(m, 166, wrist, true, clock);
            const bool ok = r.punches[0] + r.punches[1] == 0 && g.seen == 0 && r.mash_taps == 0;
            std::printf("%s 1.0.1: ... no mash up: the same wrist mash in a fight: %d blows, %d presses of X (as in 1.0.0)\n",
                        ok ? "PASS" : "FAIL", r.punches[0] + r.punches[1], g.seen);
            if (!ok) g_failed++;
        }
#ifndef MASH_ON_BASE
        {   // the read (qte.h tap_fast_widget): one of the FINISHMOVETAP widgets 12, 13, 14 shown (+0x2c), as the game's X tests
            std::vector<std::pair<std::uint32_t, std::uint32_t>> mem;
            const auto word = [&mem](std::uint32_t a) -> std::uint32_t {
                for (const auto& [k, v] : mem) if (k == a) return v;
                return 0;
            };
            const std::uint32_t bias = 0x1000000;
            mem = {{0x134fa98 + bias, 0x5000}, {0x5000, 0x6000}, {0x6000 + 4 * 12, 0x7000}, {0x6000 + 4 * 13, 0x8000},
                   {0x6000 + 4 * 14, 0x9000}};
            int shown12 = 0, shown13 = 0, shown14 = 0;
            const auto read = [&]() {
                return tap_fast_widget(word, [&](std::uint32_t a) -> std::uint8_t {
                    return (a == 0x702c && shown12) || (a == 0x802c && shown13) || (a == 0x902c && shown14) ? 1 : 0;
                }, bias);
            };
            const int none = read();
            shown14 = 1;
            const int w14 = read();
            shown13 = 1;
            const int w13 = read();
            mem[0].second = 0;  // no HUD manager yet
            const int no_mgr = read();
            const bool ok = none == 0 && w14 == 14 && w13 == 13 && no_mgr == 0;
            std::printf("%s 1.0.1: the mash read: none shown %d, widget 14 %d, 13 and 14 %d (13 first, as the game's X), no HUD %d\n",
                        ok ? "PASS" : "FAIL", none, w14, w13, no_mgr);
            if (!ok) g_failed++;
        }
#endif
        g_tweak = nullptr;
        g_game = nullptr;
    }
    std::printf(g_failed == 0 ? "motion_test: all cases hold\n" : "motion_test: %d case(s) failed\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
