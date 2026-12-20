// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.8 his webs in SpaceWarp's motion (vr/space_warp_math.cpp warp_web_paired, warp_web_depth, warp_web_corners) against
// places followed by hand: which strand of last frame is this frame's (the same web moved on, or a new shot), each step's
// motion (now less then, seen from last frame's eye through this frame's field of view), still in the room when unpaired,
// none without a last eye, nothing drawn behind the eye or fading out, the corners where the overlay draws them, the
// depth by the overlay's rows. Run by tools/test_warp_webs.py.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

#include "vr/space_warp.h"

using namespace tvr;
using quest::Pose;
using quest::Quat;
using quest::Vec3;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (!ok) {
        g_bad++;
        if (g_bad < 40) std::printf("FAIL: %s (%g)\n", what, v);
    }
}
std::mt19937 rng(11);
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
Quat turn_about(Vec3 k, float angle) {
    const float l = quest::length(k);
    k = k * (1.0f / l);
    return Quat{k.x * std::sin(angle * 0.5f), k.y * std::sin(angle * 0.5f), k.z * std::sin(angle * 0.5f), std::cos(angle * 0.5f)};
}
Quat random_turn(float most) { return turn_about(Vec3{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}, rnd(-most, most)); }

// The Quest 3's eye field of view, roughly (left, right, up, down)
const float kFov[4] = {-0.90f, 0.75f, 0.80f, -0.85f};

// A place of the room seen by an eye through `fov`: NDC x, y (upright) and metres ahead; false behind the eye
bool ndc_of(const Pose& eye, const float fov[4], Vec3 p, float out[3]) {
    const Vec3 c = quest::rotate(quest::conjugate(eye.orientation), p - eye.position);
    if (-c.z < 0.05f) return false;
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    const float z = -c.z;
    out[0] = (2.0f * c.x / z - (tr + tl)) / (tr - tl);
    out[1] = (2.0f * c.y / z - (tu + td)) / (tu - td);
    out[2] = z;
    return true;
}
// Step i of a straight strand (no slack, no bow): the place build_strand puts it
Vec3 step_of(const WebStrand& s, int i) {
    const float t = static_cast<float>(i) / kStrandSteps;
    return s.from + (s.to - s.from) * (s.out * t * t);
}
WebStrand line(Vec3 from, Vec3 to) {
    WebStrand s;
    s.on = true;
    s.from = from;
    s.to = to;
    return s;
}
// A GL projection's depth rows (game units: `scale` a metre), near 0.08 m and far 3000 m, looking along -z
WarpDepthRows gl_rows(float scale) {
    WarpDepthRows r;
    const float n = 0.08f * scale, f = 3000.0f * scale;
    r.valid = true;
    r.p22 = -(f + n) / (f - n);
    r.p23 = -2.0f * f * n / (f - n);
    r.p32 = -1.0f;
    r.p33 = 0.0f;
    r.forward = -1.0f;
    r.scale = scale;
    return r;
}

void test_pairing() {
    const Vec3 hand{0.2f, 1.1f, -0.3f};
    const Vec3 ahead{0.0f, 0.4f, -1.0f};
    const WebStrand held = line(hand, hand + ahead * 18.0f);
    // the same web, held: the hand moved 6 cm, its end 0.7 m (the room carried past the world), the line turned a little
    {
        WebStrand now = line(hand + Vec3{0.04f, -0.03f, 0.03f}, held.to + Vec3{0.5f, -0.4f, 0.2f});
        check(warp_web_paired(held, now), "the held web moved on is the same web");
    }
    // flying out: 3.9 m then 7.8 m (140 m/s at 36 frames a second), the same way: the same web
    {
        const WebStrand a = line(hand, hand + ahead * 3.5f), b = line(hand + Vec3{0.01f, 0, 0}, hand + ahead * 7.0f);
        check(warp_web_paired(a, b), "a web flying on is the same web");
    }
    // a new shot from the same wrist: short again (its first 3.9 m), even the same way
    {
        const WebStrand shot = line(hand, hand + ahead * (3.9f / quest::length(ahead)));
        check(!warp_web_paired(held, shot), "a new shot the same way is another web (it starts short at the wrist)");
    }
    // a new shot another way (40 degrees), as long
    {
        const Quat q = turn_about(Vec3{0, 1, 0}, 0.70f);
        const WebStrand other = line(hand, hand + quest::rotate(q, held.to - hand));
        check(!warp_web_paired(held, other), "a web 40 degrees round is another web");
        const Quat q2 = turn_about(Vec3{0, 1, 0}, 0.30f);  // 17 degrees: the same
        const WebStrand round = line(hand, hand + quest::rotate(q2, held.to - hand));
        check(warp_web_paired(held, round), "a web 17 degrees round is the same web");
    }
    // the hand's end leapt: 1.2 m on a 2 m line is another; on an 18 m line (a missed web's tail following it) the same
    {
        const WebStrand shortw = line(hand, hand + Vec3{0, 0, -2});
        const WebStrand leapt = line(hand + Vec3{1.2f, 0, 0}, shortw.to + Vec3{1.2f, 0, 0});
        check(!warp_web_paired(shortw, leapt), "the hand's end 1.2 m off on a 2 m line: another web");
        const WebStrand tail = line(held.from + (held.to - held.from) * 0.07f, held.to);
        check(warp_web_paired(held, tail), "a web's end sliding along it (1.3 m of 19 m): the same web");
    }
    // off, not finite, too short
    {
        WebStrand off = held;
        off.on = false;
        check(!warp_web_paired(off, held) && !warp_web_paired(held, off), "a web off is paired with nothing");
        WebStrand bad = held;
        bad.to.x = NAN;
        check(!warp_web_paired(held, bad) && !warp_web_paired(bad, held), "a web not finite is paired with nothing");
        const WebStrand tiny = line(hand, hand + Vec3{0, 0, -0.02f});
        check(!warp_web_paired(tiny, tiny), "a web of 2 cm is paired with nothing");
    }
    // a web flying out (out 0.3 -> 0.5 of its way, web_strands' kind): the same; reset to 0.1 (a new shot): another
    {
        WebStrand a = held, b = held, c = held;
        a.out = 0.3f, b.out = 0.5f, c.out = 0.1f;
        check(warp_web_paired(a, b), "out 0.3 -> 0.5: the same web flying on");
        check(!warp_web_paired(b, c), "out 0.5 -> 0.1: a new shot");
    }
}

// each step's motion against the hand's sums: last frame's strand (or this one, still in the room) seen from last frame's
// eye through this frame's field of view
double worst_step(const WarpWebCorner* c, const WebStrand& now, const WebStrand& then, const Pose& eye_now, const Pose& eye_then,
                  const float fov[4], int& steps) {
    double worst = 0;
    for (int i = 0; i <= kStrandSteps; i++) {
        float a[3], b[3];
        if (!ndc_of(eye_now, fov, step_of(now, i), a) || !ndc_of(eye_then, fov, step_of(then, i), b)) continue;
        for (int s = 0; s < 2; s++) {
            const WarpWebCorner& k = c[2 * i + s];
            worst = std::max(worst, double(std::fabs(k.motion[0] - (a[0] - b[0]))));
            worst = std::max(worst, double(std::fabs(k.motion[1] - (a[1] - b[1]))));
            worst = std::max(worst, double(std::fabs(k.ahead - a[2])));
        }
        steps++;
    }
    return worst;
}

void test_corners() {
    const WarpDepthRows rows = gl_rows(100.0f);
    double worst_paired = 0, worst_still = 0, worst_place = 0, worst_z = 0;
    int steps = 0, cases = 0;
    for (int it = 0; it < 3000; it++) {
        // the head and its two eyes (6.4 cm apart), last frame and now (it turned and moved a little)
        const Pose head_then{{rnd(-.3f, .3f), rnd(1.4f, 1.8f), rnd(-.3f, .3f)}, turn_about(Vec3{0, 1, 0}, rnd(-3, 3))};
        const Pose head_now{head_then.position + Vec3{rnd(-.03f, .03f), rnd(-.03f, .03f), rnd(-.03f, .03f)},
                            head_then.orientation * random_turn(0.08f)};
        const int e = it % 2;
        const Vec3 off{e == 0 ? -0.032f : 0.032f, 0, 0};
        const Pose eye_then{head_then.position + quest::rotate(head_then.orientation, off), head_then.orientation};
        const Pose eye_now{head_now.position + quest::rotate(head_now.orientation, off), head_now.orientation};
        // his hand ahead and below, the web up and out ahead 5..45 m; last frame's: the hand a little elsewhere, its end
        // carried by the world (the swing) up to 0.7 m
        const Vec3 hand_now = head_now.position + quest::rotate(head_now.orientation, Vec3{rnd(-.3f, .3f), -0.35f, -0.45f});
        const Vec3 way = quest::rotate(head_now.orientation, Vec3{rnd(-.4f, .4f), rnd(0.2f, 0.7f), -1.0f});
        const WebStrand now = line(hand_now, hand_now + way * (rnd(5, 45) / quest::length(way)));
        const WebStrand then = line(hand_now + Vec3{rnd(-.08f, .08f), rnd(-.08f, .08f), rnd(-.08f, .08f)},
                                    now.to + Vec3{rnd(-.4f, .4f), rnd(-.4f, .4f), rnd(-.4f, .4f)});
        const int height = it % 3 == 0 ? 1760 : 880;
        WarpWebCorner c[kWarpWebCorners];
        const bool paired = warp_web_paired(then, now);
        check(paired, "a held web a frame on is the same web", it);
        const int n = warp_web_corners(now, &then, eye_now, &eye_then, kFov, height, rows, c);
        check(n == kWarpWebCorners, "a web ahead has every corner", n);
        if (n != kWarpWebCorners) continue;
        cases++;
        worst_paired = std::max(worst_paired, worst_step(c, now, then, eye_now, eye_then, kFov, steps));
        // the corners: where the overlay puts them (build_strand, this eye, its field of view, the motion image's dots)
        StrandVertex v[kStrandVertices];
        check(build_strand(now, eye_now, kFov, height, v) == n, "the overlay's strand has as many corners", it);
        for (int k = 0; k < n; k++) {
            for (int q = 0; q < 4; q++) worst_place = std::max(worst_place, double(std::fabs(c[k].clip[q] - v[k].clip[q])));
        }
        // z: the depth of then less now, NDC (the headset's way round)
        for (int i = 0; i <= kStrandSteps; i += 8) {
            float a[3], b[3];
            if (!ndc_of(eye_now, kFov, step_of(now, i), a) || !ndc_of(eye_then, kFov, step_of(then, i), b)) continue;
            const double dn = warp_web_depth(rows, a[2]), dt = warp_web_depth(rows, b[2]);
            worst_z = std::max(worst_z, std::fabs(c[2 * i].motion[2] - ((2 * dt - 1) - (2 * dn - 1))));
        }
        // unpaired (a new shot): still in the room: this strand from last frame's eye
        WarpWebCorner u[kWarpWebCorners];
        check(warp_web_corners(now, nullptr, eye_now, &eye_then, kFov, height, rows, u) == n, "a new web is drawn", it);
        worst_still = std::max(worst_still, worst_step(u, now, now, eye_now, eye_then, kFov, steps));
    }
    std::printf("webs: %d strands, %d steps: worst %.6f (moved on), %.6f (still in the room), places %.7f, z %.7f\n", cases,
                steps, worst_paired, worst_still, worst_place, worst_z);
    check(cases > 2500, "most strands drawn", cases);
    check(worst_paired < 2e-4, "a step's motion: now less last frame's from last frame's eye", worst_paired);
    check(worst_still < 2e-4, "a new web's motion: still in the room", worst_still);
    check(worst_place == 0, "the corners are the overlay's", worst_place);
    check(worst_z < 1e-5, "the z motion: the depth then less now", worst_z);
}

void test_rules() {
    const WarpDepthRows rows = gl_rows(100.0f);
    const Pose eye{{0, 1.6f, 0}, {0, 0, 0, 1}};
    const Pose eye_then{{-0.05f, 1.62f, 0.02f}, turn_about(Vec3{0, 1, 0}, 0.05f)};
    const WebStrand web = line(Vec3{0.2f, 1.2f, -0.4f}, Vec3{3, 12, -25});
    WarpWebCorner c[kWarpWebCorners];
    // no last eye: no movement at all (the motion image says the web stays where it is in the picture)
    {
        check(warp_web_corners(web, &web, eye, nullptr, kFov, 880, rows, c) == kWarpWebCorners, "no last eye: still drawn");
        double most = 0;
        for (const WarpWebCorner& k : c) most = std::max({most, double(std::fabs(k.motion[0])), double(std::fabs(k.motion[1])),
                                                          double(std::fabs(k.motion[2]))});
        check(most == 0, "no last eye: no motion", most);
    }
    // the same eye, still in the room: no motion
    {
        check(warp_web_corners(web, nullptr, eye, &eye, kFov, 880, rows, c) == kWarpWebCorners, "still: drawn");
        double most = 0;
        for (const WarpWebCorner& k : c) most = std::max({most, double(std::fabs(k.motion[0])), double(std::fabs(k.motion[1]))});
        check(most < 1e-6, "a web still in the room, the eye still: no motion", most);
    }
    // the judder: the hand swept 10 cm right, the far end held on a building (the eye still): the web at his hand moves as
    // the hand, its far end hardly at all (0.6.7 gave every dot of it the far building's motion)
    {
        WebStrand then = web;
        then.from = web.from - Vec3{0.10f, 0, 0};
        check(warp_web_corners(web, &then, eye, &eye, kFov, 880, rows, c) == kWarpWebCorners, "a swept web is drawn");
        float a[3], b[3];
        ndc_of(eye, kFov, web.from, a);
        ndc_of(eye, kFov, then.from, b);
        check(std::fabs(c[0].motion[0] - (a[0] - b[0])) < 1e-4f && c[0].motion[0] > 0.1f, "the web at his hand moves as his hand",
              c[0].motion[0]);
        check(std::fabs(c[kWarpWebCorners - 1].motion[0]) < 0.002f, "the far end held on the building: hardly moves",
              c[kWarpWebCorners - 1].motion[0]);
    }
    // behind the eye: nothing; partly behind: drawn (as the overlay: slid to the near plane)
    {
        const WebStrand behind = line(Vec3{0.1f, 1.5f, 0.3f}, Vec3{0.5f, 3, 9});
        check(warp_web_corners(behind, nullptr, eye, &eye, kFov, 880, rows, c) == 0, "a web wholly behind the eye: nothing");
        const WebStrand part = line(Vec3{0.1f, 1.5f, 0.3f}, Vec3{0.5f, 3, -9});
        check(warp_web_corners(part, nullptr, eye, &eye_then, kFov, 880, rows, c) == kWarpWebCorners,
              "a web partly behind the eye: drawn as the overlay draws it");
        bool fine = true;
        for (const WarpWebCorner& k : c) {
            for (float f : k.motion) fine = fine && std::isfinite(f);
        }
        check(fine, "its motion is finite");
        // last frame's wholly behind last frame's eye (a fast turn): this one still in the room from there; also behind:
        // no movement
        const Pose turned{eye.position, turn_about(Vec3{0, 1, 0}, 3.14159f)};
        check(warp_web_corners(web, &web, eye, &turned, kFov, 880, rows, c) == kWarpWebCorners, "last eye turned away: drawn");
        double most = 0;
        for (const WarpWebCorner& k : c) most = std::max({most, double(std::fabs(k.motion[0])), double(std::fabs(k.motion[1]))});
        check(most == 0, "last frame's eye saw none of it: no motion", most);
    }
    // fading out: under half solid, the scene behind it shows more than it does: not drawn; off: not drawn
    {
        WebStrand f = web;
        f.alpha = 0.45f;
        check(warp_web_corners(f, nullptr, eye, &eye, kFov, 880, rows, c) == 0, "a web fading out (0.45): nothing");
        f.alpha = 0.55f;
        check(warp_web_corners(f, nullptr, eye, &eye, kFov, 880, rows, c) == kWarpWebCorners, "a web at 0.55: drawn");
        f.on = false;
        check(warp_web_corners(f, nullptr, eye, &eye, kFov, 880, rows, c) == 0, "a web off: nothing");
        Pose bad = eye;
        bad.position.y = NAN;
        check(warp_web_corners(web, nullptr, bad, &eye, kFov, 880, rows, c) == 0, "an eye not finite: nothing");
    }
    // the motion image's dots: a far web is never thinner than 1.6 of them (on a smaller image, wider in the room)
    {
        WarpWebCorner big[kWarpWebCorners], small[kWarpWebCorners];
        warp_web_corners(web, nullptr, eye, &eye, kFov, 1760, rows, big);
        warp_web_corners(web, nullptr, eye, &eye, kFov, 440, rows, small);
        const int k = kWarpWebCorners - 2;
        const float wb = std::fabs(big[k].clip[0] / big[k].clip[3] - big[k + 1].clip[0] / big[k + 1].clip[3]) +
                         std::fabs(big[k].clip[1] / big[k].clip[3] - big[k + 1].clip[1] / big[k + 1].clip[3]);
        const float ws = std::fabs(small[k].clip[0] / small[k].clip[3] - small[k + 1].clip[0] / small[k + 1].clip[3]) +
                         std::fabs(small[k].clip[1] / small[k].clip[3] - small[k + 1].clip[1] / small[k + 1].clip[3]);
        check(ws > 3.0f * wb, "a far web on a quarter-size image: four times as wide in the picture", ws / wb);
    }
}

void test_depth() {
    // the overlay's rows turned into metres (overlay.cpp kWebFs) and back: warp_web_depth is its inverse; a GL
    // projection's depth: d = f (z - n) / (z (f - n))
    for (const float scale : {100.0f, 62.5f}) {
        const WarpDepthRows r = gl_rows(scale);
        double worst = 0, worst_gl = 0;
        for (const float m : {0.1f, 0.3f, 1.0f, 4.0f, 20.0f, 150.0f}) {
            const float d = warp_web_depth(r, m);
            const float ndc = d * 2.0f - 1.0f;
            const float den = ndc * r.p32 - r.p22;
            const float far = r.forward * (r.p23 - ndc * r.p33) / den / r.scale;
            worst = std::max(worst, double(std::fabs(far - m) / m));
            const double n = 0.08 * scale, f = 3000.0 * scale, z = m * scale;
            worst_gl = std::max(worst_gl, std::fabs(d - f * (z - n) / (z * (f - n))));
        }
        check(worst < 2e-3, "the depth back to metres by the overlay's rule", worst);
        check(worst_gl < 1e-5, "a GL projection's depth", worst_gl);
        WarpDepthRows d3d = r;  // looking along +z (Direct3D's way): the same depth for the same distance
        d3d.forward = 1.0f;
        d3d.p22 = -r.p22, d3d.p32 = -r.p32;
        check(std::fabs(warp_web_depth(d3d, 5.0f) - warp_web_depth(r, 5.0f)) < 1e-6f, "looking along +z: the same depth");
    }
    WarpDepthRows none;
    check(warp_web_depth(none, 3.0f) < 0, "no rows: no depth");
    // no rows: the corners are drawn with no z motion (frame() leaves the webs out then; the math says nothing of z)
    const Pose eye{{0, 1.6f, 0}, {0, 0, 0, 1}}, eye_then{{0.02f, 1.6f, 0.05f}, {0, 0, 0, 1}};
    const WebStrand web = line(Vec3{0.2f, 1.2f, -0.4f}, Vec3{3, 12, -25});
    WarpWebCorner c[kWarpWebCorners];
    check(warp_web_corners(web, nullptr, eye, &eye_then, kFov, 880, none, c) == kWarpWebCorners, "no rows: corners");
    double z = 0;
    for (const WarpWebCorner& k : c) z = std::max(z, double(std::fabs(k.motion[2])));
    check(z == 0, "no rows: no z motion", z);
}

}  // namespace

// rev48 (the merge with swing44's web_strand.h): a web stuck where it hits gets a splat after its line in build_strand's
// corners (kStrandLine of the line, then 5 to 7 threads and a ring: kStrandVertices at most). The motion takes the line
// alone: as many corners as the line has, each one written and where the overlay draws the line, with a splat or none,
// now or last frame; never a corner it did not write (a strip to the middle of the picture), never nothing.
void test_splat() {
    const WarpDepthRows rows = gl_rows(100.0f);
    const Pose eye{{0, 1.6f, 0}, Quat{0, 0, 0, 1}};
    const Pose eye_then{{0.01f, 1.6f, 0}, Quat{0, 0, 0, 1}};
    int splats = 0, full = 0;
    for (std::uint32_t seed = 1; seed <= 64; seed++) {
        WebStrand web = line(Vec3{0.1f, 1.3f, -0.4f}, Vec3{2.0f, 6.0f, -20.0f});
        web.splat = 0.6f;
        web.splat_seed = seed * 2654435761u;
        WebStrand bare = web;
        bare.splat = 0;
        StrandVertex v[kStrandVertices];
        const int drawn = build_strand(web, eye, kFov, 880, v);
        check(drawn > kStrandLine && drawn <= kStrandVertices, "the overlay draws the splat after the line", drawn);
        if (drawn <= kStrandLine) continue;
        splats++;
        full += drawn == kStrandVertices ? 1 : 0;
        for (int pass = 0; pass < 4; pass++) {
            const WebStrand& now = pass < 2 ? web : bare;
            const WebStrand& then = pass % 2 == 0 ? web : bare;
            WarpWebCorner c[kStrandVertices];
            for (WarpWebCorner& k : c) k.clip[0] = k.clip[1] = k.clip[2] = k.clip[3] = k.ahead = NAN;
            const int n = warp_web_corners(now, &then, eye, &eye_then, kFov, 880, rows, c);
            check(n == kStrandLine, "a web with a splat (now or then): the line's corners in the motion", n);
            check(n <= kWarpWebCorners, "never more corners than the motion's buffer has for a strand", n);
            bool written = n > 0;
            for (int k = 0; k < n; k++) written = written && std::isfinite(c[k].clip[3]) && std::isfinite(c[k].ahead);
            check(written, "every corner it gives is written", n);
            for (int k = n; k < kStrandVertices; k++) {
                if (!std::isnan(c[k].clip[3])) {
                    check(false, "nothing written past the corners it gives", k);
                    break;
                }
            }
            double place = 0;
            StrandVertex w[kStrandVertices];
            build_strand(now, eye, kFov, 880, w);
            for (int k = 0; k < n; k++) {
                for (int q = 0; q < 4; q++) place = std::max(place, double(std::fabs(c[k].clip[q] - w[k].clip[q])));
            }
            check(place == 0, "its corners are the overlay's line", place);
            float most = 0;
            for (int k = 0; k < n; k++) most = std::max(most, std::fabs(c[k].motion[0]) + std::fabs(c[k].motion[1]));
            check(most > 0, "a web with a splat moves in the picture as the eye moves", most);
        }
    }
    std::printf("webs with a splat: %d (%d with every thread), each: the line's %d corners in the motion\n", splats, full,
                kStrandLine);
    check(splats >= 32, "most seeds give a splat", splats);
    check(full > 0, "some splats have every thread (build_strand gives kStrandVertices)", full);
}

int main() {
    test_pairing();
    test_corners();
    test_splat();
    test_rules();
    test_depth();
    std::printf(g_bad == 0 ? "ALL PASS\n" : "%d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
