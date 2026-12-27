// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 87; the owner: "make sure the venom characters webs are black"): the webs the game itself draws (the shot of a
// fight, the web balls, an enemy wrapped up, the web that holds him to the ground, the ones in its scenes) in the colour of his
// own (vr/character_web.h). The game has them as see-through sheets, white or in the worn suit's colour, all through one shader
// (textured_vp / textured_fp) that it uses for hundreds of other things too. So a web is known by its picture, and where a
// picture holds more than webs, by the piece of it, the material's colour and how much is drawn:
//   a6913 every strand            but the all but black ones: Venom's own blast
//   a6907 a6918 a6490 a6580 a6586 webs only
//   a6910 its upper half          (below: a beam, Electro's)
//   a6915 left of 0.55; right of it the shot of a fight is one sheet a draw, a bullet's trail is two
//   a6912 all but the lower right (a speech bubble); its dark ones are the Symbiote suit's, or Venom's own web round him
//   a6902 the lower right, with the Symbiote or the Scarlet suit on (else: Venom's slime; elsewhere a knife's light, a laser)
//   a6259 one tile, a6262 the Future suit's tiles (elsewhere: map pins, his spider-sense), a6080 its left strip
//   a6914 a6404 the Scarlet suit's red ones only (Kraven's blade, Venom), a6527 the Iron suit's only (Kraven's sword)
//   a6909 the puff where a web leaves or lands: just after one flew (else a bullet that hit him)
// (measured in the game's own meshes: notes/swarm/session95/state.md.) Off, or Spider-Man himself with his suit's webs: the game's
// picture to the bit, not one call more. No GL in here: tests/web_gl_test.cpp and tools/shader_check.py read the same text.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

namespace tvr::glx::webs {

enum Kind : std::uint8_t { kNone, kStrands, kWhole, kUpper, kShot, kBubble, kInk, kTile, kRainbow, kStrip, kRed, kIron, kPuff };
struct Picture {
    std::uint64_t key;
    Kind kind;
};
// gl/picture_mods.h picture_key of each one's colours (their first level, ETC1; none has an HD one)
inline constexpr Picture kPictures[] = {
    {0xf66bcf8c7d2d6b5aull, kStrands}, {0xab2257607da2f9d1ull, kWhole}, {0xfe9070a7690b2c2cull, kWhole}, {0xf6a171b7cd710e78ull, kWhole},
    {0x1f258dc7d152ac7dull, kWhole},   {0x74233ac39a6e1a6cull, kWhole}, {0x02c7560d3f3b091cull, kUpper}, {0x97c0e0d2164e54aaull, kShot},
    {0x29b85be2b54a651full, kBubble},  {0xbbcba98e518b112cull, kInk},   {0xfbe74f3a9f13fdadull, kTile},  {0xe09c3ce3ac7829c3ull, kRainbow},
    {0x23ffa08c8659ac61ull, kStrip},   {0x413e9a1affe1bc7aull, kRed},   {0x59ca6983105835afull, kRed},   {0x14db4ef13501608bull, kIron},
    {0xf43eb61cb18f5c3aull, kPuff}};
inline Kind picture(std::uint64_t key) {
    for (const Picture& p : kPictures) {
        if (p.key == key) return p.kind;
    }
    return kNone;
}
inline bool may_be(int w, int h, long bytes) { return w == h && (w == 256 || w == 512 || w == 1024) && bytes == static_cast<long>(w) * h / 2; }

enum Suit : unsigned { kSymbiote = 1, kScarlet = 2 };
struct Paint {
    bool on = false;        // false: the game's own
    unsigned rgb = 0xffffff;
    float sheen = 0;        // 0..1: a black web's wet shine
    unsigned suit = 0;      // Suit: whose web files the game takes
    bool flew = false;      // a web of his left or landed a moment ago
};

// Which piece of its picture a draw's web is (the shader's vr_web.w, whole part); 0: no web, the game's own. `tint` the
// material's colour times its strength (white where it has none), `count` how many corners the draw has.
inline int piece(Kind kind, int count, const float tint[3], const Paint& p) {
    const float most = std::max({tint[0], tint[1], tint[2]});
    switch (kind) {
        case kNone: return 0;
        case kStrands: return most < 0.14f ? 0 : 1;
        case kWhole: return 1;
        case kUpper: return 2;
        case kShot: return count <= 6 ? 1 : 3;
        case kBubble: return most < 0.3f && !(p.suit & kSymbiote) ? 0 : 4;
        case kInk: return (p.suit & (kSymbiote | kScarlet)) ? 5 : 0;
        case kTile: return 6;
        case kRainbow: return 7;
        case kStrip: return 8;
        case kRed: return tint[0] > 1.0f && tint[1] < 0.02f && tint[2] < 0.02f ? 1 : 0;
        case kIron: return count <= 6 && std::min({tint[0], tint[1], tint[2]}) > 0.98f && most < 1.02f ? 1 : 0;
        case kPuff: return p.flew ? 1 : 0;
    }
    return 0;
}

namespace text {
// WEBS-BEGIN (tools/shader_check.py reads the texts from here)
inline const std::string kFragment =
    "uniform HIGHP vec4 vr_web;\n"
    "LOWP vec3 vr_webbed(LOWP vec3 vr_c, LOWP float vr_a)\n"
    "{\n"
    "    HIGHP float vr_piece = floor(vr_web.w + 0.01);\n"
    "    HIGHP vec2 vr_at = fract(vTexcoord0);\n"
    "    LOWP float vr_on = 1.0;\n"
    "    if (vr_piece > 1.5) {\n"
    "        if (vr_piece < 2.5) vr_on = step(vr_at.y, 0.5);\n"
    "        else if (vr_piece < 3.5) vr_on = step(vr_at.x, 0.55);\n"
    "        else if (vr_piece < 4.5) vr_on = 1.0 - step(0.5, vr_at.x) * step(0.5, vr_at.y);\n"
    "        else if (vr_piece < 5.5) vr_on = step(0.44, vr_at.x) * step(0.5, vr_at.y);\n"
    "        else if (vr_piece < 6.5) vr_on = step(0.74, vr_at.x) * step(0.6, vr_at.y) * step(vr_at.y, 0.76);\n"
    "        else if (vr_piece < 7.5) vr_on = max(step(0.745, vr_at.x) * step(0.125, vr_at.y) * step(vr_at.y, 0.63),\n"
    "                                             step(0.74, vr_at.y) * max(step(vr_at.x, 0.25), step(0.47, vr_at.x)));\n"
    "        else vr_on = step(vr_at.x, 0.25);\n"
    "    }\n"
    // the game's own light and dark along the strands stays, a little; a black web gets the wet glints of his own strands
    "    LOWP vec3 vr_p = vr_web.rgb * (0.82 + 0.18 * min(1.0, max(vr_c.r, max(vr_c.g, vr_c.b))));\n"
    "    HIGHP float vr_wet = 2.0 * fract(vr_web.w + 0.01) - 0.02;\n"
    "    if (vr_wet > 0.0) {\n"
    "        HIGHP float vr_run = (0.5 + 0.5 * sin(vr_at.y * 71.0 + 4.0 * sin(vr_at.x * 31.0))) * (0.5 + 0.5 * sin(vr_at.x * 83.0 + 3.0 * sin(vr_at.y * 19.0)));\n"
    "        vr_run *= vr_run;\n"  // (beads, narrow and bright: black by day, still there by night)
    "        vr_p += vec3(0.62, 0.68, 0.85) * (0.60 * vr_wet * vr_run * vr_a);\n"
    "    }\n"
    "    return mix(vr_c, vr_p, vr_on);\n"
    "}\n";
// WEBS-END
}  // namespace text

// The shader of the game's sheets with the paint in it; unchanged when it is not that shader as the game has it.
inline std::string web_fragment(const std::string& src) {
    static const std::string kMain = "void main()", kRead = "HANDLE_TEX2D_READ(DiffuseMapSampler,", kEnd = "#ifdef DISABLE_TONE",
                             kOut = "LOWP vec4 col2 = vec4(tone(col.rgb), alpha);";
    const auto one = [&src](const std::string& what) {
        const std::size_t at = src.find(what);
        return at != std::string::npos && src.find(what, at + 1) == std::string::npos ? at : std::string::npos;
    };
    const std::size_t main_at = one(kMain), read = one(kRead), end = one(kEnd), out_at = one(kOut);
    if (main_at == std::string::npos || read == std::string::npos || end == std::string::npos || out_at == std::string::npos ||
        !(main_at < read && read < end && end < out_at) || src.find("vr_web") != std::string::npos || src.find("vTexcoord0;") > main_at) {
        return src;
    }
    std::string out = src;
    out.insert(end, "\n\tif (vr_web.w > 0.0) col.rgb = vr_webbed(col.rgb, col.a);\n");
    out.insert(main_at, "\n" + text::kFragment);
    return out;
}

}  // namespace tvr::glx::webs
