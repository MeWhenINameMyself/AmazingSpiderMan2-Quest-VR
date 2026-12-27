// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59 B): two things the multiview twins (gl/mv_twin.h) can do that the game's GLSL ES 1.00
// cannot. Pure text and numbers: tests/twin_look_test.cpp, tools/test_twin_look.py; the pictures: tests/gl_stereo_test.cpp.
//
// 1. SMOOTH CUTS (option smooth_cuts). The scene has four samples a dot, but what a shader leaves out by `discard` is cut
//    by whole dots: the edges of the game's cut-out textures (`if (a < 0.5) discard;`: fences, leaves, grilles, signs) crawl
//    as the head moves, and his body's near fade (one 4x4 ordered dither) is a grid of holes. Here a dot is covered by as
//    many of its samples as it should be (gl_SampleMask, GL_OES_sample_variables: in the Quest's driver): a cut edge as a
//    ramp one dot wide, the fade by quarters (the dither only between two of them). Not by the alpha (GL_SAMPLE_ALPHA_TO_
//    COVERAGE): the scene's alpha is the sun rays' mask of the sky, which must stay the game's.
//    vr_smooth / vr_smooth_cut (0 or 1, the twin's own uniforms: the fade's, a cut-out's; there only where the shader
//    really cuts): 0 (the option off, a scene of one sample, the driver's proof failed) is the game's own cut, dot for
//    dot. The mask is written only by shaders that already discard: the others keep the chip's early depth test. (So each
//    write and each discard stands where the shader's own discard stood, inside the game's #ifdef round it: a function that
//    only holds one makes GLSL ES call the whole program's mask undefined, though nothing calls it.)
//    vr_whole (the fade's): 0 where the fade covers a dot in part. The scene's depth carried as a second colour (kMvPacked)
//    is resolved as a colour is: such a dot's would be between his body and what is behind it, where nothing is: it keeps
//    what is behind it instead (twin_pack_depth's alpha, gl_layer mv_digits_state).
// 2. EACH EYE'S OWN REFLECTIONS (option eye_reflections). The game's EyePos is its camera, the eyes' middle: the sky in a
//    window and the shine on a car were the same in both eyes, so they lay ON the surface like paint. In the twin each eye
//    looks from its own place: EyePos + vr_eye_off[eye] (world units; 0: the game's own).
#pragma once

#include <cmath>
#include <string>

#include "core/mat.h"

#define TVR_TWIN_LOOK 1  // (the tests: an older layer has none)
#define TVR_TWIN_DIGITS 1  // (... a dot the fade covers in part keeps the depth digits behind it)

namespace tvr::glx {

inline bool twin_look_word(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// A fragment twin (multiview_twin's text, before twin_pack_depth) with smooth cuts; empty where it cuts nothing the known
// way (then it is left as it is).
inline std::string smooth_cut_twin(const std::string& twin) {
    static const std::string kHead = "#version 300 es\n", kDecl = "out mediump vec4 vr_frag;\n", kMain = "void main()";
    if (twin.rfind(kHead, 0) != 0 || twin.find("vr_smooth") != std::string::npos) return std::string();
    std::string t = twin;
    int cuts = 0;
    const auto swap_all = [&](const std::string& from, const std::string& to) {
        int n = 0;
        for (size_t at = t.find(from); at != std::string::npos; at = t.find(from, at + to.size())) {
            t.replace(at, from.size(), to);
            n++;
        }
        return n;
    };
    // the game's cut-outs (lightmap_fp, character_fp; textured_fp)
    cuts += swap_all("if (diff.a < 0.5) discard;", "if (vr_cut_edge(diff.a)) discard; gl_SampleMask[0] = vr_covered;");
    cuts += swap_all("if (col.a < 0.5) discard;", "if (vr_cut_edge(col.a)) discard; gl_SampleMask[0] = vr_covered;");
    bool fade = false;
    // the near fade's dither (gl_layer inject_fragment)
    static const std::string kFade = "if (vr_show < (", kFadeEnd = ") / 16.0) discard;";
    if (const size_t at = t.find(kFade); at != std::string::npos) {
        const size_t end = t.find(kFadeEnd, at);
        if (end == std::string::npos || t.find(kFade, at + 1) != std::string::npos) return std::string();
        t.replace(end, kFadeEnd.size(), ") / 16.0)) discard;\n            gl_SampleMask[0] = vr_covered;");
        t.replace(at, kFade.size(), "if (vr_fade_by(vr_show, (");
        fade = true;
        cuts++;
    }
    if (cuts == 0) return std::string();
    const size_t decl = t.find(kDecl);
    size_t main_at = t.rfind(kMain);
    if (decl == std::string::npos || main_at == std::string::npos || main_at < decl) return std::string();
    const size_t brace = t.find('{', main_at);
    if (brace == std::string::npos) return std::string();
    // (the fade stands inside an if: a mask written on some ways only is undefined on the others)
    if (fade) t.insert(brace + 1, "\n    gl_SampleMask[0] = -1;\n");
    t.insert(decl + kDecl.size(),
             "uniform mediump float vr_smooth;\n"
             "uniform mediump float vr_smooth_cut;\n"
             "highp int vr_covered = -1;\n"
             "highp float vr_whole = 1.0;\n"
             "bool vr_cover(highp float vr_n)\n"  // that many of the dot's four samples; true: none
             "{\n"
             "    highp int vr_k = int(floor(vr_n));\n"
             "    if (vr_k < 4) vr_covered &= (1 << max(vr_k, 0)) - 1;\n"
             "    return vr_k < 1;\n"
             "}\n"
             "bool vr_cut_edge(highp float vr_a)\n"  // the 0.5 line of a cut-out's alpha, one dot wide
             "{\n"
             "    highp float vr_w = max(fwidth(vr_a), 0.004);\n"
             "    if (vr_smooth_cut < 0.5) return vr_a < 0.5;\n"
             "    return vr_cover(4.0 * clamp((vr_a - 0.5) / vr_w + 0.5, 0.0, 1.0) + 0.5);\n"
             "}\n"
             "bool vr_fade_by(highp float vr_s, highp float vr_order)\n"  // the share of a dot shown
             "{\n"
             "    if (vr_smooth < 0.5) return vr_s < vr_order;\n"
             "    bool vr_none = vr_cover(4.0 * vr_s + vr_order);\n"
             "    if (vr_covered != -1) vr_whole = 0.0;\n"
             "    return vr_none;\n"
             "}\n");
    t.insert(kHead.size(), "#extension GL_OES_sample_variables : require\n");
    return t;
}

// A vertex twin whose EyePos is each eye's own; empty where the shader does not use it.
inline std::string eye_place_twin(const std::string& twin) {
    static const std::string kDecl = "uniform HIGHP vec3 EyePos;", kWord = "EyePos";
    const size_t decl = twin.find(kDecl);
    if (decl == std::string::npos || twin.find(kDecl, decl + 1) != std::string::npos ||
        twin.find("vr_eye_off") != std::string::npos || twin.find("gl_ViewID_OVR") == std::string::npos) {
        return std::string();
    }
    const size_t after = decl + kDecl.size();
    std::string t = twin.substr(0, after) + "\nuniform highp vec3 vr_eye_off[2];";
    int uses = 0;
    size_t i = after;
    while (i < twin.size()) {
        const size_t at = twin.find(kWord, i);
        if (at == std::string::npos) break;
        const bool whole = !twin_look_word(twin[at - 1]) &&
                           (at + kWord.size() >= twin.size() || !twin_look_word(twin[at + kWord.size()]));
        t.append(twin, i, at - i);
        t += whole ? "(EyePos + vr_eye_off[int(gl_ViewID_OVR)])" : kWord;
        uses += whole ? 1 : 0;
        i = at + kWord.size();
    }
    t.append(twin, i, std::string::npos);
    return uses > 0 ? t : std::string();
}

// Where an eye stands off the game's camera, in the world: `clip` the camera's view space to the eye's clip space (the
// eye's matrix times the projection). The eye is the one point with no x, y and w there, whatever the frustum (a crop of
// it, an off-axis one, mirrored). False (off 0): no such point, or farther than `most`.
inline bool eye_place(const Mat4& clip, const Mat4& view, float most, float off[3]) {
    off[0] = off[1] = off[2] = 0;
    double a[3][4];
    static const int kRow[3] = {0, 1, 3};
    for (int r = 0; r < 3; r++) {
        double len = 0;
        for (int c = 0; c < 4; c++) a[r][c] = clip.at(kRow[r], c);
        for (int c = 0; c < 3; c++) len += a[r][c] * a[r][c];
        len = std::sqrt(len);
        if (!(len > 1e-12) || !std::isfinite(len)) return false;
        for (int c = 0; c < 4; c++) a[r][c] /= len;
    }
    const auto det = [](const double m[3][3]) {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    };
    double m[3][3];
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) m[r][c] = a[r][c];
    const double d = det(m);
    if (!(std::fabs(d) > 1e-6)) return false;
    double at[3];
    for (int c = 0; c < 3; c++) {
        double n[3][3];
        for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) n[r][k] = k == c ? -a[r][3] : m[r][k];
        at[c] = det(n) / d;
    }
    const double far = std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    if (!(far <= most)) return false;
    for (int i = 0; i < 3; i++) {
        double w = 0;
        for (int k = 0; k < 3; k++) w += static_cast<double>(view.at(k, i)) * at[k];
        off[i] = static_cast<float>(w);
    }
    return true;
}

}  // namespace tvr::glx
