// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.9 (multiview R2 groundwork): gl/mv_twin.h. Its own cases (exact texts, what it refuses), then every shader of the
// game's (re/data/x/effects/*.glsl; many stored with each byte XOR 0xAB) written out three ways for the reference
// compiler (tools/test_mv_twin.py): as the game has it, as the layer injects it (GLSL ES 1.00), and its multiview twin.
// Usage: mv_twin_test <effects dir> <out dir>    (no arguments: its own cases only)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "gl/mv_twin.h"
#include "gl/sun_shadow.h"

using namespace tvr::glx;
int bad = 0, cases = 0;
void check(bool ok, const char* what, const std::string& got = "") {
    cases++;
    if (!ok && ++bad < 20) std::printf("FAIL: %s\n%s\n", what, got.c_str());
}
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

// The layer's inject() for a vertex shader, its eye matrix part (gl_layer.cpp: the game's main renamed, a main of the
// layer's after it); and inject_fragment() reduced to what the twin must turn: a varying of the layer's.
std::string injected_vertex(const std::string& src) {
    std::string out = std::regex_replace(src, std::regex(R"(\bvoid(\s+)main(\s*)\()"), "void$1vr_main_$2(");
    out += "\nuniform highp mat4 vr_eye_corr;\n"
           "void main()\n{\n    vr_main_();\n    highp vec4 vr_p = gl_Position;\n    highp vec4 vr_q = vr_eye_corr * vr_p;\n"
           "    if (vr_p.w > 0.0 && vr_p.z >= vr_p.w * 0.9999) vr_q.z = vr_q.w * (vr_p.z / vr_p.w);\n"
           "    gl_Position = vr_q;\n}\n";
    return out;
}

void own_cases() {
    const std::string vs = "// a varying in a comment: attribute texture2D\n"
                           "attribute vec3 position; attribute vec2 uv; varying vec2 v_uv; uniform mat4 wvp;\n"
                           "/* varying */ void main() { v_uv = uv * 1e5 + 0x1F * 0.0; gl_Position = wvp * vec4(position, 1.0); }\n";
    const TwinText v = multiview_twin(injected_vertex(vs), true);
    check(v.why.empty() && v.text.rfind("#version 300 es\n#extension GL_OVR_multiview2 : require\n", 0) == 0 &&
              has(v.text, "texture2D\nlayout(num_views = 2) in;\nin vec3 position;"), "the vertex twin's head", v.text);
    check(has(v.text, "in vec3 position;") && has(v.text, "out vec2 v_uv;") && !has(v.text, "attribute vec3"),
          "attribute -> in, varying -> out", v.text);
    check(has(v.text, "// a varying in a comment: attribute texture2D") && has(v.text, "/* varying */"),
          "comments left as they are", v.text);
    check(has(v.text, "1e5") && has(v.text, "0x1F"), "numbers left as they are", v.text);
    check(has(v.text, "uniform highp mat4 vr_eye_corr_mv[2];") &&
              has(v.text, "vr_q = vr_eye_corr_mv[int(gl_ViewID_OVR)] * vr_p;"), "one eye matrix per eye", v.text);

    const std::string fs = "#ifdef GL_ES\nprecision mediump float;\n#endif\n#define SAMPLE(t, c) texture2D(t, c)\n"
                           "uniform sampler2D texture; uniform samplerCube env; varying vec2 v_uv;\n"
                           "void main() { gl_FragColor = SAMPLE(texture, v_uv) + textureCube(env, vec3(v_uv, 1.0)); }\n";
    const TwinText f = multiview_twin(fs, false);
    check(f.why.empty() && f.text.rfind("#version 300 es\n#ifdef GL_ES\nprecision mediump float;\n#endif\n", 0) == 0 &&
              has(f.text, "texture(t, c)\nout mediump vec4 vr_frag;\nuniform sampler2D"),
          "the fragment twin's head: its declaration outside every #if", f.text);
    check(has(f.text, "#define SAMPLE(t, c) texture(t, c)") && has(f.text, "uniform sampler2D vr_texture;") &&
              has(f.text, "SAMPLE(vr_texture, v_uv) + texture(env,") && f.renamed_texture,
          "texture2D / textureCube -> texture, the game's own `texture` -> vr_texture (in directives too)", f.text);
    check(has(f.text, "in vec2 v_uv;") && has(f.text, "vr_frag = "), "varying -> in, gl_FragColor -> vr_frag", f.text);

    const TwinText d = multiview_twin("void main() { gl_FragData [ 0 ] = vec4(1.0); }\n", false);
    check(d.why.empty() && has(d.text, "vr_frag = vec4(1.0);"), "gl_FragData[0] -> vr_frag", d.text);
    check(!multiview_twin("void main() { gl_FragData[1] = vec4(1.0); }\n", false).why.empty(), "gl_FragData[1]: no twin");
    check(!multiview_twin("#version 100\nvoid main() { gl_FragColor = vec4(1.0); }\n", false).why.empty(),
          "a #version of its own: no twin");
    const TwinText x = multiview_twin("#define A 1\n#if !GL_ES\n#  extension GL_ARB_texture_rectangle : enable\n#endif\n"
                                      "/* c */ uniform vec4 k; void main() { gl_FragColor = k; }\n", false);
    check(x.why.empty() && has(x.text, "#  extension GL_ARB_texture_rectangle : enable\n#endif\n/* c */ out mediump vec4 "
                                       "vr_frag;\nuniform vec4 k;"),
          "another extension's line kept, the twin's declaration after every directive of the head", x.text);
    const TwinText s = multiview_twin("#if GL_ES\n#extension GL_EXT_shadow_samplers : require\n#endif\n"
                                      "uniform sampler2DShadow sm; varying vec3 c;\n"
                                      "void main() { gl_FragColor = vec4(shadow2DEXT(sm, c)); }\n", false);
    check(s.why.empty() && !has(s.text, "#extension GL_EXT_shadow") && has(s.text, "#if GL_ES\n\n#endif") &&
              has(s.text, "vec4(texture(sm, c))"), "a core extension's line left out, shadow2DEXT -> texture", s.text);
    check(!multiview_twin("attribute vec3 position; void main() { gl_Position = vec4(position, 1.0); }\n", true).why.empty(),
          "a vertex shader the layer did not inject: no twin");

    // 0.6.11 (p68, kMvPacked): the fragment twin carrying its depth as a second colour (twin_pack_depth)
    const TwinText r = multiview_twin("varying vec2 v; uniform sampler2D t;\n"
                                      "void main() { if (v.x < 0.0) discard; if (v.y > 1.0) { gl_FragColor = vec4(1.0); return; }\n"
                                      "gl_FragColor = texture2D(t, v); }\n", false);
    const std::string z = twin_pack_depth(r.text);
    check(r.why.empty() && z.rfind("#version 300 es\n#define main vr_scene_main\n", 0) == 0 &&
              has(z, "layout(location = 0) out mediump vec4 vr_frag;\nlayout(location = 1) out highp vec4 vr_zpack;\n") &&
              !has(z, "\nout mediump vec4 vr_frag;") && has(z, "\n#undef main\nvoid main() {\n    vr_scene_main();\n") &&
              has(z, "(1.0 - gl_FragCoord.z) * vec3(1.0, 255.0, 65025.0)") && has(z, "vr_zpack = vec4(vr_z, 1.0);"),
          "the game's main renamed (its returns and discards as they were), the depth's digits written after it", z);
    check(twin_pack_depth(z).empty(), "a twin already carrying its digits: not again");
    const TwinText fd = multiview_twin("#extension GL_EXT_frag_depth : enable\nvoid main() { gl_FragColor = vec4(1.0); "
                                       "gl_FragDepthEXT = 0.5; }\n", false);
    check(twin_pack_depth(fd.text).empty(), "a twin writing its own depth (gl_FragDepthEXT): no digits (its depth is not the "
          "window's)", fd.text);
    check(twin_pack_depth("void main() { gl_FragColor = vec4(1.0); }\n").empty(), "a text that is no twin: no digits");
    const TwinText vt = multiview_twin(injected_vertex("attribute vec3 p; void main() { gl_Position = vec4(p, 1.0); }\n"), true);
    check(vt.why.empty() && twin_pack_depth(vt.text).empty(), "a vertex twin: no digits", vt.text);
}

std::string read_shader(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string raw = ss.str();
    const auto printable = [](const std::string& s) {
        size_t k = 0, m = std::min<size_t>(64, s.size());
        for (size_t i = 0; i < m; i++) {
            const unsigned char b = static_cast<unsigned char>(s[i]);
            k += (b >= 32 && b < 127) || b == 9 || b == 10 || b == 13;
        }
        return m == 0 || k >= m * 0.9;
    };
    if (!printable(raw)) {
        std::string d = raw;
        for (char& c : d) c = static_cast<char>(c ^ 0xAB);
        if (printable(d)) raw = d;
    }
    for (char& c : raw) {  // (the game's comments hold bytes the reference compiler refuses)
        if (static_cast<unsigned char>(c) >= 128) c = ' ';
    }
    return raw;
}

const char* stage_of(const std::string& name) {
    std::string low = name;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (std::regex_search(low, std::regex(R"((_fp|fp|_fs|fs|frag|_ps|ps)\.glsl$)")) || has(low, "fs_")) return "frag";
    if (std::regex_search(low, std::regex(R"((_vp|vp|_vs|vs|vert)\.glsl$)")) || has(low, "vs_")) return "vert";
    return nullptr;
}

void write(const std::filesystem::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}

int main(int argc, char** argv) {
    own_cases();
    std::printf("mv_twin_test: its own cases: %d of %d hold\n", cases - bad, cases);
    if (argc >= 3) {
        const std::filesystem::path in = argv[1], out = argv[2];
        std::filesystem::create_directories(out);
        int made = 0, none = 0, packed = 0;
        for (const auto& e : std::filesystem::directory_iterator(in)) {
            if (e.path().extension() != ".glsl") continue;
            const std::string name = e.path().filename().string(), stem = e.path().stem().string();
            const char* stage = stage_of(name);
            if (stage == nullptr) continue;
            const bool vertex = std::string(stage) == "vert";
            const std::string src = read_shader(e.path());
            const std::string inj = vertex ? injected_vertex(src) : sun_filter(src);  // 1.0.0 (shad74): as gl_layer.cpp
            if (!vertex && inj != src) {  // the city's, the sun's shadows on it: with them compiled in, and its twins
                const std::string on = "#define Shader_Shadowed 1\n";
                write(out / (stem + "_sun.orig." + stage), "#version 100\n" + on + src);
                write(out / (stem + "_sun.inj." + stage), "#version 100\n" + on + inj);
                const TwinText sun = multiview_twin(on + inj, false);
                write(out / (stem + "_sun.twin." + stage), sun.text);
                write(out / (stem + "_sun.twinz." + stage), twin_pack_depth(sun.text));
                std::printf("SUN %s\n", name.c_str());
            }
            write(out / (stem + ".orig." + stage), "#version 100\n" + src);
            write(out / (stem + ".inj." + stage), "#version 100\n" + inj);
            const TwinText t = multiview_twin(inj, vertex);
            if (t.text.empty()) {
                none++;
                std::printf("NOTWIN %s: %s\n", name.c_str(), t.why.c_str());
                continue;
            }
            made++;
            write(out / (stem + ".twin." + stage), t.text);
            if (!vertex) {  // 0.6.11 (p68, kMvPacked): the twin with its depth's digits too, compiled as well
                const std::string z = twin_pack_depth(t.text);
                if (!z.empty()) {
                    packed++;
                    write(out / (stem + ".twinz." + stage), z);
                }
            }
        }
        std::printf("mv_twin_test: %d twins made, %d not; %d fragment twins carrying their depth as a colour\n", made, none,
                    packed);
    }
    return bad ? 1 : 0;
}
