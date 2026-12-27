// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 72, VR menu > City): the city by night: rooms with their light on, and no sun's shadows in the dark.
//
// The game's city has one hour: its pictures and light maps are painted for a late afternoon, and nothing in it shines. Its
// one shader (lightmap_vp / lightmap_fp) knows glass from wall, though: the mask picture that says what mirrors the sky. Nearly
// every facade picture is one window, or one room's windows, a tile: a room is a whole tile, never a pane cut in half.
// Here: the text of that shader with two things beside the game's own, both off (uniform 0: the game's picture to the bit):
//   vr_night.x  the share of the rooms that are lit (0 .. 1); each room by its own number, so they go on and off one by one
//   vr_night.y  how much of the sun is taken out of the painted light (0 .. 1): sunlit places come down to the shade's light
//   vr_night.z  how bright a lit room is
//   vr_night.w  1: the far skyline's picture is bound (building_2k_lod02 / 4k_lod02): its windows are only painted, bluish
// The rooms are numbered by the picture's tile and the wall's place in the world: both eyes and every frame see the same ones.
// No GL in here: tests/day_gl_test.cpp and tools/shader_check.py read the same text.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace tvr::glx::night {

// How many rooms are lit at an hour (0 .. 24), and how much of the sun is out of the light maps.
struct Night {
    float rooms = 0, no_sun = 0;
};
inline float step_between(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline Night at_hour(float hour) {
    if (!std::isfinite(hour)) return {};
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    const float h = hour < 12 ? hour + 24 : hour;  // (12 .. 36: one evening to the next noon)
    Night n;
    // people come home from half past six in the evening; most have gone to bed by two; the early ones get up from five
    n.rooms = 0.42f * step_between(18.4f, 21.0f, h) - 0.27f * step_between(23.3f, 26.3f, h) + 0.09f * step_between(28.8f, 30.2f, h) -
              0.24f * step_between(30.2f, 31.3f, h);
    n.rooms = std::max(0.0f, n.rooms);
    n.no_sun = step_between(19.0f, 21.0f, h) * (1 - step_between(29.0f, 30.6f, h));
    return n;
}

// The far city's two pictures, building_2k_lod02 and building_4k_lod02, by gl/picture_mods.h picture_key: every tower on one sheet.
inline bool far_city(std::uint64_t key) { return key == 0x7c2e79c686db3315ull || key == 0xe6edb6319c0d1e80ull; }
inline constexpr float kRoomLight = 0.96f;  // how bright a lit room is on the screen (the lamp's own colour times this)

namespace text {
inline bool one(const std::string& s, const std::string& what, size_t& at) {
    at = s.find(what);
    return at != std::string::npos && s.find(what, at + 1) == std::string::npos;
}
// NIGHT-BEGIN (tools/shader_check.py reads the texts from here)
inline const std::string kFragment =
    "#if !defined(USE_WATER_FX)\n"
    "uniform HIGHP vec4 vr_night;\n"
    "varying HIGHP vec4 vr_room;\n"
    // (the street's shops are cut out of one sheet: there a picture is no room, the block is a shop's width)
    "#ifdef USE_ALPHA_MAP\n#define VR_BLOCK 9000.0\n#else\n#define VR_BLOCK 1500.0\n#endif\n"
    "HIGHP float vr_number(HIGHP vec3 vr_p)\n"
    "{\n"
    "    vr_p = fract(vr_p * vec3(0.1031, 0.1030, 0.0973));\n"
    "    vr_p += dot(vr_p, vr_p.yzx + 33.33);\n"
    "    return fract((vr_p.x + vr_p.y) * vr_p.z);\n"
    "}\n"
    "LOWP vec3 vr_rooms(LOWP vec3 vr_seen, LOWP vec3 vr_paint, LOWP float vr_glass)\n"
    "{\n"
    "    if (vr_night.x <= 0.0 || vr_room.w <= 0.0) return vr_seen;\n"
    "    HIGHP vec2 vr_uv = vTexcoord0;\n"
    "    HIGHP vec3 vr_cell;\n"
    "    HIGHP float vr_edge = 1.0;\n"
    "    if (vr_night.w > 0.5) {\n"
    "        vr_glass = smoothstep(0.02, 0.09, vr_paint.b - vr_paint.r);\n"
    "        vr_uv = vec2(vr_room.x / 420.0, vr_room.z / 350.0);\n"
    "        vr_cell = vec3(floor(vr_uv), floor(vr_room.y / 9000.0));\n"
    "    } else {\n"
    "        vr_glass *= 1.0 - smoothstep(0.25, 0.42, max(vr_paint.r, max(vr_paint.g, vr_paint.b)));\n"
    // (the same pictures come again on the next house: another block, another street's side, other numbers)
    "        HIGHP float vr_far = vr_room.x / VR_BLOCK;\n"
    "        vr_edge = smoothstep(0.0, 180.0, (0.5 - abs(fract(vr_far) - 0.5)) * VR_BLOCK);\n"
    "        vr_cell = vec3(floor(vr_uv), floor(vr_far) * 17.0 + floor(vr_room.y / 713.0 + 0.37) * 131.0);\n"
    "    }\n"
    "    HIGHP float vr_who = vr_number(vr_cell);\n"
    "    HIGHP float vr_kind = vr_number(vr_cell.zxy + 7.0);\n"
    "    LOWP float vr_on = smoothstep(0.0, 0.015, vr_night.x - vr_who);\n"
    // from afar a room is less than a dot: all of them together at their mean, so nothing sparkles
    "    LOWP float vr_dots = smoothstep(70000.0, 160000.0, vr_room.w);\n"
    "    vr_on = mix(vr_on, vr_night.x, vr_dots);\n"
    "    LOWP vec3 vr_lamp = vr_kind < 0.62 ? vec3(1.0, 0.72, 0.36) : (vr_kind < 0.88 ? vec3(1.0, 0.87, 0.62) : vec3(0.72, 0.86, 1.0));\n"
    "    HIGHP vec2 vr_at = fract(vr_uv);\n"
    "    if (vr_night.w < 0.5) vr_at.y = 1.0 - vr_at.y;\n"
    "    HIGHP float vr_look = fract(vr_kind * 41.0);\n"
    // the lamp hangs at the ceiling; some have a blind half down, some a curtain drawn from a side
    "    LOWP float vr_deep = 0.62 + 0.38 * vr_at.y;\n"
    "    if (vr_look < 0.30) vr_deep *= 1.0 - 0.36 * smoothstep(-0.02, 0.02, vr_at.y - 0.45 - 0.9 * vr_look);\n"
    "    else if (vr_look < 0.55) vr_deep *= 1.0 - 0.38 * smoothstep(-0.02, 0.02, abs(vr_at.x - 0.5) - 0.62 + 0.5 * vr_look);\n"
    "    vr_deep = mix(vr_deep, 0.75, vr_dots) * (0.60 + 0.40 * fract(vr_kind * 13.0));\n"
    // (its light in place of the night's own glass, not on top of the blue: a warm room stays warm)
    "    vr_lamp *= vr_deep * vr_night.z * (1.0 - 0.45 * smoothstep(20000.0, 200000.0, vr_room.w));\n"
    "    return mix(vr_seen, max(vr_seen, vr_lamp), 0.94 * vr_on * vr_edge * vr_glass);\n"
    "}\n"
    "#endif\n";
// NIGHT-END
}  // namespace text

// The city's vertex shader with a room's place in it (world, and how far the eye is; not a wall: 0).
inline std::string night_vertex(const std::string& src) {
    // (one line each: the game's texts come with either line end)
    static const std::string kDecl = "varying HIGHP vec2 vTexcoord1;", kEnd = "tone(fog(worldP));";
    size_t decl, end;
    if (!text::one(src, kDecl, decl) || !text::one(src, kEnd, end) || !(decl < end) || src.find("vr_room") != std::string::npos ||
        src.find("HIGHP vec4 worldP = world*P;") == std::string::npos) {
        return src;
    }
    std::string out = src;
    // How far along its wall a place is, how deep in the city the wall stands, its height, and how far the eye is (0: no wall).
    // (without a normal the material has no glass but the far city's sheet: any way through the city does)
    out.insert(end, "\n#if !defined(USE_WATER_FX)\n"
                    "#if defined USE_CUBEMAP || defined USE_SPECULAR || USE_SHADOW_MAP\n"
                    "\tHIGHP vec2 vr_n = worldN.xy / max(length(worldN.xy), 0.001);\n"
                    "\tvr_room = vec4(worldP.y * vr_n.x - worldP.x * vr_n.y, dot(worldP.xy, vr_n), worldP.z,\n"
                    "\t               step(abs(worldN.z), 0.5) * length(EyePos - worldP.xyz));\n"
                    "#else\n"
                    "\tvr_room = vec4(worldP.x + worldP.y, worldP.x - worldP.y, worldP.z, length(EyePos - worldP.xyz));\n"
                    "#endif\n#endif\n\t");
    out.insert(decl, "\n#if !defined(USE_WATER_FX)\nvarying HIGHP vec4 vr_room;\n#endif\n");
    return out;
}

// The city's fragment shader with the rooms and the dark in it; unchanged when it is not that shader as the game has it.
inline std::string night_fragment(const std::string& src) {
    static const std::string kMain = "void main()",
                             kLight = "HANDLE_LIGHTMAP_READ(lm, LightMapSampler, vTexcoord1, LightMapSampler_bias, LightMapSampler_alpha);",
                             kLayer = "diff.rgb *= vColor.r;", kPaint = "# ifdef USE_LAYERED_VC", kShade = "lm.rgb *= shadowColor;",
                             kOut = "vec4(tone(final), alpha)";
    size_t main_at, light, paint, shade;
    if (!text::one(src, kMain, main_at) || !text::one(src, kLight, light) || !text::one(src, kLayer, paint) || !text::one(src, kShade, shade) ||
        !(main_at < light && light < paint && paint < shade) || src.find("vr_night") != std::string::npos) {
        return src;
    }
    paint = src.rfind(kPaint, paint);
    if (paint == std::string::npos || paint < light) return src;
    std::string out = src;
    for (size_t at = out.rfind(kOut); at != std::string::npos && at > shade; at = at > 0 ? out.rfind(kOut, at - 1) : std::string::npos) {
        out.replace(at, kOut.size(), "vec4(VR_ROOMS(tone(final)), alpha)");
    }
    out.insert(shade, "\n#if !defined(USE_WATER_FX)\n\tif (vr_night.y > 0.0) shadowColor = mix(shadowColor, vec3(1.0), 0.7 * vr_night.y);\n#endif\n");
    out.insert(paint, "\n\tvr_paint = diff.rgb;\n"
                      "# ifdef USE_ALPHA_MAP\n\tvr_glass = smoothstep(0.55, 0.85, reflIntensity);\n"
                      "# elif defined USE_CUBEMAP\n\tvr_glass = smoothstep(0.18, 0.30, reflIntensity);\n# endif\n");
    out.insert(light + kLight.size(), "\n#if !defined(USE_WATER_FX)\n"
                                      "\tif (vr_night.y > 0.0) lm.rgb = mix(lm.rgb, min(lm.rgb, vec3(0.75, 0.84, 1.0)), vr_night.y);\n"
                                      "\tLOWP vec3 vr_paint = vec3(1.0);\n\tLOWP float vr_glass = 0.0;\n"
                                      "#define VR_ROOMS(vr_c) vr_rooms(vr_c, vr_paint, vr_glass)\n#else\n#define VR_ROOMS(vr_c) vr_c\n#endif\n");
    out.insert(main_at, "\n" + text::kFragment);
    return out;
}

}  // namespace tvr::glx::night
