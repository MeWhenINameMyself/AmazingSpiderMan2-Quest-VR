// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (items 78, 80 and the loft): SOLID THINGS OF THE PORT'S OWN in the world: a pistol in the hand, its holster,
// a bomb, a cup. Real 3D models (corners with a colour, a shine and a glow of their own), drawn into each eye's picture from that
// eye's own place, lit by the very light the game lights his body with (gl/mask_tap.h MaskLight), hidden dot by dot where the
// game's scene is nearer (his own fingers round a grip), smooth at their edges (4 samples), and in the headset's made frames with
// their own movement. Each GROUP is drawn at the size it has in the view: a thing seen small costs little; one out of view, nothing.
#include <cstdint>
#include <vector>

#include "gl/mask_tap.h"
#include "vr/mask_view.h"  // MaskDepth, mask_view_of, mask_projection
#include "xr/rig.h"

namespace tvr {

struct PropVertex {
    float pos[3], nrm[3];  // metres, the model's own frame
    float rgb[3];
    float shine;           // 0 cloth, rubber .. 1 polished metal
    float glow;            // light of its own (a flash, a lit dot): times its colour
};
struct PropMesh {
    std::vector<PropVertex> v;
    std::vector<std::uint16_t> idx;
};

struct PropDraw {
    int mesh = -1;                 // PropsView::add's answer
    int group = 0;                 // drawn together (things that touch each other)
    float lin[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, off[3] = {};  // the model to the room (tracking, metres; columns)
    float lin_was[9] = {}, off_was[3] = {};
    bool was = false;              // ... where it was a frame ago is known (else it stands still in the room)
    float tint[3] = {1, 1, 1};
    float alpha = 1;
    bool light = false;            // a flash, a tracer: added to the picture, lit by nothing, hides nothing
    bool over = false;             // (item 101) a soft light, no hard edge to smooth: straight onto the eye's picture, all of a frame's in one go
};
void prop_place(PropDraw& d, const quest::Pose& at, float size = 1);      // where it is now ...
void prop_place_was(PropDraw& d, const quest::Pose& at, float size = 1);  // ... and was

struct PropLight {
    glx::MaskLight light;           // colours as the game set them
    float sun[3] = {0, 1, 0}, up[3] = {0, 1, 0};  // in the room
};

class PropsView {
public:
    static constexpr int kMost = 48;     // drawn a frame
    static constexpr int kSide = 768;    // the picture of a group, at most
    int add(PropMesh m);                 // kept for the run
    void reset();                        // a new GL context: its names are gone
    bool failed() const { return m_failed; }
    // Into the eye's picture, after the scene. True: something of it was in view.
    bool draw_eye(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], const PropDraw* d, int n, const PropLight& l,
                  const MaskDepth& depth);
    // Into the motion image that is bound (smoother motion): `then` last frame's eye, null: no movement known.
    void draw_motion(int w, int h, const quest::Pose& eye, const quest::Pose* then, const float fov[4], const PropDraw* d, int n,
                     const MaskDepth& depth);
    int groups = 0, dots = 0, overs = 0;  // the last draw_eye's, for the log and the tests

private:
    struct Kept {
        PropMesh m;
        float lo[3], hi[3];
        unsigned vao = 0, vbo = 0, ibo = 0;
    };
    bool ensure();
    bool upload(Kept& k);
    std::vector<Kept> m_kept;
    bool m_ready = false, m_failed = false;
    unsigned m_prog = 0, m_comp = 0, m_move = 0, m_quad = 0;
    unsigned m_ms = 0, m_ms_col = 0, m_ms_dep = 0, m_rs = 0, m_rs_tex = 0, m_fbo = 0;
};

// Pure: the part of the view (tangents: left, right, up, down) the group is in; false: none of it.
bool prop_part(const float lo[3], const float hi[3], const PropDraw& d, const quest::Pose& eye, const float fov[4], float part[4]);

}  // namespace tvr
