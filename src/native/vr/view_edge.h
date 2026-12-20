// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (vis67; the owner's 0.6.9 point 7: "a little bit of a black box at the bottom of the screen"). The
// eyes' pictures are drawn a few degrees wider than the lenses (gl/scene_size.h SpareView: 6 still, 13 turning) so the
// headset, turning a picture to where the head is when it is shown, never runs out of it. Out of it is black. This measures,
// per eye and per side, how far the lens's view at this frame (the eye's pose and fov the headset gives) reaches past the
// picture last given to it (the pose and fov it was drawn with): 0 everywhere on a frame the picture covers the lens. The
// frame counts it and tells the 10 s's worst (tasm2vr.cpp "the view past the eyes' pictures"), so a headset log says whether
// a black edge was the pictures falling short and on which side. Pure: tests/view_edge_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>

#include "rig.h"

namespace tvr {

// Degrees the lens's view reaches past the picture: left, right, up, down (0: covered).
struct EdgeShort {
    float side[4] = {0, 0, 0, 0};
    float most() const { return std::max(std::max(side[0], side[1]), std::max(side[2], side[3])); }
};

// `lens` the eye's orientation now and its fov (left, right, up, down; radians, left and down negative); `pic` the
// orientation the picture was drawn from and its fov. Points along the lens's four edges (corners included) are turned
// into the picture's frame and set against its edges.
inline EdgeShort edge_short(const quest::Quat& lens, const float lens_fov[4], const quest::Quat& pic, const float pic_fov[4]) {
    EdgeShort out;
    const quest::Quat to_pic = quest::conjugate(pic) * lens;
    const float tl = std::tan(lens_fov[0]), tr = std::tan(lens_fov[1]), tu = std::tan(lens_fov[2]), td = std::tan(lens_fov[3]);
    const float pl = pic_fov[0], pr = pic_fov[1], pu = pic_fov[2], pd = pic_fov[3];
    constexpr int kSteps = 8;
    constexpr float kDeg = 180.0f / 3.14159265f;
    for (int edge = 0; edge < 4; edge++) {
        for (int i = 0; i <= kSteps; i++) {
            const float f = static_cast<float>(i) / kSteps;
            float x = 0, y = 0;
            if (edge == 0 || edge == 1) x = edge == 0 ? tl : tr, y = td + (tu - td) * f;
            else y = edge == 2 ? tu : td, x = tl + (tr - tl) * f;
            const quest::Vec3 d = quest::rotate(to_pic, quest::Vec3{x, y, -1.0f});
            if (d.z > -1e-4f) {  // (behind the picture's plane: as far out as it goes, on the side it leans)
                const float lean_x = std::atan2(d.x, -d.z) * kDeg, lean_y = std::atan2(d.y, -d.z) * kDeg;
                const int s = std::fabs(lean_x) >= std::fabs(lean_y) ? (d.x < 0 ? 0 : 1) : (d.y > 0 ? 2 : 3);
                out.side[s] = std::max(out.side[s], 90.0f);
                continue;
            }
            const float h = std::atan(d.x / -d.z), v = std::atan(d.y / -d.z);  // (the picture's flat edges: tangents)
            if (h < pl) out.side[0] = std::max(out.side[0], (pl - h) * kDeg);
            if (h > pr) out.side[1] = std::max(out.side[1], (h - pr) * kDeg);
            if (v > pu) out.side[2] = std::max(out.side[2], (v - pu) * kDeg);
            if (v < pd) out.side[3] = std::max(out.side[3], (pd - v) * kDeg);
        }
    }
    return out;
}

// The 10 s's count: frames with any side short by more than kSlack degrees, and per side the frames and the most.
struct EdgeCount {
    static constexpr float kSlack = 0.25f;  // (a hair's breadth: the headset's own filtering at the very edge)
    long frames = 0, short_frames = 0;
    long side_frames[4] = {0, 0, 0, 0};
    float side_most[4] = {0, 0, 0, 0};
    void add(const EdgeShort& e) {
        frames++;
        bool any = false;
        for (int s = 0; s < 4; s++) {
            if (e.side[s] <= kSlack) continue;
            any = true;
            side_frames[s]++;
            side_most[s] = std::max(side_most[s], e.side[s]);
        }
        if (any) short_frames++;
    }
    float most() const { return std::max(std::max(side_most[0], side_most[1]), std::max(side_most[2], side_most[3])); }
    void told() { *this = EdgeCount{}; }
};

}  // namespace tvr
