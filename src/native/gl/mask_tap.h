// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57, option immersive_mask): the mask of the suit he wears as the game itself draws it: its head's
// triangles and its lens piece read once from the draws of his body (bind space), the textures bound for them and the values the
// game lights him with each frame. Nothing here runs with the option off (one bool looked at per draw of his).
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "vr/mask_shape.h"

namespace tvr::glx {

namespace roster {
struct Files;
}

struct MaskTex {
    unsigned colour = 0, alpha = 0;            // the suit's texture (alpha: its split alpha's, 0: in `colour`)
    unsigned bump = 0, shine = 0;              // its normal map, its shine map (0: none bound)
    unsigned lens_colour = 0, lens_alpha = 0, sky = 0;  // the lens piece's; the game's own reflection picture
};

// character_fp.glsl's names (VB_MC_SHADER): ambient cube + CharDiffuseColor * N.L + CharBackDiffuseColor * -N.L, * SunOcclusion
struct MaskLight {
    bool ok = false;
    float dir[3] = {0.4f, 0.3f, 0.85f};        // toward the sun, the game's world (Z up)
    float diffuse[3] = {0.7f, 0.68f, 0.62f}, back[3] = {0.1f, 0.1f, 0.12f};
    float top[3] = {0.35f, 0.38f, 0.45f}, side[3] = {0.25f, 0.25f, 0.28f}, bottom[3] = {0.15f, 0.14f, 0.13f};
    float shine_colour[3] = {1, 1, 1}, shine = 0.2f, shininess = 30;
    float occlusion = 1;                       // SunOcclusion: his shade
};

struct MaskTap {
    MaskMesh cloth, lens;
    long suit = 0;               // goes up with every other suit read (0: none yet)
    long lens_of = -1;           // the suit the lens piece is of
    int lens_count = 0;          // its index count (the suit's name)
    float lens_gap = 1e9f;       // cm between it and its hole, as read
    long body_frame = -1, lens_frame = -1;  // the last frame each was drawn
    long frames = 0;             // frames of his body since this suit was read
    MaskTex tex;
    MaskLight light;
    float outline[3] = {0, 0, 0}, outline_size = 0;  // the lens outline pass's own (SilhouetteColor, SilhouetteSize)
    long reads = 0, failed = 0;
};

// Item 84: the character drawn in his body's place: his files as they were read (gl/roster_head.h makes the mask's pieces of them, on
// any thread) and the pictures they are on the graphics chip. His light is mask_tapped().light. On the GL thread; false: no character
// is on (he himself is drawn), `out` empty.
struct CharacterHead {
    int id = -1;  // the model's number (characters.txt's cNN)
    std::shared_ptr<const roster::Files> files;
    std::vector<unsigned> pictures;  // Files::pictures' names, one for one
    unsigned shine = 0;              // a plain picture: how much light its surface throws back
};
bool character_head(CharacterHead& out);

void mask_tap(bool on);              // before the frame's draws; off forgets all
const MaskTap& mask_tapped();
// 1.0.1 (item 78, vr/props.h): the light alone, as the game gave it to his body's last draw (whoever is drawn), for the port's own solid
// things; costs ten reads of a frame's own numbers. Before the frame's draws; the GL thread.
void light_tap(bool on);
const MaskLight& light_tapped();
// The held mask in his body's own shadow: `n` triangles' corners (3 floats each, the game's world); null: none
void mask_shadow(const float* corners, int n);

}  // namespace tvr::glx
