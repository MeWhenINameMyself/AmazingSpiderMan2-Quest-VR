// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.1: the real size of the scene's pictures. The game believes in a 16:9 screen (its menus and HUD
// are laid out for it), but an eye's view is nearly square: squeezed into 1920x1080 it had 1.14 times the headset's
// dots across and only 0.61 of them down, so every ledge and window row was soft and crawled. The GL layer gives the
// screen-sized surfaces the scene is drawn in the eye's own shape instead, and turns the game's rectangles (viewport,
// scissor, copies) into theirs; the game sees none of it. Pure math: tests/scene_size_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tvr::glx {

struct SceneSize {
    int w = 0, h = 0;
};

// As many dots as `rows` rows of a 16:9 picture have, in the eye picture's shape (eye_w x eye_h, the headset's own
// size for it), and never more than 1.25 times the eye's size each way (past it nothing is seen of them).
inline SceneSize scene_size(int rows, int eye_w, int eye_h) {
    SceneSize s;
    if (rows < 64 || eye_w < 64 || eye_h < 64) return s;
    const double dots = static_cast<double>(rows) * rows * 16.0 / 9.0;
    const double shape = std::clamp(static_cast<double>(eye_w) / eye_h, 0.5, 2.0);
    const double most = 1.25;
    const double h = std::min(std::sqrt(dots / shape), eye_h * most);
    s.h = static_cast<int>(h / 8.0 + 0.5) * 8;  // whole tiles' corners: the graphics chip's blocks
    s.w = static_cast<int>(h * shape / 8.0 + 0.5) * 8;
    // nearly the eye's own size: exactly it, so the picture goes over dot for dot and nothing softens it
    if (std::abs(s.w - eye_w) * 25 <= eye_w && std::abs(s.h - eye_h) * 25 <= eye_h) {
        s.w = eye_w;
        s.h = eye_h;
    }
    return s;
}

// 0.6.5, 0.6.6 (the owner's 0.6.4 test: "still very blurry"). Both eyes share the game's one frustum, straight ahead and
// even about its middle; 0.6.4 gave it 10 degrees to spare on every side and put all of it into a picture of the eye's own
// size: 6 dots a degree across in the middle (9 down) where the headset's own picture has 13. 0.6.6: the same number of
// dots drawn by the same work of the game's, but the scene's picture is as high as the eye's own and as wide as its view
// asks, the eye is handed only the columns it can see, dot for dot (nothing scaled, nothing softened), and the frustum
// has as much to spare as the head's turn needs then (SpareView): 10 dots a degree both ways while he looks.
//
// The corners of the eyes' fields of view in the head's frame (x right, y up, z back; z < 0 ahead): k bit 0: 0 the left
// edge, 1 the right; bit 1: 0 the upper, 1 the lower.
struct EyeCorners {
    float at[2][4][3] = {};
};
// From the eyes' fields of view (left, right, up, down; radians), the eyes turned as the head is.
inline EyeCorners eye_corners(const float fov[2][4]) {
    EyeCorners c;
    for (int e = 0; e < 2; e++) {
        for (int k = 0; k < 4; k++) {
            c.at[e][k][0] = std::tan(fov[e][k & 1]);
            c.at[e][k][1] = std::tan(fov[e][2 + (k >> 1)]);
            c.at[e][k][2] = -1.0f;
        }
    }
    return c;
}

// 0.6.6: what the pictures have to spare past what the eyes see, degrees every side. A picture is shown after the head
// has turned on (the frame between SpaceWarp makes, a frame shown twice): what it lacks then is black at the view's edge
// (the owner's 0.6.1 test, with 3 degrees: "the world's edges coming in late"; 0.6.2 to 0.6.4 had 10, always). So: 6 while
// the head is still, where sharpness is seen, 13 while it turns; nothing between, and both ways at once: nothing written
// says what the headset takes from two pictures of different frustums when it makes a frame of its own from them
// (SpaceWarp), so the frustum changes twice a turn, not every frame, and that frame is given without a motion
// (vr/space_warp_math.cpp warp_lens_moved). Wide at once past 25 degrees a second
// (past 30 a quick turn that begins between two frames, shown twice as long, came to the picture's very edge: the test), 6
// again after 0.7 s in a row under 20.
constexpr float kSpareStill = 6.0f, kSpareMost = 13.0f;
constexpr float kSpareTurns = 25.0f, kSpareRests = 20.0f, kSpareCalm = 0.7f;  // (degrees a second, twice; seconds)
// 1.0.1 (the owner: "the picture blurs when the head moves"): the wide view holds the same dots over a wider field, 8.1 a
// degree for 11.4 (his log's "the picture's way" line): every look round past 25 degrees a second went a quarter softer and
// stayed so 0.7 s after it, and each change of the view cost SpaceWarp a frame. `sharp` (option turn_sharp): the still
// head's view kept through ordinary turns (a frame shown on time lacks 2.5 degrees at the most at 100 a second, 5.8 at
// 300; one shown twice as long 5.2 at 100: the test), wide only in a whip of the head past 130, sharp again 0.25 s after.
constexpr float kSharpTurns = 130.0f, kSharpRests = 70.0f, kSharpCalm = 0.25f;
// 1.0.1 (item 54, option edge_margin "Edge margin" Auto; work75/readings/clarity54.md R2): while the head is really still
// (under 20 degrees a second for 0.7 s) 4.5 degrees to spare instead of 6: the same dots over a field 3 degrees narrower,
// about 6% more dots a degree each way where sharpness is seen, at no cost (a turn of 20 degrees a second shown a whole
// SpaceWarp frame late lacks 0.6 degrees); any turn past 20 degrees a second: 6 at once, as before; a whip: 13. `tight`
// false: exactly the view without it. With it the scene is sized from the tight view (eyes_scene_size's `least`: an eye
// there takes the largest share of the frustum), so no view is ever scaled; without it, 1.0.0's size exactly.
constexpr float kSpareTight = 4.5f, kTightTurns = 20.0f, kTightCalm = 0.7f;
struct SpareView {
    bool sharp = false;                            // (1.0.1; false: 1.0.0's way)
    bool tight = false;                            // (1.0.1 item 54: Edge margin Auto; false: 6 the least, as before)
    float across = kSpareMost, down = kSpareMost;  // (until the head's turn is known: the most)
    float calm = 0;                                // seconds in a row the head was calm
    float tight_calm = 0;                          // (1.0.1 item 54) seconds in a row at 6 the head was really still
    // The head's turn rates about its own axes (degrees a second: up, across, ahead), `dt` seconds since the last call.
    void step(float yaw, float pitch, float roll, float dt) {
        const float rate = std::max({std::fabs(yaw), std::fabs(pitch), 0.5f * std::fabs(roll)});
        const bool known = std::isfinite(yaw) && std::isfinite(pitch) && std::isfinite(roll);
        if (!known || rate > (sharp ? kSharpTurns : kSpareTurns)) {
            across = down = kSpareMost;
            calm = 0;
        } else if (across > kSpareStill) {
            calm = rate < (sharp ? kSharpRests : kSpareRests) ? calm + (std::isfinite(dt) && dt > 0 ? std::min(dt, 0.25f) : 0.0f) : 0.0f;
            if (calm >= (sharp ? kSharpCalm : kSpareCalm)) across = down = kSpareStill, calm = 0;
        }
        // 1.0.1 (item 54): the tight view while the head is really still; back to 6 at once on any turn (or tight off)
        if (across > kSpareStill + 0.01f) {
            tight_calm = 0;
        } else if (!tight || !known || rate > kTightTurns) {
            if (across < kSpareStill) across = down = kSpareStill;
            tight_calm = 0;
        } else if (across > kSpareTight) {
            tight_calm += std::isfinite(dt) && dt > 0 ? std::min(dt, 0.25f) : 0.0f;
            if (tight_calm >= kTightCalm) across = down = kSpareTight, tight_calm = 0;
        }
    }
};

// The frustum both are drawn with: pitched to the middle of their rows, half its size as tangents, so much to spare.
struct EyesFrustum {
    bool ok = false;
    float pitch = 0, tan_h = 0, tan_v = 0;
};

// How far aside an eye's edge reaches (a tangent, signed, about the pitched frustum's middle): the further of its two
// corners, `spare` degrees more; 80 degrees at most.
inline float eye_edge(const EyeCorners& c, int eye, bool right, float pitch, float spare) {
    const float cp = std::cos(pitch), sp = std::sin(pitch), side = right ? 1.0f : -1.0f;
    float most = -1.4f;
    for (int i = 0; i < 2; i++) {  // the edge's upper and lower corner, in the pitched frame
        const float* a = c.at[eye][(right ? 1 : 0) | (i << 1)];
        const float z = -sp * a[1] + cp * a[2];
        if (z < -1e-3f) most = std::max(most, std::atan(side * a[0] / -z));
    }
    return side * std::tan(std::clamp(most + spare * 0.01745329f, -1.3962634f, 1.3962634f));
}

// Pitched to the middle of the eyes' rows, `spare` past them up and down and past the widest of their corners across (as
// the pitched frustum sees them), 80 degrees a side at most. (0.6.2 to 0.6.4: 10 and 10.) Not ok (the eyes' fields not
// known yet, or no numbers): no frustum of the port's.
inline EyesFrustum eyes_frustum(const EyeCorners& c, float spare_across, float spare_down) {
    constexpr float kDeg = 0.01745329f;
    EyesFrustum f;
    float top = -10.0f, bottom = 10.0f;
    bool numbers = std::isfinite(spare_across) && std::isfinite(spare_down);
    for (int e = 0; e < 2; e++) {
        for (int k = 0; k < 4; k++) {
            const float* a = c.at[e][k];
            numbers = numbers && std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]);
            const float el = std::atan2(a[1], -a[2]);
            top = std::max(top, el);
            bottom = std::min(bottom, el);
        }
    }
    f.pitch = 0.5f * (top + bottom);
    const float cp = std::cos(f.pitch), sp = std::sin(f.pitch);
    float across = 0;
    for (int e = 0; e < 2; e++) {
        for (int k = 0; k < 4; k++) {
            const float* a = c.at[e][k];
            const float z = -sp * a[1] + cp * a[2];  // (turned down by the pitch about x)
            if (z < -1e-3f) across = std::max(across, std::fabs(a[0]) / -z);
        }
    }
    const float cap = 80.0f * kDeg, up = 0.5f * (top - bottom);
    const float h = std::min(std::atan(across) + spare_across * kDeg, cap), v = std::min(up + spare_down * kDeg, cap);
    f.tan_h = std::tan(h);
    f.tan_v = std::tan(v);
    f.ok = numbers && across > 0.01f && up > 0.01f && std::isfinite(f.pitch);
    return f;
}

// The columns (NDC x, -1..1) an eye sees, with `spare` degrees past its edges, of a picture that reaches from tangent
// `left` to `right` (the camera's own frustum as the game drew with it, whatever it was).
inline void eye_columns(const EyeCorners& c, float pitch, int eye, float spare, float left, float right, float& x0, float& x1) {
    x0 = -1, x1 = 1;
    const float a = eye_edge(c, eye, false, pitch, spare), b = eye_edge(c, eye, true, pitch, spare);
    if (!(right - left > 1e-3f) || !std::isfinite(a) || !std::isfinite(b) || !(b > a)) return;
    x0 = std::clamp((a - left) / (right - left) * 2.0f - 1.0f, -1.0f, 1.0f);
    x1 = std::clamp((b - left) / (right - left) * 2.0f - 1.0f, -1.0f, 1.0f);
    if (!(x1 - x0 > 0.5f)) x0 = -1, x1 = 1;  // (nothing sensible: all of it)
}

// The scene's pictures at most (each way). 0.6.7 (the owner: "raised even higher if needed, to like 200%"): 8192, past
// 200%'s 4224 x 3520 on a Quest 3 (its GLES 3.2 makes textures and renderbuffers up to 16384); 0.6.6: 4096 (194%).
constexpr double kSceneMost = 8192.0;

// The scene's pictures' size for eye pictures of eye_w x eye_h dots (the headset's own size for them, more at a Resolution
// over 100%): as many rows as the eye's, as many columns as make the part an eye sees eye_w of them at any spare the view
// can have: handed over dot for dot. `share`: of that (a Resolution under 100%: fewer dots, scaled up). `hand`: the columns
// handed over. 0: nothing usable.
inline SceneSize eyes_scene_size(int eye_w, int eye_h, double share, const float fov[2][4], int& hand,
                                 float least = kSpareStill) {
    SceneSize s;
    hand = 0;
    if (eye_w < 64 || eye_h < 64) return s;
    const EyeCorners c = eye_corners(fov);
    float widest = 0;
    // (1.0.1 item 54: `least` kSpareTight with Edge margin Auto: an eye at 4.5 takes the largest share, so the scene is
    // sized for it and no view is ever scaled; at 6 its columns then hold a hair more than its 6 degrees)
    for (float spare = least; spare <= kSpareMost + 0.01f; spare += 0.5f) {
        const EyesFrustum f = eyes_frustum(c, spare, spare);
        if (!f.ok) return s;
        for (int e = 0; e < 2; e++) {
            float x0 = -1, x1 = 1;
            eye_columns(c, f.pitch, e, spare, -f.tan_h, f.tan_h, x0, x1);
            widest = std::max(widest, x1 - x0);
        }
    }
    const double k = std::clamp(share, 0.25, 1.0);
    const double w = k * eye_w * 2.0 / widest, h = k * eye_h, fit = std::min({1.0, kSceneMost / w, kSceneMost / h});
    s.h = k * fit >= 1.0 ? eye_h : static_cast<int>(h * fit / 8.0 + 0.5) * 8;
    s.w = static_cast<int>(w * fit / 8.0 + 1e-6) * 8;  // whole tiles' corners (down: an eye's part never over its dots)
    hand = k * fit >= 1.0 ? eye_w : static_cast<int>(std::ceil(k * fit * eye_w));
    if (s.w < hand) s.w = hand;  // (an eye that sees all of it, even about the middle: exactly its dots)
    return s;
}

// 0.6.7 (the owner's 0.6.6 test on the Quest 3: "it still seems lower than it should be ... I switched it to 150%"):
// an eye's picture (the headset's swapchain image) for a Resolution of `scale` (1.5 = 150%): the size the headset
// recommends that much bigger, never smaller (under 100% the scene alone has fewer dots: eyes_scene_size's `share`),
// even, within the largest it takes. xr_openxr.cpp makes the images at it, at the start and when the Resolution changes in
// the headset's VR menu. (0.6.6 cut the float product: 1680 x 1.3f gave 2182, not 2184; 100%, 120% and 150% the same.)
inline void eye_image_size(int rec_w, int rec_h, int max_w, int max_h, float scale, int& w, int& h) {
    const double k = std::isfinite(scale) ? std::max(1.0, std::round(static_cast<double>(scale) * 100.0) / 100.0) : 1.0;
    const auto size = [k](int rec, int most) {
        const int scaled = static_cast<int>(std::lround(static_cast<double>(rec) * k));
        return std::clamp(scaled & ~1, 64, most > 0 ? std::max(64, most) : 16384);  // (0: the headset's most not known)
    };
    w = size(rec_w, max_w);
    h = size(rec_h, max_h);
}

// 0.6.7: the whole way from the game's drawing to the headset at a Resolution, as the port sets it up (the start's log line
// and tools/test_resolution.py): the eye's picture, the scene's pictures the game draws for each eye, the columns of them
// an eye is handed (dot for dot when as many as the eye's picture has and as high), and the dots a degree in the middle
// of the view while the head is still and while it turns (the frustum's spare), with what a frustum of the eye's own would
// give at the same eye picture (the most there can be).
struct PictureChain {
    bool ok = false;
    int eye_w = 0, eye_h = 0, scene_w = 0, scene_h = 0, hand = 0;
    bool dot_for_dot = false;
    float still_dpd = 0, turning_dpd = 0, own_dpd = 0;  // dots a degree across, in the middle
};
inline PictureChain picture_chain(int rec_w, int rec_h, int max_w, int max_h, int percent, const float fov[2][4],
                                  float least = kSpareStill) {  // (1.0.1 item 54: `least` as eyes_scene_size's)
    PictureChain p;
    eye_image_size(rec_w, rec_h, max_w, max_h, static_cast<float>(percent) / 100.0f, p.eye_w, p.eye_h);
    const SceneSize s = eyes_scene_size(p.eye_w, p.eye_h, std::min(1.0, percent / 100.0), fov, p.hand, least);
    if (s.w <= 0 || s.h <= 0) return p;
    p.scene_w = s.w;
    p.scene_h = s.h;
    p.dot_for_dot = p.hand == p.eye_w && p.scene_h == p.eye_h;
    const EyeCorners c = eye_corners(fov);
    const auto dpd = [&](float spare) {
        const EyesFrustum f = eyes_frustum(c, spare, spare);
        return f.ok ? static_cast<float>(0.5 * s.w / f.tan_h * 0.01745329) : 0.0f;
    };
    p.still_dpd = dpd(kSpareStill);
    p.turning_dpd = dpd(kSpareMost);
    const float across = std::tan(-fov[0][0]) + std::tan(fov[0][1]);
    p.own_dpd = across > 0.01f ? static_cast<float>(p.eye_w / across * 0.01745329) : 0.0f;
    p.ok = p.still_dpd > 0;
    return p;
}

// The columns of the scene's picture (dots: first, one past the last) that are handed over for an eye whose view is NDC
// x0..x1: as many as the eye's own picture has, about the middle of what it sees, so they go over dot for dot; more
// where that is not enough (a wider view than the sizes were made for: scaled).
inline void eye_dots(float x0, float x1, int scene_w, int eye_w, int dots[2]) {
    const double a = (x0 + 1.0) * 0.5 * scene_w, b = (x1 + 1.0) * 0.5 * scene_w;
    const int need = static_cast<int>(std::ceil(b - a - 0.01));
    const int w = std::clamp(need <= eye_w ? eye_w : need, 1, scene_w);
    dots[0] = std::clamp(static_cast<int>(std::floor(0.5 * (a + b) - 0.5 * w + 0.5)), 0, scene_w - w);
    dots[1] = dots[0] + w;
}

// 0.6.9 (multiview R3, option eye_frustum): each eye drawn with its own off-axis frustum, exactly the columns `d0`..`d1`
// (eye_dots) of the one frustum's picture `union_w` dots wide: in clip space x' = a x + b w takes that picture's NDC x
// X0..X1 to -1..1 (y, z, w as they were: the same rows, the same depth). The scene's pictures are then only as wide as the
// columns (no dots drawn that no eye sees) and hold exactly what the eye was handed of the wide one. False: nothing
// sensible (the whole picture).
inline bool crop_map(int d0, int d1, int union_w, float& a, float& b) {
    if (union_w <= 0 || d0 < 0 || d1 > union_w || d1 - d0 < 2) return false;
    const double x0 = 2.0 * d0 / union_w - 1.0, x1 = 2.0 * d1 / union_w - 1.0;
    a = static_cast<float>(2.0 / (x1 - x0));
    b = static_cast<float>(-(x1 + x0) / (x1 - x0));
    return std::isfinite(a) && std::isfinite(b) && a >= 1.0f;
}
// The same map on a place in the picture's texture space (0..1 across): what the god rays' centre (the sun's place the
// game works out from its camera) is in the eye's own picture.
inline float crop_u(float u, float a, float b) { return 0.5f * (a * (2.0f * u - 1.0f) + b + 1.0f); }

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
};

// A rectangle of a from_w x from_h picture on the same picture at to_w x to_h: its edges to the nearest dot, so two
// that met still meet and the whole picture stays whole; one with any size keeps at least a dot.
inline Rect scale_rect(const Rect& r, int from_w, int from_h, int to_w, int to_h) {
    if (from_w <= 0 || from_h <= 0 || (from_w == to_w && from_h == to_h)) return r;
    const auto at = [](long long v, long long to, long long from) {
        const long long n = 2 * v * to + from;  // round half up, for negatives too
        const long long d = 2 * from;
        return static_cast<int>(n >= 0 ? n / d : -((-n + d - 1) / d));
    };
    Rect o;
    o.x = at(r.x, to_w, from_w);
    o.y = at(r.y, to_h, from_h);
    o.w = at(static_cast<long long>(r.x) + r.w, to_w, from_w) - o.x;
    o.h = at(static_cast<long long>(r.y) + r.h, to_h, from_h) - o.y;
    if (r.w > 0) o.w = std::max(1, o.w);
    if (r.h > 0) o.h = std::max(1, o.h);
    if (r.w <= 0) o.w = r.w;  // (an error of the game's stays one)
    if (r.h <= 0) o.h = r.h;
    return o;
}

}  // namespace tvr::glx
