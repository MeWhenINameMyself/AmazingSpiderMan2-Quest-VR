// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.8: his own head at the eyes, left out WHOLE (gl_layer.cpp inject / inject_fragment, set_fade;
// vr/tasm2vr.cpp corr_from_camera). Pure math: tests/gl_stereo_test.cpp ("his_head_cut_*") and tests/head_cut_test.cpp.
//
// 0.4 to 0.6.7 thinned out whatever of the characters' draws lay nearer the eyes than a window depth (0.33 m, a 4x4 ordered
// dither, all gone at 0.17 m). His hands and forearms are that near all the time (the phone, a look at a hand, a swing, a
// punch): the owner's "film grain ... I can see the pixels" (0.6.7's video: the hand nearest the eyes a regular dot grid).
// What must not be seen at the eyes is his own head and neck: skin_ik collapses his head onto the joint it is drawn at, his
// neck's top hangs from it. So the cut is now a ball in the world round that joint, and what lies in it is left out whole:
// no pattern anywhere, and nothing of his hands (20 cm and more from that joint while he holds them before his face; his
// neck lies within 7 to 13 cm of it, his clavicles 16, his shoulders' joints 29: skin_ik.cpp kJoints, cm).
//
// The characters' vertex shaders hand on the game's clip x, y, w of each vertex (`vr_cp`: the camera's, before the eye's
// matrix, so the same for both eyes); the fragment shader takes it to the camera's view space less the ball's centre with
// one matrix (`vr_cut`):  d = vr_cut * vec4(x, y, w, 1): d.xyz the fragment against the centre (view space, game units),
// d.w the radius squared; left out when dot(d.xyz, d.xyz) < d.w.
// Exact for any perspective: x, y, w are affine in the vertex's place, and the GPU's perspective-correct interpolation
// hands each fragment its own. Nothing of the near plane (the projection's z row is not used), the viewport, MSAA or the
// eye's matrix enters. Off: all zero (0 < 0: nothing is left out). The identity (the engine's default for a matrix it has
// no value for, rewritten before each draw anyway) would leave out only what is within one unit (1 cm) of the camera.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/mat.h"

namespace tvr::glx {

// The ball's radius round the joint his head is drawn at, metres (times the world's units in a metre): his neck and the
// head's collapse wholly, his hands, forearms, upper arms and chest never (see above).
constexpr float kHeadCutM = 0.15f;
// His head NOT collapsed (his palette not found: the game's head drawn): round the head joint, the whole head (its top
// 25 cm above the joint in his bind).
constexpr float kHeadCutWholeM = 0.28f;

// `out` for the camera (`proj` view to clip, `view` world to view, rigid) and the ball (`centre` world, `radius` world
// units). False (out all zero: nothing left out) for a projection that is no perspective or numbers not finite.
inline bool head_cut_matrix(const Mat4& proj, const Mat4& view, const float centre[3], float radius, Mat4& out) {
    out = Mat4{};
    if (!(radius > 0) || !std::isfinite(radius) || !std::isfinite(centre[0] + centre[1] + centre[2])) return false;
    // x, y, w of the clip: rows 0, 1, 3 of the projection (a 3x3 `a` on the view's x, y, z, and `b` the constant)
    const int rows[3] = {0, 1, 3};
    double a[3][3], b[3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) a[i][j] = proj.at(rows[i], j);
        b[i] = proj.at(rows[i], 3);
    }
    const double c00 = a[1][1] * a[2][2] - a[1][2] * a[2][1];
    const double c01 = a[1][2] * a[2][0] - a[1][0] * a[2][2];
    const double c02 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    const double det = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02;
    if (!(std::fabs(det) > 1e-12) || !std::isfinite(det)) return false;
    double inv[3][3];
    inv[0][0] = c00 / det;
    inv[1][0] = c01 / det;
    inv[2][0] = c02 / det;
    inv[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) / det;
    inv[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) / det;
    inv[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) / det;
    inv[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) / det;
    inv[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) / det;
    inv[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) / det;
    // the centre in the view space
    double c[3];
    for (int i = 0; i < 3; i++) {
        c[i] = view.at(i, 0) * centre[0] + view.at(i, 1) * centre[1] + view.at(i, 2) * centre[2] + view.at(i, 3);
    }
    Mat4 m{};
    for (int i = 0; i < 3; i++) {
        double k = 0;
        for (int j = 0; j < 3; j++) {
            m.at(i, j) = static_cast<float>(inv[i][j]);
            k += inv[i][j] * b[j];
        }
        m.at(i, 3) = static_cast<float>(-k - c[i]);
    }
    m.at(3, 3) = radius * radius;
    for (float v : m.m) {
        if (!std::isfinite(v)) return false;
    }
    out = m;
    return true;
}

// Spare bottom-row component, otherwise zero. Clip depth from the centre camera is common to both
// eyes. Leave the old joint sphere intact and also trim character fragments in the first 12 cm,
// even when the body animation or a physical lean has moved the eyes outside that sphere.
inline void eye_clearance(Mat4& cut, const Mat4& proj, float scale) {
    const float depth = 0.12f * scale * std::fabs(proj.at(3,2));
    if (cut.at(3,3)>0 && depth>0 && std::isfinite(depth) &&
        proj.at(3,0)==0 && proj.at(3,1)==0 && proj.at(3,3)==0) cut.at(3,2)=depth;
}

// What the fragment shader decides, on the CPU (the tests): the game's clip x, y, w of a point left out by `cut`.
inline bool head_cut_leaves_out(const Mat4& cut, float x, float y, float w) {
    float d[4];
    for (int i = 0; i < 4; i++) d[i] = cut.at(i, 0) * x + cut.at(i, 1) * y + cut.at(i, 2) * w + cut.at(i, 3);
    return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < cut.at(3,3) || std::fabs(w) < cut.at(3,2);
}

// ---- 0.6.9 (fix15, item 6; the owner: "Sometimes there's still some weird lower body clipping into the face ... do the
// dither fade a little bit more so it's more smoother for the lower torso portion. I still like ... seeing the legs ... move
// during combos ... I don't want it to be too overbearing"). His HIPS AND LEGS (within kLowLegM of his legs' bones: hip to
// knee to ankle, each side, as skin_ik drew them: body_limbs 6-9) fade out as they come within kLowFadeOutM of the head
// joint at his eyes, all gone at kLowFadeInM, by a fine per-dot noise (interleaved gradient noise of the dot's place: no 4x4
// grid, the same from frame to frame). Anything else of him never fades: his hands, arms, chest (perf44's 0.6.8: no grain on
// his hands). The height along his trunk could not tell them: in a tuck or a crouch his knees come up to his chest's height.
// Two matrices beside vr_cut (gl_layer inject_fragment), in the camera's view space less the head cut's centre (game
// units), as vr_cut's d.xyz:
//   vr_low:  columns 0-2 his left hip, knee, ankle; column 3 (radius all gone, radius it begins, the legs' reach, > 0: on)
//   vr_low2: columns 0-2 his right hip, knee, ankle; column 3 zero.
// All zero: off, 0.6.8's way exactly.
#define TVR_LOW_FADE 1
constexpr float kLowFadeInM = 0.17f;   // metres from his head joint: nothing of his legs nearer
constexpr float kLowFadeOutM = 0.40f;  // ... all of them farther (his legs before him as he looks down: 0.9 m and more)
constexpr float kLowLegM = 0.14f;      // round his legs' bones: his thighs and hips (warp_limbs: thigh 12 cm, shin 11)

// `low`, `low2` for the camera (`view` world to view, rigid), the head cut's centre `head` and his legs `legs` (world,
// game units: left hip, knee, ankle, right hip, knee, ankle), the world's units in a metre. False (both all zero: off) when
// a number is not finite or a leg's bone is under 5 units or over 2 m long.
inline bool low_fade_matrices(const Mat4& view, const float head[3], const float legs[6][3], float units_m, Mat4& low,
                              Mat4& low2) {
    low = Mat4{};
    low2 = Mat4{};
    if (!(units_m > 0) || !std::isfinite(units_m)) return false;
    for (int s = 0; s < 2; s++) {
        for (int k = 0; k < 2; k++) {
            const float* p = legs[3 * s + k];
            const float* q = legs[3 * s + k + 1];
            const float d = std::sqrt((q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]));
            if (!(d > 5.0f) || !(d < 2.0f * units_m) || !std::isfinite(d)) return false;
        }
    }
    double h[3];
    for (int i = 0; i < 3; i++) h[i] = view.at(i, 0) * head[0] + view.at(i, 1) * head[1] + view.at(i, 2) * head[2] + view.at(i, 3);
    Mat4 m[2] = {};
    for (int s = 0; s < 2; s++) {
        for (int k = 0; k < 3; k++) {
            const float* p = legs[3 * s + k];
            for (int i = 0; i < 3; i++) {
                m[s].at(i, k) = static_cast<float>(view.at(i, 0) * p[0] + view.at(i, 1) * p[1] + view.at(i, 2) * p[2] +
                                                   view.at(i, 3) - h[i]);
            }
        }
    }
    m[0].at(0, 3) = kLowFadeInM * units_m;
    m[0].at(1, 3) = kLowFadeOutM * units_m;
    m[0].at(2, 3) = kLowLegM * units_m;
    m[0].at(3, 3) = 1.0f;
    for (const Mat4& x : m) {
        for (float v : x.m) {
            if (!std::isfinite(v)) return false;
        }
    }
    low = m[0];
    low2 = m[1];
    return true;
}

// The injected shader's noise for a dot (gl_FragCoord.xy, a dot's centre at .5), 0..1: interleaved gradient noise.
inline float low_fade_noise(float fx, float fy) {
    const float a = 0.06711056f * fx + 0.00583715f * fy;
    const float f = 52.9829189f * (a - std::floor(a));
    return f - std::floor(f);
}

// A point's distance from a bone a..b (the injected shader's vr_seg)
inline float low_fade_seg(const float p[3], const float a[3], const float b[3]) {
    float ab[3], ap[3];
    for (int i = 0; i < 3; i++) ab[i] = b[i] - a[i], ap[i] = p[i] - a[i];
    const float t = std::clamp((ap[0] * ab[0] + ap[1] * ab[1] + ap[2] * ab[2]) /
                                   std::max(ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2], 1e-4f), 0.0f, 1.0f);
    float d = 0;
    for (int i = 0; i < 3; i++) d += (ap[i] - ab[i] * t) * (ap[i] - ab[i] * t);
    return std::sqrt(d);
}

// What the fragment shader keeps of a dot, on the CPU (the tests; line for line the injected GLSL): how much of his body
// is kept there (1 all, 0 none) for `cut` (vr_cut), `low`, `low2` at the game's clip x, y, w. The dot is drawn when the
// keep is at least its noise (low_fade_noise).
inline float low_fade_keep(const Mat4& cut, const Mat4& low, const Mat4& low2, float x, float y, float w) {
    float d[3];
    for (int i = 0; i < 3; i++) d[i] = cut.at(i, 0) * x + cut.at(i, 1) * y + cut.at(i, 2) * w + cut.at(i, 3);
    if (!(low.at(3, 3) > 0)) return 1.0f;
    const float r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(r < low.at(1, 3))) return 1.0f;
    float c[2][3][3];
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 3; i++) c[0][k][i] = low.at(i, k), c[1][k][i] = low2.at(i, k);
    const float g = std::min(std::min(low_fade_seg(d, c[0][0], c[0][1]), low_fade_seg(d, c[0][1], c[0][2])),
                             std::min(low_fade_seg(d, c[1][0], c[1][1]), low_fade_seg(d, c[1][1], c[1][2])));
    if (!(g < low.at(2, 3))) return 1.0f;
    const float t = std::clamp((r - low.at(0, 3)) / std::max(low.at(1, 3) - low.at(0, 3), 1e-3f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// ---- 0.6.10 (body64; the owner on 0.6.9: "The dither fade on the body, like as I look down at myself and like hands like go
// to my head ... that's not there. ... like Jak and Daxter, our port there. The dither fade was almost perfect in that port"):
// the near-eye fade, the Jak and Daxter port's (its merc2.frag: per dot by the distance to the eye, times a part's eased
// fade, ONE 4x4 ordered dither for both). Option near_fade (tasm2vr.cpp corr_from_camera); off: 0.6.9's hard cuts above.
// 0.6.9's eye_clearance left out every fragment nearer than 12 cm in view DEPTH and the ball round his head joint left out
// what was in it, both whole: a plane or a sphere through a limb or his chest leaves a ring of it, its inside seen through
// the cut (the owner's 0.6.9 videos: the long red ribbon and the blue thigh shells at a swing's start and after a landing,
// "weird clipping", the black box at the bottom). Now, per dot, for everything the characters' shaders draw in the eyes:
//   shown = ball * near * plane * legs, drawn where shown >= the ordered dither's threshold at the dot (near_fade_order):
//   ball:  0 within the head cut's radius R of his head joint (his collapsed head, his neck), up to 1 at 1.3 R (a soft
//          edge where the hard sphere was);
//   near:  0 nearer than `gone` to THIS eye (each eye its own place: a hand at 14 cm from the left eye and 18 from the right
//          is thinner in the left), 1 from `full` on (kNearGoneM, kNearFullM: the Jak port's 7 and 16 cm a little wider,
//          `gone` always past the near plane);
//   plane: 0 at the near plane's depth, 1 from `gone`'s depth on (at the frustum's edges a point on the near plane is
//          farther than `gone` from the eye: the near plane's cut edge of a limb is never seen, both eyes, any look);
//   legs:  0.6.9's legs' fade (low_fade_keep's smooth step, no longer its own noise: one pattern, never two), times the
//          legs' part fade (eased over a few frames as the Jak port's: out in 0.08 s, held 0.35 s, back in 0.28 s) while a
//          leg is at his head (a flip, a kick).
// No dither for hands held at a normal distance (past 22 cm of both eyes), nothing for other draws (no discard compiled in
// any other shader), the shadow pass whole (its draws have no eye: all zero). Where the uniforms carry it (no new uniform):
//   vr_cut row 3: [0].w gone, [1].w full (> 0: this fade; 0: 0.6.9's), [2].w the eyes' half offset h (signed), [3].w R^2;
//   vr_low2 column 3: xyz the camera (the eyes' middle) against the head cut's centre (view space), w the legs' part fade;
//   vr_low2 [0].w: the near plane's depth (the game's clip w, view units; 0.6.9 leaves vr_low2's row 3 zero);
//   vr_low: the legs as 0.6.9 (all zero: no legs' fade);
//   vr_cp.w (the vertex shader's): its eye's matrix's row 0, column 2 (vr_eye_corr[2][0]): its sign tells the eye (the
//   eyes' offsets are along the view's x alone, opposite: game_frustum_correction's I + u r3^T, u = -P t, the crop's scale
//   positive), so this eye's place is the camera's + (sign * h, 0, 0) in both-eyes-at-once and two-pass programs alike.
constexpr float kNearGoneM = 0.10f;  // metres from an eye: nothing of any character nearer
constexpr float kNearFullM = 0.22f;  // ... all of it from here on (hands held before the face: 25 cm and more)
constexpr float kNearPastPlaneM = 0.015f;  // `gone` at least this past the near plane (4, 8 or 12 cm in first person)
constexpr float kNearRampM = 0.07f;  // `full` at least this past `gone` (the near plane at 12 cm: gone 13.5, full 22)
#define TVR_NEAR_FADE 1
constexpr float kBallSoft = 0.3f;    // the head cut's soft edge: R to (1 + this) R
// The legs' part fade (the Jak port's kFadeOut, kFadeHold, kFadeIn), and how near his head joint a leg's bone asks for it.
constexpr float kLegsFadeOut = 0.08f, kLegsFadeIn = 0.28f;
constexpr double kLegsFadeHold = 0.35;
constexpr float kLegsAskM = 0.20f;

// The projection's near plane (view units; 0: not a perspective).
inline float projection_near(const Mat4& p) {
    const float s = p.at(3, 2);
    if (!(std::fabs(std::fabs(s) - 1.0f) < 1e-4f) || p.at(3, 0) != 0 || p.at(3, 1) != 0 || p.at(3, 3) != 0) return 0;
    const float d = p.at(2, 2) + s;
    if (!(std::fabs(d) > 1e-9f)) return 0;
    const float n = -s * p.at(2, 3) / d;
    return std::isfinite(n) && n > 0 ? n : 0.0f;
}

// The near fade's numbers into `cut` (head_cut_matrix's; its R^2 kept): gone and full (view units, 0 < gone < full), the
// eyes' half offset h. `ball` false: no head cut (R^2 0: the option body_fade off).
inline bool near_fade_params(Mat4& cut, float gone, float full, float h, bool ball) {
    if (!(gone > 0) || !(full > gone) || !std::isfinite(full) || !std::isfinite(h)) return false;
    cut.at(3, 0) = gone;
    cut.at(3, 1) = full;
    cut.at(3, 2) = h;
    if (!ball) cut.at(3, 3) = 0;
    return true;
}

// `gone`, `full` for a projection (its near plane) and the world's units in a metre.
inline void near_fade_reach(const Mat4& proj, float units_m, float& gone, float& full) {
    gone = std::max(kNearGoneM * units_m, projection_near(proj) + kNearPastPlaneM * units_m);
    full = std::max(kNearFullM * units_m, gone + kNearRampM * units_m);
}

// vr_low2's share of the near fade (0.6.9's vr_low2 kept in columns 0-2, rows 0-2): column 3 the camera (the eyes' middle)
// against the head cut's centre `centre` (world) in the view space, and the legs' part fade `legs` (0..1); row 3 of
// column 0 the near plane's depth (the game's clip w) of `proj`. False (low2 untouched) for numbers not finite.
inline bool near_fade_camera(const Mat4& view, const Mat4& proj, const float centre[3], float legs, Mat4& low2) {
    float c[3];
    for (int i = 0; i < 3; i++) {
        c[i] = -(view.at(i, 0) * centre[0] + view.at(i, 1) * centre[1] + view.at(i, 2) * centre[2] + view.at(i, 3));
    }
    if (!std::isfinite(c[0] + c[1] + c[2]) || !std::isfinite(legs)) return false;
    for (int i = 0; i < 3; i++) low2.at(i, 3) = c[i];
    low2.at(3, 3) = std::clamp(legs, 0.0f, 1.0f);
    low2.at(3, 0) = projection_near(proj);
    return true;
}

// The eyes' half offset h (signed: the eye whose matrix has a positive row 0, column 2 is at +h along the view's x) from
// the two eyes' matrices and their places in the camera's view space (t[e], view units: eye_offset_view's). 0 (both eyes
// at the camera, the middle) when the matrices do not tell the eyes apart (an eye test, one view for both, no matrix) or
// the eyes are not level and opposite.
inline float near_fade_half(const Mat4 corr[2], const float t[2][3]) {
    const float s0 = corr[0].at(0, 2), s1 = corr[1].at(0, 2);
    if (!(s0 * s1 < 0) || !std::isfinite(s0 * s1)) return 0;
    const float w = 0.5f * (t[0][0] - t[1][0]);
    const float level = std::fabs(t[0][1]) + std::fabs(t[0][2]) + std::fabs(t[1][1]) + std::fabs(t[1][2]);
    if (!(std::fabs(w) > 0) || !(level < 0.1f * std::fabs(w)) || !(std::fabs(t[0][0] + t[1][0]) < 0.1f * std::fabs(w))) return 0;
    return s0 > 0 ? w : -w;
}

// The ordered dither's threshold at a dot (gl_FragCoord.xy, a dot's centre at .5): (order + 0.5) / 16, the order the Jak
// port's table's (merc2.frag: 0 8 2 10 / 12 4 14 6 / 3 11 1 9 / 15 7 13 5, by x + 4 y of the dot mod 4), made in GLSL ES
// 1.00 by the two-level Bayer rule: 4 M2(x mod 2, y mod 2) + M2(x div 2, y div 2), M2(x, y) = (3 y + 2 x) mod 4.
inline float near_fade_order(float fx, float fy) {
    const float qx = std::fmod(std::floor(fx), 4.0f), qy = std::fmod(std::floor(fy), 4.0f);
    const float lx = std::fmod(qx, 2.0f), ly = std::fmod(qy, 2.0f), hx = std::floor(qx * 0.5f), hy = std::floor(qy * 0.5f);
    const float o = 4.0f * std::fmod(3.0f * ly + 2.0f * lx, 4.0f) + std::fmod(3.0f * hy + 2.0f * hx, 4.0f);
    return (o + 0.5f) / 16.0f;
}

// ---- 0.6.11 (body68; the owner: "some of the body's still clipping into the head ... like a black X that shows up"; options
// neck_closed, body_parts). Drawn offline from his symbiote suit's real mesh (tests/body_view_test.cpp): with his head and
// neck cut out his suit is an open tube seen from above, its inside not drawn (back faces), and what shows through the hole
// is only the few edges of his own waist and hips that face up, crossing black slivers, and his legs. Now:
//   - his neck is closed (skin_ik neck_lid: a lid of his own suit at his collar), and no ball is cut round his head joint
//     (his throat is 9 cm from it: the ball opened him again; nothing of his head is left there to cut);
//   - where the near fade still opens him (a lean, a bob), what lies behind his trunk's core as this eye sees it is left out
//     as his trunk would hide it (body_core_clear): never his arms or hands (their mark is 0);
//   - his trunk and legs have their own fade (body_view_params), from half of its `full` (`gone` at least) to it;
//   - a part the option hides is left out where more than a small share of a dot's skin is that part's (parts_shown).
// The marks come with his palette (skin_ik.h TVR_SKIN_MARKS; vr_sk: x trunk and legs 1, arms 0; y hidden 1), everyone
// else's are 0. Where the uniforms carry the rest (no new uniform): vr_low [0..2].w the core's upper end against the head
// cut's centre (view space), its lower end the middle of vr_low's and vr_low2's hips; vr_low2 [1].w the core's radius (> 0:
// on), [2].w his trunk's and legs' `full` (> 0: instead of vr_cut [1].w; their `gone` the more of vr_cut [0].w and half of it).
#define TVR_BODY_VIEW 1
constexpr float kBodyFullM = 0.16f, kBodyWideM = 0.36f;
constexpr float kCoreEyeM = 0.30f, kCoreInM = 0.18f;  // the eyes off the core: in their place, inside his trunk
constexpr float kCoreM = 0.06f;     // the core's radius (his waist is 9 to 13 cm, his chest 12 to 16)
constexpr float kCoreSoft = 0.5f;   // ... and its soft edge: to (1 + this) of it

// The least distance between the segments p..q and a..b (the injected shader's vr_segs)
inline float seg_seg(const float p[3], const float q[3], const float a[3], const float b[3]) {
    float d1[3], d2[3], r[3];
    for (int i = 0; i < 3; i++) d1[i] = q[i] - p[i], d2[i] = b[i] - a[i], r[i] = p[i] - a[i];
    const auto dot3 = [](const float* x, const float* y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
    const float aa = std::max(dot3(d1, d1), 0.0001f), e = std::max(dot3(d2, d2), 0.0001f);
    const float bb = dot3(d1, d2), c = dot3(d1, r), f = dot3(d2, r);
    const float den = aa * e - bb * bb;
    float s = std::clamp((bb * f - c * e) / std::max(den, 0.0001f), 0.0f, 1.0f);
    const float t = std::clamp((bb * s + f) / e, 0.0f, 1.0f);
    s = std::clamp((bb * t - c) / aa, 0.0f, 1.0f);
    float g[3];
    for (int i = 0; i < 3; i++) g[i] = r[i] + d1[i] * s - d2[i] * t;
    return std::sqrt(dot3(g, g));
}

// A part the option hides, by its mark over a dot (skin_ik kPartHide, 2, times its share of the skin there): all kept to a
// share of 17%, gone over 32%.
inline float parts_shown(float hidden) { return std::clamp((0.65f - hidden) / 0.3f, 0.0f, 1.0f); }
// ... with the near fade off (0.6.9's hard cuts: the injected shader's else branch): gone past half its share, one clean edge
inline bool parts_drawn_hard(float hidden) { return !(hidden > 0.5f); }

// 1.0.0 (gl/skin_ik.h TVR_ARM_RINGS, its kRingLow and kRingStep): his arms' fade by rings: `q` a dot's share of its bones'
// marks (vr_sk.z; 0 nobody's): how much of it the nearness of its whole piece leaves (1 all, 0 none). His arms fade by this
// alone; his trunk (its share of the dot `body`, his clavicles' half of one) by the dot's own distance as before.
inline float ring_shown(float q) { return q > 0.01f ? std::clamp((q - 0.02f) / 0.24f - 1.0f, 0.0f, 1.0f) : 1.0f; }

// How much of a dot is shown (1 all, 0 none), on the CPU, line for line the injected GLSL (gl_layer inject_fragment) in
// near-fade mode: `cp` the vertex shader's vr_cp (the game's clip x, y, w; its eye's matrix's [2][0]).
// (0.6.11: `sk` his marks, vr_sk: everyone else's 0; seg_seg, parts_shown: body_view_params, below)
// (1.0.0: `ring` the dot's third mark, vr_sk.z: ring_shown)
inline float near_fade_shown(const Mat4& cut, const Mat4& low, const Mat4& low2, const float cp[4], const float sk[2] = nullptr,
                             float ring = 0.0f) {
    const float body = sk != nullptr ? sk[0] : 0.0f, hidden = sk != nullptr ? sk[1] : 0.0f;
    float d[3];
    for (int i = 0; i < 3; i++) d[i] = cut.at(i, 0) * cp[0] + cut.at(i, 1) * cp[1] + cut.at(i, 2) * cp[2] + cut.at(i, 3);
    const float r = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float R = std::sqrt(std::max(cut.at(3, 3), 0.0f));
    float show = std::clamp((r - R) / std::max(kBallSoft * R, 0.001f), 0.0f, 1.0f);
    const float side = cp[3] > 0 ? 1.0f : cp[3] < 0 ? -1.0f : 0.0f;
    const float e[3] = {d[0] - low2.at(0, 3) - side * cut.at(3, 2), d[1] - low2.at(1, 3), d[2] - low2.at(2, 3)};
    const float de = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    const float wide = low2.at(3, 2) > 0 ? body : 0.0f;  // his trunk and legs: their own reach
    const float gone = cut.at(3, 0) + (std::max(cut.at(3, 0), 0.5f * low2.at(3, 2)) - cut.at(3, 0)) * wide;
    const float full = cut.at(3, 1) + (low2.at(3, 2) - cut.at(3, 1)) * wide;
    float near = std::clamp((de - gone) / std::max(full - gone, 0.001f), 0.0f, 1.0f);
    if (ring > 0.01f) near = std::min(1.0f + (near - 1.0f) * std::clamp(2.0f * body, 0.0f, 1.0f), ring_shown(ring));
    show *= near * parts_shown(hidden);
    if (body > 0 && low2.at(3, 1) > 0) {
        float eye[3], a[3], b[3];
        for (int i = 0; i < 3; i++) eye[i] = d[i] - e[i], a[i] = low.at(3, i), b[i] = 0.5f * (low.at(i, 0) + low2.at(i, 0));
        const float g = std::clamp((seg_seg(eye, d, a, b) / low2.at(3, 1) - 1.0f) / kCoreSoft, 0.0f, 1.0f);
        show *= 1.0f + (g - 1.0f) * body;
    }
    show *= std::clamp((cp[2] - low2.at(3, 0)) / std::max(cut.at(3, 0) - low2.at(3, 0), 0.001f), 0.0f, 1.0f);
    if (low.at(3, 3) > 0 && r < low.at(1, 3)) {
        float c[2][3][3];
        for (int k = 0; k < 3; k++)
            for (int i = 0; i < 3; i++) c[0][k][i] = low.at(i, k), c[1][k][i] = low2.at(i, k);
        const float g = std::min(std::min(low_fade_seg(d, c[0][0], c[0][1]), low_fade_seg(d, c[0][1], c[0][2])),
                                 std::min(low_fade_seg(d, c[1][0], c[1][1]), low_fade_seg(d, c[1][1], c[1][2])));
        if (g < low.at(2, 3)) {
            const float t = std::clamp((r - low.at(0, 3)) / std::max(low.at(1, 3) - low.at(0, 3), 1e-3f), 0.0f, 1.0f);
            show *= std::min(t * t * (3.0f - 2.0f * t), 1.0f - low2.at(3, 3));
        }
    }
    return show;
}

// A dot drawn (true) or left out, as the shader decides it in near-fade mode.
inline bool near_fade_drawn(const Mat4& cut, const Mat4& low, const Mat4& low2, const float cp[4], float fx, float fy,
                            const float sk[2] = nullptr, float ring = 0.0f) {
    const float show = near_fade_shown(cut, low, low2, cp, sk, ring);
    return !(show < 1.0f) || !(show < near_fade_order(fx, fy));
}

// The core's numbers into `low`, `low2` (low_fade_matrices' and near_fade_camera's, made before, kept): its upper end `neck`
// (world; skin_ik body_core). His trunk's and legs' fade by where the eyes (their middle) are against the core: in their own
// place, over his collar (33 cm from it), whole from kBodyFullM on (his collar is 16 cm from the eyes: solid as he looks
// down); come down into his trunk (a move the port did not follow), from kBodyWideM: gone sooner, evenly. `core` false (a
// part of him hidden: nothing behind his trunk to hide): the fade only. False (nothing written: his trunk and legs fade as
// his hands) when his legs are not known (low all zero) or a number is not finite.
inline bool body_view_params(const Mat4& view, const float centre[3], const float neck[3], float units_m, bool core, Mat4& low,
                             Mat4& low2) {
    if (!(low.at(3, 3) > 0) || !(units_m > 0)) return false;
    float at[3], hips[3], eye[3];
    for (int i = 0; i < 3; i++) {
        at[i] = view.at(i, 0) * (neck[0] - centre[0]) + view.at(i, 1) * (neck[1] - centre[1]) + view.at(i, 2) * (neck[2] - centre[2]);
        hips[i] = 0.5f * (low.at(i, 0) + low2.at(i, 0));
        eye[i] = low2.at(i, 3);
    }
    const float off = low_fade_seg(eye, at, hips) / units_m;
    if (!std::isfinite(off) || !std::isfinite(at[0] + at[1] + at[2])) return false;
    const float out = std::clamp((kCoreEyeM - off) / (kCoreEyeM - kCoreInM), 0.0f, 1.0f);
    low2.at(3, 2) = (kBodyFullM + (kBodyWideM - kBodyFullM) * out) * units_m;
    if (core) {
        for (int i = 0; i < 3; i++) low.at(3, i) = at[i];
        low2.at(3, 1) = kCoreM * units_m;
    }
    return true;
}

// The legs' part fade (vr_low2 [3].w), eased: `fade` 0..1 moved on by `dt` seconds, `ask` this frame, `asked` the time
// of the last ask (below 0: none), `now` seconds.
inline void legs_part_fade(float& fade, bool ask, double& asked, double now, float dt) {
    if (ask) asked = now;
    const bool out = ask || (asked >= 0.0 && now - asked < kLegsFadeHold);
    fade = std::clamp(fade + (out ? dt / kLegsFadeOut : -dt / kLegsFadeIn), 0.0f, 1.0f);
}

}  // namespace tvr::glx
