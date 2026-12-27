// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "gl/scene_size.h"
#include "vr/eye_guard.h"

using namespace tvr::glx;
int bad = 0, cases = 0;
void check(bool ok, const char* what, int a = 0, int b = 0) {
    cases++;
    if (!ok && ++bad < 20) std::printf("FAIL: %s (%d %d)\n", what, a, b);
}
int main() {
    const int rows[] = {720, 900, 1080, 1260, 1440};
    for (int r : rows) {
        const SceneSize s = scene_size(r, 1680, 1760);
        const double dots = double(s.w) * s.h, want = double(r) * r * 16 / 9;
        std::printf("%d rows: %dx%d, %.2f of the eye's dots across, %.2f down (16:9 gave %.2f and %.2f)\n", r, s.w, s.h,
                    s.w / 1680.0, s.h / 1760.0, r * 16 / 9 / 1680.0, r / 1760.0);
        check(std::abs(dots / want - 1) < (r == 1260 ? 0.06 : 0.02), "as many dots as the 16:9 picture", s.w, s.h);
        check(std::abs(double(s.w) / s.h - 1680.0 / 1760) < 0.01, "the eye's shape", s.w, s.h);
        check(s.w % 8 == 0 && s.h % 8 == 0, "whole blocks", s.w, s.h);
    }
    check(scene_size(2160, 1680, 1760).h <= 2200, "never far past the eye's size");
    check(scene_size(1260, 1680, 1760).w == 1680 && scene_size(1260, 1680, 1760).h == 1760, "the default: the eye's own size");
    check(scene_size(1080, 0, 0).w == 0, "no headset size: the game's own");
    const int gw = 1920, gh = 1080, pw = 1640, ph = 1720;
    const Rect all = scale_rect({0, 0, gw, gh}, gw, gh, pw, ph);
    check(all.x == 0 && all.y == 0 && all.w == pw && all.h == ph, "the whole picture stays whole", all.w, all.h);
    std::srand(3);
    for (int i = 0; i < 200000; i++) {
        const int x = std::rand() % 2400 - 240, y = std::rand() % 1400 - 160, w = 1 + std::rand() % 1900, h = 1 + std::rand() % 1000;
        const Rect a = scale_rect({x, y, w, h}, gw, gh, pw, ph), b = scale_rect({x + w, y, 50, h}, gw, gh, pw, ph);
        check(a.w >= 1 && a.h >= 1, "a rectangle keeps a dot", a.w, a.h);
        check(a.x + a.w == b.x || a.w == 1, "two that met still meet", a.x + a.w, b.x);
        check(std::abs(a.x - double(x) * pw / gw) <= 0.5001 && std::abs(a.y - double(y) * ph / gh) <= 0.5001, "its place", x, a.x);
    }
    const Rect same = scale_rect({3, 4, 5, 6}, gw, gh, gw, gh);
    check(same.x == 3 && same.h == 6, "the same size: untouched");
    check(scale_rect({0, 0, 0, 0}, gw, gh, pw, ph).w == 0, "empty stays empty");
    // 0.6.6: the eyes' one frustum, the scene's size and the columns handed to an eye, at any spare. A Quest 3's fields of
    // view, others', wider and narrower.
    const float deg = 0.01745329f;
    const float fields[][4] = {{-54, 40, 44, -55}, {-52, 43, 48, -50}, {-45, 45, 46, -46}, {-57, 38, 40, -58}};
    for (const auto& q : fields) {
        const float fov[2][4] = {{q[0] * deg, q[1] * deg, q[2] * deg, q[3] * deg}, {-q[1] * deg, -q[0] * deg, q[2] * deg, q[3] * deg}};
        const EyeCorners c = eye_corners(fov);
        for (int p : {60, 80, 100, 125, 150}) {
            const int ew = p > 100 ? (1680 * p / 100) & ~1 : 1680, eh = p > 100 ? (1760 * p / 100) & ~1 : 1760;  // (xr_openxr.cpp)
            int hand = 0;
            const SceneSize s = eyes_scene_size(ew, eh, std::min(1.0, p / 100.0), fov, hand);
            check(s.w > 0 && s.w <= 4096 && s.h <= 4096 && hand > 0 && hand <= s.w && (s.w % 8 == 0 || s.w == hand), "the sizes", s.w, hand);
            if (p >= 100 && s.w < 4096) check(s.h == eh && hand == ew, "100% and over: dot for dot", s.h, hand);
            for (float spare = kSpareStill; spare <= kSpareMost + 0.01f; spare += 0.25f) {
                const EyesFrustum f = eyes_frustum(c, spare, spare);
                check(f.ok, "a frustum");
                int dots[2][2];
                for (int e = 0; e < 2; e++) {
                    float x0 = 0, x1 = 0;
                    eye_columns(c, f.pitch, e, spare, -f.tan_h, f.tan_h, x0, x1);
                    eye_dots(x0, x1, s.w, hand, dots[e]);
                    check(dots[e][1] - dots[e][0] == hand, "as many columns at any spare", dots[e][1] - dots[e][0], hand);
                    check(dots[e][0] >= 0 && dots[e][1] <= s.w, "inside the picture", dots[e][0], dots[e][1]);
                    // every direction the eye sees is in its columns and in the rows, with the spare to spare
                    float least = 99, least_v = 99;
                    for (int i = 0; i <= 20; i++) {
                        for (int j = 0; j <= 20; j++) {
                            const float x = std::tan(fov[e][0]) + (std::tan(fov[e][1]) - std::tan(fov[e][0])) * i / 20;
                            const float y = std::tan(fov[e][3]) + (std::tan(fov[e][2]) - std::tan(fov[e][3])) * j / 20;
                            const float cp = std::cos(f.pitch), sp = std::sin(f.pitch);
                            const float py = cp * y - sp, pz = -sp * y - cp;
                            const float sx = std::atan(x / -pz), sy = std::atan(py / -pz);
                            const float l = std::atan((2.0f * dots[e][0] / s.w - 1) * f.tan_h), r = std::atan((2.0f * dots[e][1] / s.w - 1) * f.tan_h);
                            least = std::min({least, (sx - l) / deg, (r - sx) / deg});
                            least_v = std::min(least_v, std::atan(f.tan_v) / deg - std::fabs(sy) / deg);
                        }
                    }
                    check(least > spare - 0.12f && least_v > spare - 0.01f, "a direction in its columns and rows, the spare past it",
                          int(least * 100), int(least_v * 100));
                }
                check(std::abs(dots[0][0] - (s.w - dots[1][1])) <= 1, "the eyes alike, mirrored", dots[0][0], dots[1][1]);
                if (&q == &fields[0] && p == 100 && (spare == kSpareStill || spare == 10.0f)) {
                    // dots a degree in the middle: the picture's over its tangents
                    const double across = s.w / (2.0 * f.tan_h) * deg, down = s.h / (2.0 * f.tan_v) * deg;
                    std::printf("  a Quest 3, %.0f deg to spare: %.1f x %.1f deg, the scene %dx%d (0.6.4: 1872x1968), columns %d..%d and "
                                "%d..%d, %.1f x %.1f dots a degree in the middle (0.6.4: 6.4 x 9.0)\n", spare, 2 * std::atan(f.tan_h) / deg,
                                2 * std::atan(f.tan_v) / deg, s.w, s.h, dots[0][0], dots[0][1], dots[1][0], dots[1][1], across, down);
                    check(double(s.w) * s.h < 1.03 * 1872 * 1968, "100%: no more dots to draw than 0.6.4's", s.w, s.h);
                    if (spare == kSpareStill) check(across > 9.4 && down > 10.4, "sharper both ways", int(across * 10), int(down * 10));
                }
            }
        }
    }
    {
        int d[2];
        eye_dots(-1, 1, 1000, 600, d);
        check(d[0] == 0 && d[1] == 1000, "a wider view than planned: all of it", d[0], d[1]);
        eye_dots(-1, 0.1f, 1000, 600, d);
        check(d[0] == 0 && d[1] == 600, "at the edge", d[0], d[1]);
        int hand = 1;
        const float none[2][4] = {};
        check(eyes_scene_size(1680, 1760, 1.0, none, hand).w == 0 && hand == 0, "no fields of view: none");
        // a camera that did not draw with the planned frustum: the columns by what it drew
        const float fov[2][4] = {{-54 * deg, 40 * deg, 44 * deg, -55 * deg}, {-40 * deg, 54 * deg, 44 * deg, -55 * deg}};
        const EyeCorners c = eye_corners(fov);
        float x0 = 0, x1 = 0;
        eye_columns(c, 0, 0, 6, -4, 4, x0, x1);
        check(std::fabs(x0 * 4 + std::tan(60 * deg)) < 0.01f && std::fabs(x1 * 4 - std::tan(46 * deg)) < 0.01f, "a wider camera", int(x0 * 1000), int(x1 * 1000));
        eye_columns(c, 0, 0, 6, 0, 0, x0, x1);
        check(x0 == -1 && x1 == 1, "no camera's frustum: the whole");
        eye_columns(c, 0, 0, 6, std::nanf(""), 1, x0, x1);
        check(x0 == -1 && x1 == 1, "not a number: the whole");
    }
    // 0.6.6 the spare by the head's turn: the owner's app makes 36 frames a second, each shown as it is at its own time and
    // again (SpaceWarp) half a frame later, its pose foretold 45 ms before with the turn rate of then; and one frame late
    // in between (shown twice more). How far the view then is from the picture's, against what the picture has to spare.
    {
        struct Turn { float speed, rise; bool late; };  // degrees a second, seconds to reach it
        const Turn turns[] = {{60, 0.15f, true}, {100, 0.15f, true}, {150, 0.15f, true}, {200, 0.2f, false}, {250, 0.2f, false}, {300, 0.25f, false}};
        for (const Turn& t : turns) {
            float worst_new = 99, worst_3 = 99, spare_most = 0, before = 0;
            int changes = 0;
            const auto yaw = [&](float at) {  // eased in, held 0.5 s, eased out
                const float a = std::clamp(at / t.rise, 0.0f, 1.0f), hold = t.rise + 0.5f;
                const float in = t.speed * t.rise * (a * a * a - 0.5f * a * a * a * a);
                if (at <= t.rise) return in;
                if (at <= hold) return t.speed * t.rise * 0.5f + t.speed * (at - t.rise);
                const float b = std::clamp((at - hold) / t.rise, 0.0f, 1.0f);
                return t.speed * t.rise * 0.5f + t.speed * 0.5f + t.speed * t.rise * (b - (b * b * b - 0.5f * b * b * b * b));
            };
            // (wherever in a frame's time the turn begins)
            for (int phase = 0; phase < 8; phase++) {
            SpareView v;
            float last = 0;
            int turned = 0;
            for (int i = 0; i < 40; i++) v.step(0, 0, 0, 1 / 36.0f);
            check(std::fabs(v.across - kSpareStill) < 0.1f && std::fabs(v.down - kSpareStill) < 0.1f, "a still head: the least", int(v.across * 100));
            before = v.across;
            for (int i = 0; i < 80; i++) {
                const float shown = (i + phase / 8.0f) / 36.0f - 0.2f, known = shown - 0.045f;
                const float foretold = yaw(std::max(0.0f, known)) + (yaw(std::max(0.0f, known)) - yaw(std::max(0.0f, known - 0.01f))) * 4.5f;
                v.step((foretold - last) * 36.0f, 0, 0, 1 / 36.0f);
                last = foretold;
                spare_most = std::max(spare_most, v.across);
                turned += std::fabs(v.across - before) > 0.01f || std::fabs(v.across - v.down) > 0.01f ? 1 : 0;
                before = v.across;
                const float again[4] = {0, 1 / 72.0f, 2 / 72.0f, 3 / 72.0f};
                for (int k = 0; k < (t.late ? 4 : 2); k++) {
                    const float off = std::fabs(yaw(std::max(0.0f, shown + again[k])) - foretold);
                    worst_new = std::min(worst_new, v.across - off);
                    worst_3 = std::min(worst_3, 3.0f - off);
                }
            }
            for (int i = 0; i < 60; i++) {
                v.step(0, 0, 0, 1 / 36.0f);
                turned += std::fabs(v.across - before) > 0.01f ? 1 : 0;
                before = v.across;
            }
            check(v.across < kSpareStill + 0.1f, "back to the least after it", int(v.across * 100));
            changes = std::max(changes, turned);
            }
            std::printf("  a turn of %.0f deg/s in %.2f s%s: %.1f deg still to spare at the worst (up to %.1f had; with 0.6.1's 3: %.1f), "
                        "the frustum changed %d times in it\n",
                        t.speed, t.rise, t.late ? ", frames shown twice as long" : "", worst_new, spare_most, worst_3, changes);
            check(worst_new > 0, "no black edge in a turn", int(t.speed), int(worst_new * 100));
            if (t.speed >= 80) check(spare_most >= 10.0f, "0.6.4's 10 degrees and more in a turn", int(t.speed), int(spare_most * 100));
            // (a frustum that changes has no motion for the headset's own frames: never more than up once and down once)
            check(changes <= 2, "the frustum changes twice a turn at the most", int(t.speed), changes);
        }
        {  // a head that nods and sways as a resting one does: never a change; nor in a slow look round
            SpareView v;
            for (int i = 0; i < 40; i++) v.step(0, 0, 0, 1 / 36.0f);
            int changes = 0;
            float before = v.across, before_down = v.down;
            for (int i = 0; i < 3600; i++) {
                const float at = i / 36.0f;
                v.step(15 * std::sin(2.1f * at), 15 * std::sin(3.7f * at + 1), 30 * std::sin(1.3f * at + 2), 1 / 36.0f);
                changes += v.across != before || v.down != before_down ? 1 : 0;
                before = v.across, before_down = v.down;
            }
            check(changes == 0, "an idling head: the frustum stays", changes);
            for (int i = 0; i < 360; i++) v.step(24, 0, 0, 1 / 36.0f);
            check(v.across == before, "a slow look round: it stays", int(v.across * 100));
            // looking about for ten seconds, half a second's rest between the turns: wide all the while
            for (int i = 0; i < 360; i++) {
                v.step(i % 36 < 18 ? 120 : 0, 0, 0, 1 / 36.0f);
                changes += v.across != before ? 1 : 0;
                before = v.across;
            }
            check(changes == 1, "turns one after the other: wide all the while", changes);
        }
        // 1.0.1 (option turn_sharp; the owner: "the picture blurs when the head moves"): as many dots a degree while he
        // looks round as while he holds still, and no dark edge in a frame shown on time, whatever the turn
        for (const float speed : {30.0f, 60.0f, 80.0f, 100.0f, 150.0f, 200.0f, 250.0f, 300.0f}) {
            const float rise = speed > 250 ? 0.25f : speed > 150 ? 0.2f : 0.15f;
            const auto yaw = [&](float at) {
                const float a = std::clamp(at / rise, 0.0f, 1.0f);
                return at <= rise ? speed * rise * (a * a * a - 0.5f * a * a * a * a) : speed * rise * 0.5f + speed * (at - rise);
            };
            int wide = 0, changes = 0;
            float worst = 99, worst_late = 99;
            for (int phase = 0; phase < 8; phase++) {
                SpareView s;
                s.sharp = true;
                for (int i = 0; i < 40; i++) s.step(0, 0, 0, 1 / 36.0f);
                float last = 0, before = s.across;
                int turned = 0;
                for (int i = 0; i < 40; i++) {
                    const float shown = (i + phase / 8.0f) / 36.0f - 0.2f, known = std::max(0.0f, shown - 0.045f);
                    const float foretold = yaw(known) + (yaw(known) - yaw(std::max(0.0f, known - 0.01f))) * 4.5f;
                    s.step((foretold - last) * 36.0f, 0, 0, 1 / 36.0f);
                    last = foretold;
                    wide += s.across > kSpareStill ? 1 : 0;
                    for (int k = 0; k < 4; k++) {
                        const float left = s.across - std::fabs(yaw(std::max(0.0f, shown + k / 72.0f)) - foretold);
                        (k < 2 ? worst : worst_late) = std::min(k < 2 ? worst : worst_late, left);
                    }
                    turned += s.across != before ? 1 : 0;
                    before = s.across;
                }
                for (int i = 0; i < 11; i++) {  // the head at rest: sharp again in 0.3 s (0.7 s in 1.0.0)
                    s.step(0, 0, 0, 1 / 36.0f);
                    turned += s.across != before ? 1 : 0;
                    before = s.across;
                }
                check(s.across == kSpareStill && s.down == kSpareStill, "sharp again at once after a whip", int(speed));
                changes = std::max(changes, turned);
            }
            std::printf("  turn_sharp, %.0f deg/s: %d of 320 frames wide, %.1f deg to spare at the worst on time, %.1f shown "
                        "twice as long, %d changes\n", speed, wide, worst, worst_late, changes);
            if (speed <= 100) check(wide == 0 && changes == 0, "a look round keeps the picture sharp", int(speed), wide);
            if (speed <= 100) check(worst_late > 0.5f, "no dark edge in it, late frames too", int(speed), int(worst_late * 100));
            if (speed >= 150) check(wide > 0 && changes <= 2, "a whip: wide, once up and once down", int(speed), changes);
            check(worst > 1.0f, "no dark edge on time", int(speed), int(worst * 100));
        }
        SpareView v;
        check(v.across == kSpareMost && v.down == kSpareMost, "until the head is known: the most");
        v.step(std::nanf(""), 0, 0, 1 / 36.0f);
        check(v.across == kSpareMost && std::isfinite(v.down), "no number: the most");
        v.step(0, 0, 0, std::nanf(""));
        check(std::isfinite(v.across) && std::isfinite(v.down), "no time: kept");
        v.step(0, 500, 0, 1 / 36.0f);
        check(v.down == kSpareMost && v.across == kSpareMost, "a fast nod: wide (both ways at once: one change)");
    }
    // 0.6.6 the watch over the eyes' pictures (vr/eye_guard.h)
    {
        using G = tvr::EyeGuard;
        // `bad_below`: the picture is black at any level under it (0: never; 9: always)
        const auto run = [&](G& g, int bad_below, double& now, int counts, bool scene = true) {
            int tries = 0;
            for (int i = 0; i < counts; i++) {
                now += g.count_every();
                tries += g.count(g.level < bad_below, scene, now) == G::Event::kTrying ? 1 : 0;
            }
            return tries;
        };
        double now = 100;
        G g;
        check(run(g, 0, now, 1000) == 0 && g.level == 0 && g.kept == 0, "all is well: nothing changes");
        for (int need = 1; need <= 2; need++) {
            G b;
            double t0 = now, t = now;
            for (int i = 0; i < 12 && b.kept == 0; i++) run(b, need, t, 1);
            check(b.kept == need && b.level == need, "black the newer way: the older way that draws is kept", need, b.kept);
            check(t - t0 < 4.5, "in a few seconds", int(t - t0));
            run(b, need, t, 500);
            check(b.kept == need && b.level == need && b.state == G::State::kWatch, "and stays", need, b.level);
        }
        G a;
        run(a, 9, now, 400);
        check(a.kept == 0 && a.level == 0, "black whatever the way: as built, not cut down", a.kept, a.level);
        check(run(a, 9, now, 40) <= 2, "and hardly tried again");
        G f;  // a dark moment of the game's of any length, at any time: never a way lost
        for (int len = 1; len < 60; len++) {
            for (int i = 0; i < len; i++) now += f.count_every(), f.count(true, true, now);
            for (int i = 0; i < 40; i++) now += f.count_every(), f.count(false, true, now);
            check(f.kept == 0 && f.level == 0 && f.state == G::State::kWatch, "a dark moment changes nothing", len, f.kept);
        }
        {  // a light of the game's that comes and goes, at any beat, for a long time: never a way lost either
            unsigned seed = 7;
            const auto rnd = [&](int m) { return static_cast<int>(((seed = seed * 1664525u + 1013904223u) >> 10) % static_cast<unsigned>(m)); };
            int lost = 0, beats = 0;
            for (int dark = 1; dark < 24; dark++) {
                for (int light = 1; light < 24; light++, beats++) {
                    G b;
                    double t = 100;
                    for (int i = 0; i < 400; i++) t += b.count_every(), b.count(i % (dark + light) < dark, true, t);
                    lost += b.kept != 0 ? 1 : 0;
                }
            }
            check(lost == 0, "a beat of dark and light: no way lost", beats, lost);
            lost = 0;
            for (int k = 0; k < 400; k++) {  // spells of 1 to 12 counts each
                G b;
                double t = 100;
                bool dark = true;
                for (int i = 0; i < 400; i++) {
                    for (int n = 1 + rnd(12); n > 0; n--) t += b.count_every(), b.count(dark, true, t);
                    dark = !dark;
                }
                lost += b.kept != 0 ? 1 : 0;
            }
            std::printf("  the watch: 400 runs of 400 spells of dark and light by chance: a way lost in %d\n", lost);
            check(lost <= 8, "spells by chance: hardly ever", lost);
        }
        G n;
        check(run(n, 9, now, 300, false) == 0 && n.level == 0, "no scene drawn: no watch");
        G h;  // a menu comes up while an older way is tried
        for (int i = 0; i < 4; i++) now += 0.25, h.count(true, true, now);
        check(h.level == 1 && h.state == G::State::kTry, "trying");
        h.count(true, false, now + 0.25);
        check(h.level == 0 && h.state == G::State::kWatch, "the scene gone: back as it was");
    }
    // 0.6.6: 0.6.4's frustum (eyes_frustum with its 10 degrees, what a turning head has): every direction either eye sees inside it with
    // the 10 degrees to spare every side, whatever fields of view the headset gives in a frame (the Quest 3's for any
    // IPD, others', the eyes turned out or tilted), none when it gives none (the frames before its first views)
    {
        const float deg = 0.01745329f;
        unsigned seed = 12345;
        const auto rnd = [&](float a, float b) {
            seed = seed * 1664525u + 1013904223u;
            return a + (b - a) * static_cast<float>(seed >> 8) / 16777216.0f;
        };
        float least_h = 99, least_v = 99;
        int n = 0, caps = 0;
        // (an eye's view turned: `yaw` about up, then `tilt` about across)
        const auto turn = [](float v[3], float yaw, float tilt) {
            const float x = std::cos(yaw) * v[0] + std::sin(yaw) * v[2], z = -std::sin(yaw) * v[0] + std::cos(yaw) * v[2];
            const float y = std::cos(tilt) * v[1] - std::sin(tilt) * z, z2 = std::sin(tilt) * v[1] + std::cos(tilt) * z;
            v[0] = x, v[1] = y, v[2] = z2;
        };
        for (int i = 0; i < 3000; i++) {
            float fov[2][4];
            if (i == 0) {  // the owner's Quest 3 (his 0.6.5 log)
                const float q3[2][4] = {{-54, 40, 44, -55}, {-40, 54, 44, -55}};
                for (int e = 0; e < 2; e++) for (int k = 0; k < 4; k++) fov[e][k] = q3[e][k] * deg;
            } else {
                const bool mirrored = i % 3 != 0;
                for (int e = 0; e < 2; e++) {
                    const float l = rnd(-60, -36), r = rnd(30, 54), u = rnd(35, 52), d = rnd(-60, -38);
                    if (e == 1 && mirrored) {
                        fov[1][0] = -fov[0][1], fov[1][1] = -fov[0][0], fov[1][2] = fov[0][2], fov[1][3] = fov[0][3];
                    } else {
                        fov[e][0] = l * deg, fov[e][1] = r * deg, fov[e][2] = u * deg, fov[e][3] = d * deg;
                    }
                }
            }
            const float yaw[2] = {i == 0 ? 0 : rnd(-5, 5) * deg, i == 0 ? 0 : rnd(-5, 5) * deg};
            const float tilt = i == 0 ? 0 : rnd(-6, 6) * deg;
            EyeCorners c = eye_corners(fov);
            for (int e = 0; e < 2; e++) for (int k = 0; k < 4; k++) turn(c.at[e][k], yaw[e], tilt);
            const EyesFrustum f = eyes_frustum(c, 10.0f, 10.0f);
            check(f.ok, "0.6.4's frustum: one", i);
            if (!f.ok) continue;
            const float h = std::atan(f.tan_h), v = std::atan(f.tan_v);
            const bool capped = h > 79.99f * deg;  // (80 degrees a side at most: past the cap less to spare)
            caps += capped ? 1 : 0;
            if (i == 0) {
                check(std::fabs(2 * h / deg - 133) < 1.0f && std::fabs(2 * v / deg - 119) < 1.0f,
                      "0.6.4's frustum: the owner's 133 x 119 deg", static_cast<int>(2 * h / deg), static_cast<int>(2 * v / deg));
            }
            const float cp = std::cos(f.pitch), sp = std::sin(f.pitch);
            for (int e = 0; e < 2; e++) {
                for (int s = 0; s < 4; s++) {  // along each edge of the eye's own view
                    for (int t = 0; t <= 16; t++) {
                        const float a = static_cast<float>(t) / 16;
                        float x = 0, y = 0;
                        const float l = std::tan(fov[e][0]), r = std::tan(fov[e][1]), u = std::tan(fov[e][2]), d = std::tan(fov[e][3]);
                        if (s < 2) x = l + a * (r - l), y = s == 0 ? u : d;
                        else x = s == 2 ? l : r, y = d + a * (u - d);
                        float dir[3] = {x, y, -1};
                        turn(dir, yaw[e], tilt);
                        const float y2 = cp * dir[1] + sp * dir[2], z2 = -sp * dir[1] + cp * dir[2];
                        check(z2 < 0, "0.6.4's frustum: ahead", i, e);
                        if (!(z2 < 0)) continue;
                        const float spare = (h - std::atan(std::fabs(dir[0]) / -z2)) / deg;
                        check(spare > -0.01f, "0.6.4's frustum: inside it across", i, e);
                        if (!capped) least_h = std::min(least_h, spare);
                        least_v = std::min(least_v, (v - std::atan(std::fabs(y2) / -z2)) / deg);
                    }
                }
            }
            n++;
        }
        check(least_h > 9.95f && least_v > 9.95f, "0.6.4's frustum: 10 degrees to spare past either eye's view",
              static_cast<int>(least_h * 100), static_cast<int>(least_v * 100));
        std::printf("0.6.4's frustum: %d fields of view (the owner's Quest 3, random ones -60..54 deg, eyes turned out to 5 "
                    "deg and tilted to 6): every direction either eye sees inside it, %.2f deg to spare across and %.2f up "
                    "and down at the least (%d wider than 140 deg: the 80 a side, inside still)\n", n, least_h, least_v, caps);
        const float none[2][4] = {};
        check(!eyes_frustum(eye_corners(none), 10.0f, 10.0f).ok, "0.6.4's frustum: none before the headset's first views");
        float odd[2][4] = {{-0.9f, 0.7f, 0.8f, -0.9f}, {-0.7f, 0.9f, 0.8f, -0.9f}};
        odd[1][2] = std::nanf("");
        check(!eyes_frustum(eye_corners(odd), 10.0f, 10.0f).ok, "0.6.4's frustum: none from a view that is not numbers");
    }
    // 0.6.9 (multiview R3, option eye_frustum): each eye its own frustum. For a Quest 3 at 100% to 200% and every spare the
    // head's turn gives: the columns each eye is handed (eye_dots) mapped onto a picture as wide as they are (crop_map)
    // take the columns' edges exactly to the picture's (NDC -1 and 1), the god rays' centre the same way (crop_u), and the
    // scene's pictures are the handed width: the share of the one frustum's dots no longer drawn.
    {
        const float q3[2][4] = {{-0.9425f, 0.6981f, 0.7679f, -0.9599f}, {-0.6981f, 0.9425f, 0.7679f, -0.9599f}};
        double saved_most = 0, saved_least = 1;
        for (int pct : {100, 110, 120, 130, 150, 200}) {
            int ew = 0, eh = 0, hand = 0;
            eye_image_size(1680, 1760, 4096, 4096, pct / 100.0f, ew, eh);
            const SceneSize s = eyes_scene_size(ew, eh, 1.0, q3, hand);
            check(s.w > hand && hand == ew, "the one frustum's picture is wider than an eye is handed", s.w, hand);
            const EyeCorners c = eye_corners(q3);
            for (float spare = kSpareStill; spare <= kSpareMost + 0.01f; spare += 3.5f) {
                const EyesFrustum f = eyes_frustum(c, spare, spare);
                for (int e = 0; e < 2; e++) {
                    float x0 = -1, x1 = 1, a = 0, b = 0;
                    eye_columns(c, f.pitch, e, spare, -f.tan_h, f.tan_h, x0, x1);
                    int d[2];
                    eye_dots(x0, x1, s.w, hand, d);
                    const bool ok = crop_map(d[0], d[1], s.w, a, b);
                    check(ok && a >= 1.0f, "a map for each eye's columns", d[0], d[1]);
                    const double l = a * (2.0 * d[0] / s.w - 1.0) + b, r = a * (2.0 * d[1] / s.w - 1.0) + b;
                    check(std::fabs(l + 1.0) < 1e-4 && std::fabs(r - 1.0) < 1e-4, "the columns' edges are the picture's", d[0], d[1]);
                    const float u = (d[0] + 0.25f * (d[1] - d[0])) / s.w;  // a quarter in: a quarter in on the eye's own
                    check(std::fabs(crop_u(u, a, b) - 0.25f) < 1e-4f, "the god rays' centre in the eye's own picture", d[0], d[1]);
                }
            }
            const double saved = 1.0 - double(hand) / s.w;
            saved_most = std::max(saved_most, saved);
            saved_least = std::min(saved_least, saved);
            if (pct == 120) {
                std::printf("  each eye its own frustum (0.6.9 R3), a Quest 3 at 120%%: the scene %dx%d instead of %dx%d: %.0f%% of "
                            "its dots no longer drawn\n", hand, s.h, s.w, s.h, 100.0 * saved);
            }
        }
        check(saved_least > 0.15 && saved_most < 0.3, "a fifth or so of the scene's dots saved", int(saved_least * 100), int(saved_most * 100));
        float a = 0, b = 0;
        check(!crop_map(10, 5, 100, a, b) && !crop_map(0, 101, 100, a, b) && !crop_map(0, 50, 0, a, b), "no map for nonsense");
    }
    std::printf(bad ? "%d FAILED of %d\n" : "ALL PASS: %d failed of %d\n", bad, cases);
    return bad != 0;
}
