// SPDX-License-Identifier: GPL-3.0-or-later
// vr/glider.h (item 80) flown: called on the street, in a fall, sent off; the head steers only while the stick is pushed; curves, dives,
// walls, the street; numbers for delay, overshoot and jerk. tools/test_glider.py runs it.
#include <cstdio>
#include <cstdlib>
#include "vr/glider.h"
using namespace tvr;
using namespace tvr::glider;
static int g_all = 0, g_bad = 0;
#define CHECK(ok, ...) do { g_all++; if (!(ok)) g_bad++, std::printf("FAIL "), std::printf(__VA_ARGS__), std::printf("\n"); } while (0)
static unsigned s_dice = 7;
static float rnd(float a, float b) { return s_dice = s_dice * 1103515245u + 12345u, a + (b - a) * static_cast<float>((s_dice >> 8) & 0xffff) / 65535.0f; }
constexpr float kDt = 1 / 72.0f;
struct Sky {  // z up, m; `hand` -1: a mirrored world
    Glider g;
    In in;
    Vec3 at{0, 0, 0};
    float yaw = 0, pitch = 0, hand = 1, worst_step = 0, worst_acc = 0, low = 1e9f, street = 0, hit = 0;
    Vec3 his;
    void look() { in.right = hand, in.look = Vec3{std::sin(yaw) * std::cos(pitch) * hand, std::cos(yaw) * std::cos(pitch), std::sin(pitch)}; }  // (yaw: to the right)
    float nose() const { return std::atan2(g.nose.x * hand, g.nose.y); }
    void step(int n = 1) {
        for (int i = 0; i < n; i++) {
            look(), in.height = at.z - street;
            const Vec3 was = g.v;
            const bool rode = g.rides();
            g.step(in, his, kDt);
            if (g.rides()) {
                his = g.v, at = at + g.v * kDt;
                if (rode) worst_acc = std::max(worst_acc, quest::length(g.v - was) / kDt);
                low = std::min(low, at.z - street);
                if (at.z < street) {  // (the game's own mover holds him on the ground; how hard he met it, once the board has had a second)
                    if (g.t > 1) hit = std::max(hit, -g.v.z);
                    at.z = street, g.v.z = std::max(0.0f, g.v.z), his = g.v;
                }
            } else {  // (he stands or falls)
                if (at.z > street) his.z = std::max(-45.0f, his.z - 20 * kDt), at = at + his * kDt;
                if (at.z <= street) at.z = street, his = Vec3{};
            }
        }
    }
    void mount(float z = 0) { at.z = z, his = Vec3{}, look(), in.height = z - street, g.call(in, his); step(60); }
};
int main() {
    {  // the street: it comes under his feet in 0.7 s, lifts him a little, hovers there
        Sky s;
        s.look(), s.in.height = 0;
        CHECK(s.g.call(s.in, Vec3{}) && s.g.where == kComing && quest::length(s.g.off) > 10, "called: it comes from afar");
        float gone = 1e9f, jump = 0;
        Vec3 off = s.g.off;
        int n = 0;
        for (; n < 200 && !s.g.rides(); n++) s.step(), jump = std::max(jump, quest::length(s.g.off - off)), off = s.g.off, gone = std::min(gone, s.g.off.z);
        CHECK(std::fabs(static_cast<float>(n) * kDt - kComes) < 0.03f && jump < 1.2f && gone > -0.6f, "under his feet after %.2f s, no leap (%.2f m a frame), not through the street (%.2f)", static_cast<float>(n) * kDt, jump, gone);
        s.step(144);
        CHECK(std::fabs(s.at.z - kLift) < 0.05f && quest::length(s.g.v) < 0.05f, "it floats %.2f m up and stands (%.2f m/s)", s.at.z, quest::length(s.g.v));
        // the head is free while the stick rests
        const float nose = s.nose();
        const Vec3 at = s.at;
        for (int i = 0; i < 1440; i++) s.yaw = 2.5f * std::sin(static_cast<float>(i) * 0.05f), s.pitch = std::sin(static_cast<float>(i) * 0.031f), s.step();
        CHECK(std::fabs(s.nose() - nose) < 1e-3f && quest::length(s.at - at) < 0.05f, "20 s of looking round: the board does not turn (%.4f) nor wander (%.3f m)", s.nose() - nose, quest::length(s.at - at));
        // off on the street: set down
        s.look(), s.g.leave(s.in);
        CHECK(quest::length(s.g.parting(s.in)) < 6.01f && s.g.where == kGoing, "sent off");
        s.step(100);
        CHECK(!s.g.here(), "gone");
    }
    int ways = 0;
    {  // a fall: caught from any height and speed, softly, never into the street
        for (const float z : {6.0f, 12.0f, 40.0f, 150.0f}) for (const float down : {0.0f, 15.0f, 30.0f, 42.0f}) {
            Sky s;
            s.at.z = z, s.his = Vec3{4, 9, -down}, s.look(), s.in.height = z;
            s.g.call(s.in, s.his);
            const float left = z - down * s.g.comes - 10 * s.g.comes * s.g.comes, fast = down + 20 * s.g.comes;
            const bool reach = left - kLift > 1.2f * fast * fast / (2 * kCatchMost) + 0.1f * fast;  // (nearer than that he lands first)
            ways += reach;
            s.step(72 * 5);
            CHECK(!reach || (s.low > 0.05f && s.g.rides()), "from %.0f m at %.0f m/s: %.2f m over the street at the lowest", z, down, s.low);
            CHECK(!reach || s.worst_acc < kCatchMost * 1.25f, "... %.0f m/s2 at most", s.worst_acc);
            if (z > 100) CHECK(s.worst_acc < 60, "high up it is soft: %.0f m/s2", s.worst_acc);
        }
    }
    CHECK(ways >= 11, "... %d of 16 falls are caught", ways);
    float delay = 0;
    for (const float hand : {1.0f, -1.0f}) {  // on the way: speed, curves after his look, no swinging past it
        Sky s;
        s.hand = hand;
        s.mount(60), s.in.y = 1, s.step(72 * 4);
        CHECK(std::fabs(quest::length(s.g.v) - kCruise) < 0.5f && std::fabs(s.g.v.z) < 0.3f, "stick ahead: %.1f m/s, level", quest::length(s.g.v));
        for (const float to : {0.35f, 1.2f, -1.57f, 2.8f}) for (const bool boost : {false, true}) {
            s.in.boost = boost, s.step(200);
            const float from = s.yaw;
            s.yaw += to;
            float over = 0;
            int first = -1, there = -1;
            for (int i = 0; i < 72 * 5; i++) {
                s.step();
                float left = std::remainder(s.yaw - s.nose(), 6.2831853f) * (to > 0 ? 1.0f : -1.0f);
                if (first < 0 && std::fabs(std::remainder(s.nose() - from, 6.2831853f)) > 0.02f) first = i;
                if (there < 0 && left < 0.05f) there = i;
                over = std::max(over, -left);
            }
            const Vec3 w = s.g.v * (1 / quest::length(s.g.v));
            CHECK(first >= 0 && first <= 9 && over < 0.06f && there > 0, "a look %.2f aside%s: begun after %d frames, there after %.2f s, %.3f past it", to, boost ? " in the boost" : "", first, there * kDt, over);
            CHECK(dot3(w, s.g.nose) > 0.995f, "... and he flies where its nose points (%.3f)", dot3(w, s.g.nose));
            delay = std::max(delay, first * kDt);
        }
        s.in.boost = false;
        CHECK(s.worst_acc < 75, "no jerk: %.0f m/s2 at most", s.worst_acc);
        const float bank_way = s.g.bank;
        s.yaw += 1.5f, s.step(14);
        CHECK(s.g.bank - bank_way > 0.08f, "a curve to the right: its right side goes down (%.2f), in a mirrored world too", s.g.bank);
        // small nods change nothing; up climbs, down dives and pulls out over the street
        s.step(200), s.pitch = -0.10f, s.step(144);
        CHECK(std::fabs(s.g.v.z) < 0.3f, "a glance a little down flies level");
        s.pitch = 0.9f, s.step(144);
        CHECK(s.g.v.z > 10, "looking up climbs: %.1f m/s", s.g.v.z);
        s.low = 1e9f, s.pitch = -1.3f, s.in.boost = true, s.step(72 * 12);
        CHECK(s.low > 0.10f && s.at.z < 2, "a dive straight at the street in the boost: %.2f m at the lowest, then along it", s.low);
        CHECK(quest::length(s.g.v) > kBoost - 2, "... as fast as before: %.1f m/s", quest::length(s.g.v));
        // stick let go: he slows and hovers
        s.in.boost = false, s.pitch = 0, s.in.y = 0;
        int stop = 0;
        for (; stop < 720 && quest::length(s.g.v) > 0.5f; stop++) s.step();
        CHECK(stop * kDt > 0.8f && stop * kDt < 4.0f, "stick let go: it stands after %.1f s", stop * kDt);
        // back and aside
        const float n0 = s.nose();
        s.in.y = -1, s.step(144);
        CHECK(std::fabs(dot3(s.g.v, s.g.nose) + kBack) < 0.5f && std::fabs(s.nose() - n0) < 0.02f, "stick back: slowly backwards");
        s.in.y = 0, s.in.x = 1, s.yaw += 1, s.step(144);
        CHECK(std::fabs(quest::length(s.g.v) - kSide) < 0.5f && std::fabs(std::remainder(s.nose() - n0, 6.2831853f)) < 0.02f && s.g.v.x * hand * std::cos(n0) - s.g.v.y * std::sin(n0) > 10, "stick aside: aside to the right, the nose stays");
        s.in.x = 0, s.in.y = 1, s.yaw = s.nose(), s.step(200);
        const float w0 = s.g.turn;
        s.in.lean = 1, s.step(12);
        CHECK(std::fabs(w0) < 0.02f && s.g.turn > 0.25f, "a lean to the right curves to the right (%.2f, then %.2f rad/s)", w0, s.g.turn);
    }
    {  // walls: along them, never in; anything at all: numbers stay sound
        Sky s;
        s.mount(30), s.in.y = 1, s.step(200), s.in.wall = Vec3{0, -1, 0}, s.step(10);
        CHECK(s.g.v.y < 0.01f, "into a wall: no further");
        s.yaw = 1.0f, s.step(100);
        CHECK(s.g.v.x > 8 && s.g.v.y < 0.01f, "... along it: %.1f m/s", s.g.v.x);
        bool sound = true;
        float hit = 0;
        for (int k = 0; k < 400; k++) {
            Sky r;
            r.hand = rnd(0, 1) < 0.5f ? 1.0f : -1.0f, r.at.z = rnd(0, 80), r.his = Vec3{rnd(-40, 40), rnd(-40, 40), rnd(-45, 20)}, r.look(), r.in.height = r.at.z;
            r.g.call(r.in, r.his);
            for (int i = 0; i < 400; i++) {
                if (rnd(0, 1) < 0.05f) r.yaw = rnd(-3, 3), r.pitch = rnd(-1.57f, 1.57f), r.in.x = rnd(-1, 1), r.in.y = rnd(-1, 1), r.in.boost = rnd(0, 1) < 0.3f, r.in.lean = rnd(-1, 1), r.in.crouch = rnd(0, 1);
                if (rnd(0, 1) < 0.004f) r.g.leave(r.in);
                if (rnd(0, 1) < 0.01f) r.g.call(r.in, r.his);
                r.in.body = rnd(0, 1) < 0.002f;
                r.step();
                sound = sound && glide::sound(r.g.v) && glide::sound(r.g.nose) && std::fabs(quest::length(r.g.nose) - 1) < 1e-3f && quest::length(r.g.v) < 75 && std::isfinite(r.g.bank + r.g.tip + r.g.push) && std::fabs(r.g.bank) <= kBankMost + 0.01f && r.at.z > -0.01f;
            }
            hit = std::max(hit, r.hit);
        }
        CHECK(sound, "160,000 steps of anything: the numbers stay sound");
        CHECK(hit < 6, "... and the street is never met hard: %.1f m/s at most", hit);
        Sky b;
        b.in.body = true, b.look();
        CHECK(!b.g.call(b.in, Vec3{}) && !b.g.here(), "the game holds him: it does not come");
        b.in.body = false, b.mount(20), b.in.body = true, b.step(2);
        CHECK(b.g.where == kGoing, "... and goes as a film begins");
    }
    {  // hovering, he turns his whole body: his feet cannot turn on it, so it comes round under him; a small turn leaves it still
        for (const float side : {1.0f, -1.0f}) {
            for (const float far : {0.7f, 1.2f, 2.0f, 3.0f}) {
                Sky b;
                b.mount(20), b.step(140);
                const Vec3 nose = b.g.nose, aside = cross3(b.in.up, nose) * -b.in.right * side;
                b.in.chest = nose * std::cos(far) + aside * std::sin(far);
                float fastest = 0, jerk = 0, was = 0;
                for (int i = 0; i < 360; i++) b.step(), fastest = std::max(fastest, std::fabs(b.g.turn)), jerk = std::max(jerk, std::fabs(b.g.turn - was)), was = b.g.turn;
                const float off = std::acos(std::clamp(dot3(b.g.nose, b.in.chest), -1.0f, 1.0f));
                if (far < 0.87f) CHECK(std::fabs(off - far) < 0.01f, "his chest %.1f rad off: the board stays (%.2f)", far, off);
                else CHECK(off < 0.36f && fastest < 1.6f && jerk < 0.25f, "his chest %.1f rad off: it comes round under him (%.2f left, %.2f rad/s, %.2f a frame)", far, off, fastest, jerk);
                CHECK(quest::length(b.g.v) < 0.1f, "... on the spot");
            }
        }
        for (const float push : {0.0f, 0.5f, 1.0f}) {
            float g0, r0, g1, r1;
            jet_sound(push, 20, 0, g0, r0), jet_sound(push, 20, 15, g1, r1);
            CHECK(g0 > 0.15f && g0 <= 1 && g1 < g0 * 0.5f && g1 > 0.05f && r0 >= 0.5f && r0 <= 1.8f, "its sound: %.2f under him, %.2f from 15 m, rate %.2f", g0, g1, r0);
        }
    }
    std::printf("glider_test: %d checks, %d failed; the nose answers a look within %.0f ms\n", g_all, g_bad, delay * 1000);
    return g_bad != 0;
}
