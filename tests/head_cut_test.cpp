// SPDX-License-Identifier: GPL-3.0-or-later
// gl/head_cut.h (0.6.8: his own head at the eyes left out whole, no dither) on the PC: the fragment shader's decision
// (head_cut_leaves_out, line for line the injected GLSL) against the ball itself, for every kind of camera the game and
// the port use (GL's -Z, Direct3D's +Z, y flipped, x mirrored, off-axis), and the owner's own case: his hands 25 cm before
// his eyes are never left out, his neck always. Built by tools/test_head_cut.py.
#include <cmath>
#include <cstdio>
#include <cstdint>

#include "gl/head_cut.h"
#include "vr/eye_frustum.h"

using tvr::Mat4;
using namespace tvr::glx;

namespace {

int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

struct Rng {
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed * 2654435761u + 7u) {}
    float unit() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s >> 8) / 16777216.0f;
    }
    float between(float a, float b) { return a + (b - a) * unit(); }
};

// A frustum: left/right/bottom/top at distance 1, near, far; `fwd` -1 (GL: looks along -Z) or +1 (Direct3D's +Z).
Mat4 frustum(float l, float r, float b, float t, float n, float f, float fwd) {
    Mat4 p{};
    p.at(0, 0) = 2 / (r - l);
    p.at(1, 1) = 2 / (t - b);
    p.at(0, 2) = -fwd * (r + l) / (r - l);
    p.at(1, 2) = -fwd * (t + b) / (t - b);
    p.at(2, 2) = -fwd * (f + n) / (n - f);
    p.at(2, 3) = 2 * f * n / (n - f);
    p.at(3, 2) = fwd;
    return p;
}

// A rigid view: turned by yaw, pitch, roll, the camera at `at` (world to view).
Mat4 view_of(float yaw, float pitch, float roll, const float at[3]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch), cr = std::cos(roll),
                sr = std::sin(roll);
    // camera to world rotation R = Ry * Rx * Rz
    const float Ry[3][3] = {{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}};
    const float Rx[3][3] = {{1, 0, 0}, {0, cp, -sp}, {0, sp, cp}};
    const float Rz[3][3] = {{cr, -sr, 0}, {sr, cr, 0}, {0, 0, 1}};
    float a[3][3] = {}, R[3][3] = {};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 3; k++) a[i][j] += Ry[i][k] * Rx[k][j];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 3; k++) R[i][j] += a[i][k] * Rz[k][j];
    Mat4 v = Mat4::identity();
    for (int i = 0; i < 3; i++) {
        float t = 0;
        for (int j = 0; j < 3; j++) {
            v.at(i, j) = R[j][i];  // the inverse: transposed
            t += R[j][i] * at[j];
        }
        v.at(i, 3) = -t;
    }
    return v;
}

void clip_of(const Mat4& vp, const float p[3], float out[4]) {
    for (int i = 0; i < 4; i++) out[i] = vp.at(i, 0) * p[0] + vp.at(i, 1) * p[1] + vp.at(i, 2) * p[2] + vp.at(i, 3);
}

float dist(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

}  // namespace

int main() {
    // ---- every kind of camera: the decision is the ball's, point for point
    {
        struct Kind {
            const char* name;
            float l, r, b, t, fwd, flip_y, mirror_x;
        };
        const Kind kinds[] = {
            {"GL", -1.2f, 1.2f, -1.0f, 1.0f, -1, 1, 1},
            {"Direct3D's +Z", -1.2f, 1.2f, -1.0f, 1.0f, 1, 1, 1},
            {"y flipped", -1.2f, 1.2f, -1.0f, 1.0f, -1, -1, 1},
            {"x mirrored", -1.2f, 1.2f, -1.0f, 1.0f, -1, 1, -1},
            {"off-axis (an eye's own)", -1.4f, 0.9f, -1.2f, 0.8f, -1, 1, 1},
        };
        Rng rng(5);
        for (const Kind& k : kinds) {
            int wrong = 0, inside = 0, tested = 0;
            for (int cam = 0; cam < 20; cam++) {
                Mat4 p = frustum(k.l, k.r, k.b, k.t, 4.0f, 50000.0f, k.fwd);
                for (int c = 0; c < 4; c++) p.at(1, c) *= k.flip_y, p.at(0, c) *= k.mirror_x;
                const float at[3] = {rng.between(-30000, 30000), rng.between(-500, 8000), rng.between(-30000, 30000)};
                const Mat4 v = view_of(rng.between(-3.1f, 3.1f), rng.between(-1.5f, 1.5f), rng.between(-0.4f, 0.4f), at);
                const Mat4 vp = p * v;
                // the ball: somewhere within 40 units of the camera, 10 to 30 across
                const float centre[3] = {at[0] + rng.between(-40, 40), at[1] + rng.between(-40, 40), at[2] + rng.between(-40, 40)};
                const float r = rng.between(10, 30);
                Mat4 cut;
                if (!head_cut_matrix(p, v, centre, r, cut)) {
                    wrong += 1000;
                    continue;
                }
                for (int i = 0; i < 400; i++) {
                    const float q[3] = {centre[0] + rng.between(-1.5f * r, 1.5f * r), centre[1] + rng.between(-1.5f * r, 1.5f * r),
                                        centre[2] + rng.between(-1.5f * r, 1.5f * r)};
                    const float d = dist(q, centre);
                    if (std::fabs(d - r) < 0.02f) continue;  // (float's own rounding at the very edge)
                    float x[4];
                    clip_of(vp, q, x);
                    const bool out = head_cut_leaves_out(cut, x[0], x[1], x[3]);
                    tested++;
                    inside += d < r ? 1 : 0;
                    if (out != (d < r)) wrong++;
                }
            }
            char t[200];
            std::snprintf(t, sizeof t, "%s: %d points (%d in the ball) decided as the ball has them, %d wrong", k.name, tested,
                          inside, wrong);
            check(wrong == 0 && inside > 500, t);
        }
    }

    // ---- off: nothing; the engine's identity: nothing a camera draws (nearer than 1 unit is behind the near plane)
    {
        const Mat4 zero{};
        const Mat4 id = Mat4::identity();
        bool none = true, id_none = true;
        Rng rng(9);
        for (int i = 0; i < 10000; i++) {
            const float w = rng.between(4, 5000);
            const float x = rng.between(-w, w), y = rng.between(-w, w);
            none = none && !head_cut_leaves_out(zero, x, y, w);
            id_none = id_none && !head_cut_leaves_out(id, x, y, w);
        }
        check(none, "off (all zero): nothing left out");
        check(id_none, "the identity (the engine's default for a matrix): nothing at or past the near plane (4 units)");
        Mat4 cut;
        const Mat4 p = frustum(-1, 1, -1, 1, 4, 1000, -1);
        const float c[3] = {0, 0, -10}, bad[3] = {NAN, 0, 0};
        Mat4 ortho = Mat4::identity();
        ortho.at(0, 0) = 0.01f;
        ortho.at(1, 1) = 0.01f;
        check(!head_cut_matrix(p, id, c, 0, cut) && !head_cut_matrix(p, id, bad, 15, cut) &&
                  !head_cut_matrix(ortho, id, c, 15, cut) && cut.at(3, 3) == 0,
              "no ball (radius 0), a centre not finite, a projection with no perspective: refused, all zero");
    }

    {
        Mat4 cut{};
        const float joint[3]={0,50,0};
        Mat4 p=frustum(-1,1,-1,1,8,100000,-1);
        head_cut_matrix(p,Mat4::identity(),joint,15,cut);
        eye_clearance(cut,p,100);
        check(head_cut_leaves_out(cut,0,0,11) && !head_cut_leaves_out(cut,0,0,13),
              "an animated shoulder at the eyes, even away from the neck; hand beyond remains");
    }
    // ---- the owner's case, in his units (cm): the eye 7 cm over and 10 cm before his head joint (vr/tasm2vr.cpp plan_camera),
    // his bind's numbers (gl/skin_ik.cpp kJoints: the neck joint 6.8 cm under the head joint, the clavicles 16 cm from it,
    // the upper arms' joints 29 cm), the game's camera (90 degrees across, 8 cm near plane)
    {
        const float r = kHeadCutM * 100.0f;
        bool hands = true, neck = true, shoulders = true, dither_had = false;
        Rng rng(3);
        int hands_n = 0, neck_n = 0;
        for (int look = 0; look < 200; look++) {
            const float yaw = rng.between(-3.1f, 3.1f), pitch = rng.between(-1.5f, 1.0f);
            const float joint[3] = {rng.between(-5000, 5000), rng.between(0, 20000), rng.between(-5000, 5000)};
            // the eye: 7 up, 10 ahead of the joint along the view's level forward
            const float fx = -std::sin(yaw), fz = -std::cos(yaw);
            const float eye[3] = {joint[0] + 10 * fx, joint[1] + 7, joint[2] + 10 * fz};
            const Mat4 v = view_of(yaw, pitch, 0, eye);
            const Mat4 p = frustum(-1, 1, -1, 1, 8, 100000, -1);
            Mat4 cut;
            if (!head_cut_matrix(p, v, joint, r, cut)) {
                hands = false;
                continue;
            }
            const Mat4 vp = p * v;
            Mat4 to_world;
            invert(v, to_world);
            // his hands: 20 to 60 cm before the eye, anywhere within 50 degrees of where it looks
            for (int i = 0; i < 50; i++) {
                const float d = rng.between(20, 60), ax = rng.between(-0.9f, 0.9f), ay = rng.between(-0.9f, 0.9f);
                const float vq[3] = {ax * d * 0.7f, ay * d * 0.7f, -d};
                float q[3];
                for (int k = 0; k < 3; k++) q[k] = to_world.at(k, 0) * vq[0] + to_world.at(k, 1) * vq[1] + to_world.at(k, 2) * vq[2] + to_world.at(k, 3);
                float x[4];
                clip_of(vp, q, x);
                hands = hands && !head_cut_leaves_out(cut, x[0], x[1], x[3]);
                hands_n++;
                // (0.6.7: window depth nearer than 0.33 m: thinned out)
                const float wz = 0.5f * x[2] / x[3] + 0.5f;
                const float vz = -33.0f, ws = 0.5f * (p.at(2, 2) * vz + p.at(2, 3)) / -vz + 0.5f;
                if (wz < ws) dither_had = true;
            }
            // his neck: the axis from the neck joint (6.8 cm under the head joint) up to it, 6 cm round
            for (int i = 0; i < 50; i++) {
                const float h = rng.between(0, 6.8f), a = rng.between(0, 6.283f), rr = rng.between(0, 6.0f);
                const float q[3] = {joint[0] + rr * std::cos(a), joint[1] - h, joint[2] + rr * std::sin(a)};
                float x[4];
                clip_of(vp, q, x);
                neck = neck && head_cut_leaves_out(cut, x[0], x[1], x[3]);
                neck_n++;
            }
            // his shoulders' joints (29 cm off) with their 6 cm round them: never
            for (int s = -1; s <= 1; s += 2) {
                const float q[3] = {joint[0] + s * 21.4f * fz + 0 * fx, joint[1] - 19.8f, joint[2] - s * 21.4f * fx};
                for (int i = 0; i < 20; i++) {
                    const float o[3] = {q[0] + rng.between(-3.4f, 3.4f), q[1] + rng.between(-3.4f, 3.4f), q[2] + rng.between(-3.4f, 3.4f)};
                    float x[4];
                    clip_of(vp, o, x);
                    shoulders = shoulders && !head_cut_leaves_out(cut, x[0], x[1], x[3]);
                }
            }
        }
        char t[220];
        std::snprintf(t, sizeof t, "his hands 20 to 60 cm before his eyes, in any look: never left out (%d places; 0.6.7's "
                                   "fade thinned some of them out: %s)", hands_n, dither_had ? "yes" : "no");
        check(hands && dither_had, t);
        std::snprintf(t, sizeof t, "his neck (6.8 cm under the head joint, 6 cm round): always left out whole (%d places)", neck_n);
        check(neck, t);
        check(shoulders, "his shoulders' joints and 3.4 cm round them: never left out");
        check(kHeadCutWholeM * 100.0f >= 25.0f && kHeadCutM * 100.0f < 20.0f,
              "his head not collapsed: the ball takes all of it (its top 25 cm over the joint); collapsed: under 20 cm");
    }

    // ---- 0.6.9 (fix15, item 6; the owner: "weird lower body clipping into the face ... more smoother for the lower torso
    // ... I like seeing the legs"): his hips and legs fade out by a fine noise near his head joint, nothing else of him does.
    // In cm: a tuck (a flip, a crouch, a knee in a combo): his hips 55 under the head joint, his knees brought up to 8-35 cm
    // before and under it, his ankles back down; his hands held before his face (20-35 cm), as near as his knees, never fade.
#ifdef TVR_LOW_FADE
    {
        Rng rng(11);
        bool made = true, hands_whole = true, far_whole = true, near_gone = true, off_whole = true, refused = true;
        long band_n = 0, band_soft = 0, hands_n = 0, near_n = 0, far_n = 0;
        for (int look = 0; look < 200; look++) {
            const float yaw = rng.between(-3.1f, 3.1f), pitch = rng.between(-1.5f, 1.0f);
            const float joint[3] = {rng.between(-5000, 5000), rng.between(0, 20000), rng.between(-5000, 5000)};
            const float fx = -std::sin(yaw), fz = -std::cos(yaw), sx = -fz, sz = fx;  // his forward, his right (level)
            const float eye[3] = {joint[0] + 10 * fx, joint[1] + 7, joint[2] + 10 * fz};
            const Mat4 v = view_of(yaw, pitch, 0, eye);
            const Mat4 p = frustum(-1, 1, -1, 1, 8, 100000, -1);
            float legs[6][3];
            for (int s = 0; s < 2; s++) {
                const float side = s == 0 ? -10.0f : 10.0f, kf = rng.between(8, 35), ku = rng.between(-25, -6);
                const float hip[3] = {joint[0] + side * sx, joint[1] - 55, joint[2] + side * sz};
                const float knee[3] = {joint[0] + side * sx + kf * fx, joint[1] + ku, joint[2] + side * sz + kf * fz};
                const float ankle[3] = {knee[0] - 10 * fx, knee[1] - 42, knee[2] - 10 * fz};
                for (int i = 0; i < 3; i++) legs[3 * s][i] = hip[i], legs[3 * s + 1][i] = knee[i], legs[3 * s + 2][i] = ankle[i];
            }
            Mat4 cut, low, low2;
            if (!head_cut_matrix(p, v, joint, kHeadCutM * 100.0f, cut) || !low_fade_matrices(v, joint, legs, 100.0f, low, low2)) {
                made = false;
                continue;
            }
            const Mat4 vp = p * v;
            const auto keep_at = [&](const float q[3], const Mat4& l, const Mat4& l2) {
                float x[4];
                clip_of(vp, q, x);
                return x[3] > 8.0f ? low_fade_keep(cut, l, l2, x[0], x[1], x[3]) : -1.0f;  // (-1: behind the near plane)
            };
            // his legs: points on their bones and within 10 cm of them
            for (int i = 0; i < 200; i++) {
                const int s = i & 1, k = (i >> 1) & 1;
                const float f = rng.between(0, 1);
                float q[3];
                for (int j = 0; j < 3; j++) q[j] = legs[3 * s + k][j] + (legs[3 * s + k + 1][j] - legs[3 * s + k][j]) * f + rng.between(-5.5f, 5.5f);
                const float keep = keep_at(q, low, low2);
                if (keep < 0) continue;
                const float r = dist(q, joint);
                if (r < kLowFadeInM * 100.0f - 0.5f) near_gone = near_gone && keep < 1e-3f, near_n++;
                if (r > kLowFadeOutM * 100.0f + 0.5f) far_whole = far_whole && keep == 1.0f, far_n++;
                if (r > 22.0f && r < 35.0f) band_n++, band_soft += keep > 0.02f && keep < 0.98f;
                Mat4 none{};
                off_whole = off_whole && keep_at(q, none, none) == 1.0f;
            }
            // his hands before his face, 20-35 cm off, at least 16 cm from his legs' bones
            for (int i = 0; i < 100; i++) {
                const float d = rng.between(20, 35), ax = rng.between(-0.6f, 0.6f), ay = rng.between(-0.6f, 0.2f);
                const float q[3] = {joint[0] + d * fx + ax * d * sx, joint[1] + ay * d, joint[2] + d * fz + ax * d * sz};
                float g = 1e9f;
                for (int s = 0; s < 2; s++)
                    for (int k = 0; k < 2; k++) g = std::min(g, low_fade_seg(q, legs[3 * s + k], legs[3 * s + k + 1]));
                if (g < 16.0f) continue;
                const float keep = keep_at(q, low, low2);
                if (keep < 0) continue;
                hands_whole = hands_whole && keep == 1.0f;
                hands_n++;
            }
            float bad[6][3];
            for (int s = 0; s < 6; s++)
                for (int i = 0; i < 3; i++) bad[s][i] = legs[s][i];
            bad[1][0] = bad[0][0], bad[1][1] = bad[0][1], bad[1][2] = bad[0][2];  // a bone of no length
            Mat4 l3, l4;
            refused = refused && !low_fade_matrices(v, joint, bad, 100.0f, l3, l4) && l3.at(3, 3) == 0;
        }
        check(made, "low_fade_matrices made for every look");
        char t[240];
        std::snprintf(t, sizeof t, "his hands before his face (20-35 cm, as near as his knees, 16 cm and more off his legs): "
                                   "never fade (%ld places)", hands_n);
        check(hands_whole && hands_n > 2000, t);
        std::snprintf(t, sizeof t, "his legs 40 cm and more from his head joint: whole (%ld places)", far_n);
        check(far_whole && far_n > 1000, t);
        std::snprintf(t, sizeof t, "his legs nearer than 17 cm: all gone (%ld places)", near_n);
        check(near_gone && near_n > 30, t);
        std::snprintf(t, sizeof t, "his legs 22 to 35 cm off: a soft fade, partly kept (%ld of %ld)", band_soft, band_n);
        check(band_n > 500 && band_soft == band_n, t);
        check(off_whole, "off (vr_low all zero): nothing fades (0.6.8's way)");
        check(refused, "a leg's bone of no length: refused, off");
        // the noise: fine and steady, no 4x4 grid: over a 64x64 patch every share of the dots is kept as asked (+-3%),
        // and a 4x4 shift of it is another pattern
        bool even = true, no_grid = false;
        for (int k = 1; k < 10; k++) {
            const float keep = k / 10.0f;
            int kept = 0;
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++) kept += keep >= low_fade_noise(x + 0.5f, y + 0.5f);
            even = even && std::fabs(kept / 4096.0f - keep) < 0.03f;
        }
        for (int y = 0; y < 16 && !no_grid; y++)
            for (int x = 0; x < 16 && !no_grid; x++)
                no_grid = std::fabs(low_fade_noise(x + 0.5f, y + 0.5f) - low_fade_noise(x + 4.5f, y + 4.5f)) > 0.1f;
        check(even && no_grid, "the fade's noise: each share of the dots kept as asked (+-3%), no 4x4 grid");
    }
#else
    check(false, "0.6.8: his legs have no fade near the eyes (gl/head_cut.h: no low_fade_matrices)");
#endif

    // ---- 0.6.10 (body64; the owner on 0.6.9: "The dither fade on the body, like as I look down at myself and like hands
    // like go to my head ... like Jak and Daxter, our port there"; his videos: a long red ribbon and torn blue thigh shells
    // before the eyes): the near-eye fade (gl/head_cut.h near_fade_*), as tasm2vr.cpp corr_from_camera makes it, in cm (100
    // units a metre): each eye's real matrix (game_frustum_correction, its own frustum's crop in front: crop_eyes) and place,
    // the cameras the port meets (GL's -Z, Direct3D's +Z, y flipped), the near plane at 4, 8 and 12 cm (a wall, the ground,
    // the air and a swing), his head joint 7 cm under and 10 cm behind the eyes' middle, the eyes 6.4 cm apart.
#ifdef TVR_NEAR_FADE
    {
        struct Kind {
            const char* name;
            float fwd, proj_y;
        };
        const Kind kinds[] = {{"GL", -1, 1}, {"Direct3D's +Z", 1, 1}, {"y flipped", -1, -1}};
        const float nears[3] = {4.0f, 8.0f, 12.0f};
        Rng rng(21);
        // (a float's rounding of places 300 m from the world's origin, through the game's matrices: a hundredth of the
        // dither's 1/16 step)
        constexpr float kRound = 0.005f;
        long both = 0, wrong = 0, places_bad = 0, eyes_apart = 0, cams = 0, steps = 0, segs = 0, segs_old_torn = 0;
        long far_n = 0, far_bad = 0, plane_n = 0, plane_bad = 0, corner_old = 0, hands_n = 0, hands_bad = 0;
        long head_n = 0, head_bad = 0, noball_bad = 0, reach_bad = 0, cam_bad = 0;
        float worst = 0, step_most = 0;
        for (const Kind& k : kinds) {
            for (float n : nears) {
                for (int c = 0; c < 24; c++) {
                    const bool crop = (c & 1) != 0;
                    // the game's frustum (the eyes' union with a spare: 50 to 60 degrees each side), its near plane n
                    const float tl = rng.between(1.0f, 1.4f), tr = rng.between(1.0f, 1.4f), tb = rng.between(0.9f, 1.3f),
                                tt = rng.between(0.9f, 1.3f);
                    Mat4 p = frustum(-tl, tr, -tb, tt, n, 100000.0f, k.fwd);
                    for (int j = 0; j < 4; j++) p.at(1, j) *= k.proj_y;
                    const float at[3] = {rng.between(-30000, 30000), rng.between(0, 20000), rng.between(-30000, 30000)};
                    const Mat4 v = view_of(rng.between(-3.1f, 3.1f), rng.between(-1.5f, 1.5f), rng.between(-0.3f, 0.3f), at);
                    Mat4 to_world;
                    invert(v, to_world);
                    const Mat4 vp = p * v;
                    const auto world = [&](const float q[3], float out[3]) {
                        for (int i = 0; i < 3; i++)
                            out[i] = to_world.at(i, 0) * q[0] + to_world.at(i, 1) * q[1] + to_world.at(i, 2) * q[2] + to_world.at(i, 3);
                    };
                    // the eyes (tracking's axes, metres, the camera's frame: x right) and their matrices, as corr_from_camera
                    Mat4 corr[2];
                    float t[2][3];
                    bool made = true;
                    const float ipd = rng.between(0.058f, 0.072f);
                    for (int e = 0; e < 2; e++) {
                        const float off_m[3] = {e == 0 ? -0.5f * ipd : 0.5f * ipd, 0, 0};
                        made = made && tvr::game_frustum_correction(p, k.fwd, k.proj_y, off_m, 100.0f, corr[e]);
                        tvr::eye_offset_view(k.fwd, k.proj_y, off_m, 100.0f, t[e]);
                    }
                    if (crop) {  // each eye its own frustum (crop_eyes: x' = a x + b w, a > 1, the eyes' b opposite)
                        const float a = rng.between(1.05f, 1.4f), b = (a - 1.0f) * rng.between(0.3f, 0.7f);
                        for (int e = 0; e < 2; e++)
                            for (int j = 0; j < 4; j++)
                                corr[e].at(0, j) = a * corr[e].at(0, j) + (e == 0 ? b : -b) * corr[e].at(3, j);
                    }
                    // his head joint (view space): 7 cm under the eyes' middle, 10 behind
                    const float jv[3] = {0, -7.0f * k.proj_y, -10.0f * k.fwd};
                    float joint[3];
                    world(jv, joint);
                    Mat4 cut, low2{}, low{};
                    float gone = 0, full = 0;
                    made = made && head_cut_matrix(p, v, joint, kHeadCutM * 100.0f, cut);
                    near_fade_reach(p, 100.0f, gone, full);
                    const float h = near_fade_half(corr, t);
                    made = made && near_fade_params(cut, gone, full, h, true) && near_fade_camera(v, p, joint, 0.0f, low2);
                    if (!made) {
                        places_bad += 1000;
                        continue;
                    }
                    cams++;
                    // the reach: gone 10 cm (13.5 past a 12 cm near plane), whole from 22 cm; the camera's place, the near plane
                    const float want_gone = std::max(10.0f, n + 1.5f);
                    reach_bad += std::fabs(gone - want_gone) > 1e-3f || std::fabs(full - 22.0f) > 1e-3f;
                    for (int i = 0; i < 3; i++) cam_bad += std::fabs(low2.at(i, 3) + jv[i]) > 1e-2f;
                    cam_bad += std::fabs(low2.at(3, 0) - n) > 1e-3f;
                    // each eye's place as the shader takes it: sign(its matrix's [2][0]) * h along the view's x
                    float side[2];
                    for (int e = 0; e < 2; e++) {
                        side[e] = corr[e].at(0, 2) > 0 ? 1.0f : corr[e].at(0, 2) < 0 ? -1.0f : 0.0f;
                        places_bad += std::fabs(side[e] * h - t[e][0]) > 1e-3f;
                    }
                    const auto truth = [&](const float q[3], int e, bool ball) {  // by the point's own place (view space)
                        const float de = std::sqrt((q[0] - t[e][0]) * (q[0] - t[e][0]) + q[1] * q[1] + q[2] * q[2]);
                        const float r = std::sqrt((q[0] - jv[0]) * (q[0] - jv[0]) + (q[1] - jv[1]) * (q[1] - jv[1]) +
                                                  (q[2] - jv[2]) * (q[2] - jv[2]));
                        const float R = kHeadCutM * 100.0f;
                        const float depth = k.fwd * q[2];
                        float s = ball ? std::clamp((r - R) / (kBallSoft * R), 0.0f, 1.0f) : 1.0f;
                        s *= std::clamp((de - gone) / (full - gone), 0.0f, 1.0f);
                        s *= std::clamp((depth - n) / (gone - n), 0.0f, 1.0f);
                        return s;
                    };
                    const auto shown = [&](const Mat4& cu, const float q[3], int e) {
                        float w[3], x[4];
                        world(q, w);
                        clip_of(vp, w, x);
                        const float cp[4] = {x[0], x[1], x[3], corr[e].at(0, 2)};
                        return near_fade_shown(cu, low, low2, cp);
                    };
                    // (A) each eye its own distance: points within 35 cm before the eyes, in sight of the frustum
                    const auto in_front = [&](float q[3], float dmin, float dmax) {
                        const float depth = rng.between(dmin, dmax);
                        q[0] = rng.between(-tl, tr) * depth;
                        q[1] = rng.between(-tb, tt) * depth;
                        q[2] = k.fwd * depth;
                    };
                    for (int i = 0; i < 300; i++) {
                        float q[3];
                        in_front(q, n, 35.0f);
                        float s[2];
                        for (int e = 0; e < 2; e++) {
                            s[e] = shown(cut, q, e);
                            const float d = std::fabs(s[e] - truth(q, e, true));
                            worst = std::max(worst, d);
                            wrong += d > kRound;
                        }
                        both++;
                        eyes_apart += std::fabs(s[0] - s[1]) > 0.1f;
                    }
                    // (B) no torn pieces: along a limb through the fade (2 to 45 cm from the eyes), every mm, no step;
                    // 0.6.9's hard cuts (eye_clearance + the ball) on the same limbs
                    Mat4 old;
                    head_cut_matrix(p, v, joint, kHeadCutM * 100.0f, old);
                    eye_clearance(old, p, 100.0f);
                    for (int sgi = 0; sgi < 20; sgi++) {
                        float a[3], b[3];
                        in_front(a, n, 12.0f);
                        in_front(b, 25.0f, 45.0f);
                        const float len = std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) +
                                                    (b[2] - a[2]) * (b[2] - a[2]));
                        const int nst = static_cast<int>(len * 10.0f);
                        float prev[2] = {-1, -1};
                        bool old_prev = false, old_torn = false;
                        for (int st = 0; st <= nst; st++) {
                            const float f = static_cast<float>(st) / static_cast<float>(nst);
                            const float q[3] = {a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f};
                            for (int e = 0; e < 2; e++) {
                                const float s = shown(cut, q, e);
                                if (prev[e] >= 0) step_most = std::max(step_most, std::fabs(s - prev[e]));
                                prev[e] = s;
                            }
                            float w[3], x[4];
                            world(q, w);
                            clip_of(vp, w, x);
                            const bool o = head_cut_leaves_out(old, x[0], x[1], x[3]);
                            if (st > 0 && o != old_prev) old_torn = true;
                            old_prev = o;
                            steps++;
                        }
                        segs++;
                        segs_old_torn += old_torn;
                    }
                    // nothing far off ever left out: 22 cm and more from both eyes, past 1.3 R of his head joint: whole
                    for (int i = 0; i < 200; i++) {
                        float q[3];
                        in_front(q, n, 300.0f);
                        const float r = std::sqrt((q[0] - jv[0]) * (q[0] - jv[0]) + (q[1] - jv[1]) * (q[1] - jv[1]) +
                                                  (q[2] - jv[2]) * (q[2] - jv[2]));
                        bool far = r > (1 + kBallSoft) * kHeadCutM * 100.0f + 0.01f && k.fwd * q[2] > gone + 0.01f;
                        for (int e = 0; e < 2; e++)
                            far = far && std::sqrt((q[0] - t[e][0]) * (q[0] - t[e][0]) + q[1] * q[1] + q[2] * q[2]) > full + 0.01f;
                        if (!far) continue;
                        far_n++;
                        for (int e = 0; e < 2; e++) {
                            float w[3], x[4];
                            world(q, w);
                            clip_of(vp, w, x);
                            const float cp[4] = {x[0], x[1], x[3], corr[e].at(0, 2)};
                            bool all = near_fade_shown(cut, low, low2, cp) == 1.0f;
                            for (int dy = 0; dy < 4; dy++)
                                for (int dx = 0; dx < 4; dx++) all = all && near_fade_drawn(cut, low, low2, cp, dx + 0.5f, dy + 0.5f);
                            far_bad += !all;
                        }
                    }
                    // (C) the near plane's edge never seen: at its depth (to 0.01 cm past it) anywhere across the frustum,
                    // corners too, no dot of a 4x4 block drawn in either eye (by the distance alone a corner would be)
                    for (int i = 0; i < 100; i++) {
                        float q[3];
                        in_front(q, n, n + 0.01f);
                        if (i < 8) q[0] = ((i & 1) ? tr : -tl) * k.fwd * q[2] * k.fwd, q[1] = ((i & 2) ? tt : -tb) * k.fwd * q[2] * k.fwd;
                        for (int e = 0; e < 2; e++) {
                            const float s = shown(cut, q, e);
                            plane_n++;
                            plane_bad += !(s < 0.5f / 16.0f);
                            const float de = std::sqrt((q[0] - t[e][0]) * (q[0] - t[e][0]) + q[1] * q[1] + q[2] * q[2]);
                            corner_old += (de - gone) / (full - gone) > 0.5f / 16.0f;
                        }
                    }
                    // (D) his hands held at a normal distance (23 to 60 cm from both eyes): whole, no dither
                    for (int i = 0; i < 100; i++) {
                        float q[3];
                        in_front(q, 23.0f, 60.0f);
                        bool hand = true;
                        for (int e = 0; e < 2; e++)
                            hand = hand && std::sqrt((q[0] - t[e][0]) * (q[0] - t[e][0]) + q[1] * q[1] + q[2] * q[2]) > 23.0f;
                        if (!hand) continue;
                        hands_n++;
                        for (int e = 0; e < 2; e++) hands_bad += shown(cut, q, e) != 1.0f;
                    }
                    // (E) his head: collapsed at the joint behind the eyes, wholly behind the near plane but the neck's
                    // top; drawn whole (his palette not found: the game's head, the 28 cm ball round ITS joint, which can
                    // stand anywhere before the eyes): what lies in the ball is gone in both eyes
                    {
                        const float gv[3] = {rng.between(-10, 10), rng.between(-10, 10), k.fwd * rng.between(5, 45)};
                        float gw[3];
                        world(gv, gw);
                        Mat4 whole;
                        const float R2 = kHeadCutWholeM * 100.0f;
                        if (!head_cut_matrix(p, v, gw, R2, whole) || !near_fade_params(whole, gone, full, h, true)) head_bad += 1000;
                        for (int i = 0; i < 100; i++) {
                            const float rr = rng.between(0, R2 - 0.05f), az = rng.between(0, 6.283f), el = rng.between(-1.5f, 1.5f);
                            const float q[3] = {gv[0] + rr * std::cos(el) * std::cos(az), gv[1] + rr * std::sin(el),
                                                gv[2] + rr * std::cos(el) * std::sin(az)};
                            if (!(k.fwd * q[2] > n)) continue;  // (behind the near plane: never drawn)
                            head_n++;
                            for (int e = 0; e < 2; e++) head_bad += shown(whole, q, e) != 0.0f;
                        }
                        for (int i = 0; i < 100; i++) {  // and the collapsed head's ball, where it is before the near plane
                            const float rr = rng.between(0, kHeadCutM * 100.0f - 0.05f), az = rng.between(0, 6.283f),
                                        el = rng.between(-1.5f, 1.5f);
                            const float q[3] = {jv[0] + rr * std::cos(el) * std::cos(az), jv[1] + rr * std::sin(el),
                                                jv[2] + rr * std::cos(el) * std::sin(az)};
                            if (!(k.fwd * q[2] > n)) continue;
                            head_n++;
                            for (int e = 0; e < 2; e++) head_bad += shown(cut, q, e) != 0.0f;
                        }
                    }
                    // body_fade off: no ball (R^2 0), the near fade alone
                    Mat4 nob;
                    head_cut_matrix(p, v, joint, kHeadCutM * 100.0f, nob);
                    near_fade_params(nob, gone, full, h, false);
                    noball_bad += nob.at(3, 3) != 0.0f;
                    for (int i = 0; i < 100; i++) {
                        float q[3];
                        in_front(q, n, 35.0f);
                        for (int e = 0; e < 2; e++) noball_bad += std::fabs(shown(nob, q, e) - truth(q, e, false)) > kRound;
                    }
                }
            }
        }
        char t[300];
        std::snprintf(t, sizeof t, "near fade, each eye its own place (two passes: the eye's vr_eye_corr; both eyes at once: "
                                   "vr_eye_corr_mv[view], the same two matrices) from its real matrix, cropped or not: %ld "
                                   "cameras, h wrong for %ld eyes", cams, places_bad);
        check(cams == 216 && places_bad == 0, t);
        std::snprintf(t, sizeof t, "near fade: %ld points x 2 eyes as each eye's own distance has them (worst %.5f, %ld off); "
                                   "the eyes apart by > 0.1 at %ld", both, static_cast<double>(worst), wrong, eyes_apart);
        check(wrong == 0 && both > 60000 && eyes_apart > 500, t);
        check(reach_bad == 0 && cam_bad == 0, "near fade's reach: gone 10 cm (13.5 past a 12 cm near plane), whole from 22 "
                                              "cm; vr_low2 the camera's place and the near plane");
        std::snprintf(t, sizeof t, "no torn pieces: %ld limbs through the fade, %ld steps of 1 mm, both eyes: the most one "
                                   "step changes it %.4f (0.6.9's hard cuts tore %ld of them)", segs, steps,
                      static_cast<double>(step_most), segs_old_torn);
        check(segs > 4000 && step_most < 0.08f && segs_old_torn > segs / 4, t);
        std::snprintf(t, sizeof t, "nothing far off left out (22 cm and more from both eyes, past his head's soft edge): every "
                                   "dot drawn (%ld places, %ld not)", far_n, far_bad);
        check(far_n > 10000 && far_bad == 0, t);
        std::snprintf(t, sizeof t, "the near plane's edge never seen: no dot at its depth, corners too, both eyes (%ld, %ld "
                                   "drawn; by the distance alone %ld would be)", plane_n, plane_bad, corner_old);
        check(plane_n > 40000 && plane_bad == 0 && corner_old > 0, t);
        std::snprintf(t, sizeof t, "his hands 23 to 60 cm from both eyes: whole, no dither (%ld places, %ld dithered)", hands_n,
                      hands_bad);
        check(hands_n > 10000 && hands_bad == 0, t);
        std::snprintf(t, sizeof t, "his head (collapsed: 15 cm round his joint; drawn whole: 28 cm round the game's, before "
                                   "the eyes): gone in both eyes (%ld places, %ld seen)",
                      head_n, head_bad);
        check(head_n > 1000 && head_bad == 0, t);
        check(noball_bad == 0, "body_fade off (no head cut): the near fade alone, R^2 0");
    }
    // the dither: the Jak and Daxter port's 4x4 table, each share k/16 exactly k dots of every 4x4 block, steady
    {
        const int jak[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        bool table = true, shares = true;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                table = table && near_fade_order(x + 0.5f, y + 0.5f) == (jak[(x & 3) + 4 * (y & 3)] + 0.5f) / 16.0f &&
                        near_fade_order(x + 0.5f + 4096, y + 0.5f + 2048) == near_fade_order(x + 0.5f, y + 0.5f);
        for (int kk = 0; kk <= 16; kk++) {
            for (int by = 0; by < 3; by++)
                for (int bx = 0; bx < 3; bx++) {
                    int drawn = 0;
                    for (int y = 0; y < 4; y++)
                        for (int x = 0; x < 4; x++) drawn += !(kk / 16.0f < near_fade_order(bx * 4 + x + 0.5f, by * 4 + y + 0.5f));
                    shares = shares && drawn == kk;
                }
        }
        check(table, "the near fade's dither: the Jak and Daxter port's 4x4 ordered table, by the dot's place alone (no "
                     "crawl: the same dot, the same threshold)");
        check(shares, "the near fade's dither: each share k/16 draws exactly k dots of every 4x4 block");
    }
    // the legs: 0.6.9's legs' fade on the same dither in near mode, and their part fade (a flip, a kick) eased
    {
        Rng rng(31);
        long legs_n = 0, near_bad = 0, far_n = 0, far_bad = 0, part_n = 0, part_bad = 0, hands_n = 0, hands_bad = 0;
        for (int look = 0; look < 200; look++) {
            const float yaw = rng.between(-3.1f, 3.1f), pitch = rng.between(-1.5f, 1.0f);
            const float joint[3] = {rng.between(-5000, 5000), rng.between(0, 20000), rng.between(-5000, 5000)};
            const float fx = -std::sin(yaw), fz = -std::cos(yaw), sx = -fz, sz = fx;
            const float eye[3] = {joint[0] + 10 * fx, joint[1] + 7, joint[2] + 10 * fz};
            const Mat4 v = view_of(yaw, pitch, 0, eye);
            const Mat4 p = frustum(-1.2f, 1.2f, -1.1f, 1.1f, 8, 100000, -1);
            float legs[6][3];
            for (int s = 0; s < 2; s++) {
                const float side = s == 0 ? -10.0f : 10.0f, kf = rng.between(8, 35), ku = rng.between(-25, -6);
                const float hip[3] = {joint[0] + side * sx, joint[1] - 55, joint[2] + side * sz};
                const float knee[3] = {joint[0] + side * sx + kf * fx, joint[1] + ku, joint[2] + side * sz + kf * fz};
                const float ankle[3] = {knee[0] - 10 * fx, knee[1] - 42, knee[2] - 10 * fz};
                for (int i = 0; i < 3; i++) legs[3 * s][i] = hip[i], legs[3 * s + 1][i] = knee[i], legs[3 * s + 2][i] = ankle[i];
            }
            Mat4 cut, low, low2, low2p;
            float gone, full;
            near_fade_reach(p, 100.0f, gone, full);
            if (!head_cut_matrix(p, v, joint, kHeadCutM * 100.0f, cut) || !near_fade_params(cut, gone, full, 0.0f, true) ||
                !low_fade_matrices(v, joint, legs, 100.0f, low, low2)) {
                near_bad += 1000;
                continue;
            }
            low2p = low2;
            near_fade_camera(v, p, joint, 0.0f, low2);
            near_fade_camera(v, p, joint, 1.0f, low2p);
            const Mat4 vp = p * v;
            float depth = 0;
            const auto shown_at = [&](const float q[3], const Mat4& l2) {
                float x[4];
                clip_of(vp, q, x);
                const float cp[4] = {x[0], x[1], x[3], 0.0f};
                depth = x[3];
                return x[3] > 8.5f ? near_fade_shown(cut, low, l2, cp) : -1.0f;
            };
            for (int i = 0; i < 200; i++) {
                const int s = i & 1, kk = (i >> 1) & 1;
                const float f = rng.between(0, 1);
                float q[3];
                for (int j = 0; j < 3; j++)
                    q[j] = legs[3 * s + kk][j] + (legs[3 * s + kk + 1][j] - legs[3 * s + kk][j]) * f + rng.between(-5.5f, 5.5f);
                const float sh = shown_at(q, low2);
                if (sh < 0) continue;
                const float r = dist(q, joint), de = dist(q, eye);
                legs_n++;
                if (r < kLowFadeInM * 100.0f - 0.5f) near_bad += sh != 0.0f;
                if (r > kLowFadeOutM * 100.0f + 0.5f && de > full + 0.5f && depth > gone + 0.5f) far_n++, far_bad += sh != 1.0f;
                if (r < kLowFadeOutM * 100.0f - 0.5f) part_n++, part_bad += shown_at(q, low2p) != 0.0f;
            }
            for (int i = 0; i < 100; i++) {
                const float d = rng.between(25, 40), ax = rng.between(-0.6f, 0.6f), ay = rng.between(-0.6f, 0.2f);
                const float q[3] = {eye[0] + d * fx + ax * d * sx, eye[1] + ay * d, eye[2] + d * fz + ax * d * sz};
                float g = 1e9f;
                for (int s = 0; s < 2; s++)
                    for (int kk = 0; kk < 2; kk++) g = std::min(g, low_fade_seg(q, legs[3 * s + kk], legs[3 * s + kk + 1]));
                if (g < 16.0f || dist(q, eye) < full + 0.5f || dist(q, joint) < 20.0f) continue;
                const float a = shown_at(q, low2), b = shown_at(q, low2p);
                if (a < 0 || !(depth > gone + 0.5f)) continue;
                hands_n++;
                hands_bad += a != 1.0f || b != 1.0f;
            }
        }
        char t[260];
        std::snprintf(t, sizeof t, "near fade, his legs: nearer than 17 cm to his head joint gone, past 40 cm (and 22 from the "
                                   "eyes, past the near plane's edge) whole (%ld places; %ld, %ld of %ld wrong)", legs_n, near_bad, far_bad, far_n);
        check(legs_n > 20000 && near_bad == 0 && far_n > 1000 && far_bad == 0, t);
        std::snprintf(t, sizeof t, "near fade, his legs' part fade at 1 (a flip, a kick): all of them within 40 cm of his head "
                                   "gone (%ld places, %ld seen), his hands still whole (%ld places, %ld not)", part_n, part_bad,
                      hands_n, hands_bad);
        check(part_n > 5000 && part_bad == 0 && hands_n > 2000 && hands_bad == 0, t);
        // eased as the Jak port's: one frame's ask at 90 Hz: all out by 0.08 s, held to 0.35 s after it, back by 0.28 s more
        float fade = 0;
        double asked = -1;
        bool out_in_time = false, held = true, back_in_time = false, smooth = true;
        float last = 0;
        for (int f = 0; f < 120; f++) {
            const double now = f / 90.0;
            legs_part_fade(fade, f == 0, asked, now, 1.0f / 90.0f);
            if (now <= 0.081 && fade >= 1.0f) out_in_time = true;
            if (now > 0.09 && now < kLegsFadeHold - 0.001 && fade < 1.0f) held = false;
            if (now >= kLegsFadeHold + kLegsFadeIn + 0.012 && fade <= 0.0f) back_in_time = true;
            smooth = smooth && std::fabs(fade - last) <= 1.0f / 90.0f / kLegsFadeOut + 1e-4f;
            last = fade;
        }
        check(out_in_time && held && back_in_time && smooth,
              "near fade, the legs' part fade: out in 0.08 s, held 0.35 s, back in 0.28 s, never a jump");
    }
    // off and refused: 0.6.9's matrices never ask for the near fade ([1].w 0); bad numbers change nothing
    {
        Mat4 cut;
        const float joint[3] = {0, 50, 0};
        const Mat4 p = frustum(-1, 1, -1, 1, 8, 100000, -1);
        head_cut_matrix(p, Mat4::identity(), joint, 15, cut);
        eye_clearance(cut, p, 100);
        const Mat4 keep = cut;
        bool same = true;
        for (int i = 0; i < 16; i++) same = same && keep.m[i] == cut.m[i];
        const bool refused = !near_fade_params(cut, 0, 22, 3.2f, true) && !near_fade_params(cut, 10, 10, 3.2f, true) &&
                             !near_fade_params(cut, 10, NAN, 3.2f, true) && !near_fade_params(cut, 10, 22, NAN, true);
        for (int i = 0; i < 16; i++) same = same && keep.m[i] == cut.m[i];
        check(cut.at(3, 1) == 0 && cut.at(3, 0) == 0 && same && refused,
              "near_fade off: 0.6.9's cut (ball + 12 cm) has [1].w 0 (the shader's 0.6.9 branch); bad numbers refused");
        Mat4 c2[2] = {Mat4::identity(), Mat4::identity()};
        const float tt[2][3] = {{-3.2f, 0, 0}, {3.2f, 0, 0}};
        check(near_fade_half(c2, tt) == 0, "the eyes not told apart (an eye test, one view for both): the eyes' middle");
    }
#else
    check(false, "0.6.9: no near-eye dither fade (gl/head_cut.h: no near_fade_*): his limbs torn by the hard cuts");
#endif

    std::printf("%s: %d failed\n", g_fail == 0 ? "ALL PASS" : "FAILED", g_fail);
    return g_fail == 0 ? 0 : 1;
}
