// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.0 (shad74, the owner's videos: his, his hands' and people's shadows with big stair-steps): the sun's shadow map and
// how the city reads it.
//
// The game: one 1024 x 1024 depth map from the sun (its "LiSP" renderer, guest 0x4f0944; nearest filtering), its box just
// round everything that casts (him and the people near: never the city) and cut by the view: half a centimetre a texel
// looking straight down, four to five looking along the street. The one shader that receives it (lightmap_fp, the city's)
// reads ONE texel and compares it: hard squares of that size.
//
// Here: the text of that shader with a second way to read the map beside the game's own (chosen by the uniform vr_sun,
// so live): the nine texels round the place, each compared, weighed by a quadratic B-spline: the edge is smooth whatever
// its slope, about two texels wide. Outside the map's box nothing casts: lit, no texel read (the far city costs less than
// the game's own). The map itself is made larger by the layer (gl_layer.cpp sun_follow).
// No GL in here: tests/sun_shadow_test.cpp and tools/shader_check.py read the same text.
#pragma once

#include <algorithm>
#include <string>

namespace tvr::glx {

// The option shadow_quality: 0 the game's own, 1 its edges smooth (its own map), 2 sharper too (a map twice as fine each
// way), 3 the finest (four times).
constexpr int kSunOwn = 0, kSunSmooth = 1, kSunSharp = 2, kSunFinest = 3;

// How many dots wide the map is made for a quality, from the game's own (`most`: the driver's largest texture).
inline int sun_map_dots(int own, int quality, int most) {
    int times = quality >= kSunFinest ? 4 : quality == kSunSharp ? 2 : 1;
    while (times > 1 && own * times > std::min(most, 4096)) times /= 2;
    return own * times;
}

// vr_sun: the map's dots a side, one dot, 1 (smooth) or 0 (the game's own way), how far before the caster's depth a place
// must be to stay lit (the share of the map's depth). The game's: 0.005, 16 cm of the 33 m its box is deep in the street:
// a hand nearer the wall than that cast nothing on it. The city that receives it casts nothing, so it needs no more than
// the filter's own reach.
constexpr float kSunBias = 0.002f;
inline void sun_constants(float out[4], int dots, int quality) {
    const bool on = quality > kSunOwn && dots > 0;
    out[0] = on ? static_cast<float>(dots) : 0.0f;
    out[1] = on ? 1.0f / static_cast<float>(dots) : 0.0f;
    out[2] = on ? 1.0f : 0.0f;
    out[3] = on ? kSunBias : 0.0f;
}

// The receiving shader's text with the smooth way in it; unchanged when it is not that shader as the game has it.
inline std::string sun_filter(const std::string& src) {
    static const std::string kSampler = "uniform LOWP sampler2D global_ShadowMapSampler;",
                             kOwn = "LOWP float computeVisibility(HIGHP vec4 worldPos)",
                             kUser = "LOWP vec3 computeShadowColor(LOWP float NdotL, HIGHP vec4 worldPos)";
    const size_t sampler = src.find(kSampler), own = src.find(kOwn), user = src.find(kUser);
    if (sampler == std::string::npos || own == std::string::npos || user == std::string::npos || !(sampler < own && own < user) ||
        src.find(kOwn, own + 1) != std::string::npos || src.find(kUser, user + 1) != std::string::npos ||
        src.find("uniform HIGHP mat4 global_LiSPMatrix;") == std::string::npos || src.find("vr_sun") != std::string::npos) {
        return src;
    }
    static const std::string kSmooth =
        // SUN-BEGIN (tools/shader_check.py reads the text from here)
        "uniform HIGHP vec4 vr_sun;\n"
        "HIGHP float vr_sun_row(HIGHP vec3 vr_u, HIGHP float vr_v, HIGHP float vr_z, HIGHP vec3 vr_w)\n"
        "{\n"
        "    HIGHP vec3 vr_d = vec3(texture2D(global_ShadowMapSampler, vec2(vr_u.x, vr_v)).r, "
        "texture2D(global_ShadowMapSampler, vec2(vr_u.y, vr_v)).r, texture2D(global_ShadowMapSampler, vec2(vr_u.z, vr_v)).r);\n"
        "    return dot(step(vec3(vr_z), vr_d), vr_w);\n"
        "}\n"
        "LOWP float computeVisibility(HIGHP vec4 worldPos)\n"
        "{\n"
        "    if (vr_sun.z < 0.5) return vr_sun_own(worldPos);\n"
        "    HIGHP vec4 vr_l = global_LiSPMatrix * worldPos;\n"
        "    if (max(abs(vr_l.x), abs(vr_l.y)) >= vr_l.w) return 1.0;\n"
        "    HIGHP vec3 vr_p = vr_l.xyz / vr_l.w;\n"
        "    HIGHP float vr_z = clamp(vr_p.z, -1.0, 1.0) * 0.5 + 0.5 - vr_sun.w;\n"
        "    HIGHP vec2 vr_t = vec2(0.5 + 0.5 * vr_p.x, 0.5 - 0.5 * vr_p.y) * vr_sun.x;\n"
        "    HIGHP vec2 vr_c = floor(vr_t) + 0.5;\n"
        "    HIGHP vec2 vr_f = vr_t - vr_c;\n"
        "    HIGHP vec2 vr_a = 0.5 - vr_f;\n"
        "    HIGHP vec2 vr_b = 0.5 + vr_f;\n"
        "    HIGHP vec3 vr_x = vec3(0.5 * vr_a.x * vr_a.x, 0.75 - vr_f.x * vr_f.x, 0.5 * vr_b.x * vr_b.x);\n"
        "    HIGHP vec3 vr_y = vec3(0.5 * vr_a.y * vr_a.y, 0.75 - vr_f.y * vr_f.y, 0.5 * vr_b.y * vr_b.y);\n"
        "    HIGHP vec3 vr_u = (vec3(vr_c.x) + vec3(-1.0, 0.0, 1.0)) * vr_sun.y;\n"
        "    HIGHP vec3 vr_v = (vec3(vr_c.y) + vec3(-1.0, 0.0, 1.0)) * vr_sun.y;\n"
        "    return dot(vec3(vr_sun_row(vr_u, vr_v.x, vr_z, vr_x), vr_sun_row(vr_u, vr_v.y, vr_z, vr_x), "
        "vr_sun_row(vr_u, vr_v.z, vr_z, vr_x)), vr_y);\n"
        "}\n"
        // SUN-END
        "\n";
    std::string out = src;
    out.insert(user, kSmooth);
    out.replace(out.find("computeVisibility", own), 17, "vr_sun_own");
    out.replace(sampler, kSampler.size(), "uniform HIGHP sampler2D global_ShadowMapSampler;");
    return out;
}

}  // namespace tvr::glx
