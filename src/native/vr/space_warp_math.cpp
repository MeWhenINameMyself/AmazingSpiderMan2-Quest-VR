// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstring>

#include "vr/space_warp.h"

namespace tvr {
namespace {

constexpr float kJumpMetres = 4.0f;   // the world moved against the room by more in a frame: a cut (a dive at 60 m/s is
                                      // 1.7 m at 36 frames a second)
constexpr float kTurnCos = 0.906f;    // or turned by more than 25 degrees
constexpr float kLimbJump = 0.9f;     // a limb that moved further than this against the eyes in a frame: a cut for it
                                      // (0.6.5: it moves with the eyes; 0.6.4 took it as the still world)

void apply(const Mat4& m, const float v[3], float out[3]) {
    for (int r = 0; r < 3; r++) out[r] = m.at(r, 0) * v[0] + m.at(r, 1) * v[1] + m.at(r, 2) * v[2] + m.at(r, 3);
}

// The room (the recentre's frame, metres) to a frame's base space (the game's view axes and units): the base head's
// inverse, then the axes' signs, then the units.
Mat4 room_to_base(const WarpView& v) {
    const quest::Quat qc = quest::conjugate(v.base.orientation);
    const quest::Vec3 unit[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Mat4 m = Mat4::identity();
    for (int c = 0; c < 3; c++) {
        const quest::Vec3 col = quest::rotate(qc, unit[c]);
        const float cc[3] = {col.x, col.y, col.z};
        for (int r = 0; r < 3; r++) m.at(r, c) = v.axis[r] * cc[r] * v.scale;
    }
    const quest::Vec3 t = quest::rotate(qc, v.base.position);
    const float tt[3] = {t.x, t.y, t.z};
    for (int r = 0; r < 3; r++) m.at(r, 3) = -v.axis[r] * tt[r] * v.scale;
    return m;
}

Mat4 pose_matrix(const quest::Pose& p) {
    const quest::Vec3 unit[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Mat4 m = Mat4::identity();
    for (int c = 0; c < 3; c++) {
        const quest::Vec3 col = quest::rotate(p.orientation, unit[c]);
        m.at(0, c) = col.x;
        m.at(1, c) = col.y;
        m.at(2, c) = col.z;
    }
    m.at(0, 3) = p.position.x;
    m.at(1, 3) = p.position.y;
    m.at(2, 3) = p.position.z;
    return m;
}

// A rigid 4x4 (rotation and place, metres) as a pose; false when it is not one (a mirror, a stretch).
bool matrix_pose(const Mat4& m, quest::Pose& out) {
    float r[3][3];
    for (int a = 0; a < 3; a++) {
        for (int b = 0; b < 3; b++) r[a][b] = m.at(a, b);
    }
    for (int c = 0; c < 3; c++) {
        const float l = std::sqrt(r[0][c] * r[0][c] + r[1][c] * r[1][c] + r[2][c] * r[2][c]);
        if (!(std::fabs(l - 1.0f) < 0.02f)) return false;
    }
    const float det = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
                      r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
    if (!(det > 0.95f)) return false;
    quest::Quat q;
    const float tr = r[0][0] + r[1][1] + r[2][2];
    if (tr > 0) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        q = {(r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s, 0.25f * s};
    } else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        const float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2.0f;
        q = {0.25f * s, (r[0][1] + r[1][0]) / s, (r[0][2] + r[2][0]) / s, (r[2][1] - r[1][2]) / s};
    } else if (r[1][1] > r[2][2]) {
        const float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2.0f;
        q = {(r[0][1] + r[1][0]) / s, 0.25f * s, (r[1][2] + r[2][1]) / s, (r[0][2] - r[2][0]) / s};
    } else {
        const float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2.0f;
        q = {(r[0][2] + r[2][0]) / s, (r[1][2] + r[2][1]) / s, 0.25f * s, (r[1][0] - r[0][1]) / s};
    }
    const float ql = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(ql > 0.5f) || !std::isfinite(ql)) return false;
    out.orientation = {q.x / ql, q.y / ql, q.z / ql, q.w / ql};
    out.position = {m.at(0, 3), m.at(1, 3), m.at(2, 3)};
    return std::isfinite(out.position.x) && std::isfinite(out.position.y) && std::isfinite(out.position.z);
}

}  // namespace

// 0.6.1 (session 19, W1 + W2): Meta's XrSpaceWarp sample gives each pixel's NDC now less its NDC through LAST frame's
// whole view-projection (the head's movement in it), and the app space's movement as appSpaceDeltaPose; the headset
// takes the head's and the space's parts back out itself from the depth. 0.6.0 left the head out and gave no space
// movement: every head turn and every metre run read as the world moving: smearing, judder.
WarpMotion warp_motion(const WarpView& then, const WarpView& now, const WarpBody& body_then, const WarpBody& body_now) {
    WarpMotion w;
    for (int e = 0; e < 2; e++) {
        w.back[e] = Mat4::identity();
        w.to_then[e] = Mat4::identity();
        w.clip_then[e] = now.base_to_clip[e];
        if (!invert(now.base_to_clip[e], w.to_base[e])) {
            w.to_base[e] = Mat4::identity();
            w.cut = true;
        }
    }
    if (!now.valid || !then.valid || then.frame != now.frame - 1 || then.kind != now.kind || then.anchor != now.anchor) {
        w.cut = true;
    }
    if (w.cut) return w;
    if (warp_lens_moved(then, now)) {  // 0.6.6: nothing is said of a motion between two frustums: none
        w.cut = w.lens_cut = true;
        return w;
    }
    // A still place of the world, from this frame's base space to last frame's (both cameras whole: the head's turn,
    // the eyes' place, the player's running and swinging)
    Mat4 inv_now;
    if (!invert(now.world_to_base, inv_now)) {
        w.cut = true;
        return w;
    }
    const Mat4 x = then.world_to_base * inv_now;
    const float moved = std::sqrt(x.at(0, 3) * x.at(0, 3) + x.at(1, 3) * x.at(1, 3) + x.at(2, 3) * x.at(2, 3)) /
                        (now.scale > 0 ? now.scale : 1.0f);
    const float turn_cos = (x.at(0, 0) + x.at(1, 1) + x.at(2, 2) - 1.0f) * 0.5f;
    if (!std::isfinite(moved) || moved > kJumpMetres || !(turn_cos > kTurnCos)) {
        w.cut = true;
        return w;
    }
    for (int e = 0; e < 2; e++) {
        w.to_then[e] = x * w.to_base[e];
        // 0.6.6: last frame's place and turn seen through THIS frame's projection: a frustum a little wider or narrower
        // than the last is no movement of the world (it would pull the edges of the picture in and out in a turn)
        w.clip_then[e] = then.base_to_clip[e];
        Mat4 unlens;
        if (now.lens_valid && then.lens_valid && std::memcmp(now.lens[e].m, then.lens[e].m, sizeof now.lens[e].m) != 0 &&
            invert(then.lens[e], unlens)) {
            w.clip_then[e] = now.lens[e] * unlens * then.base_to_clip[e];
        }
        w.back[e] = w.clip_then[e] * w.to_then[e];
        // 0.6.9 cars and people: the world to this eye's clip space now, and to last frame's (still places: = back * now)
        w.obj_now[e] = now.base_to_clip[e] * now.world_to_base;
        w.obj_then[e] = w.clip_then[e] * then.world_to_base;
    }
    w.obj_valid = true;
    // the room's movement through the world: this frame's room to last frame's, in the headset's space
    Mat4 rb_then_inv;
    if (invert(room_to_base(then), rb_then_inv)) {
        const Mat4 in_room = rb_then_inv * x * room_to_base(now);
        Mat4 anchor_inv;
        const Mat4 anchor = pose_matrix(now.anchor_pose);
        if (invert(anchor, anchor_inv)) w.delta_valid = matrix_pose(anchor * in_room * anchor_inv, w.delta);
    }
    // his limbs (0.6.5): each end in this frame's base space, and where it was in last frame's: the shader finds the pixel
    // in this frame's base space (to_base) and moves it by the limb's own movement against the eyes. A limb with no last
    // frame, or one that leapt, gets none: it moves with the eyes (in first person he is carried by them).
    if (body_now.valid) {
        const bool paired = body_then.valid && body_then.count == body_now.count;
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, most_r = 0;
        for (int i = 0; i < body_now.count && i < kWarpLimbs; i++) {
            const WarpLimb& n = body_now.limb[i];
            if (!(n.radius > 0) || !std::isfinite(n.radius)) continue;
            float ca[3], cb[3], ta[3] = {}, tb[3] = {};
            apply(now.world_to_base, n.a, ca);
            apply(now.world_to_base, n.b, cb);
            bool fine = true, own = paired && body_then.limb[i].radius > 0;
            for (int k = 0; k < 3; k++) fine = fine && std::isfinite(ca[k]) && std::isfinite(cb[k]);
            if (!fine) continue;
            if (own) {
                const WarpLimb& t = body_then.limb[i];
                apply(then.world_to_base, t.a, ta);
                apply(then.world_to_base, t.b, tb);
                float da2 = 0, db2 = 0;
                for (int k = 0; k < 3; k++) {
                    own = own && std::isfinite(ta[k]) && std::isfinite(tb[k]);
                    da2 += (ta[k] - ca[k]) * (ta[k] - ca[k]);
                    db2 += (tb[k] - cb[k]) * (tb[k] - cb[k]);
                }
                const float most = kLimbJump * now.scale;
                own = own && da2 <= most * most && db2 <= most * most;  // (a leap against the eyes: a cut for it)
            }
            float ab2 = 0;
            const int j = w.limbs++;
            for (int k = 0; k < 3; k++) {
                w.limb_a[j][k] = ca[k];
                w.limb_b[j][k] = cb[k];
                w.limb_da[j][k] = own ? ta[k] - ca[k] : 0.0f;
                w.limb_db[j][k] = own ? tb[k] - cb[k] : 0.0f;
                ab2 += (cb[k] - ca[k]) * (cb[k] - ca[k]);
                lo[k] = std::min({lo[k], ca[k], cb[k]});
                hi[k] = std::max({hi[k], ca[k], cb[k]});
            }
            w.limbs_with_eyes += own ? 0 : 1;
            w.limb_a[j][3] = n.radius;
            w.limb_b[j][3] = ab2 > 1e-6f ? 1.0f / ab2 : 0.0f;
            most_r = std::max(most_r, n.radius);
        }
        if (w.limbs > 0) {  // the ball: the ends' box's middle, out to its corner and the widest reach
            float h2 = 0;
            for (int k = 0; k < 3; k++) {
                w.bound[k] = 0.5f * (lo[k] + hi[k]);
                h2 += 0.25f * (hi[k] - lo[k]) * (hi[k] - lo[k]);
            }
            w.bound[3] = std::sqrt(h2) + most_r * kWarpReach * 1.001f;
        }
    }
    return w;
}

namespace {
float smoothstep01(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
void mul4(const Mat4& m, const float v[4], float out[4]) {
    for (int r = 0; r < 4; r++) out[r] = m.at(r, 0) * v[0] + m.at(r, 1) * v[1] + m.at(r, 2) * v[2] + m.at(r, 3) * v[3];
}
}  // namespace

// space_warp.cpp kFs motion_at(), step for step
WarpSample warp_sample(const WarpMotion& m, int eye, float x, float y, float d, bool flipped) {
    WarpSample s;
    s.depth = d;
    const float now[4] = {x, y, d * 2.0f - 1.0f, 1.0f};
    float world[4];
    mul4(m.back[eye], now, world);
    float before[3] = {now[0], now[1], now[2]};
    if (world[3] > 1e-6f) {
        for (int k = 0; k < 3; k++) before[k] = world[k] / world[3];
    }
    if (m.limbs > 0 && d < 1.0f) {
        float h[4];
        mul4(m.to_base[eye], now, h);
        const float p[3] = {h[0] / h[3], h[1] / h[3], h[2] / h[3]};
        const float o[3] = {p[0] - m.bound[0], p[1] - m.bound[1], p[2] - m.bound[2]};
        if (o[0] * o[0] + o[1] * o[1] + o[2] * o[2] < m.bound[3] * m.bound[3]) {
            float best = kWarpReach * kWarpReach;
            float shift[3] = {};
            for (int i = 0; i < m.limbs; i++) {
                float ab[3], ap[3];
                for (int k = 0; k < 3; k++) {
                    ab[k] = m.limb_b[i][k] - m.limb_a[i][k];
                    ap[k] = p[k] - m.limb_a[i][k];
                }
                const float t = std::clamp((ap[0] * ab[0] + ap[1] * ab[1] + ap[2] * ab[2]) * m.limb_b[i][3], 0.0f, 1.0f);
                float q2 = 0;
                for (int k = 0; k < 3; k++) q2 += (ap[k] - ab[k] * t) * (ap[k] - ab[k] * t);
                const float k2 = q2 / (m.limb_a[i][3] * m.limb_a[i][3]);
                if (k2 < best) {
                    best = k2;
                    for (int k = 0; k < 3; k++) shift[k] = m.limb_da[i][k] + (m.limb_db[i][k] - m.limb_da[i][k]) * t;
                }
            }
            if (best < kWarpReach * kWarpReach) {
                s.body = 1.0f - smoothstep01(1.0f, kWarpReach, std::sqrt(best));
                const float was[4] = {p[0] + shift[0], p[1] + shift[1], p[2] + shift[2], 1.0f};
                float c[4];
                mul4(m.clip_then[eye], was, c);
                float limb[3] = {now[0], now[1], now[2]};
                if (c[3] > 1e-6f) {
                    for (int k = 0; k < 3; k++) limb[k] = c[k] / c[3];
                }
                for (int k = 0; k < 3; k++) before[k] = before[k] * (1.0f - s.body) + limb[k] * s.body;
            }
        }
    }
    s.motion[0] = now[0] - before[0];
    s.motion[1] = (now[1] - before[1]) * (flipped ? -1.0f : 1.0f);
    s.motion[2] = before[2] - now[2];
    return s;
}

// space_warp.cpp kFs main(), step for step
WarpSample warp_pixel(const WarpMotion& m, int eye, float frag_x, float frag_y, float w, float h, bool flipped,
                      WarpDepth depth, void* ctx, float edges) {
    const float flip = flipped ? -1.0f : 1.0f;
    const auto at = [&](float fx, float fy) {
        const float sx = fx / w, sy = fy / h;
        const float x = sx * 2.0f - 1.0f, y = (sy * 2.0f - 1.0f) * flip;
        const float d = depth(ctx, x * 0.5f + 0.5f, y * 0.5f + 0.5f);
        return warp_sample(m, eye, x, y, d, flipped);
    };
    WarpSample c = at(frag_x, frag_y);
    const float edge = edges * (1.0f - c.depth);
    if ((m.limbs > 0 || edges > 0.0f) && c.body <= 0.0f) {
        for (int k = 0; k < 4; k++) {
            const WarpSample e = at(frag_x + ((k & 1) != 0 ? 0.5f : -0.5f), frag_y + ((k & 2) != 0 ? 0.5f : -0.5f));
            if (e.body > c.body || (e.body > 0.0f && e.body == c.body && e.depth < c.depth)) c = e;
            else if (edges > 0.0f && c.body <= 0.0f && e.depth < c.depth && 1.0f - e.depth > edge) c = e;
        }
    }
    return c;
}

Mat4 warp_columns(const Mat4& base_to_clip, int x0, int x1, int width) {
    if (width <= 0 || x1 <= x0) return base_to_clip;
    const float sw = static_cast<float>(width);
    const float a = 2.0f * static_cast<float>(x0) / sw - 1.0f;
    const float b = 2.0f * static_cast<float>(x1) / sw - 1.0f;
    Mat4 part = Mat4::identity();
    part.at(0, 0) = 2.0f / (b - a);
    part.at(0, 3) = -(a + b) / (b - a);
    return part * base_to_clip;
}

bool warp_lens_moved(const WarpView& then, const WarpView& now) {
    if (!then.valid || !now.valid || !then.lens_valid || !now.lens_valid) return false;
    for (int e = 0; e < 2; e++) {
        const Mat4 &a = then.lens[e], &b = now.lens[e];
        // where the picture's edges and middle lie: the terms that place a direction across and up and down
        for (const int k : {0, 1, 2}) {
            if (!(std::fabs(a.at(0, k) - b.at(0, k)) < 0.004f) || !(std::fabs(a.at(1, k) - b.at(1, k)) < 0.004f)) return true;
        }
    }
    return false;
}

// 0.6.8 his webs in the motion (space_warp.h WarpWebs)
namespace {
bool finite3(const quest::Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool finite_pose(const quest::Pose& p) {
    return finite3(p.position) && std::isfinite(p.orientation.x) && std::isfinite(p.orientation.y) &&
           std::isfinite(p.orientation.z) && std::isfinite(p.orientation.w);
}
// the strand's line as drawn: from the hand's end to its tip (the part flown out)
bool web_line(const WebStrand& s, quest::Vec3& way, float& len) {
    if (!s.on || !finite3(s.from) || !finite3(s.to) || !std::isfinite(s.out)) return false;
    const quest::Vec3 all = s.to - s.from;
    const float whole = quest::length(all);
    if (!(whole >= 0.05f) || !std::isfinite(whole)) return false;
    way = all * (1.0f / whole);
    len = whole * std::clamp(s.out, 0.0f, 1.0f);
    return len > 0.0f;
}
// a step of the ribbon (its two corners): the line's own point, in clip space (their mean: build_strand puts them either
// side of it, at the same distance)
void step_clip(const StrandVertex* v, int i, float out[4]) {
    for (int k = 0; k < 4; k++) out[k] = 0.5f * (v[2 * i].clip[k] + v[2 * i + 1].clip[k]);
}
}  // namespace

bool warp_web_paired(const WebStrand& then, const WebStrand& now) {
    quest::Vec3 wt, wn;
    float lt = 0, ln = 0;
    if (!web_line(then, wt, lt) || !web_line(now, wn, ln)) return false;
    if (quest::length(now.from - then.from) > std::max(kWarpWebHandJump, 0.25f * lt)) return false;
    if (!(wt.x * wn.x + wt.y * wn.y + wt.z * wn.z >= kWarpWebTurnCos)) return false;
    return ln >= kWarpWebShorter * lt;
}

float warp_web_depth(const WarpDepthRows& rows, float ahead) {
    if (!rows.valid || !std::isfinite(ahead) || !(rows.scale > 0)) return -1.0f;
    // the game's view z of it (forward: -1 GL's -z, +1 Direct3D's +z), then its clip z and w by the rows (overlay.cpp's
    // kWebFs turns a depth into metres by the same rows: this is the other way)
    const float z = ahead * rows.scale * (rows.forward < 0 ? -1.0f : 1.0f);
    const float cz = rows.p22 * z + rows.p23, cw = rows.p32 * z + rows.p33;
    if (!(std::fabs(cw) > 1e-9f)) return -1.0f;
    const float d = (cz / cw) * 0.5f + 0.5f;
    return std::isfinite(d) ? d : -1.0f;
}

int warp_web_corners(const WebStrand& now, const WebStrand* then, const quest::Pose& eye_now, const quest::Pose* eye_then,
                     const float fov[4], int height, const WarpDepthRows& rows, WarpWebCorner* out) {
    if (!now.on || !(now.alpha >= kWarpWebSolid) || !finite_pose(eye_now)) return 0;
    // (rev48: build_strand gives the line's kStrandLine corners, then a splat's, if any: the line alone is drawn here)
    StrandVertex vn[kStrandVertices], vt[kStrandVertices];
    if (build_strand(now, eye_now, fov, height, vn) < kWarpWebCorners) return 0;
    const int n = kWarpWebCorners;
    for (int k = 0; k < n; k++) {
        for (int c = 0; c < 4; c++) {
            if (!std::isfinite(vn[k].clip[c])) return 0;
        }
        if (!std::isfinite(vn[k].ahead)) return 0;
    }
    // last frame's: its own strand from last frame's eye; else this one there (still in the room); no eye: none
    int m = 0;
    if (eye_then != nullptr && finite_pose(*eye_then)) {
        if (then != nullptr) m = build_strand(*then, *eye_then, fov, height, vt);
        if (m < n) m = build_strand(now, *eye_then, fov, height, vt);
    }
    const bool moved = m >= n;  // (its line: a splat then or now changes nothing of it)
    for (int i = 0; i <= kStrandSteps; i++) {
        float cn[4], ct[4];
        step_clip(vn, i, cn);
        float motion[3] = {0, 0, 0};
        if (moved && cn[3] > 1e-6f) {
            step_clip(vt, i, ct);
            if (ct[3] > 1e-6f) {
                motion[0] = cn[0] / cn[3] - ct[0] / ct[3];
                motion[1] = cn[1] / cn[3] - ct[1] / ct[3];
                const float dn = warp_web_depth(rows, vn[2 * i].ahead), dt = warp_web_depth(rows, vt[2 * i].ahead);
                // (NDC z: 2 d - 1; the headset's depth is the other way round, as the world's: then less now)
                if (dn >= 0 && dt >= 0) motion[2] = (2.0f * dt - 1.0f) - (2.0f * dn - 1.0f);
            }
        }
        if (!(std::isfinite(motion[0]) && std::isfinite(motion[1]) && std::isfinite(motion[2]))) {
            motion[0] = motion[1] = motion[2] = 0;
        }
        for (int s = 0; s < 2; s++) {
            const StrandVertex& v = vn[2 * i + s];
            WarpWebCorner& o = out[2 * i + s];
            for (int c = 0; c < 4; c++) o.clip[c] = v.clip[c];
            for (int c = 0; c < 3; c++) o.motion[c] = motion[c];
            o.ahead = v.ahead;
        }
    }
    return n;
}

int WarpAuto::step(double now, double work_seconds, double period_seconds) {
    const double work = std::clamp(std::isfinite(work_seconds) ? work_seconds : 0.0, 0.0, 0.05);
    if (since < 0) {
        since = now;
        mean = work;
        on = false;
        low_since = -1;
        return 0;
    }
    mean += (work - mean) * 0.04;
    if (mean < period_seconds * 0.70) {
        if (low_since < 0) low_since = now;
    } else {
        low_since = -1;
    }
    if (!on && now - since > 1.0 && mean > period_seconds * 0.92) {
        on = true;
        since = now;
        low_since = -1;
        return 1;
    }
    if (on && now - since > kAutoHoldOn && low_since >= 0 && now - low_since > kAutoLowFor) {
        on = false;
        since = now + 4.0;  // (and not on again for five seconds)
        return 2;
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// 0.6.9 cars and people (warp_objects)

namespace {
// Two runs of matrices differ by more than rounding (a tenth of a millimetre at a few metres; a NaN: differ).
bool obj_mats_moved(const float* a, const float* b, int mats) {
    for (int k = 0; k < mats * 16; k++) {
        if (!(std::fabs(a[k] - b[k]) <= 1e-5f * (1.0f + std::fabs(a[k])))) return true;
    }
    return false;
}
float obj_dist(const float a[3], const float b[3]) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}
bool obj_kin(const ObjDraw& a, const ObjDraw& b) { return obj_same_key(a, b) && a.bones == b.bones; }
}  // namespace

bool warp_obj_moved(const ObjDraw& then, const float* then_bones, const ObjDraw& now, const float* now_bones) {
    if (now.skinned != then.skinned) return true;
    if (!now.skinned) return obj_mats_moved(then.world, now.world, 1);
    if (now.bones != then.bones || now.bones <= 0 || then_bones == nullptr || now_bones == nullptr) return true;
    return obj_mats_moved(then_bones + static_cast<size_t>(then.bone_at) * 16u,
                          now_bones + static_cast<size_t>(now.bone_at) * 16u, now.bones);
}

int warp_match_objects(const ObjDraw* then, int n_then, const float* then_bones, const ObjDraw* now, int n_now,
                       const float* now_bones, float scale, const float eye[3], WarpObjPick* out, WarpObjCounts& counts) {
    counts = WarpObjCounts{};
    counts.seen = n_now > 0 ? n_now : 0;
    if (then == nullptr || now == nullptr || n_then <= 0 || n_now <= 0 || !(scale > 0) || out == nullptr) {
        counts.unmatched = counts.seen;
        return 0;
    }
    // (the motion's own thread alone; kept between frames: no allocation once grown)
    static thread_local std::vector<std::pair<std::uint64_t, int>> s_then, s_now;
    static thread_local std::vector<WarpObjPick> s_moved;
    s_then.clear();
    s_now.clear();
    s_moved.clear();
    for (int i = 0; i < n_then; i++) s_then.emplace_back(obj_key_hash(then[i]), i);
    for (int i = 0; i < n_now; i++) s_now.emplace_back(obj_key_hash(now[i]), i);
    std::sort(s_then.begin(), s_then.end());
    std::sort(s_now.begin(), s_now.end());
    const auto group = [](const std::vector<std::pair<std::uint64_t, int>>& v, std::uint64_t h) {
        const auto lo = std::lower_bound(v.begin(), v.end(), std::make_pair(h, -1));
        auto hi = lo;
        while (hi != v.end() && hi->first == h) ++hi;
        return std::make_pair(lo, hi);
    };
    const float reach = kWarpObjReach * scale, same = kWarpObjSame * scale;
    constexpr float kFar = 3.4e38f;
    for (const auto& [h, i] : s_now) {
        const ObjDraw& d = now[i];
        const auto [tlo, thi] = group(s_then, h);
        // last frame's nearest of its kind
        int best = -1;
        float d1 = kFar;
        for (auto it = tlo; it != thi; ++it) {
            const ObjDraw& t = then[it->second];
            if (!obj_kin(t, d)) continue;
            const float dist = obj_dist(t.root, d.root);
            if (dist < d1) d1 = dist, best = it->second;
        }
        if (best < 0 || !(d1 <= reach)) {
            counts.unmatched++;
            continue;
        }
        // the next nearest of its kind last frame (one drawn twice in the same place is the same), and this frame's
        // nearest other of its kind to that one (both ways: it is the nearest to its match)
        float d2 = kFar, back = kFar;
        for (auto it = tlo; it != thi; ++it) {
            const ObjDraw& t = then[it->second];
            if (it->second == best || !obj_kin(t, d) || obj_dist(t.root, then[best].root) <= same) continue;
            d2 = std::min(d2, obj_dist(t.root, d.root));
        }
        const auto [nlo, nhi] = group(s_now, h);
        for (auto it = nlo; it != nhi; ++it) {
            const ObjDraw& o = now[it->second];
            if (it->second == i || !obj_kin(o, d) || obj_dist(o.root, d.root) <= same) continue;
            back = std::min(back, obj_dist(o.root, then[best].root));
        }
        if (!(d2 > kWarpObjApart * d1) || !(back > kWarpObjApart * d1)) {
            counts.ambiguous++;
            continue;
        }
        counts.matched++;
        if (!warp_obj_moved(then[best], then_bones, d, now_bones)) continue;
        counts.moved++;
        WarpObjPick p;
        p.now = i;
        p.then = best;
        p.away = eye != nullptr ? obj_dist(d.root, eye) : 0.0f;
        if (!std::isfinite(p.away)) p.away = kFar;
        s_moved.push_back(p);
    }
    std::sort(s_moved.begin(), s_moved.end(), [](const WarpObjPick& a, const WarpObjPick& b) {
        return a.away < b.away || (a.away == b.away && a.now < b.now);
    });
    int n = 0, skinned = 0;
    long indices = 0;
    for (const WarpObjPick& p : s_moved) {
        const ObjDraw& d = now[p.now];
        if (n >= kWarpObjMostDraws || indices + d.count > kWarpObjMostIndices || (d.skinned && skinned >= kWarpObjMostSkinned)) {
            counts.capped++;
            continue;
        }
        out[n++] = p;
        indices += d.count;
        skinned += d.skinned ? 1 : 0;
    }
    counts.picked = n;
    return n;
}

// space_warp.cpp kObjVs, step for step (a palette's matrices past its own count are zeros there: the buffer's)
void warp_obj_vertex(const WarpMotion& m, int eye, const ObjDraw& now, const float* now_bones, const ObjDraw& then,
                     const float* then_bones, const float pos[3], const float slots[4], const float weights[4],
                     float clip_now[4], float clip_then[4]) {
    const float p[4] = {pos[0], pos[1], pos[2], 1.0f};
    float pn[4] = {0, 0, 0, 1}, pt[4] = {0, 0, 0, 1};
    const auto add = [&](const float* mat, float w, float* to) {
        for (int r = 0; r < 3; r++) {
            to[r] += w * (mat[r] * p[0] + mat[4 + r] * p[1] + mat[8 + r] * p[2] + mat[12 + r] * p[3]);
        }
    };
    if (now.skinned) {
        static const float zero[16] = {};
        for (int i = 0; i < 4; i++) {
            const float w = weights[i] * now.mask[i];
            const int k = std::clamp(static_cast<int>(slots[i]), 0, kObjBones - 1);
            add(k < now.bones && now_bones != nullptr ? now_bones + static_cast<size_t>(now.bone_at + k) * 16u : zero, w, pn);
            add(k < then.bones && then_bones != nullptr ? then_bones + static_cast<size_t>(then.bone_at + k) * 16u : zero, w,
                pt);
        }
    } else {
        add(now.world, 1.0f, pn);
        add(then.world, 1.0f, pt);
    }
    const int e = eye == 1 ? 1 : 0;
    mul4(m.obj_now[e], pn, clip_now);
    mul4(m.obj_then[e], pt, clip_then);
}

// space_warp.cpp kObjFs's motion
bool warp_obj_motion(const float cn[4], const float ct[4], bool flipped, float motion[3]) {
    if (!(cn[3] > 1e-6f) || !(ct[3] > 1e-6f)) return false;
    const float f = flipped ? -1.0f : 1.0f;
    motion[0] = cn[0] / cn[3] - ct[0] / ct[3];
    motion[1] = (cn[1] / cn[3] - ct[1] / ct[3]) * f;
    motion[2] = ct[2] / ct[3] - cn[2] / cn[3];
    return true;
}

}  // namespace tvr
