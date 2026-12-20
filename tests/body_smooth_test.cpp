// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.5: his body without jumps, at the 30 pictures a second the owner's headset drew in a fight. Each case
// of gl/skin_ik.cpp gives what 0.6.4 did in the same one (built with -DSMOOTH_0_6_4 against its sources the cases fail;
// the "as before" ones hold in both). Then vr/motion_meter.h, which counts the same in the log.
// Built and run by tools/test_smooth.py.
#define main skin_ik_test_main
#include "skin_ik_test.cpp"
#undef main

#ifndef SMOOTH_0_6_4
#include "vr/motion_meter.h"
#endif

namespace {

constexpr float kStep = 1.0f / 30.0f;
const V kFace{0, -1, 0}, kUpZ{0, 0, 1};

void say(bool ok, const char* fmt, ...) {
    char b[240];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    check(ok, b);
}

bool frame30(const Targets& t) {
    g_now += kStep - kDt;
    return frame(t);
}

// the pose built with its head joint at `head`
void build_at(Pose p, V head) {
    build(p);
    p.at = p.at + (head - g_w[g_rig.head].p);
    build(p);
}
const V kHead{1000, -2000, 210};

// the targets of eyes `bob` over (z) a head joint at `joint`, the hands where the player has them against his eyes
Targets eyes_at(V joint, V bob, const V hands[2], int state) {
    Targets t = base_targets(kFace);
    t.body_state = state;
#ifdef SMOOTH_0_6_4
    put(joint + bob, t.head);  // (0.6.4 was given the steadied head)
#else
    put(joint, t.head);
    put(bob, t.bob);
#endif
    for (int h = 0; h < 2; h++) t.hand[h] = hand_at(h, joint + bob + hands[h], M3{}, 1);
    return t;
}
const V kHands[2] = {{20, -35, -25}, {-20, -35, -25}};
V wrist(int h) { return g_f[g_rig.side[h].hand].p; }

// The player's own hand: never anything between it and his, a punch at 6 m/s (as before).
void test_no_lag() {
    fresh();
    Pose p;
    build_at(p, kHead);
    Targets t = eyes_at(kHead, V{}, kHands, 0);
    for (int i = 0; i < 40; i++) frame30(t);
    float off = 0;
    for (int i = 0; i < 30; i++) {
        const float x = std::fabs(static_cast<float>(i % 4) - 2.0f) * 20.0f;  // 20 cm a frame, out and back
        put(kHead + kHands[1] + kFace * (x - 10.0f), t.hand[1].wrist);
        frame30(t);
        off = std::max(off, len(wrist(1) - vec(t.hand[1].wrist)));
    }
    say(off < 0.05f, "no lag: a 6 m/s punch's wrist %.3f cm off the controller in any frame (as before)", off);
}

// His first draw of the frame comes before any camera: targets of the step before.
void test_old_targets() {
    for (float cm : {10.0f, 25.0f, 39.0f}) {
        fresh();
        Pose p;
        build_at(p, kHead);
        const Targets t = eyes_at(kHead, V{}, kHands, 0);
        for (int i = 0; i < 40; i++) frame30(t);
        float off = 0;
        bool posed = true;
        for (int i = 1; i <= 3; i++) {  // he runs: the targets always one step old
            const V now = kHead + kFace * (cm * static_cast<float>(i));
            build_at(p, now);
            posed = frame30(eyes_at(now - kFace * cm, V{}, kHands, 0)) && posed;
            for (int h = 0; h < 2; h++) off = std::max(off, len(wrist(h) - (now + kHands[h])));
        }
        say(posed && off < 0.5f, "old targets: he moves %.0f cm a step, his wrists %.1f cm off the player's (0.6.4: %.0f)", cm, off, cm);
    }
}

#ifndef SMOOTH_0_6_4
V g_src_head, g_src_hands[2];
int g_src_asked = 0;
Fresh made_now() {
    g_src_asked++;
    g_src_hands[0] = kHands[0], g_src_hands[1] = kHands[1];
    set_targets(eyes_at(g_src_head, V{0, 0, 3}, g_src_hands, 0));
    return Fresh::kMade;
}
void test_source() {
    fresh();
    Pose p;
    build_at(p, kHead);
    const Targets t = eyes_at(kHead, V{0, 0, 3}, kHands, 0);
    for (int i = 0; i < 40; i++) frame30(t);
    set_targets_source(&made_now);
    g_src_head = kHead + kFace * 90.0f;  // 27 m/s: past the 40 cm his palette is known by
    g_src_asked = 0;
    build_at(p, g_src_head);
    const bool posed = frame30(t);
    float off = 0;
    for (int h = 0; h < 2; h++) off = std::max(off, len(wrist(h) - (g_src_head + V{0, 0, 3} + kHands[h])));
    float again[kMaxPalette * 16];
    const bool second = pose(MeshKey{}, g_tbones, kSlots_n, nullptr, nullptr, nullptr, again);
    say(posed && off < 0.05f && status().fresh == Fresh::kMade, "targets asked for: a 90 cm step, posed, his wrists %.2f cm off", off);
    say(second && g_src_asked == 1 && std::memcmp(again, g_tout, sizeof(float) * kSlots_n * 16) == 0,
        "targets asked for: once a frame (%d), every draw of him the same", g_src_asked);
    set_targets_source(nullptr);
}
#endif

// A fall's end: the joint stops (and dips) in a frame, the steadied eyes are up to 84 cm off it for some frames.
void test_landing() {
    fresh();
    Pose p;
    build_at(p, kHead);
    for (int i = 0; i < 40; i++) frame30(eyes_at(kHead, V{}, kHands, 2));
    int missed = 0;
    float off = 0, step = 0;
    V last[2] = {};
    const float bob[10] = {-30, -84, -76, -60, -44, -30, -18, -9, -3, 0};
    for (int i = 0; i < 10; i++) {
        const V b{0, 0, bob[i]};
        if (!frame30(eyes_at(kHead, b, kHands, 0))) {
            missed++;
            continue;
        }
        for (int h = 0; h < 2; h++) {
            const V eye = kHead + b;
            off = std::max(off, len(wrist(h) - (eye + kHands[h])));
            const V el = g_f[g_rig.side[h].ft].p - eye;
            if (i > 0) step = std::max(step, len(el - last[h]));
            last[h] = el;
        }
    }
    say(missed == 0 && off < 0.5f, "landing: not posed in %d of 10 frames (0.6.4: 4), his wrists %.1f cm off the player's", missed, off);
    say(missed == 0 && step < 20.0f, "landing: his elbows %.0f cm in a frame at most, seen from the eyes", step);
}

#ifndef SMOOTH_0_6_4
// The eyes 40 cm under his head joint: his trunk goes down with them by that, once, whichever way the lean is known.
void test_bob_once() {
    for (bool lean : {true, false}) {
        V neck[2];
        for (int k = 0; k < 2; k++) {
            fresh();
            Pose p;
            build_at(p, kHead);
            const V bob{0, 0, k == 0 ? 0.0f : -40.0f};
            Targets t = eyes_at(kHead, bob, kHands, 0);
            t.lean_valid = lean;
            t.neck_valid = true;
            put(kHead + bob + V{0, 8, -7}, t.neck);  // under and behind the eyes
            for (int i = 0; i < 60; i++) frame30(t);
            neck[k] = g_f[g_rig.neck].p;
        }
        const V by = neck[1] - neck[0];
        say(std::fabs(by.z + 40.0f) < 4.0f && len(perp(by, kUpZ)) < 4.0f, "the eyes 40 cm low (%s): his neck %.1f cm lower",
            lean ? "the lean given" : "the neck given", -by.z);
    }
}
#endif

// In a fight the game faces him at the next target in a few frames; the player did not turn.
void test_turned() {
    const struct {
        float deg;
        int frames, state, was;
    } kCases[] = {{120, 3, 0, 64}, {60, 2, 0, 39}, {170, 4, 0, 74}};
    for (const auto& c : kCases) {
        fresh();
        Pose p;
        build_at(p, kHead);
        const Targets t = eyes_at(kHead, V{}, kHands, c.state);
        for (int i = 0; i < 40; i++) frame30(t);
        V el = g_f[g_rig.side[1].ft].p;
        float off = 0, step = 0;
        for (int i = 1; i <= 30; i++) {
            Pose q = p;
            q.yaw = c.deg * kDeg * std::min(1.0f, static_cast<float>(i) / static_cast<float>(c.frames));
            build_at(q, kHead);
            frame30(t);
            const V f = facing(g_f[g_rig.spine2], g_rig.face_spine2, kUpZ);
            off = std::max(off, std::fabs(std::atan2(f.x, -f.y)) / kDeg);
            step = std::max(step, len(g_f[g_rig.side[1].ft].p - el));
            el = g_f[g_rig.side[1].ft].p;
        }
        say(off < 8.0f && step < 3.0f, "turned %.0f deg in %d frames by the game: his chest %.0f deg off the player's at most (0.6.4: %d), "
            "his elbow %.1f cm in a frame", c.deg, c.frames, off, c.was, step);
    }
}

// Upside down in the air: the game's somersault, and the player's own flip (the view goes round, the game's body does not).
void test_over() {
    for (int kind = 0; kind < 4; kind++) {
        fresh();
        Pose p;
        build_at(p, kHead);
        Targets t0 = eyes_at(kHead, V{}, kHands, 2);
        for (int i = 0; i < 40; i++) frame30(t0);
        const int n = kind < 2 ? 21 : 24;
        const float dir = kind % 2 == 0 ? 1.0f : -1.0f;
        const V ax = kind < 2 ? unit(V{1, 0, 0.1f}) : kind == 2 ? V{1, 0, 0} : V{0, 1, 0};
        V last{};
        float most = 0, off = 0, wrists = 0;
        for (int i = 0; i <= n + 20; i++) {
            float x = std::min(1.0f, static_cast<float>(i) / static_cast<float>(n));
            if (kind >= 2) x = x * x * (3 - 2 * x);
            const M3 R = axis_angle(ax, dir * 2 * kPi * x);
            Targets t = t0;
            M3 view;  // the room in the world
            if (kind < 2) {
                Pose q = p;
                q.extra[0] = mul(mul(tr(g_rig.bind[0].r), R), g_rig.bind[0].r);
                build_at(q, kHead);
            } else {
                view = R;
                const auto turned = [&](float* v) { put(mul(R, vec(v)), v); };
                turned(t.up), turned(t.forward), turned(t.right), turned(t.side);
                for (int h = 0; h < 2; h++) {
                    put(kHead + mul(R, kHands[h]), t.hand[h].wrist);
                    turned(t.hand[h].fingers), turned(t.hand[h].back);
                }
            }
            frame30(t);
            const V pelvis = mul(tr(view), g_f[g_rig.pelvis].p - kHead);
            if (i > 0) most = std::max(most, len(pelvis - last));
            last = pelvis;
            const V axis = unit(mul(tr(view), g_f[g_rig.neck].p - g_f[g_rig.pelvis].p));
            off = std::max(off, std::acos(std::clamp(axis.z, -1.0f, 1.0f)) / kDeg);
            for (int h = 0; h < 2; h++) wrists = std::max(wrists, len(wrist(h) - vec(t.hand[h].wrist)));
        }
        static const char* const kName[4] = {"a somersault", "a back somersault", "the player's flip", "the player's roll"};
        static const int kWas[4] = {39, 39, 66, 66};
        say(most < 26.0f, "%s: his hips %.0f cm in a frame at most, seen by the player (0.6.4: %d)", kName[kind], most, kWas[kind]);
        say(off < 31.0f && wrists < 0.5f, "%s: his trunk within %.0f deg of the player's up, his wrists %.2f cm off", kName[kind], off, wrists);
    }
}

// The headset loses a hand for a moment; it comes back elsewhere.
void test_lost() {
    for (int frames : {1, 2, 4}) {
        fresh();
        Pose p;
        build_at(p, kHead);
        Targets t = eyes_at(kHead, V{}, kHands, 0);
        for (int i = 0; i < 40; i++) frame30(t);
        const V was = wrist(1);
        const V to = was + V{-20, 0, 10};
        float held = 0, most = 0, left = 0;
        V last = was;
        t.hand[1].valid = false;
        for (int i = 0; i < frames; i++) {
            frame30(t);
            held = std::max(held, len(wrist(1) - was));
            most = std::max(most, len(wrist(1) - last));
            last = wrist(1);
        }
        t.hand[1].valid = true;
        put(to, t.hand[1].wrist);
        for (int i = 0; i < 8; i++) {
            frame30(t);
            most = std::max(most, len(wrist(1) - last));
            last = wrist(1);
            left = len(wrist(1) - to);
        }
        // (longer than a tenth of a second: his arm is on its way to the game's, as before)
        say((frames > 2 || held < 0.1f) && most < (frames > 2 ? 24.0f : 16.0f) && left < 0.1f,
            "a hand lost for %d frames%s: %.1f cm from where it was, come back 22 cm away %.1f cm in a frame at most, then %.2f off",
            frames, frames > 2 ? " (as before)" : "", held, most, left);
    }
}

#ifndef SMOOTH_0_6_4
void test_meter() {
    using quest::Vec3;
    const auto hand = [](double t) {
        return Vec3{static_cast<float>(0.3 * std::sin(9 * t)), 1.2f, static_cast<float>(-0.4 + 0.2 * std::cos(6 * t))};
    };
    for (double lag : {0.0, 0.020}) {
        tvr::HandMeter m;
        for (int i = 0; i < 300; i++) m.add(hand(i / 30.0), hand(i / 30.0 - lag), 1.0f / 30.0f, false);
        say(std::fabs(m.lag_ms() - lag * 1000) < 5.0 && m.lag_n > 100, "meter: %.0f ms behind read as %.1f", lag * 1000, m.lag_ms());
        say(m.offset.pops == 0 && std::fabs(m.rms(true) - m.rms(false)) < 0.1 * m.rms(false), "meter: no jump, the jerk the controller's (%.0f, %.0f)",
            m.rms(true), m.rms(false));
    }
    tvr::HandMeter m;
    for (int i = 0; i < 300; i++) m.add(hand(i / 30.0), hand(i / 30.0) + Vec3{0, i >= 150 ? 0.10f : 0.0f, 0}, 1.0f / 30.0f, false);
    say(m.offset.pops == 1 && std::fabs(m.offset.most - 0.10f) < 1e-3f && m.rms(true) > 1.5 * m.rms(false),
        "meter: one jump of 10 cm counted %ld time (%.0f cm)", m.offset.pops, m.offset.most * 100);
    tvr::PopCounter c;
    for (int i = 0; i < 60; i++) c.add(Vec3{0, 0, i % 20 < 4 ? -0.15f * static_cast<float>(i % 20) : -0.15f * static_cast<float>(std::max(0, 7 - i % 20))});
    say(c.pops == 0, "meter: punches out and back at 4.5 m/s are no jumps (%ld)", c.pops);
    tvr::HandMeter bad;
    bad.add(Vec3{NAN, 0, 0}, Vec3{0, 0, 0}, 0.03f, false);
    bad.add(Vec3{0, 0, 0}, Vec3{0, 0, 0}, 0.0f, false);
    say(bad.n == 0 && bad.lag_ms() == 0 && bad.rms(true) == 0, "meter: no number, no time: nothing counted");
}
#endif

}  // namespace

int main() {
    build_rig();
    test_no_lag();
    test_old_targets();
#ifndef SMOOTH_0_6_4
    test_source();
#endif
    test_landing();
#ifndef SMOOTH_0_6_4
    test_bob_once();
#endif
    test_turned();
    test_over();
    test_lost();
#ifndef SMOOTH_0_6_4
    test_meter();
#endif
    std::printf("%s: %d failed\n", g_fail ? "FAILED" : "ALL PASS", g_fail);
    return g_fail ? 1 : 0;
}
