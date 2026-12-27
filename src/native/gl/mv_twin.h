// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.9 (multiview R2, groundwork): a game shader's multiview twin. Every shader of the game's is GLSL ES 1.00;
// GL_OVR_multiview2 (both eyes in one submission: each vertex shader run once per eye, gl_ViewID_OVR telling which) needs
// GLSL ES 3.00. multiview_twin() turns the text the layer hands the driver (after inject() / inject_fragment()) into its
// ES 3.00 twin, word for word outside comments:
//   attribute -> in, varying -> out (vertex) / in (fragment), gl_FragColor and gl_FragData[0] -> vr_frag (an out of the
//   twin's own), texture2D / textureCube / texture3D / shadow2DEXT ... -> texture (and their Lod / Proj / Grad forms), the
//   game's own word `texture` (a sampler's name in a few of its shaders; a function in ES 3.00) -> vr_texture;
//   the vertex shader's eye matrix (vr_eye_corr) -> one per eye, vr_eye_corr_mv[gl_ViewID_OVR]; layout(num_views = 2);
//   the extensions ES 3.00 has in its core (GL_EXT_shadow_samplers, GL_OES_texture_3D, GL_OES_standard_derivatives,
//   GL_EXT_shader_texture_lod) dropped (their lines left blank); any other extension's line kept as it is (the game's
//   are for its desktop builds, inside an #if GL_ES never takes). The twin's own declarations (vr_frag, num_views) go just
//   before the game's first code outside every #if (#extension must come before any code; an #if may not be taken).
// What it cannot turn (gl_FragData[n > 0], a #version already there) gives no twin, nor what then does not compile: the
// program is then drawn as 0.6.8 drew it (the layer's dual-pass), never wrongly. Pure text: tests/mv_twin_test.cpp
// (tools/test_mv_twin.py: every shader of the game's, as it is and as its twin, through the reference compiler).
#pragma once

#include <cctype>
#include <string>

namespace tvr::glx {

struct TwinText {
    std::string text;        // the twin (empty: none)
    std::string why;         // why none
    bool renamed_texture = false;  // the game's `texture` is the twin's `vr_texture` (its uniform looked up by that name)
};

inline bool twin_word_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

// The word a game word becomes in the twin (nullptr: as it is).
inline const char* twin_word(const std::string& w, bool vertex) {
    struct Pair {
        const char* from;
        const char* to;
    };
    static const Pair kBoth[] = {{"texture", "vr_texture"},         {"texture2D", "texture"},
                                 {"texture2DProj", "textureProj"},  {"texture2DLod", "textureLod"},
                                 {"texture2DLodEXT", "textureLod"}, {"texture2DProjLod", "textureProjLod"},
                                 {"texture2DProjLodEXT", "textureProjLod"}, {"texture2DGradEXT", "textureGrad"},
                                 {"textureCube", "texture"},        {"textureCubeLod", "textureLod"},
                                 {"textureCubeLodEXT", "textureLod"}, {"textureCubeGradEXT", "textureGrad"},
                                 {"texture3D", "texture"},          {"texture3DLod", "textureLod"},
                                 {"texture3DProj", "textureProj"},  {"shadow2DEXT", "texture"},
                                 {"shadow2DProjEXT", "textureProj"}};
    for (const Pair& p : kBoth) {
        if (w == p.from) return p.to;
    }
    if (w == "attribute") return vertex ? "in" : nullptr;
    if (w == "varying") return vertex ? "out" : "in";
    if (w == "gl_FragColor") return vertex ? nullptr : "vr_frag";
    if (w == "vr_eye_corr") return vertex ? "vr_eye_corr_mv[int(gl_ViewID_OVR)]" : nullptr;
    return nullptr;
}

// The extensions GLSL ES 3.00 has in its core: their lines are left out of the twin.
inline bool twin_core_extension(const std::string& line) {
    for (const char* e : {"GL_EXT_shadow_samplers", "GL_OES_texture_3D", "GL_OES_standard_derivatives",
                          "GL_EXT_shader_texture_lod"}) {
        if (line.find(e) != std::string::npos) return true;
    }
    return false;
}

inline TwinText multiview_twin(const std::string& src, bool vertex) {
    TwinText out;
    std::string t;
    t.reserve(src.size() + 256);
    const size_t n = src.size();
    size_t i = 0;
    bool line_start = true;     // only blanks since the last new line (a '#' there: a directive)
    bool in_directive = false;  // on a directive's line
    bool declared = false;      // the twin's own declarations written
    int depth = 0;              // #if / #ifdef / #ifndef ... #endif
    const char* const decl = vertex ? "layout(num_views = 2) in;\n" : "out mediump vec4 vr_frag;\n";
    const auto code_word = [&]() {
        if (!in_directive && !declared && depth == 0) {
            t += decl;
            declared = true;
        }
    };
    while (i < n) {
        const char c = src[i];
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            const size_t e = src.find('\n', i);
            const size_t end = e == std::string::npos ? n : e;
            t.append(src, i, end - i);
            i = end;
            continue;
        }
        if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            const size_t e = src.find("*/", i + 2);
            const size_t end = e == std::string::npos ? n : e + 2;
            t.append(src, i, end - i);
            i = end;
            continue;
        }
        if (c == '#' && line_start) {
            size_t e = src.find('\n', i);
            if (e == std::string::npos) e = n;
            const std::string line = src.substr(i, e - i);
            size_t k = 1;
            while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) k++;
            const std::string word = line.substr(k, line.find_first_of(" \t\r(", k) - k);
            if (word == "version") {
                out.why = "it names its own #version";
                return out;
            }
            if (word == "extension" && twin_core_extension(line)) {
                i = e;  // (left out: the new line after it is kept)
                line_start = false;
                continue;
            }
            // other directives: their words turned as the code's are (a #define of texture2D(...) and the like)
            if (word == "if" || word == "ifdef" || word == "ifndef") depth++;
            if (word == "endif" && depth > 0) depth--;
            line_start = false;
            in_directive = true;
            t += '#';
            i++;
            continue;
        }
        if (twin_word_char(c) && !std::isdigit(static_cast<unsigned char>(c))) {
            size_t e = i;
            while (e < n && twin_word_char(src[e])) e++;
            const std::string w = src.substr(i, e - i);
            code_word();
            if (w == "gl_FragData" && !vertex) {
                size_t k = e;
                while (k < n && std::isspace(static_cast<unsigned char>(src[k]))) k++;
                size_t m = k + 1;
                while (m < n && std::isspace(static_cast<unsigned char>(src[m]))) m++;
                size_t z = m + 1;
                while (z < n && std::isspace(static_cast<unsigned char>(src[z]))) z++;
                if (k < n && src[k] == '[' && m < n && src[m] == '0' && z < n && src[z] == ']') {
                    t += "vr_frag";
                    i = z + 1;
                    line_start = false;
                    continue;
                }
                out.why = "it writes more than one colour (gl_FragData[n])";
                return out;
            }
            const char* to = twin_word(w, vertex);
            if (to != nullptr && w == "texture") out.renamed_texture = true;
            t += to != nullptr ? std::string(to) : w;
            i = e;
            line_start = false;
            continue;
        }
        if (twin_word_char(c)) {  // a number: its letters (1e5, 0x1F, 2.0f) are not words
            size_t e = i;
            while (e < n && (twin_word_char(src[e]) || src[e] == '.')) e++;
            code_word();
            t.append(src, i, e - i);
            i = e;
            line_start = false;
            continue;
        }
        if (c == '\n') {
            line_start = true;
            if (i == 0 || src[i - 1] != '\\') in_directive = false;
        } else if (!in_directive && (c == '(' || c == ';' || c == '{')) {
            code_word();
            line_start = false;
        } else if (c != ' ' && c != '\t' && c != '\r') line_start = false;
        t += c;
        i++;
    }
    if (vertex) {
        // the eye matrix's declaration: one per eye (the word pass made it vr_eye_corr_mv[int(gl_ViewID_OVR)])
        const std::string decl = "uniform highp mat4 vr_eye_corr_mv[int(gl_ViewID_OVR)];";
        const size_t at = t.find(decl);
        if (at == std::string::npos) {
            out.why = "no eye matrix (not a shader the layer injected)";
            return out;
        }
        t.replace(at, decl.size(), "uniform highp mat4 vr_eye_corr_mv[2];");
        out.text = "#version 300 es\n#extension GL_OVR_multiview2 : require\n" + t;
    } else {
        out.text = "#version 300 es\n" + t;
    }
    if (!declared) out.text += decl;  // (no code at all)
    return out;
}

// 0.6.11 (p68, "Draw both eyes at once" on the Quest): the depth the chip never stores, carried as a second colour. A
// fragment twin wrapped so that, after the game's own main (renamed: its early returns and discards behave as they did),
// it also writes this fragment's window depth, reversed (1 - z: the far plane is 0), as three base-255 digits into
// location 1 (vr_zpack, the layers' packed array, resolved by the chip with the colour). Where the draw buffers hold one
// colour, location 1 goes nowhere (the GL drops it): the same twin serves every way. gl_layer.cpp's decode (the layer's
// own small pass) turns the digits back into depth: 1 - (r + g / 255 + b / 65025). Empty (the twin kept unwrapped) where
// the twin is not one multiview_twin made or writes its own depth (gl_FragDepth: its digits would not be the depth).
inline std::string twin_pack_depth(const std::string& twin) {
    static const std::string kHead = "#version 300 es\n", kDecl = "out mediump vec4 vr_frag;\n";
    if (twin.rfind(kHead, 0) != 0 || twin.find("gl_FragDepth") != std::string::npos ||
        twin.find("vr_zpack") != std::string::npos || twin.find("vr_scene_main") != std::string::npos) {
        return std::string();
    }
    const size_t at = twin.find(kDecl);
    if (at == std::string::npos || twin.find(kDecl, at + 1) != std::string::npos) return std::string();
    std::string t = twin;
    t.replace(at, kDecl.size(), "layout(location = 0) out mediump vec4 vr_frag;\nlayout(location = 1) out highp vec4 vr_zpack;\n");
    t.insert(kHead.size(), "#define main vr_scene_main\n");
    t += "\n#undef main\n"
         "void main() {\n"
         "    vr_scene_main();\n"
         "    highp vec3 vr_z = (1.0 - gl_FragCoord.z) * vec3(1.0, 255.0, 65025.0);\n"
         "    vr_z.yz = fract(vr_z.yz);\n"
         "    vr_z.xy -= vr_z.yz / 255.0;\n"
         "    vr_zpack = vec4(vr_z, 1.0);\n";
    // 1.0.1 (gl/twin_look.h: a dot his body's fade covers in part: gl_layer mv_digits_state leaves the digits behind it)
    if (twin.find("if (vr_fade_by(") != std::string::npos) t += "    vr_zpack.a = vr_whole;\n";
    t += "}\n";
    return t;
}

}  // namespace tvr::glx
