// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.4: each eye drawn with the GAME's own frustum from the eye's own place (the owner's 0.6.3 test: "the one that works
// best in terms of visuals is the game's own (Eye test 4) ... get it so the game's own form of rendering works, but both
// eyes properly, stereo 3D").
//
// The game's camera draws are moved to an eye by its place alone: the camera's view space shifted by the eye's offset t
// (the camera's own axes and units), then the camera's own projection P again: clip' = P T(-t) P^-1 clip. Nothing is
// turned and no field of view is changed in the game's pictures: the headset is given each picture with the camera's
// orientation and the camera's own frustum (drawn_views), and turns it to the eye itself, as it does the game's own
// picture. So all the game works out on its screen with its own projection (its passes, the sun's rays' centre, its
// scissors, whatever is placed by the screen) stays where the game put it, its margin is there for the headset's late
// turns, and an eye offset along the camera's x (level eyes) leaves the clip z and w rows as the game made them (its
// depth untouched, bit for bit). As a matrix: I + u r3^T, u = P (-t, 0), r3 = row 3 of P^-1 (a vertex's view w, as the
// draw's own depth tells it: the sky, pinned at the far plane, gets no parallax).
//
// Conventions as tasm2vr.cpp eye_from_base: the projection as gl_layer.cpp decompose() splits it (P(0,0), P(1,1) > 0),
// `forward` the view axis the camera looks along (-1 -Z, +1 +Z), `proj_y` the projection's y sign (learn_projection_y):
// a camera's direction in tracking's axes (x right, y up, z back) is (sx x, sy y, -forward z) in its view space, sx =
// -forward * proj_y, sy = proj_y. Pure functions: tools/test_camera.py mirrors them, tests/gl_stereo_test.cpp draws them.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/mat.h"

namespace tvr {

// The eye's offset from the camera (metres, tracking's axes, the camera's frame) in the camera's view space (its units).
// (Under a micrometre is none: the level eyes' offset is along x alone, their y and z only a rounding's: so the z and w rows
// stay the game's exactly.)
inline void eye_offset_view(float forward, float proj_y, const float off_m[3], float scale, float t[3]) {
    const float sx = -forward * proj_y, sy = proj_y;
    const float d[3] = {sx, sy, -forward};
    for (int i = 0; i < 3; i++) t[i] = std::fabs(off_m[i]) < 1e-6f ? 0.0f : d[i] * off_m[i] * scale;
}

// The camera's view space to the eye's clip space: P T(-t) (smoother motion's base_to_clip).
inline Mat4 game_frustum_eye(const Mat4& p, float forward, float proj_y, const float off_m[3], float scale) {
    float t[3];
    eye_offset_view(forward, proj_y, off_m, scale, t);
    Mat4 m = Mat4::identity();
    for (int i = 0; i < 3; i++) m.at(i, 3) = -t[i];
    return p * m;
}

// The camera's clip space to the eye's: I + u r3^T (see above). False: P has no inverse.
inline bool game_frustum_correction(const Mat4& p, float forward, float proj_y, const float off_m[3], float scale,
                                    Mat4& out) {
    Mat4 inv;
    if (!invert(p, inv)) return false;
    float t[3];
    eye_offset_view(forward, proj_y, off_m, scale, t);
    float u[4];
    for (int i = 0; i < 4; i++) u[i] = -(p.at(i, 0) * t[0] + p.at(i, 1) * t[1] + p.at(i, 2) * t[2]);
    out = Mat4::identity();
    for (int i = 0; i < 4; i++) {
        if (u[i] == 0.0f) continue;  // (a row with nothing to add stays the game's exactly)
        for (int j = 0; j < 4; j++) out.at(i, j) += u[i] * inv.at(3, j);
    }
    for (float v : out.m) {
        if (!std::isfinite(v)) return false;
    }
    return true;
}

// 0.6.6: the projection the camera is ABOUT to have, for the draws of a frame that come before any that shows its
// view-projection (many of the game's materials have their own world-view-projection alone): last frame's (`p`, split as
// decompose() does) with the half angles' tangents and the near plane (the game's units) the engine's camera is told for
// this step, the far plane kept. An eye's matrix made from last frame's projection moves such a draw by near_now / near_then
// and tan_then / tan_now of its right shift. False: `p` is no such projection (then: last frame's).
inline bool planned_projection(const Mat4& p, float forward, float tan_h, float tan_v, float near_plane, Mat4& out) {
    const double s = p.at(3, 2), a = p.at(2, 2), b = p.at(2, 3), f = forward < 0 ? -1.0 : 1.0, n = near_plane;
    if (!(s * f > 1e-6) || !(tan_h > 0.01f) || !(tan_v > 0.01f) || !(n > 0) || p.at(3, 3) != 0.0f) return false;
    const double df = a - s;                         // (z ndc = (a z + b) / (s z), z = f * distance: 1 at the far plane)
    const double far_plane = -b / df / f;
    if (!std::isfinite(far_plane) || !(far_plane > n * 2.0)) return false;
    out = p;
    out.at(0, 0) = static_cast<float>(s * f / tan_h);  // (decompose: above 0 both, the signs in the view's axes)
    out.at(1, 1) = static_cast<float>(s * f / tan_v);
    out.at(0, 2) = out.at(1, 2) = 0.0f;
    out.at(2, 2) = static_cast<float>(s * (far_plane + n) / (far_plane - n));
    out.at(2, 3) = static_cast<float>(-2.0 * s * f * far_plane * n / (far_plane - n));
    for (float v : out.m) {
        if (!std::isfinite(v)) return false;
    }
    return true;
}

// 0.6.6: the frustum and near plane a step's plan gives the engine's camera (tasm2vr.cpp plan_lens; the game's units).
struct LensPlan {
    bool ok = false;
    float tan_h = 0, tan_v = 0, near_plane = 0;
};
inline bool same_plan(const LensPlan& a, const LensPlan& b) {
    return a.ok && b.ok && a.tan_h == b.tan_h && a.tan_v == b.tan_v && a.near_plane == b.near_plane;
}

// Whether projection `seen` (split as decompose() does) is the one `plan` gives: the engine made it from what it was
// told, up to its own rounding (a thousandth; a near plane of 8 against 12 cm is a half, 6 against 13 degrees to spare a
// fifth).
inline bool made_as_planned(const Mat4& seen, float forward, const LensPlan& plan) {
    Mat4 want;
    if (!plan.ok || !planned_projection(seen, forward, plan.tan_h, plan.tan_v, plan.near_plane, want)) return false;
    const auto near_to = [](float a, float b) { return std::fabs(a - b) <= 1e-3f * std::max(1.0f, std::fabs(b)); };
    const auto share = [](float a, float b) { return std::fabs(a - b) <= 1e-3f * std::fabs(b); };
    return share(seen.at(0, 0), want.at(0, 0)) && share(seen.at(1, 1), want.at(1, 1)) && near_to(seen.at(0, 2), 0) &&
           near_to(seen.at(1, 2), 0) && share(seen.at(2, 3), want.at(2, 3)) && near_to(seen.at(2, 2), want.at(2, 2));
}

// 0.6.6: the projection for the draws of a step that come before any that shows its camera (the game's people and shiny
// things have a world-view-projection alone): the one this step's plan gives, made from the last camera seen. Taken only
// while the engine is PROVEN to make its camera as planned: the last camera seen of a planned frame was that frame's plan
// (a frame whose camera the game kept, or any other camera, proves it wrong: last frame's camera again, as until 0.6.5).
// The plan unchanged since the frame the camera is from: that camera's own projection, bit for bit (no rounding of its
// own). Pure: tests/gl_stereo_test.cpp early_draws.
struct EarlyLens {
    bool proven = false;
    // `seen`, `forward`: the last camera seen; `seen_plan`: the plan of the frame it is from (not ok: none, or a selfie's);
    // `now`: this step's. True: `out` is the projection this step's camera will have.
    bool step(const Mat4& seen, float forward, const LensPlan& seen_plan, const LensPlan& now, Mat4& out) {
        if (seen_plan.ok) proven = made_as_planned(seen, forward, seen_plan);
        if (!proven || !now.ok) return false;
        if (same_plan(seen_plan, now)) {
            out = seen;
            return true;
        }
        return planned_projection(seen, forward, now.tan_h, now.tan_v, now.near_plane, out);
    }
};

// The camera's own frustum in tracking's convention (left, right, up, down; radians about its forward): what its picture
// covers, the field of view the headset is given with it. A direction (X, Y, -1) of the camera is (sx X, sy Y, forward)
// in its view space; its NDC x = (P00 sx X + P02 forward) / (P32 forward): NDC -1 and 1 at the X below (either order).
inline bool game_frustum_fov(const Mat4& p, float forward, float proj_y, float fov[4]) {
    const float sx = -forward * proj_y, sy = proj_y;
    const float sw = p.at(3, 2) * forward;  // w of a point 1 ahead
    const float ax = p.at(0, 0) * sx, ay = p.at(1, 1) * sy;
    if (!(sw > 1e-6f) || !(std::fabs(ax) > 1e-6f) || !(std::fabs(ay) > 1e-6f)) return false;
    const float cx = p.at(0, 2) * forward, cy = p.at(1, 2) * forward;
    const float x0 = (-sw - cx) / ax, x1 = (sw - cx) / ax;
    const float y0 = (-sw - cy) / ay, y1 = (sw - cy) / ay;
    fov[0] = std::atan(std::min(x0, x1));
    fov[1] = std::atan(std::max(x0, x1));
    fov[2] = std::atan(std::max(y0, y1));
    fov[3] = std::atan(std::min(y0, y1));
    const float lim = 1.55f;  // (89 degrees)
    for (int i = 0; i < 4; i++) {
        if (!std::isfinite(fov[i]) || std::fabs(fov[i]) > lim) return false;
    }
    return fov[1] > fov[0] && fov[2] > fov[3];
}

}  // namespace tvr
