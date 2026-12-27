// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59, perf87): GL_QCOM_texture_foveated's own rule in numbers: how finely each dot of a picture is
// asked for by its focal points ({x, y, gain x, gain y, area} each, as glTextureFoveationParametersQCOM takes them; the picture
// -1..1 across and up). 1: every dot; a driver may draw finer than asked, never coarser.
#pragma once

#include <algorithm>

namespace tvr::glx {

constexpr float kFovLeast = 0.2f;   // MIN_PIXEL_DENSITY of the scene's pictures (gl_layer.cpp apply_foveation, mv_fov_array)

inline float fov_density(float x, float y, const float (*p)[5], int n) {
    float d = kFovLeast;
    for (int i = 0; i < n; i++) {
        const float dx = (x - p[i][0]) * p[i][2], dy = (y - p[i][1]) * p[i][3];
        d = std::max(d, 1.0f / std::max(dx * dx + dy * dy - p[i][4], 1.0f));
    }
    return d;
}
// The share of the whole picture's dots asked for.
inline float fov_asks(const float (*p)[5], int n) {
    constexpr int kGrid = 24;
    float sum = 0;
    for (int y = 0; y < kGrid; y++) for (int x = 0; x < kGrid; x++)
        sum += fov_density((static_cast<float>(x) + 0.5f) * 2 / kGrid - 1, (static_cast<float>(y) + 0.5f) * 2 / kGrid - 1, p, n);
    return sum / (kGrid * kGrid);
}

// What gl_layer.h set_mask_foveation answers.
struct MaskFoveation {
    int points = 0;                      // focal points a picture takes; 0: no foveated textures here (or not known yet)
    int n[2] = {};                       // those in use for each eye (0: the level's own)
    float asks[2] = {1, 1};              // the share of the scene's dots asked for now
    float level_asks[2] = {1, 1};        // ... and by the level alone
    long given = 0;                      // eyes' pictures of the scene given them so far
};

}  // namespace tvr::glx
