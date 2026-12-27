// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57): his mask drawn, always as the 3D model it is (vr/mask_shape.h: the head's own triangles, its
// lens pieces, a frame with thickness round each opening), never a flat picture:
//  - worn: the inside of that model round the player's eyes, each eye from its own place, fixed to the head;
//  - in the hand, falling, on the ground: the same model as cloth (vr/mask_physics.h), outside and inside.
// Lit dot by dot with the very values the game lights his body with (gl/mask_tap.h MaskLight) and by what comes in through the
// eye openings; the suit's own texture, normal map and shine map, sampled from the game's textures as they are bound.
#pragma once

#include <vector>

#include "core/mat.h"
#include "gl/mask_tap.h"
#include "vr/mask_physics.h"
#include "vr/mask_shape.h"
#include "xr/rig.h"

namespace tvr {

struct MaskVertex {
    float pos[3], nrm[3], uv[2];
    float lens[2];   // on a lens: its own plane, cm (the knit lies in it)
    float kind;      // 0 cloth, 1 lens piece, 2 the frame
    float solid;     // the frame's soft inner edge: 0 .. 1
};

struct MaskDepth {   // the scene's depth, to hide what is behind it (overlay.h DepthSpace's rule)
    bool on = false;
    unsigned texture = 0;
    float rows[4] = {};
    float forward = -1, scale = 100;
    bool flip_x = false, flip_y = false;
};

struct MaskLook {    // what both draws are given
    glx::MaskTex tex;                // (a character's: `tex.sky` alone is used, the pictures are those of set_shape)
    glx::MaskLight light;            // colours as the game set them
    float sun[3] = {0, 1, 0};        // toward the sun, in the frame drawn in (the head's worn, the room's held)
    float up[3] = {0, 1, 0};
    float room[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // that frame's x, y, z in the room (columns): the glass's streaks stand in the world
    bool mesh = false;               // option realistic_lenses
    float tint[3] = {1, 1, 1};       // the lens's own colour
    float edge[3] = {0, 0, 0};       // the suit's own outline colour, `edge_on` how much of the frame it is
    float edge_on = 0;
};

class MaskView {
public:
    // The realistic lens's knit, cm on the lens: a hole's step across and up (each row half a step along), its open part, the
    // cords' depth.
    static constexpr float kStepX = 0.21f, kStepY = 0.16f, kOpen = 0.72f, kDeep = 0.02f;

    void reset();                    // a new GL context: its names are gone
    bool failed() const { return m_failed; }
    // The suit's glass by its texture's alpha, read once (512 x 512), and its lens's mean colour.
    bool read_alpha(unsigned rgba, unsigned split_alpha, std::vector<unsigned char>& px, int& n);
    // The model worn / held, from the suit's shape (kept until the next one). Item 84: a character's (mask_head.h) has cloth of several
    // pictures: `pictures` are their names by the shape's own numbers, `shine` a plain picture of how much its surface throws back.
    bool set_shape(const MaskShape& s, const MaskShell& h, const MaskCloth& c, const std::vector<unsigned>& pictures = {}, unsigned shine = 0);
    bool of_character() const { return !m_group.empty(); }
    // Item 84, a mask lent by another character's model: that one's pictures put on the graphics chip, one a call (a frame each: no
    // hitch); true: all there, `lent()` their names, which set_shape takes over. The ones in use stay until then.
    bool lend(const glx::roster::Files& f);
    void unlend();  // (not wanted after all: those on their way go)
    const std::vector<unsigned>& lent() const { return m_lending; }
    // Whether the graphics chip still has all of a character's pictures (a suit's: true).
    bool pictures_there() const;
    // A small, slow copy of the eye's picture: the light that comes in through the openings. `fbo` its w x h part from x0.
    void see(unsigned fbo, int x0, int x1, int h, float dt);
    // Worn: into the eye's picture. `eye` the eye in the head's frame; `lift` 0 on the face .. 1 off (it goes up with the hand).
    bool draw_worn(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], const MaskLook& k, float lift, float seen);
    // Its part of a motion image (smoother motion): fixed to the head, at `depth_near` (0..1) where cloth and frame are.
    void draw_worn_motion(int w, int h, const quest::Pose& eye, const float fov[4], float lift, float depth_near);
    // Held or dropped: the cloth's places as they are, turned to the room by `lin` (columns) and `off`.
    bool draw_held(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], const MaskLook& k, const MaskCloth& c,
                   const float lin[9], const float off[3], const MaskDepth& d, float fade);
    const std::vector<MaskVertex>& worn() const { return m_worn; }  // (tests)
    int worn_draws = 0, held_draws = 0, held_sent = 0;

private:
    bool ensure();
    bool target(int w, int h);
    bool held_target();
    void bind_look(unsigned p, const MaskLook& k, bool held);
    void draw_cloth(int first, int count, bool worn) const;
    void lens_tex(const MaskLook& k, bool lens);
    bool m_ready = false, m_failed = false, m_scene_ok = false;
    unsigned m_prog = 0, m_comp = 0, m_move = 0, m_vao = 0, m_vbo = 0, m_ibo = 0, m_hvao = 0, m_hvbo = 0, m_hibo = 0, m_quad = 0;
    unsigned m_fbo = 0, m_depth = 0, m_white = 0;
    // 1.0.1 (item 59 B): Bag-Man's paper. The game has no picture of his own suit in its files: his model names another suit's
    // (mc_special_suit_7), laid out for other parts, so the bag came out in pieces of red boots and black legs.
    unsigned m_paper = 0;
    bool m_bag = false;              // the shape worn is the bag (no lens piece)
    std::vector<MaskGroup> m_group;  // a character's (item 84): his cloth picture by picture, `picture` the texture's name
    std::vector<unsigned> m_lending, m_lent;  // a lent mask's pictures: on their way, in use
    unsigned m_lens_picture = 0, m_shine = 0, m_rim_picture = 0;  // (the last made here: his frames' colours, a row an eye)
    unsigned m_none = 0;             // nothing in it: "all of the lens piece is glass"
    glx::MaskTex look_tex(const MaskLook& k) const;
    int m_dw = 0, m_dh = 0;
    unsigned m_ms_fbo = 0, m_ms_col = 0, m_ms_dep = 0, m_rs_fbo = 0, m_rs_tex = 0;
    unsigned m_small[2] = {0, 0}, m_small_fbo[2] = {0, 0};
    std::vector<MaskVertex> m_worn, m_held;
    std::vector<std::uint32_t> m_held_place;  // m_held's vertex -> the cloth's place
    int m_n_cloth = 0, m_n_lens = 0, m_n_rim = 0, m_h_cloth = 0, m_h_lens = 0;
    int m_fill[2][2] = {};            // what fills each opening: first index, count
    // the held mask's corners in m_held: of which moment of which cloth, placed how; and whether its buffer has them
    const void* m_held_of = nullptr;
    unsigned m_held_moved = 0;
    float m_held_lin[9] = {}, m_held_off[3] = {};
    bool m_held_sent = false;
    unsigned m_lens_alpha = 0;        // this frame's texture that says where a lens piece is glass, in its r (split) or its a
    bool m_lens_split = false;
    float m_open[2][4][3] = {};       // each opening, head frame: middle, right * half, up * half, outward
};

// Pure pieces, for the tests.
void mask_worn_mesh(const MaskShape& s, const MaskShell& h, std::vector<MaskVertex>& v, std::vector<std::uint32_t>& idx, int count[3],
                    float open[2][4][3]);
void mask_fill_mesh(const MaskShape& s, const MaskShell& h, std::vector<MaskVertex>& v, std::vector<std::uint32_t>& idx, const int count[3], int fill[2][2]);
Mat4 mask_projection(const float fov[4], float near_m, float far_m);
Mat4 mask_view_of(const quest::Pose& eye);

}  // namespace tvr
