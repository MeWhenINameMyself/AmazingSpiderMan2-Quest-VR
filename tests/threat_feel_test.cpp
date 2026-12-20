// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.5: the Spider-Sense warning and the blows he takes felt on the side they come from (src/native/vr/threat_feel.h,
// option haptic_direction), on the PC: the side in every layout of the world the port can meet (which axis is up, which
// way its angles turn, a mirrored one, in the middle of a flip), with the head turned; behind as two pulses a hand can
// tell apart; no direction (nothing known, not finite, too near or far, straight above) = today's feel; whose direction a
// blow is felt from; the game's guarded numbers. tools/test_threat.py builds and runs it.
#include "vr/threat_feel.h"

#include <cstdio>
#include <limits>
#include <random>

using namespace tvr;

namespace {

int g_run = 0, g_failed = 0;
void check(bool ok, const char* what) {
    g_run++;
    if (!ok) {
        g_failed++;
        std::printf("FAIL: %s\n", what);
    }
}
bool close(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

// tasm2vr.cpp world_map, as it is there (g_up_axis, g_yaw_sign, g_up_sign, the own yaw, then a flip's turn).
struct World {
    int up_axis = 2;
    float yaw_sign = 1, up_sign = 1, yaw = 0, flip = 0;
    float flip_axis[3] = {1, 0, 0};  // in the room
};
ThreatAxes axes(const World& w) {
    ThreatAxes m{};
    const int e1 = (w.up_axis + 1) % 3, e2 = (w.up_axis + 2) % 3;
    const float c = std::cos(w.yaw), sn = std::sin(w.yaw);
    m.f[e1] = c;
    m.f[e2] = w.yaw_sign * sn;
    m.r[e1] = sn;
    m.r[e2] = -w.yaw_sign * c;
    m.u[w.up_axis] = w.up_sign;
    if (w.flip != 0) {
        float k[3];
        for (int i = 0; i < 3; i++) k[i] = w.flip_axis[0] * m.r[i] + w.flip_axis[1] * m.u[i] - w.flip_axis[2] * m.f[i];
        const float th = w.up_sign * w.yaw_sign < 0 ? -w.flip : w.flip;
        const float cs = std::cos(th), s = std::sin(th);
        const auto turn = [&](float v[3]) {
            const float kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
            const float x[3] = {k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
            for (int i = 0; i < 3; i++) v[i] = v[i] * cs + x[i] * s + k[i] * kv * (1.0f - cs);
        };
        turn(m.f);
        turn(m.r);
        turn(m.u);
    }
    return m;
}
// tasm2vr.cpp map_dir: a room direction in the world (what the picture is drawn with)
void to_world(const ThreatAxes& m, float x, float y, float z, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = x * m.r[i] + y * m.u[i] - z * m.f[i];
}
// The head's level forward in the room, turned `right` radians to the right of the room's forward (0, 0, -1)
void facing(float right, float& fx, float& fz) { fx = std::sin(right), fz = -std::cos(right); }
// A threat `round` radians to the right of the head's forward, `far` units off and `up` of them above him, felt
ThreatFeel felt(const World& w, float head_right, float round, float far_off = 300, float up = 0, float base = 1) {
    const ThreatAxes m = axes(w);
    float fx, fz, v[3];
    facing(head_right, fx, fz);
    const float a = head_right + round;
    to_world(m, std::sin(a) * far_off, up, -std::cos(a) * far_off, v);
    return threat_feel(m, v, fx, fz, base);
}

constexpr float kDeg = 3.14159265f / 180.0f;

void by_hand() {
    // A z-up world whose angles turn left (right-handed), own yaw 0: forward is +x, so his right is -y, his left +y.
    const ThreatAxes m = axes(World{});
    check(m.f[0] == 1 && m.r[1] == -1 && m.u[2] == 1, "the map of a z-up world at yaw 0");
    const float right[3] = {0, -300, 0}, left[3] = {0, 300, 0}, ahead[3] = {300, 0, 0}, behind[3] = {-300, 0, 0};
    ThreatFeel f = threat_feel(m, right, 0, -1, 0.55f);
    check(f.valid && !f.behind && close(f.amp[1], 0.55f) && close(f.amp[0], 0.55f * kFarHandLeast), "by hand: right");
    f = threat_feel(m, left, 0, -1, 0.55f);
    check(f.valid && !f.behind && close(f.amp[0], 0.55f) && close(f.amp[1], 0.55f * kFarHandLeast), "by hand: left");
    f = threat_feel(m, ahead, 0, -1, 0.55f);
    check(f.valid && !f.behind && f.amp[0] == 0.55f && f.amp[1] == 0.55f, "by hand: ahead is both hands, as today");
    f = threat_feel(m, behind, 0, -1, 0.55f);
    check(f.valid && f.behind && close(f.amp[0], 0.44f) && f.amp[0] == f.amp[1], "by hand: behind");
    // The same place, the head turned 90 degrees to the right (the room's +x ahead): what was ahead is on his left now.
    f = threat_feel(m, ahead, 1, 0, 1);
    check(f.valid && !f.behind && f.amp[0] == 1 && close(f.amp[1], kFarHandLeast), "head turned right: ahead becomes left");
    f = threat_feel(m, right, 1, 0, 1);
    check(f.valid && close(f.ahead, 1) && f.amp[0] == 1 && f.amp[1] == 1, "head turned right: right becomes ahead");
    f = threat_feel(m, left, 1, 0, 1);
    check(f.behind, "head turned right: left becomes behind");
    // A mirrored one (its angles turn the other way): forward +x, right +y.
    World mw;
    mw.yaw_sign = -1;
    const ThreatAxes mm = axes(mw);
    check(mm.r[1] == 1, "the mirrored map's right");
    f = threat_feel(mm, left, 0, -1, 1);
    check(f.amp[1] == 1 && close(f.amp[0], kFarHandLeast), "mirrored: +y is the right hand");
}

void every_layout() {
    bool sides = true, fronts = true, backs = true, small = true;
    for (int up_axis = 0; up_axis < 3; up_axis++)
        for (float yaw_sign : {1.0f, -1.0f})
            for (float up_sign : {1.0f, -1.0f})
                for (float yaw = -3.0f; yaw < 3.2f; yaw += 0.7f)
                    for (float head = -3.0f; head < 3.2f; head += 0.9f)
                        for (float flip : {0.0f, 0.8f, 3.0f}) {
                            World w;
                            w.up_axis = up_axis, w.yaw_sign = yaw_sign, w.up_sign = up_sign, w.yaw = yaw, w.flip = flip;
                            const ThreatFeel r = felt(w, head, 90 * kDeg), l = felt(w, head, -90 * kDeg);
                            const ThreatFeel f = felt(w, head, 0), b = felt(w, head, 180 * kDeg);
                            sides = sides && r.valid && !r.behind && close(r.amp[1], 1) && close(r.amp[0], kFarHandLeast) &&
                                    l.valid && !l.behind && close(l.amp[0], 1) && close(l.amp[1], kFarHandLeast);
                            fronts = fronts && f.valid && !f.behind && close(f.amp[0], 1) && close(f.amp[1], 1);
                            backs = backs && b.valid && b.behind && close(b.amp[0], kBehindShare) && b.amp[0] == b.amp[1];
                            // a little to a side: that hand whole, the other a little less
                            const ThreatFeel s = felt(w, head, 20 * kDeg);
                            small = small && s.valid && close(s.amp[1], 1) && s.amp[0] < 0.6f && s.amp[0] > 0.4f;
                        }
    check(sides, "every layout: right is the right hand, left the left");
    check(fronts, "every layout: ahead is both");
    check(backs, "every layout: behind is two pulses in both");
    check(small, "every layout: a little to the right");
}

void shape() {
    World w;
    w.yaw = 0.4f;
    float last = 2;
    bool falls = true, least = true, near_whole = true;
    for (float a = 0; a <= 118; a += 2) {
        const ThreatFeel f = felt(w, 0.3f, a * kDeg);
        falls = falls && f.valid && !f.behind && (a > 90 || f.amp[0] <= last + 1e-4f);
        least = least && f.amp[0] >= kFarHandLeast - 1e-5f;
        near_whole = near_whole && close(f.amp[1], 1, 0.02f);
        last = f.amp[0];
    }
    check(falls, "the far hand's share only falls as it goes round to the side");
    check(least, "and never below its least");
    check(near_whole, "the near hand keeps the whole of it");
    check(!felt(w, 0, 118 * kDeg).behind && felt(w, 0, 122 * kDeg).behind && felt(w, 0, -122 * kDeg).behind &&
              !felt(w, 0, -118 * kDeg).behind, "behind begins at 120 degrees, both ways");
    check(felt(w, 0, 90 * kDeg, 300, 250).valid, "above and to the right: still the right");
    check(!felt(w, 0, 90 * kDeg, 30, 300).valid, "nearly straight above: no side");
    check(!felt(w, 0, 90 * kDeg, 30, -300).valid, "nearly straight below: no side");
    const ThreatFeel zero = felt(w, 0, 90 * kDeg, 300, 0, 0);
    check(zero.valid && zero.amp[0] == 0 && zero.amp[1] == 0, "no strength, nothing felt");
}

void no_direction() {
    const ThreatAxes m = axes(World{});
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const auto none = [&](float x, float y, float z) {
        const float w[3] = {x, y, z};
        const ThreatFeel f = threat_feel(m, w, 0, -1, 1);
        return !f.valid && !f.behind && f.amp[0] == 0 && f.amp[1] == 0;
    };
    check(none(0, 0, 0), "a zero way is none");
    check(none(0.5f, 0, 0), "on top of him is none");
    check(none(nan, 0, 0) && none(0, nan, 100) && none(100, 100, nan), "not a number is none");
    check(none(inf, 0, 0) && none(0, -inf, 0) && none(3e38f, 3e38f, 3e38f), "endless is none");
    check(none(5001, 0, 0) && !none(4999, 0, 0), "50 m is the farthest");
    check(none(0, 0, 300) && none(0, 0, -300), "straight above and below are none");
    const float w[3] = {0, 300, 0};
    check(!threat_feel(m, w, 0, 0, 1).valid, "no facing, no side");
    check(!threat_feel(m, w, nan, -1, 1).valid && !threat_feel(m, w, 0, inf, 1).valid, "a facing that is no number");
    check(!threat_feel(m, w, 0, -1, nan).valid, "a strength that is no number");
    // looking steeply down or up: the little level part of the forward still tells the sides
    const ThreatFeel steep = threat_feel(m, w, 0, -0.05f, 1);
    check(steep.valid && steep.amp[0] == 1, "looking down, the side is kept");

    float out[3];
    const float him[3] = {1000, 2000, 50}, there[3] = {1000, 2300, 50}, far_off[3] = {9000, 2000, 50};
    const float broken[3] = {1000, nan, 50};
    check(threat_between(him, there, out) && out[0] == 0 && out[1] == 300 && out[2] == 0, "from him to the threat");
    check(!threat_between(him, him, out), "himself is no threat");
    check(!threat_between(him, far_off, out), "too far");
    check(!threat_between(him, broken, out) && !threat_between(broken, him, out), "a place that is none");
}

void the_blow() {
    // The hurt info's way goes from the attacker to him; any length.
    float w[3];
    const float way[3] = {0, 0.25f, 0};
    check(threat_from_way(way, w) && close(w[1], -100) && w[0] == 0, "the blow's way turned round, 1 m");
    const float long_way[3] = {-700, 0, 0};
    check(threat_from_way(long_way, w) && close(w[0], 100), "and of any length");
    const float no_way[3] = {0, 0, 0}, bad[3] = {0, std::numeric_limits<float>::quiet_NaN(), 1};
    check(!threat_from_way(no_way, w) && !threat_from_way(bad, w), "no way, no direction");
    // struck from his right (the blow goes left): the right hand
    const ThreatAxes m = axes(World{});
    const float to_left[3] = {0, 1, 0};
    check(threat_from_way(to_left, w) && threat_feel(m, w, 0, -1, 1).amp[1] == 1, "a blow that goes to his left came from his right");
    // whose direction
    check(blow_from(true, true, true) == kBlowAttacker && blow_from(true, false, false) == kBlowAttacker, "the attacker first");
    check(blow_from(false, true, true) == kBlowWay, "then the blow's own way");
    check(blow_from(false, false, true) == kBlowWarned, "then the enemy that warned");
    check(blow_from(false, false, false) == kBlowNobody, "else nobody");
    // the memory of a warning: 2 s
    check(warned_lately(10, 10) && warned_lately(11.99, 10) && !warned_lately(12.01, 10), "a warning is remembered for 2 s");
    check(!warned_lately(9, 10) && !warned_lately(50, -100), "not before it, and not from long ago");
    const float a[3] = {1, 0, 0}, b[3] = {5, 4, 0}, c[3] = {3, 4, 0}, z[3] = {0, 0, 0};
    check(threat_agree(a, b) && !threat_agree(a, c) && !threat_agree(a, z), "agreeing is less than 45 degrees apart");
}

// 0x1b8938 writes one (any key): +8 the key, +4 value ^ key, +0xc value ^ the key's bytes turned round; 0x1b888c reads it
void guarded() {
    std::mt19937 rng(7);
    bool right = true, wrong = true;
    for (int i = 0; i < 20000; i++) {
        const std::int32_t v = i == 0 ? 0 : i == 1 ? -1 : static_cast<std::int32_t>(rng());
        const std::uint32_t key = rng(), u = static_cast<std::uint32_t>(v);
        const unsigned char bytes[4] = {static_cast<unsigned char>(key), static_cast<unsigned char>(key >> 8),
                                        static_cast<unsigned char>(key >> 16), static_cast<unsigned char>(key >> 24)};
        const std::uint32_t turned = static_cast<std::uint32_t>(bytes[0]) << 24 | static_cast<std::uint32_t>(bytes[1]) << 16 |
                                     static_cast<std::uint32_t>(bytes[2]) << 8 | bytes[3];
        std::int32_t out = 12345;
        right = right && guarded_int(u ^ key, key, u ^ turned, out) && out == v;
        out = 12345;
        wrong = wrong && !guarded_int(u ^ key, key, u ^ turned ^ 1u << (i % 32), out) && out == 12345;
    }
    check(right, "a guarded number reads back");
    check(wrong, "a broken one is none");
}

// Two pulses with a gap: what one hand feels, frame by frame, as tasm2vr.cpp plays them (clip: a weaker never cuts a
// stronger; a frame's buzz lasts 1.6 frames, 20 ms at least; nothing at 0.02 or less).
void pulses() {
    for (double frame : {1.0 / 120, 1.0 / 90, 1.0 / 72, 1.0 / 36}) {
        struct {
            double start = -1;
            float amp = 0, hold = 0, fade = 0;
            float at(double now) const {
                if (start < 0) return 0;
                const float t = static_cast<float>(now - start);
                return t < hold ? amp : t < hold + fade ? amp * (1 - (t - hold) / fade) : 0;
            }
        } c;
        const auto clip = [&](double now, float amp, float hold, float fade) {
            if (!(c.at(now) > amp)) c.start = now, c.amp = amp, c.hold = hold, c.fade = fade;
        };
        SecondPulse second;
        double until = -1, quiet = 0, quiet_most = 0;
        int begins = 0;
        bool strong = true;
        for (int i = 0; i * frame < 0.6; i++) {
            const double now = i * frame;
            if (const float s = second.take(now, true); s > 0) clip(now, s, kBehindHold2, kBehindFade2);
            if (i == 0) clip(now, 0.8f, kBehindHold, kBehindFade), second.set(true, now, 0.8f);
            const float a = c.at(now);
            if (a > 0.02f) {
                if (now > until + 1e-9) {
                    begins++;
                    strong = strong && a > 0.75f;
                    if (begins > 1) quiet_most = std::max(quiet_most, now - until);
                }
                until = now + std::max(0.02, frame * 1.6);
            }
            (void)quiet;
        }
        check(begins == 2 && strong, "behind is two pulses, each whole from its start");
        check(quiet_most >= 0.035, "with a gap between them a hand can feel");
    }
    SecondPulse s;
    check(s.take(5, true) == 0, "no second pulse of nothing");
    s.set(true, 10, 0.8f);
    check(s.take(10.1, true) == 0 && s.take(10.15, true) == 0.8f && s.take(10.2, true) == 0, "the second pulse, once");
    s.set(true, 10, 0.8f);
    s.set(false, 10.05, 0.5f);
    check(s.take(10.15, true) == 0, "a newer threat on a side takes its place");
    s.set(true, 10, 0.8f);
    check(s.take(10.05, false) == 0 && s.take(10.15, true) == 0, "the option or first person gone: none");
    s.set(true, 10, 0.8f);
    check(s.take(11, true) == 0 && s.take(11.1, true) == 0, "too late: none");
}

}  // namespace

int main() {
    by_hand();
    every_layout();
    shape();
    no_direction();
    the_blow();
    guarded();
    pulses();
    std::printf("threat_feel_test: %d checks, %d failed\n", g_run, g_failed);
    return g_failed == 0 ? 0 : 1;
}
