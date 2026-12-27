// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (session 87: the whole of combat checked again): on the PC, what that check found wrong and is right now.
// The real vr/motion.cpp driven by made-up bodies (smooth strokes at the owner's own speeds, 72 / 36 / 28 frames a second): a lean or
// a duck with closed fists dodges as one with open hands and throws no punch; a wide hook is a hook; a slow hammer blow's way back up
// is no uppercut; a hard punch at the finisher prompt is one though it is judged while it still speeds up; a fist leaving a body
// strikes nothing. Its review: a blow with the whole body behind it counts when it did and is no dodge out or back, hands that follow a
// lean late throw nothing, a raised fist's hammer blow is not lost, a fist's last enemy is not its next one's. The pure rules: whose blow lands (vr/combat_blow.h, with the times of the owner's log 24), its own touch, an arrow
// answered as thrown, where a blow that stopped short was going and whether that was at him, a hard blow's freeze right after a firm one's, a tick after a
// landing's clip, which hand's line picks the enemy.
// Build and run: python -I tools/test_combat87.py. Exit 0 when every case holds. (On the tree before session 87 the motion's cases
// fail one by one; the rest needs vr/combat_blow.h and counts as failed.)
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "vr/combat_contact.h"
#include "vr/combat_cue.h"
#include "vr/combat_feel.h"
#include "vr/combat_moves.h"
#include "vr/hit_stop.h"
#include "vr/motion.h"
#if __has_include("vr/combat_blow.h")
#include "vr/combat_blow.h"
#define S87 1
#else
#define S87 0
#endif

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using quest::Vec3;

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

// ---- the real motion, driven
const Vec3 kNeck{0, 1.45f, 0};
double ease(double u) {  // a smooth reach (minimum jerk)
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    return u * u * u * (10 - 15 * u + 6 * u * u);
}
Vec3 curve(Vec3 a, Vec3 b, Vec3 c, double u) {
    const float s = static_cast<float>(u);
    return a * ((1 - s) * (1 - s)) + b * (2 * s * (1 - s)) + c * (s * s);
}
struct Seen {
    int punches = 0, dodges = 0, contacts = 0, waits = 0, fin = 0, aim_enemy = -1, enemy_last = -1;
    double punch_at = -1, last_at = -1, dodge_at = -1, fin_at = -1;
    int kind = 0;  // the blow's kind, as last told
    double wait_at = -1;
};
struct Rig {
    float fps = 72;
    bool fists = true;
    bool finisher = false;
    const EnemyBody* body = nullptr;
    int bodies = 1;
    bool own = true;        // MotionSettings.own_strokes (false: the punches as 1.0.0 counted them)
    int swipes = 1;         // MotionSettings.hand_swipes (item 89c)
    double trig_to = -9;    // the right trigger pulled till then
    double lost_from = 9;   // the right hand's tracking lost for 80 ms from then (after the stroke's start); the finisher prompt gone 0.4 s after
};
// `at(t, head, hands)`: the pose t s after the start (the stroke begins at 0.6).
template <class F>
Seen run(const Rig& r, double seconds, F at) {
    Motion m;
    MotionSettings set;
    set.own_strokes = r.own;
    set.hand_swipes = r.swipes;
    m.configure(set);
    Seen s;
    const float dt = 1.0f / r.fps;
    for (int f = 0; f * dt < seconds; f++) {
        const double t = f * dt;
        Vec3 off{0, 0, 0};
        Vec3 hands[2] = {kNeck + Vec3{-0.16f, -0.12f, -0.24f}, kNeck + Vec3{0.16f, -0.12f, -0.24f}};
        at(t - 0.6, off, hands);
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = quest::Pose{Vec3{0, 1.6f, 0}, quest::Quat{0, 0, 0, 1}};
        fi.head.position = fi.head.position + (kNeck - quest::neck_of(fi.head)) + off;
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = h == 0 || t - 0.6 < r.lost_from || t - 0.6 > r.lost_from + 0.08;
            fi.hand_grip[h] = fi.hand_aim[h] = quest::Pose{hands[h] + off, quest::Quat{0, 0, 0, 1}};
        }
        fi.controls.left_grip = fi.controls.right_grip = r.fists ? 1.0f : 0.0f;
        fi.controls.right_trigger = t - 0.6 < r.trig_to ? 1.0f : 0.0f;
        MotionInput in;
        in.fi = &fi;
        in.now = 300 + t;
        in.dt = in.pose_dt = dt;
        in.play = in.combat = in.fighting = true;
        in.finisher_prompt = r.finisher && t > 0.3 && t - 0.6 < r.lost_from + 0.4;
        if (r.body != nullptr) in.bodies = r.body, in.body_count = r.bodies;
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        for (int h = 0; h < 2; h++) {
            if (ev.punched[h]) {
                s.punches++;
                if (s.punch_at < 0) s.punch_at = t - 0.6;
                s.last_at = t - 0.6;
                if (s.punches == 1) s.kind = ev.stroke[h];
            }
            s.contacts += ev.contact[h].on ? 1 : 0;
#if S87
            if (ev.stroke_kind[h] != 0 && s.punches == 1) s.kind = ev.stroke_kind[h];
            if (ev.aim[h].enemy >= 0) s.aim_enemy = ev.aim[h].enemy;
            if (ev.punched[h]) s.enemy_last = ev.aim[h].enemy;
#endif
        }
        if (ev.dodged) {
            s.dodges++;
            if (s.dodge_at < 0) s.dodge_at = t - 0.6;
        }
        if (ev.finisher_by != 0 && s.fin == 0) s.fin = ev.finisher_by, s.fin_at = t - 0.6;
        if (ev.finisher_wait) s.waits++, s.wait_at = t - 0.6;
    }
    return s;
}
// his right hand's stroke a -> b -> c in `T` s, back to a in 0.3
auto stroke(Vec3 a, Vec3 b, Vec3 c, double T, double back = 0.3) {
    return [=](double t, Vec3&, Vec3 (&hands)[2]) {
        hands[1] = kNeck + (t < T ? curve(a, b, c, ease(t / T)) : c + (a - c) * static_cast<float>(ease((t - T) / back)));
    };
}

void leans() {
    const struct { const char* name; Vec3 way; } ways[3] = {
        {"right", {0.32f, -0.05f, 0}}, {"left", {-0.32f, -0.05f, 0}}, {"down (a duck)", {0, -0.32f, -0.05f}}};
    for (float fps : {72.0f, 36.0f, 28.0f}) {
        for (const auto& w : ways) {
            int open = 0, fists = 0, punches = 0;
            double late = 0;
            for (double T : {0.42, 0.34, 0.27, 0.20}) {
                const auto lean = [&](double t, Vec3& off, Vec3 (&)[2]) { off = w.way * static_cast<float>(ease(t / T)); };
                Rig r;
                r.fps = fps;
                r.fists = false;
                const Seen a = run(r, 1.6, lean);
                r.fists = true;
                const Seen b = run(r, 1.6, lean);
                open += a.dodges;
                fists += b.dodges;
                punches += b.punches;
                if (b.dodge_at > 0) late = std::fmax(late, b.dodge_at - a.dodge_at);
            }
            check(open == 4 && fists == 4 && punches == 0 && late <= 1.01 / fps,
                  "%2.0f fps, four leans %s (1.4 to 3 m/s): fists closed %d dodges (open hands %d), %d punches of them", fps, w.name, fists,
                  open, punches);
        }
    }
    // a real punch with the body behind it (0.25 m forward at up to 0.9 m/s) is one, and no dodge
    Rig r;
    const Seen s = run(r, 1.6, [](double t, Vec3& off, Vec3 (&hands)[2]) {
        off = Vec3{0, -0.02f, -0.25f} * static_cast<float>(ease((t + 0.08) / 0.5));
        hands[1] = kNeck + curve({0.14f, -0.12f, -0.24f}, {0.12f, -0.07f, -0.45f}, {0.05f, -0.02f, -0.70f}, ease(t / 0.30));
    });
    check(s.punches == 1 && s.dodges == 0, "a punch with the body behind it: %d punch, %d dodges", s.punches, s.dodges);
}

void kinds() {
    using namespace moves;
    int hooks = 0, n = 0, straights = 0, ns = 0;
    for (float fps : {72.0f, 36.0f}) {
        for (double T : {0.50, 0.40, 0.30}) {  // the wide hook: out to the side first, then across (2.6 to 4.4 m/s)
            Rig r;
            r.fps = fps;
            const Seen s = run(r, 1.7, stroke({0.16f, -0.10f, -0.24f}, {0.52f, -0.06f, -0.42f}, {-0.12f, -0.04f, -0.52f}, T));
            n++;
            hooks += s.punches == 1 && s.kind == kStrokeHookRight ? 1 : 0;
        }
        for (double T : {0.32, 0.24, 0.18}) {
            Rig r;
            r.fps = fps;
            const Seen s = run(r, 1.6, stroke({0.14f, -0.12f, -0.24f}, {0.12f, -0.07f, -0.45f}, {0.05f, -0.02f, -0.70f}, T));
            ns++;
            straights += s.punches == 1 && s.kind == kStrokeStraight ? 1 : 0;
        }
    }
    check(hooks == n, "a wide right hook reads as one: %d of %d", hooks, n);
    check(straights == ns, "a straight punch stays one: %d of %d", straights, ns);
    Rig slow;
    slow.fps = 33;
    const Seen s = run(slow, 1.8, stroke({0.18f, 0.22f, -0.26f}, {0.16f, 0.20f, -0.52f}, {0.12f, -0.36f, -0.50f}, 0.45));
    check(s.punches == 1, "a hammer blow and its way back up at 33 frames a second: %d punch", s.punches);
}

void finisher() {
    using namespace moves;
    // a hook of 3.7 m/s at the prompt just up: at its first 15 cm it goes 2.3, under a heavy blow's 2.9
    Rig r;
    r.finisher = true;
    Seen s = run(r, 0.95, stroke({0.16f, -0.10f, -0.24f}, {0.52f, -0.06f, -0.42f}, {-0.12f, -0.04f, -0.52f}, 0.30));
    check(s.fin == kFinHeavy && s.waits == 0 && s.fin_at < 0.3, "a hard punch at the finisher prompt: %s (%.0f ms), light jabs told %d",
          finisher_name(s.fin), s.fin_at * 1000, s.waits);
    s = run(r, 1.1, stroke({0.14f, -0.12f, -0.24f}, {0.12f, -0.07f, -0.40f}, {0.08f, -0.05f, -0.56f}, 0.27));
    check(s.fin == 0 && s.waits == 1, "a light jab there: not yet, told once (%s, %d)", finisher_name(s.fin), s.waits);
}

EnemyBody man(float x, float z, int id) {
    EnemyBody b;
    contact::body_from_place(Vec3{x, 0, z}, false, b);
    b.id = id;
    return b;
}

void bodies() {
    // a fist that rests on him and is drawn out sideways: no blow (it was a contact and a punch)
    const EnemyBody b = man(0.05f, -0.62f, 9);
    Rig r;
    r.body = &b;
    const Seen out = run(r, 1.4, [](double t, Vec3&, Vec3 (&hands)[2]) {
        const float u = static_cast<float>(ease(t / 0.22));
        hands[1] = Vec3{0.16f + 0.24f * u, 1.25f, -0.50f + 0.02f * u};  // in his right side of the chest, out to the right
    });
    check(out.contacts == 0 && out.punches == 0, "a fist resting on him and drawn away: %d contacts, %d punches", out.contacts, out.punches);
    const Seen in = run(r, 1.4, stroke({0.14f, -0.12f, -0.20f}, {0.12f, -0.12f, -0.30f}, {0.06f, -0.14f, -0.52f}, 0.24));
    check(in.contacts == 1 && in.punches == 1, "a punch into him: %d contact, %d punch", in.contacts, in.punches);
#if S87
    check(in.aim_enemy == 9, "... and its line names him (%d)", in.aim_enemy);
#endif
}

// The review of the above: blows thrown with the whole body, hands that follow a lean late, a hand's blow against the way of its last.
void whole_body() {
    const Vec3 g{0.16f, -0.13f, -0.25f};
    const struct { Vec3 a, b, c; double T0, T1; Vec3 body; } blows[4] = {
        {{0.15f, -0.12f, -0.26f}, {0.13f, -0.08f, -0.42f}, {0.06f, -0.03f, -0.62f}, 0.16, 0.26, {-0.2f, -0.1f, -1.0f}},   // a jab
        {{0.16f, -0.12f, -0.22f}, {0.13f, -0.06f, -0.45f}, {-0.02f, -0.02f, -0.72f}, 0.18, 0.32, {-0.6f, -0.2f, -0.8f}},  // a cross
        {{0.18f, -0.12f, -0.24f}, {0.50f, -0.06f, -0.40f}, {-0.12f, -0.04f, -0.50f}, 0.26, 0.46, {-1.0f, -0.1f, -0.2f}},  // a hook
        {{0.16f, -0.22f, -0.24f}, {0.14f, -0.34f, -0.40f}, {0.02f, -0.38f, -0.66f}, 0.20, 0.34, {-0.3f, -0.7f, -0.6f}}};  // a body blow
    double late_still = 0, late_body = 0;
    int once = 0, dodges = 0, n = 0;
    for (float fps : {120.0f, 90.0f, 72.0f, 36.0f, 28.0f}) {
        for (const auto& k : blows) {
            for (int i = 0; i < 16; i++) {  // the neck still, or 16 to 22 cm with the blow, begun 0 to 90 ms before it (a little load the
                                            // other way first), and back
                const float far = i % 4 == 0 ? 0.0f : 0.13f + 0.03f * static_cast<float>(i % 4);
                const double T = k.T0 + (k.T1 - k.T0) * i / 15, lead = 0.03 * (i / 4), Tb = T + 0.06;
                const auto blow = [&](double t, Vec3& off, Vec3 (&hands)[2]) {
                    const double b = t + lead;
                    off = k.body * (far * static_cast<float>(ease(b / Tb) - ease((b - Tb - 0.05) / 0.36) -
                                                             0.35 * (ease((b + 0.25) / 0.25) - ease(b / (0.6 * Tb)))));
                    hands[1] = kNeck + (t < 0 ? g + (k.a - g) * static_cast<float>(ease((t + 0.22) / 0.22))
                                              : t < T ? curve(k.a, k.b, k.c, ease(t / T)) : k.c + (g - k.c) * static_cast<float>(ease((t - T) / 0.28)));
                };
                Rig r;
                r.fps = fps;
                const Seen now = run(r, 2.0, blow);
                r.own = false;
                const Seen was = run(r, 2.0, blow);
                n++;
                once += now.punches == 1 ? 1 : 0;
                dodges += now.dodges;
                double& late = far <= 0 ? late_still : late_body;
                if (now.punches > 0 && was.punches > 0) late = std::fmax(late, (now.punch_at - was.punch_at) * fps);
            }
        }
    }
    check(late_still < 0.01, "a blow with the body still counts on the very frame it did (%.0f frames later)", late_still);
    check(late_body < 1.01, "one with the whole body behind it, at most a frame later (%.0f)", late_body);
    check(once == n && dodges == 0, "%d such blows, out and back: %d are one punch each, %d dodges", n, once, dodges);
    // ... and a jab or a cross whose fist meets him as only the body still carries it: the touch is told all the same
    int met = 0, met_was = 0;
    for (float fps : {120.0f, 72.0f, 36.0f}) {
        for (int i = 0; i < 80; i++) {
            const auto& k = blows[i & 1];
            const float far = 0.10f + 0.04f * static_cast<float>(i / 2 % 4);
            const EnemyBody b = man(0.02f, -0.85f - 0.05f * static_cast<float>(i / 8), 4);
            Rig r;
            r.fps = fps;
            r.body = &b;
            const auto blow = [&](double t, Vec3& off, Vec3 (&hands)[2]) {
                off = k.body * (far * static_cast<float>(ease((t + 0.02) / 0.34) - ease((t - 0.42) / 0.4)));
                hands[1] = kNeck + (t < 0 ? g + (k.a - g) * static_cast<float>(ease((t + 0.22) / 0.22))
                                          : t < k.T0 ? curve(k.a, k.b, k.c, ease(t / k.T0)) : k.c + (g - k.c) * static_cast<float>(ease((t - 0.36) / 0.3)));
            };
            met += run(r, 1.7, blow).contacts;
            r.own = false;
            met_was += run(r, 1.7, blow).contacts;
        }
    }
    check(met_was > 60 && met == met_was, "240 of them at a man 0.85 to 1.3 m off: %d meet him (%d before)", met, met_was);
    // hands that follow a lean 60 to 90 ms late throw no punch
    int punches = 0, dodged = 0, leans = 0;
    for (float fps : {72.0f, 36.0f, 28.0f}) {
        for (double lag : {0.06, 0.075, 0.09}) {
            for (double T : {0.42, 0.34, 0.27}) {
                for (int w = 0; w < 3; w++) {
                    const Vec3 way = w == 0 ? Vec3{0.34f, -0.05f, 0} : w == 1 ? Vec3{-0.34f, -0.05f, 0} : Vec3{0, -0.34f, -0.05f};
                    Rig r;
                    r.fps = fps;
                    const Seen s = run(r, 1.6, [&](double t, Vec3& off, Vec3 (&hands)[2]) {
                        off = way * static_cast<float>(ease(t / T));
                        for (Vec3& p : hands) p = p + way * static_cast<float>(ease((t - lag) / T) - ease(t / T));
                    });
                    leans++;
                    punches += s.punches;
                    dodged += s.dodges > 0 ? 1 : 0;
                }
            }
        }
    }
    check(punches == 0 && dodged == leans, "%d leans the fists follow 60 to 90 ms late: %d dodge, %d punches", leans, dodged, punches);
    // a fist raised fast (an uppercut), then hammered down: the hammer blow is one too, when it did count
    int fewer = 0;
    double later = 0;
    for (float fps : {120.0f, 90.0f, 72.0f, 60.0f, 40.0f, 36.0f, 28.0f}) {
        for (int i = 0; i < 48; i++) {
            const double up = 0.18 + 0.03 * (i % 6), hold = 0.06 * (i / 24), T = 0.22 + 0.06 * (i / 6 % 4);
            const Vec3 top{0.18f, 0.22f, -0.26f}, end{0.12f, -0.36f, -0.50f};
            const auto raise = [&](double t, Vec3&, Vec3 (&hands)[2]) {
                const double u = t - up - hold;
                hands[1] = kNeck + (u < 0 ? g + (top - g) * static_cast<float>(ease(t / up))
                                          : u < T ? curve(top, {0.16f, 0.22f, -0.50f}, end, ease(u / T)) : end + (g - end) * static_cast<float>(ease((u - T) / 0.35)));
            };
            Rig r;
            r.fps = fps;
            const Seen now = run(r, 1.9, raise);
            r.own = false;
            const Seen was = run(r, 1.9, raise);
            fewer += now.punches < was.punches ? 1 : 0;
            if (now.punches == was.punches) later = std::fmax(later, (now.last_at - was.last_at) * fps);
        }
    }
    check(fewer == 0 && later < 1.01, "raised fast, then hammered down, 336 times: %d hammer blows lost, %.0f frames later at most", fewer, later);
    // a light jab at the finisher prompt whose tracking breaks off; the prompt goes; an uppercut a second later is no jab there
    Rig r;
    r.finisher = true;
    int told = 0;
    for (double lost_from : {0.12, 0.14, 0.16, 0.18}) {
        r.lost_from = lost_from;
        const Seen s = run(r, 2.2, [&](double t, Vec3&, Vec3 (&hands)[2]) {
            const Vec3 end{0.08f, -0.05f, -0.58f}, low{0.16f, -0.34f, -0.24f};
            Vec3 p = t < 0.26 ? curve(g, {0.12f, -0.07f, -0.42f}, end, ease(t / 0.26)) : end + (g - end) * static_cast<float>(ease((t - 0.26) / 0.3));
            if (t > 0.6) p = g + (low - g) * static_cast<float>(ease((t - 0.6) / 0.35));
            if (t > 1.0) p = curve(low, {0.14f, -0.42f, -0.42f}, {0.05f, 0.08f, -0.50f}, ease((t - 1.0) / 0.3));
            hands[1] = kNeck + p;
        });
        told += s.wait_at > 0.6 ? 1 : 0;
    }
    check(told == 0, "a jab at the finisher prompt cut off by the tracking: the next blow, no prompt up, told as one %d times of 4", told);
}

#if S87
void two_enemies() {
    // the right fist meets one enemy, is drawn back in a loop (never slower than 0.5 m/s) and strikes toward the other, short of him
    int second = 0, wrong = 0;
    for (float fps : {72.0f, 45.0f, 36.0f, 28.0f}) {
        for (int i = 0; i < 10; i++) {
            const EnemyBody bs[2] = {man(0.45f, -0.62f, 1), man(-0.55f, -1.15f, 2)};
            const double T = 0.16 + 0.008 * i, gap = 0.30 + 0.008 * i;
            Rig r;
            r.fps = fps;
            r.body = bs;
            r.bodies = 2;
            const Seen s = run(r, gap + T + 0.6 + 0.02, [&](double t, Vec3&, Vec3 (&hands)[2]) {
                const Vec3 g{0.16f, -0.13f, -0.25f}, a{0.34f, -0.10f, -0.56f}, b{-0.16f, -0.08f, -0.62f}, back{0.20f, -0.16f, -0.30f};
                const Vec3 p = t < T ? g + (a - g) * static_cast<float>(ease(t / T))
                               : t < gap ? curve(a, a + Vec3{0.08f, -0.06f, 0.16f}, back, (t - T) / (gap - T))
                                         : curve(back, back + Vec3{-0.06f, 0.05f, -0.06f}, b, ease(0.12 + 0.88 * (t - gap) / T));
                hands[1] = kNeck + p;
            });
            second += s.punches == 2 ? 1 : 0;
            wrong += s.punches == 2 && s.enemy_last == 1 ? 1 : 0;
        }
    }
    check(second == 40 && wrong == 0, "one enemy met, the next blow toward another: %d of 40, %d still name the first", second, wrong);
}

CombatContact touch(int hand, int enemy, int by = kByTouch) {
    CombatContact c;
    c.on = true;
    c.hand = hand;
    c.enemy = enemy;
    c.by = by;
    c.part = kPartChest;
    c.dir = Vec3{0, 0, -1};
    c.normal = Vec3{0, 0, 1};
    c.speed = 2.5f;
    return c;
}

void whose() {
    using namespace blows;
    {  // his log 24, 82.5 to 83.0 s: the right waits 264 ms for the attack before it; the left is thrown before the right's blow lands
        Ledger l;
        l.thrown(1, kPunch, 82.551, moves::kStrokeHookRight, 3.6f, moves::kArrowLeft);
        l.begun(64, 1, 0.264, 82.815, false);
        l.thrown(0, kPunch, 82.854, moves::kStrokeStraight, 2.3f, moves::kArrowLeft);
        Throw* t = l.landing(82.900);
        check(t != nullptr && t->hand == 1 && t->peak == 3.6f, "the right hook lands after the left was thrown: it is the right hand's");
        l.landed(t, 82.900);
        l.begun(65, 0, 0.070, 82.924, false);
        t = l.landing(83.000);
        check(t != nullptr && t->hand == 0 && t->landed_at < 0, "then the left's");
        l.landed(t, 83.0);
        check(l.landed_just(83.1, 0.15) == t && l.landed_just(83.2, 0.15) == nullptr, "the one just landed, for 0.15 s");
    }
    {  // a flurry of ten, each landing 150 ms after its throw, a throw every 130 ms (his 4 blows in half a second and faster)
        Ledger l;
        int right = 0;
        for (int step = 0; step < 180; step++) {
            const double now = 10.0 + step * 0.01;
            const int ms = step * 10;
            if (ms % 130 == 0 && ms / 130 < 10) l.thrown((ms / 130) % 2, kPunch, now, 1, 2.0f + 0.1f * static_cast<float>(ms / 130));
            if (ms >= 70 && (ms - 70) % 130 == 0 && (ms - 70) / 130 < 10) l.begun(61 + (ms / 130) % 7, ((ms - 70) / 130) % 2, 0.07, now, false);
            if (ms >= 150 && (ms - 150) % 130 == 0 && (ms - 150) / 130 < 10) {
                Throw* t = l.landing(now);
                right += t != nullptr && std::fabs(t->peak - (2.0f + 0.1f * static_cast<float>((ms - 150) / 130))) < 1e-3f ? 1 : 0;
                l.landed(t, now);
            }
        }
        check(right == 10, "a flurry of ten: each landing its own throw's (%d)", right);
    }
    {
        Ledger l;
        l.thrown(1, kPunch, 5.0, 1, 2.5f);
        check(l.landing(5.3) != nullptr && l.landing(5.9) == nullptr, "nothing told of the attack: the newest throw, for 0.8 s (as before)");
        l.begun(61, 2, 0.02, 5.4, false);
        check(l.landing(5.5) == nullptr, "an attack of the X button's: no hand's blow");
        l.begun(61, 1, 0.45, 5.45, false);
        check(l.landing(5.9) != nullptr, "a throw that waited half a second still lands as his");
    }
    {
        Ledger l;
        l.thrown(0, kPunch, 5.0, 1, 2.5f);
        l.begun(61, -1, -1, 5.03, true);
        check(l.landing(5.25) != nullptr && l.landing(5.25)->hand == 0, "the game's own pace: the newest throw begins its attack");
        l.thrown(1, kWeb, 5.3);
        check(l.landing(5.35) != nullptr && l.landing(5.35)->hand == 0, "a web shot right after a punch does not take the punch's landing");
        l.begun(21, -1, -1, 5.4, false);
        check(l.landing(5.6) != nullptr && l.landing(5.6)->kind == kWeb && l.landing(5.6)->hand == 1, "the web's own hit is the web hand's");
    }
    {  // the trigger tapped nine times a second right after a punch
        Ledger l;
        l.thrown(1, kPunch, 5.0, 1, 2.5f);
        l.begun(61, 1, 0.30, 5.30, false);
        for (int i = 0; i < 20; i++) l.thrown(i % 5 == 4 ? 1 : 0, kWeb, 5.05 + 0.02 * i);
        check(l.landing(5.46) != nullptr && l.landing(5.46)->kind == kPunch, "twenty web taps do not push the punch out");
    }
    {  // a counter by a blow: its clip lands 300 to 930 ms after the press
        Ledger l;
        l.thrown(0, kPunch, 7.0, 1, 2.5f);
        l.begun(62, 0, 0.03, 7.03, false);
        l.thrown(1, kCounter, 7.1, 1, 3.0f);
        check(l.landing(7.12)->hand == 0, "the punch before a counter still lands as itself");
        l.landed(l.landing(7.12), 7.12);
        Throw* t = l.landing(7.95);
        check(t != nullptr && t->kind == kCounter && t->hand == 1, "the counter's blow 0.85 s after the press: the counter hand's");
        l.begun(56, -1, -1, 7.13, false);
        check(l.landing(7.95) == t, "the same when the game tells its state");
        l.thrown(0, kPunch, 8.1, 1, 2.6f);
        l.begun(61, 0, 0.02, 8.12, false);
        check(l.landing(8.25) != nullptr && l.landing(8.25)->hand == 0 && l.landing(8.25)->kind == kPunch, "a punch after it: the punch's");
    }
    {
        Ledger l;
        l.thrown(-1, kCounter, 3.0);
        check(l.landing(3.4) == nullptr, "a dodge with no counter of the game's told: no blow of his");
        l.begun(53, -1, -1, 3.02, false);
        check(l.landing(3.4) != nullptr && l.landing(3.4)->hand == -1, "the game counters: both hands'");
    }
    {
        Ledger l;
        l.thrown(1, kPunch, 4.0, moves::kStrokeUpper, 3.0f);
        l.begun(27, 1, 0.05, 4.05, false);
        l.begun(29, -1, -1, 4.6, false);
        check(l.landing(4.95) != nullptr && l.landing(4.95)->hand == 1, "the leap to a flier, then its blow: the throw that sent him");
        l.thrown(1, kFinisher, 6.0, moves::kStrokeHammer, 3.4f);
        check(l.landing(6.1) == nullptr || l.landing(6.1)->kind != kFinisher, "a finisher has not hit anything after 0.1 s");
        check(l.landing(7.2) != nullptr && l.landing(7.2)->kind == kFinisher, "the finisher's blow 1.2 s after the press");
    }
    {  // two attackers countered one after the other: the first one's blow is still to land 0.6 s after its press
        Ledger l;
        l.thrown(0, kCounter, 6.0, 1, 3.0f);
        l.begun(55, -1, -1, 6.01, false);
        l.thrown(1, kCounter, 6.35, 1, 2.6f);
        Throw* t = l.landing(6.65);
        check(t != nullptr && t->hand == 0, "a second counter thrown before the first's blow: that blow is the first's");
        l.landed(t, 6.65);
        l.begun(57, -1, -1, 6.70, false);
        check(l.landing(7.10) != nullptr && l.landing(7.10)->hand == 1, "then the second's");
    }
    {  // the touches: each its own stroke's
        Ledger l;
        l.touched(1, touch(1, 7), 2.00);
        Throw* t = l.thrown(1, kPunch, 2.02, 1, 2.4f);
        check(t->touch.on && t->touch.enemy == 7, "a touch just before the punch counts is that punch's");
        l.touched(0, touch(0, 8), 2.05);
        check(t->touch.enemy == 7 && t->touch.hand == 1, "the other hand's touch is not");
        Throw* u = l.thrown(0, kPunch, 2.30, 1, 2.2f);
        check(!u->touch.on, "nor is one 0.25 s before its own hand's punch");
        l.touched(1, touch(1, 9), 2.60);
        check(t->touch.enemy == 7, "nor one long after the stroke ended");
    }
}

void feel() {
    using namespace combat_feel;
    // the other fist's touch just before does not take this blow over (its hand, its side, its way); its own older one still counts
    BlowIn in;
    in.allowed = in.mine = true;
    in.now = 20.0;
    in.hand = 1;
    in.thrown = 19.5;
    in.peak = 3.4f;
    in.way_known = true;
    in.way = Vec3{-0.8f, 0, -0.6f};
    in.touch = touch(0, 4);
    in.touch_at = 19.9;
    Blow b = arm_blow(in);
    check(b.on && b.hand == 1 && !b.touched && b.tier == kHard && b.way.x < -0.7f, "the left's touch does not take over the right's blow");
    in.touch = touch(1, 4);
    in.touch_at = 19.5;
    in.touch.is_circle = true;
    b = arm_blow(in);
    check(b.touched && b.heavy && b.enemy == 4, "its own touch 0.5 s before the landing counts: the circle it met is heavy");
    in.touch = CombatContact{};
    in.thrown = 19.05;
    in.heavy = true;
    b = arm_blow(in);
    check(b.on && b.tier == kHeavy && b.hand == 1, "a counter that lands 0.95 s after its press: a heavy blow");
    // a tick under a landing's clip
    Accents a;
    a.add(1, cue_buzz(true, false), 0.0, kAccentFor);
    a.add(1, cue_buzz(true, true), 0.0, kAccentFor + kCueGap, kCueGap);
    const Buzz land = landing_buzz(kHard);
    int played = 0;
    double at[2] = {0, 0};
    double level_from = 0;
    Buzz now_playing = land;
    for (int f = 0; f < 60; f++) {
        const double t = f / 72.0;
        const float s = static_cast<float>(t - level_from);
        const float level = s < now_playing.hold ? now_playing.amp
                            : s < now_playing.hold + now_playing.fade ? now_playing.amp * (1 - (s - now_playing.hold) / now_playing.fade) : 0;
        Buzz o;
        if (a.take(1, t, level, o)) {
            check(level <= 0.5f * o.amp, "tick %d comes when the hand has quieted (%.2f under %.2f) at %.0f ms", played + 1, level, o.amp, t * 1000);
            if (played < 2) at[played] = t;
            played++;
            level_from = t;
            now_playing = o;
        }
    }
    check(played == 2 && at[1] - at[0] >= kCueGap && at[1] < 0.5, "a right answer's two ticks are felt after a hard landing (%d)", played);
    a.add(0, Buzz{0.55f, 0.04f, 0.18f}, 5.0, kSenseFor);
    Buzz o;
    check(!a.take(0, 5.0, 0.85f, o) && !a.take(0, 5.31, 0.0f, o), "a warning too late to help is dropped");
    check(felt_as(1.4f, 2.0f) == 0 && felt_as(2.3f, 2.0f) == 1 && felt_as(3.4f, 2.0f) == 2 && felt_as(1.4f, 0) == 1 && felt_as(1.4f, 1.2f) == 1,
          "a dab under the punch speed is felt light, a punch as before");
    check(felt_buzz(1).amp == 0.85f && felt_buzz(1).hold == 0.09f && felt_buzz(2).amp == 1.0f && felt_buzz(2).hold == 0.14f &&
              felt_buzz(0).amp < 0.85f && felt_buzz(0).amp > 0.4f, "the punches' own clips are 1.0.0's");
}

void answers() {
    using namespace moves;
    FlowPlan f;
    FlowIn in;
    in.shown = true;
    in.target = 3;
    f.look(in, 10.0);  // a left hook first (left to right across him)
    const int asked = f.want(in, 10.1);
    f.landed(kStrokeHookLeft, in, 10.2, asked);
    check(f.clean == 1, "the first, its way: clean");
    const int second = f.want(in, 10.3);  // a right hook; he throws it, and before it lands the plan has moved on
    f.landed(kStrokeStraight, in, 10.35, asked);
    check(f.clean == 0, "another way: the run starts over");
    check(f.answers(kStrokeHookRight, in, 10.5, second), "a blow the way of the arrow he saw as he threw it is right, though another stands now");
    check(!f.answers(kStrokeUpper, in, 10.5, second), "neither the one nor the other: wrong");
    // where a blow that stopped 40 cm short was going
    const EnemyBody b = man(0, -1.05f, 3);
    const Vec3 fist{0.02f, 1.36f, -0.45f};
    contact::Hit h = contact::line_on_body(fist, Vec3{0, -0.05f, -1}, 1.3f, contact::kFist, b);
    check(h.on && h.part == kPartChest && std::fabs(h.point.y - 1.33f) < 0.05f, "a straight at his chest from 40 cm off: the chest (part %d, %.2f m)", h.part, h.point.y);
    h = contact::line_on_body(fist, Vec3{0, 0.6f, -1}, 1.3f, contact::kFist, b);
    check(h.on && h.part == kPartHead, "one that rises: the head (part %d)", h.part);
    check(!contact::line_on_body(fist, Vec3{-1, 0, 0}, 1.3f, contact::kFist, b).on, "one across before him: past him");
    // ... and whether he aimed at him at all (a strike circle's blow, touching nobody)
    int past = 0;
    for (int i = -8; i <= 8; i++) {
        const float a = (i < 0 ? -1.0f : 1.0f) * (0.60f + 0.07f * static_cast<float>(std::abs(i)));  // 34 to 66 degrees aside
        const Vec3 way{std::sin(a), 0, -std::cos(a)};
        past += contact::aimed_on_body(kNeck, kNeck + Vec3{0, -0.13f, -0.2f} + way * 0.42f, way, 1.3f, contact::kFist, b).on ? 1 : 0;
    }
    check(past == 0, "a blow 34 to 66 degrees past him was aimed at nothing of his (%d of 17)", past);
    h = contact::aimed_on_body(kNeck, kNeck + Vec3{-0.02f, -0.10f, -0.50f}, Vec3{-0.95f, 0, -0.2f}, 1.3f, contact::kFist, b);
    check(h.on && h.part == kPartChest, "a hook across before his chest was aimed there (part %d)", h.part);
    h = contact::aimed_on_body(kNeck, kNeck + Vec3{0.02f, 0.10f, -0.50f}, Vec3{0, 0.95f, -0.2f}, 1.3f, contact::kFist, b);
    check(h.on && h.part == kPartHead, "an uppercut up before his face: at the head (part %d)", h.part);
    check(!contact::aimed_on_body(kNeck, kNeck + Vec3{0, -0.10f, -0.55f}, Vec3{0, 0, -1}, 1.3f, contact::kFist, man(0, -2.9f, 3)).on,
          "nor is one at a man 2.9 m off");
    check(kCircleAimed > kCircleRadius && kCircleAimed < 0.24f, "that way's circle is a little wider, never the next part's");
}

void freezes() {
    HitStop s;
    SlowNow idle;
    const auto ask = [&](double now, int ms) {
        const bool go = s.step(idle, true, true, now, now, ms) == HitStopDo::kFreeze;
        if (go) {
            SlowNow in;
            in.ms = ms;
            in.factor = kHitStopFactor;
            in.clock = 0.2f;
            s.began(in, now, ms);
            s.step(idle, true, true, -1, now + ms / 1000.0 + 0.01, ms);  // (over)
        }
        return go;
    };
    check(ask(1.0, 40), "a firm blow: its freeze");
    check(ask(1.25, 60), "a hard one 0.25 s later keeps its own (1.0.0 gave it)");
    check(!ask(1.45, 60), "another hard one 0.2 s after that waits (1.0.0's rest)");
    check(!ask(1.5, 40) && ask(1.9, 40), "a firm one never cuts in; after the rest it may");
    check(ask(2.06, 100), "a heavy one after 0.16 s");
}

void lines() {
    bool has[2] = {true, true};
    const double at[2] = {5.00, 5.20};  // the left's old line, still held; the right's blow
    check(blows::first_line(has, at, -1) == 1, "two lines: the later hand's picks the enemy");
    check(blows::first_line(has, at, 0) == 0, "but the hand whose throw waits for the game comes first");
    has[1] = false;
    check(blows::first_line(has, at, 1) == 0, "a hand with no line picks none");
}
#endif

}  // namespace

// 1.0.1 (item 89c): an open hand swept sideways through an enemy is a blow; what only looks like it is none
void sweeps() {
    const EnemyBody near = man(0.06f, -0.52f, 5), far = man(0.0f, -2.6f, 6);
    const Vec3 a{0.46f, -0.10f, -0.42f}, m{0.12f, -0.10f, -0.56f}, b{-0.28f, -0.10f, -0.44f};
    for (float fps : {120.0f, 90.0f, 72.0f, 36.0f}) {
        Rig r;
        r.fps = fps, r.fists = false, r.body = &near;
        const Seen hit = run(r, 1.8, stroke(a, m, b, 0.24)), back = run(r, 1.8, stroke(b, m, a, 0.24));
        r.swipes = 0;
        const Seen off = run(r, 1.8, stroke(a, m, b, 0.24));
        r.swipes = 1, r.body = &far;
        const Seen past = run(r, 1.8, stroke(a, m, b, 0.24));
        r.swipes = 2;
        const Seen any = run(r, 1.8, stroke(a, m, b, 0.24));
        check(hit.punches == 1 && back.punches == 1 && off.punches == 0 && past.punches == 0 && any.punches == 1,
              "%3.0f fps, a swipe through him: %d, the other way: %d; Off: %d; past everybody: %d, with Any: %d", fps, hit.punches, back.punches, off.punches, past.punches, any.punches);
        // with Any and him right there: a slow wave, a yank home, a push out ahead, a pointing hand that only turns, a body that leans, a web just let go
        r.body = &near;
        const Seen wave = run(r, 2.4, stroke(a, m, b, 0.95, 0.95)), yank = run(r, 1.8, stroke({0.10f, -0.05f, -0.66f}, {0.14f, -0.12f, -0.40f}, {0.20f, -0.22f, -0.12f}, 0.17, 0.9)),
                   push = run(r, 1.8, stroke({0.14f, -0.12f, -0.22f}, {0.12f, -0.08f, -0.42f}, {0.08f, -0.05f, -0.68f}, 0.20, 0.9)),
                   lean = run(r, 1.6, [](double t, Vec3& off, Vec3 (&)[2]) { off = Vec3{0.34f, -0.05f, 0} * static_cast<float>(ease(t / 0.20)); });
        r.trig_to = -0.12;
        const Seen web = run(r, 1.8, stroke(a, m, b, 0.24, 0.9));
        check(wave.punches == 0 && yank.punches == 0 && push.punches == 0 && lean.punches == 0 && web.punches == 0,
              "%3.0f fps, none of these is a swipe: a wave %d, a web's yank %d, a palm push %d, a lean %d, the hand of a web just shot %d", fps, wave.punches, yank.punches, push.punches,
              lean.punches, web.punches);
    }
}

int main() {
    leans();
    kinds();
    finisher();
    bodies();
    whole_body();
#if S87
    two_enemies();
    whose();
    feel();
    answers();
    freezes();
    lines();
    sweeps();
#else
    check(false, "vr/combat_blow.h (whose blow lands) is not there: its rules and session 87's others not run");
#endif
    std::printf("combat87_test: %d of %d checks hold\n", g_checks - g_failed, g_checks);
    return g_failed == 0 ? 0 : 1;
}
