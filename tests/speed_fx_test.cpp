// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 101): the Flash's speed effects, their rules (vr/speed_fx.h). tools/test_speed_fx.py builds it whole and broken.
#include <cstdio>
#include <map>

#include "vr/speed_fx.h"
using namespace tvr::speed_fx;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float angle_of(const Vec3& eye, const Vec3& look, const Vec3& p) {
    const Vec3 d = p - eye;
    return std::acos(std::clamp(dot(d, look) / quest::length(d), -1.0f, 1.0f)) * 57.29578f;
}

int main() {
    const Vec3 eye{0, 1.7f, 0};
    for (const int mode : {1, 2}) for (int hz : {72, 120}) {
        Vec3 eye{0, 1.7f, 0};  // (he goes, the street stands)
        Street s;
        Seen out[Street::kMost];
        float yaw = 0, least = 180, close = 1e9f, most = 0, up = 0;
        long seen = 0, frames = 0;
        int many = 0;
        float was[Street::kMost] = {};
        Vec3 at_was[Street::kMost];
        int n_was = 0;
        float stands = 0;
        for (int f = 0; f < hz * 20; f++) {
            const float t = static_cast<float>(f) / static_cast<float>(hz);
            yaw = 1.8f * std::sin(0.7f * t);  // he looks about, to the sides and back
            const Vec3 look{-std::sin(yaw) * std::cos(0.4f * std::sin(t)), std::sin(0.4f * std::sin(t)), -std::cos(yaw) * std::cos(0.4f * std::sin(t))};
            const float turn = 0.5f * std::sin(0.3f * t) + 1.3f * std::floor(t / 0.7f);  // (corners: what stood beside his way is before him)
            const Vec3 v = Vec3{-std::sin(turn), 0, -std::cos(turn)} * 31.0f;
            const float dt = 1.0f / static_cast<float>(hz);
            eye = eye + v * dt;
            const int n = s.step(mode, eye, look, v, dt, out);
            many = std::max(many, n), seen += n > 0, frames++;
            for (int i = 0; i < n; i++) {
                for (int k = 0; k <= 20; k++) {
                    const Vec3 p = out[i].from + (out[i].to - out[i].from) * (static_cast<float>(k) / 20);
                    least = std::min(least, angle_of(eye, look, p)), close = std::min(close, quest::length(p - eye));
                }
                most = std::max(most, out[i].alpha);
                for (int j = 0; j < n_was; j++) if (quest::length(at_was[j] - out[i].from) < 1e-3f) up = std::max(up, out[i].alpha - was[j]), stands++;
            }
            n_was = n;
            for (int i = 0; i < n; i++) was[i] = out[i].alpha, at_was[i] = out[i].from;
        }
        CHECK(least >= kClear - 1, "mode %d: the middle of the view stays clear (%g degrees)", mode, least);
        CHECK(close >= kNear - 0.02f, "mode %d: nothing close to his eyes (%g m)", mode, close);
        CHECK(many <= much(mode).lines && many > 1, "mode %d: %d lines at most", mode, many);
        CHECK(most <= much(mode).alpha + 1e-4f && most > 0.6f * much(mode).alpha, "mode %d: alpha %g", mode, most);
        CHECK(up < 0.2f, "mode %d: none comes up at once (%g a frame)", mode, up);
        CHECK(stands > 200, "mode %d: they stand in the street (%g)", mode, stands);
        CHECK(seen * 2 > frames, "mode %d: he sees some of them (%ld of %ld frames)", mode, seen, frames);
    }
    {  // slow, off
        Street s;
        Seen out[Street::kMost];
        int n = 0;
        for (int f = 0; f < 200; f++) n += s.step(2, eye, {0, 0, -1}, {0, 0, -9}, 0.014f, out);
        CHECK(n == 0, "not at 9 m/s");
        for (int f = 0; f < 200; f++) n += s.step(0, eye, {0, 0, -1}, {0, 0, -31}, 0.014f, out);
        CHECK(n == 0, "Off is off");
        for (int f = 0; f < 200; f++) n += s.step(1, eye, {0, 0, -1}, {std::nanf(""), 0, -31}, 0.014f, out);
        CHECK(n == 0, "no number, no line");
        CHECK(much(1).lines < much(2).lines && much(1).alpha < much(2).alpha && much(1).alpha <= 0.5f, "Light is less than Full");
    }
    for (const int mode : {0, 1, 2}) {  // the arms
        Arm a;
        Seen out[Arm::kMost];
        int most = 0, on = 0, shapes = 0, sees = 0, all = 0;
        float jump = 0, off = 0, was = 0;
        for (int f = 0; f < 72 * 20; f++) {
            const Vec3 wrist{0.2f, 1.2f, -0.3f}, elbow{0.25f, 1.1f, -0.05f}, bone = (elbow - wrist) * (1 / quest::length(elbow - wrist));
            const int n = a.step(mode, wrist, elbow, eye, 1, 10 + f / 72.0, out);
            most = std::max(most, n), on += n > 0;
            for (int i = 0; i < n; i++) {
                off = std::max(off, std::max(quest::length(cross(out[i].from - wrist, bone)), quest::length(cross(out[i].to - wrist, bone))));
                CHECK(quest::length(out[i].to - out[i].from) > 0.4f * quest::length(elbow - wrist) && dot(out[i].to - out[i].from, bone) > 0 && dot(elbow - out[i].to, bone) > -1e-3f && dot(out[i].from - wrist, bone) > -1e-3f, "arm: along it");
                shapes |= 1 << out[i].shape;
                // the side it is on (powers_stroke's own way of turning it) against the way to his eye
                Vec3 x = cross(Vec3{0, 1, 0}, bone);
                x = x * (1 / quest::length(x));
                const Vec3 side = x * std::cos(out[i].turn) + cross(bone, x) * std::sin(out[i].turn);
                Vec3 to = eye - (wrist + elbow) * 0.5f;
                to = to - bone * dot(to, bone);
                sees += dot(side, to) > 0, all++;
            }
            const float is = n > 0 ? out[0].alpha : 0;
            if (mode == 1) jump = std::max(jump, std::fabs(is - was));
            was = is;
        }
        CHECK(most == much(mode).strokes && (mode == 0) == (on == 0), "arm, mode %d: %d strokes", mode, most);
        CHECK(jump < 0.2f, "arm: it fades, it does not blink (%g)", jump);
        CHECK(off < 1e-3f, "arm: on his arm (%g m)", off);
        CHECK(mode == 0 || (shapes == 15 && sees * 10 > all * 8), "arm: every shape comes, mostly on the side he sees (%d, %d of %d)", shapes, sees, all);
        CHECK(mode != 1 || (on > 72 * 4 && on < 72 * 17), "arm, Light: now and then (%d frames)", on);
    }
    for (const float side : {0.0f, 1.0f, 2.6f, 3.1415927f}) {  // he runs and looks aside, back: lines there too, none that goes out at once
        Street s;
        Seen out[Street::kMost];
        Vec3 eye{0, 1.7f, 0};
        const Vec3 look{std::sin(side), 0, -std::cos(side)}, v{0, 0, -31};
        std::map<float, float> was;
        float down = 0;
        long seen = 0;
        for (int f = 0; f < 120 * 10; f++) {
            eye = eye + v * (1 / 120.0f);
            const int n = s.step(2, eye, look, v, 1 / 120.0f, out);
            std::map<float, float> is;
            for (int i = 0; i < n; i++) is[out[i].from.z + 1000 * out[i].turn] = out[i].alpha;
            for (const auto& [k, a] : was) down = std::max(down, a - (is.count(k) ? is[k] : 0.0f));
            for (int i = 0; i < n; i++) {  // (in the headset's picture, not behind his head)
                const Vec3 d = (out[i].from + out[i].to) * 0.5f - eye;
                seen += dot(d, look) > 0.6f * quest::length(d);
            }
            was = is;
        }
        std::printf("looking %.1f rad from his way: %.1f lines a frame\n", static_cast<double>(side), static_cast<double>(seen) / 1200);
        CHECK(seen > 1200 * 2, "looking %g: lines there (%ld)", side, seen);
        CHECK(down < 0.25f, "looking %g: none goes out at once (%g a frame)", side, down);
    }
    {  // under a foot
        Ground g;
        Seen out[Ground::kMost];
        float was = 0, jump = 0, most = 0;
        int frames = 0;
        g.down({3, 0, 5}, {0, 2, 0}, 1, 10);
        for (int f = 0; f < 72; f++) {
            const int n = g.step(1, 10 + f / 72.0, out);
            const float is = n > 0 ? out[0].alpha : 0;
            jump = std::max(jump, std::fabs(is - was)), most = std::max(most, is), was = is, frames += n > 0;
            if (n > 0) CHECK(quest::length(out[0].from - Vec3{3, 0, 5}) < 1e-4f && quest::length(out[0].to - Vec3{3, 1, 5}) < 1e-4f, "a mark stands where the foot was, out of the ground");
        }
        CHECK(most > 0.35f && most <= 0.5f && jump < 0.25f && frames > 12 && frames < 24, "a mark comes and goes (%g, %g a frame, %d frames)", most, jump, frames);
        g.down({3, 0, 5}, {0, 0, 0}, 1, 20), g.down({std::nanf(""), 0, 5}, {0, 1, 0}, 1, 20), g.down({3, 0, 5}, {0, 1, 0}, 0, 20);
        CHECK(g.step(2, 20.05, out) == 0, "no way out of the ground, no place, no speed: no mark");
        for (int i = 0; i < 40; i++) g.down({static_cast<float>(i), 0, 0}, {0, 1, 0}, 1, 30 + 0.01 * i);
        CHECK(g.step(2, 30.42, out) == Ground::kMost && g.step(0, 30.42, out) == 0, "no more than six; Off: none");
        g.clear();
        CHECK(g.step(2, 30.42, out) == 0, "gone");
    }
    {  // the lightning behind him
        Wake w;
        Seen out[Wake::kKept];
        Vec3 at{0, 1, 0};
        double now = 10;
        int n = 0, most = 0;
        float jump = 0, gap = 0;
        std::map<float, float> was;
        for (int f = 0; f < 72 * 4; f++, now += 1 / 72.0) {
            at = at + Vec3{0.1f * std::sin(0.1f * static_cast<float>(f)), 0, -31.0f / 72};
            n = w.step(true, at, 0.5f, now, out), most = std::max(most, n);
            std::map<float, float> is;
            for (int i = 0; i < n; i++) is[out[i].from.z] = out[i].alpha;
            for (const auto& [k, a] : is) jump = std::max(jump, std::fabs(a - (was.count(k) ? was[k] : 0.0f)));
            was = is;
            if (f < 40) continue;
            for (int i = 0; i < n; i++) {  // each begins where another ends, but the oldest; one ends at him
                float d = quest::length(out[i].to - at);
                for (int k = 0; k < n; k++) if (k != i) d = std::min(d, quest::length(out[i].to - out[k].from));
                gap = std::max(gap, d);
            }
        }
        CHECK(most >= 4 && jump < 0.2f && gap < 0.45f, "a chain without gaps, no piece comes at once (%d, %g a frame, %g m)", most, jump, gap);
        at = at + Vec3{300, 0, 0};
        float longest = 0;
        for (int f = 0; f < 60; f++, now += 1 / 72.0) {
            at = at + Vec3{0, 0, -31.0f / 72}, n = w.step(true, at, 0.5f, now, out);
            for (int i = 0; i < n; i++) longest = std::max(longest, quest::length(out[i].to - out[i].from));
        }
        CHECK(longest < 5, "put elsewhere: no stroke across the city (%g m)", longest);
        for (int f = 0; f < 40; f++, now += 1 / 72.0) n = w.step(false, at, 0.5f, now, out);
        CHECK(n == 0, "over: it goes out");
        for (int f = 0; f < 60; f++, now += 1 / 72.0) n = w.step(true, at, 0.5f, now, out);
        CHECK(n == 0, "he stands: none");
    }
    {  // a hand
        Hand h;
        Seen o;
        const Vec3 look{0, 0, -1};
        bool any = false;
        for (int f = 0; f < 60; f++) any = h.step(1, {0.5f, 1.2f, 0}, eye, look, 1, 10 + f / 72.0, o) || any;
        CHECK(!any, "a hand that is still has no trail");
        for (int f = 0; f < 20; f++) any = h.step(1, {0.5f + 0.02f * static_cast<float>(f % 2), 0.7f + 0.07f * static_cast<float>(f), 0}, eye, look, 1, 11 + f / 72.0, o);
        CHECK(any && quest::length(o.to - o.from) <= kTrailMost + 1e-3f && o.to.y < o.from.y && o.alpha <= 0.5f, "a fast one at his side has one, behind it (%g)", o.alpha);
        Hand p;
        any = false;
        for (int f = 0; f < 20; f++) any = p.step(2, {0.1f, 1.6f, -0.2f - 0.07f * static_cast<float>(f)}, eye, look, 1, 11 + f / 72.0, o) || any;
        CHECK(!any, "a blow straight ahead: the middle stays clear");
        Hand q;
        for (int f = 0; f < 20; f++) any = q.step(0, {0.5f, 0.7f + 0.07f * static_cast<float>(f), 0}, eye, look, 1, 11 + f / 72.0, o) || any;
        CHECK(!any, "Off is off");
    }
    printf("speed_fx_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
