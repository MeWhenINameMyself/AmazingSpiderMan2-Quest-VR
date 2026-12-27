// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 72, gl/night_city.h): the city by night, the game's own city shader (lightmap_vp / lightmap_fp, read from the game's
// files) on a real GLES 3 driver (ANGLE), and gl/gl_layer.cpp with tests/gl_stereo_test.cpp's fake game round it:
//  1. "text": every way the game builds that shader compiles with the night in it; with its uniform 0 the picture is the
//     game's to the bit; the share of the rooms lit is the one asked for; a room is lit whole or not at all; one that is lit stays
//     lit when more are; nothing but glass shines; the sunlit half comes down to the shade's light;
//  2. "frames": through the layer, in two passes and with both eyes at once: each eye's picture is the one a plain driver
//     draws with the values set by hand; off: the game's.
// Run by tools/test_city_time.py: night_gl_test <text|frames> <folder of the game's shaders> [folder the texts are written to]
#include <GLES3/gl32.h>

#include <fstream>
#include <sstream>
#define main gl_stereo_main
#include "gl_stereo_test.cpp"
#undef main

namespace tvr::glx {
namespace {
int g_failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_failed++;
}
std::string g_vs, g_fs;
std::string read_text(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    std::string t = s.str();
    for (char& c : t) {
        if (static_cast<unsigned char>(c) > 127) c = ' ';  // (the game's comments)
    }
    return t;
}
struct Way {
    const char* name;
    const char* defs;
    bool glass;
};
const Way kWays[] = {
    {"mask", "#define Shader_Toned 1\n#define Shader_LightmapScale 1\n#define USE_CUBEMAP\n#define USE_ALPHA_MAP\n", true},
    {"mask, sun", "#define Shader_Toned 1\n#define Shader_LightmapScale 1\n#define USE_CUBEMAP\n#define USE_ALPHA_MAP\n#define Shader_Shadowed 1\n", true},
    {"mask, shine", "#define Shader_Toned 1\n#define Shader_LightmapScale 1\n#define USE_CUBEMAP\n#define USE_ALPHA_MAP\n#define USE_SPECULAR\n", true},
    {"split alpha", "#define Shader_Toned 1\n#define Shader_LightmapScale 1\n#define USE_CUBEMAP\n#define Shader_SplitAlphaTex 1\n", true},
    {"split alpha, sun", "#define Shader_Toned 1\n#define USE_CUBEMAP\n#define Shader_SplitAlphaTex 1\n#define Shader_Shadowed 1\n", true},
    {"low, mirrors kept", "#define Shader_Device 30\n#define Shader_UseCubeMappingOnLow 1\n#define Shader_Toned 1\n#define USE_CUBEMAP\n#define USE_ALPHA_MAP\n", true},
    {"plain", "#define Shader_Toned 1\n#define Shader_LightmapScale 1\n", false},
    {"plain, sun", "#define Shader_Toned 1\n#define Shader_LightmapScale 1\n#define Shader_Shadowed 1\n", false},
    {"leaves", "#define Shader_Toned 1\n#define USE_ALPHATEST\n", false},
    {"layers", "#define Shader_Toned 1\n#define USE_LAYERED_VC\n", false},
    {"bias", "#define Shader_Toned 1\n#define Shader_UseTexBias 1\n#define USE_CUBEMAP\n#define USE_ALPHA_MAP\n", true},
    {"no tones", "#define USE_CUBEMAP\n#define USE_ALPHA_MAP\n", true},
    {"water", "#define Shader_Toned 1\n#define USE_WATER_FX\n#define USE_CUBEMAP\n", false},
    {"water, low", "#define Shader_Device 30\n#define Shader_Toned 1\n#define USE_WATER_FX\n#define USE_CUBEMAP\n", false},
};
GLuint built(const std::string& vs, const std::string& fs, std::string& log) {
    const GLuint p = ::glCreateProgram();
    const std::string* t[2] = {&vs, &fs};
    char buf[2048];
    for (int i = 0; i < 2; i++) {
        const GLuint s = ::glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        const char* c = t[i]->c_str();
        ::glShaderSource(s, 1, &c, nullptr);
        ::glCompileShader(s);
        GLint ok = 0;
        ::glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) ::glGetShaderInfoLog(s, sizeof buf, nullptr, buf), log += buf;
        ::glAttachShader(p, s);
    }
    const char* const names[5] = {"position", "normal", "texcoord0", "texcoord1", "color0"};
    for (GLuint i = 0; i < 5; i++) ::glBindAttribLocation(p, i, names[i]);
    ::glLinkProgram(p);
    GLint ok = 0;
    ::glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) ::glGetProgramInfoLog(p, sizeof buf, nullptr, buf), log += buf;
    return ok ? p : 0;
}

// A house's front: kAcross x kUp rooms of 4 m x 3.5 m, each a tile with one window; the left half in the painted sun.
constexpr int kAcross = 20, kUp = 16, kPx = 16, kFrontW = kAcross * kPx, kFrontH = kUp * kPx;
constexpr float kX = 400, kZ = 350;
struct Vert {
    float p[3], n[3], uv[2], lm[2], c[4];
};
std::vector<Vert> front(float at = 1230.0f, float deep = 5000.0f) {
    std::vector<Vert> v;
    const float w = kAcross * kX, h = kUp * kZ;
    for (int i : {0, 1, 2, 0, 2, 3}) {
        const float x = i == 1 || i == 2 ? 1.0f : 0.0f, y = i >= 2 ? 1.0f : 0.0f;
        v.push_back({{at + x * w, deep, y * h}, {0, -1, 0}, {x * kAcross, y * kUp}, {x, y}, {1, 0, 0, 1}});
    }
    return v;
}
bool glass_at(int x, int y) {  // the window in its tile
    const int u = x % kPx, v = y % kPx;
    return u >= 4 && u < 12 && v >= 4 && v < 12;
}
GLuint image_of(int w, int h, const std::vector<std::uint8_t>& px, GLint wrap) {
    GLuint t = 0;
    ::glGenTextures(1, &t);
    ::glBindTexture(GL_TEXTURE_2D, t);
    ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) ::glTexParameteri(GL_TEXTURE_2D, e, GL_NEAREST);
    for (GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) ::glTexParameteri(GL_TEXTURE_2D, e, wrap);
    return t;
}
// diffuse, mask, light map, alpha, sky cube
struct Pictures {
    GLuint diff, mask, light, alpha, sky, paint;
    Pictures() {
        std::vector<std::uint8_t> d, m, a, s;
        for (int y = 0; y < kPx; y++) {
            for (int x = 0; x < kPx; x++) {
                const bool g = glass_at(x, y);
                for (int k = 0; k < 4; k++) {
                    d.push_back(g ? std::array<std::uint8_t, 4>{26, 36, 44, 90}[static_cast<size_t>(k)] : std::array<std::uint8_t, 4>{150, 140, 130, 255}[static_cast<size_t>(k)]);
                    m.push_back(k == 3 ? 255 : g ? 0 : 230);
                    a.push_back(k == 3 ? 255 : g ? 90 : 255);
                    s.push_back(k == 3 ? 255 : g ? std::array<std::uint8_t, 3>{70, 90, 120}[static_cast<size_t>(k)] : 140);
                }
            }
        }
        diff = image_of(kPx, kPx, d, GL_REPEAT), mask = image_of(kPx, kPx, m, GL_REPEAT), alpha = image_of(kPx, kPx, a, GL_REPEAT);
        paint = image_of(kPx, kPx, s, GL_REPEAT);
        light = image_of(2, 1, {255, 250, 240, 255, 110, 120, 140, 255}, GL_CLAMP_TO_EDGE);
        ::glGenTextures(1, &sky);
        ::glBindTexture(GL_TEXTURE_CUBE_MAP, sky);
        const std::uint8_t c[4] = {30, 40, 60, 255};
        for (GLenum f = 0; f < 6; f++) ::glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, c);
        ::glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    }
};
Mat4 straight_on(float at = 1230.0f) {  // the front fills the picture
    Mat4 m{};
    m.at(0, 0) = 2 / (kAcross * kX), m.at(0, 3) = -1 - at * m.at(0, 0);
    m.at(1, 2) = 2 / (kUp * kZ), m.at(1, 3) = -1;
    m.at(2, 1) = 0, m.at(3, 3) = 1;
    return m;
}
// Every uniform of the city's shader a program has, by calls `gl` makes.
template <class F>
void city_uniforms(GLuint p, F&& f3, const Pictures& t, bool far_sheet = false) {
    const Mat4 one = Mat4::identity();
    ::glUseProgram(p);
    const auto at = [p](const char* n) { return ::glGetUniformLocation(p, n); };
    for (const char* n : {"world", "worldit", "viewt", "global_LiSPMatrix"}) ::glUniformMatrix4fv(at(n), 1, GL_FALSE, one.m);
    f3(at("EyePos"), 5000.0f, -3000.0f, 1700.0f);
    f3(at("LightDir"), 0.4f, -0.6f, 0.7f);
    ::glUniform1f(at("global_Fog_Start"), 100000.0f), ::glUniform1f(at("global_Fog_End"), 200000.0f);
    f3(at("global_ToneGain_Near"), 0.30f, 0.36f, 0.55f), f3(at("global_ToneOffset_Near"), 0.01f, 0.01f, 0.01f);  // (the hour is a dark one)
    f3(at("global_ToneGain_Far"), 0.03f, 0.05f, 0.06f), f3(at("global_ToneOffset_Far"), 0.47f, 0.62f, 0.72f);
    ::glUniform1f(at("global_LightmapIntensity"), 1.5f);
    ::glUniform1f(at("global_ShadowIntensity"), 0.6f), f3(at("global_ShadowColor"), 0.4f, 0.5f, 0.6f);
    ::glUniform1f(at("global_LightmapSpecularLevel"), 90.0f), ::glUniform1f(at("global_LightmapSpecularIntensity"), 1.0f);
    f3(at("global_LightmapSpecularColor"), 1, 1, 1), f3(at("WaterColorGain"), 1, 1.5f, 1.5f), f3(at("WaterColorOffset"), 0.05f, 0.05f, 0.1f);
    ::glUniform1f(at("ReflDistortFactor"), 10.0f), ::glUniform1f(at("Time"), 1.0f), ::glUniform2f(at("UVTile"), 1, 1);
    const struct {
        const char* name;
        GLenum target;
        GLuint tex;
    } pics[] = {{"DiffuseMapSampler", GL_TEXTURE_2D, far_sheet ? t.paint : t.diff}, {"AlphaMapSampler", GL_TEXTURE_2D, t.mask}, {"LightMapSampler", GL_TEXTURE_2D, t.light},
                {"DiffuseMapSampler_alpha", GL_TEXTURE_2D, t.alpha}, {"EnvMapSampler", GL_TEXTURE_CUBE_MAP, t.sky}, {"LightMapSampler_alpha", GL_TEXTURE_2D, t.light},
                {"DiffuseMapSampler1", GL_TEXTURE_2D, t.diff}, {"DiffuseMapSampler2", GL_TEXTURE_2D, t.mask}, {"NormalMapSampler", GL_TEXTURE_2D, t.diff},
                {"global_ShadowMapSampler", GL_TEXTURE_2D, t.mask}};
    int unit = 0;
    for (const auto& s : pics) {
        if (at(s.name) < 0) continue;
        ::glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
        ::glBindTexture(s.target, s.tex);
        ::glUniform1i(at(s.name), unit++);
    }
}
void plain_f3(GLint l, float x, float y, float z) { ::glUniform3f(l, x, y, z); }

using Pixels = std::vector<std::uint8_t>;
Pixels drawn(GLuint p, const Pictures& t, const std::vector<Vert>& v, const Mat4& vp, const float* night, bool far_sheet = false) {
    city_uniforms(p, plain_f3, t, far_sheet);
    ::glUniformMatrix4fv(::glGetUniformLocation(p, "viewprojection"), 1, GL_FALSE, vp.m);
    if (night != nullptr) ::glUniform4fv(::glGetUniformLocation(p, "vr_night"), 1, night);
    ::glBindBuffer(GL_ARRAY_BUFFER, 0);
    const int size[5] = {3, 3, 2, 2, 4}, off[5] = {0, 3, 6, 8, 10};
    for (GLuint i = 0; i < 5; i++) {
        ::glEnableVertexAttribArray(i);
        ::glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, sizeof(Vert), reinterpret_cast<const float*>(v.data()) + off[i]);
    }
    ::glViewport(0, 0, kFrontW, kFrontH);
    ::glClearColor(0, 0, 0, 1);
    ::glClear(GL_COLOR_BUFFER_BIT);
    ::glDisable(GL_DEPTH_TEST), ::glDisable(GL_CULL_FACE), ::glDisable(GL_BLEND);
    ::glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size()));
    for (GLuint i = 0; i < 5; i++) ::glDisableVertexAttribArray(i);
    Pixels px(static_cast<size_t>(kFrontW * kFrontH) * 4);
    ::glReadPixels(0, 0, kFrontW, kFrontH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    return px;
}
int most(const Pixels& a, const Pixels& b, bool glass, int only_half = -1) {  // the biggest difference on glass / off it
    int m = 0;
    for (int y = 0; y < kFrontH; y++) {
        for (int x = 0; x < kFrontW; x++) {
            if (glass_at(x, y) != glass || (only_half >= 0 && (x * 2 < kFrontW) != (only_half == 0))) continue;
            for (int k = 0; k < 3; k++) {
                const auto i = static_cast<size_t>((y * kFrontW + x) * 4 + k);
                m = std::max(m, std::abs(int(a[i]) - int(b[i])));
            }
        }
    }
    return m;
}
// Which rooms shine against `dark`; `cut` counts those lit in a part only.
std::vector<bool> rooms_lit(const Pixels& a, const Pixels& dark, int& cut) {
    std::vector<bool> on;
    cut = 0;
    for (int r = 0; r < kUp; r++) {
        for (int c = 0; c < kAcross; c++) {
            int lit = 0, all = 0;
            for (int y = 4; y < 12; y++) {
                for (int x = 4; x < 12; x++) {
                    const auto i = static_cast<size_t>(((r * kPx + y) * kFrontW + c * kPx + x) * 4);
                    all++, lit += int(a[i]) - int(dark[i]) > 12;
                }
            }
            on.push_back(lit * 2 > all);
            cut += lit != 0 && lit != all;
        }
    }
    return on;
}
void write_text(const std::string& dir, const std::string& name, const std::string& t) {
    if (!dir.empty()) std::ofstream(dir + "/" + name, std::ios::binary) << t;
}

void texts(const std::string& dir) {
    Run run;
    if (!run.open()) return check(false, "no context");
    const Pictures t;
    GLuint fb = 0, color = 0;
    ::glGenTextures(1, &color);
    ::glBindTexture(GL_TEXTURE_2D, color);
    ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kFrontW, kFrontH);
    ::glGenFramebuffers(1, &fb);
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
    ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    check(night::night_vertex(g_vs) != g_vs && night::night_fragment(g_fs) != g_fs, "the night finds its places in the game's city shader");
    check(night::night_vertex(night::night_vertex(g_vs)) == night::night_vertex(g_vs) && night::night_fragment(night::night_fragment(g_fs)) == night::night_fragment(g_fs),
          "once in it, it is not put in again");
    std::string other = g_fs;
    other.replace(other.find("lm.rgb *= shadowColor;"), 6, "lm.xyz");
    check(night::night_fragment(other) == other && night::night_fragment("void main() {}") == "void main() {}" && night::night_vertex("void main() {}") == "void main() {}",
          "another text stays as it is");
    const std::vector<Vert> v = front();
    const Mat4 vp = straight_on();
    int k = 0;
    for (const Way& w : kWays) {
        const std::string name = w.name, defs = w.defs;
        std::string log;
        const std::string nv = inject(night::night_vertex(defs + g_vs)), nf = night::night_fragment(sun_filter(inject_fragment(defs + g_fs)));
        const std::string file = "night_" + std::to_string(k++);
        write_text(dir, file + ".vert", nv), write_text(dir, file + ".frag", nf);
        const TwinText tv = multiview_twin(nv, true), tf = multiview_twin(nf, false);
        write_text(dir, file + "_mv.vert", tv.text), write_text(dir, file + "_mv.frag", tf.text);
        const GLuint own = built(defs + g_vs, sun_filter(defs + g_fs), log), ours = built(night::night_vertex(defs + g_vs), nf, log), whole = built(nv, nf, log);
        if (own == 0 || ours == 0 || whole == 0 || tv.text.empty() || tf.text.empty()) {
            check(false, name + ": does not build: " + log + tv.why + tf.why);
            continue;
        }
        const float off[4] = {0, 0, 0, 0}, dusk[4] = {0.15f, 0, 0.85f, 0}, some[4] = {0.4f, 0, 0.85f, 0}, sun_out[4] = {0, 1, 0, 0};
        const Pixels game = drawn(own, t, v, vp, nullptr), none = drawn(ours, t, v, vp, off);
        const bool water = defs.find("WATER") != std::string::npos;
        check(game == none, name + ": with nothing asked for the picture is the game's to the bit");
        const Pixels a = drawn(ours, t, v, vp, dusk), b = drawn(ours, t, v, vp, some);
        int cut_a = 0, cut_b = 0;
        const std::vector<bool> la = rooms_lit(a, game, cut_a), lb = rooms_lit(b, game, cut_b);
        long na = 0, nb = 0, gone = 0;
        for (size_t i = 0; i < la.size(); i++) na += la[i], nb += lb[i], gone += la[i] && !lb[i];
        if (w.glass) {
            // (of the masked fronts a room is a tile; the street's sheet has a light to a shop)
            const bool tiles = defs.find("USE_ALPHA_MAP") != std::string::npos;
            const double sa = double(na) / double(la.size()), sb = double(nb) / double(lb.size());
            check(!tiles || (sa > 0.08 && sa < 0.23 && sb > 0.30 && sb < 0.50), name + ": the share of the rooms lit is the one asked for (" + std::to_string(sa) + ", " + std::to_string(sb) + ")");
            check(nb > 0 && gone == 0, name + ": who has the light on keeps it when others come home (" + std::to_string(gone) + " do not)");
            check(!tiles || (cut_a <= 6 && cut_b <= 12), name + ": a room is lit whole (" + std::to_string(cut_a) + " and " + std::to_string(cut_b) + " are not)");
        } else {
            check(a == game && b == game, name + ": no glass, no light");
        }
        check(most(b, game, false) == 0, name + ": the wall round the windows does not shine");
        const Pixels s = drawn(ours, t, v, vp, sun_out);
        if (water) {
            check(s == game, name + ": untouched");
        } else {
            long bright = 0, brighter = 0;
            for (size_t i = 0; i < s.size(); i++) bright += game[i] > s[i], brighter += s[i] > game[i] + 1;
            const bool sun = defs.find("Shader_Shadowed") != std::string::npos;
            check(bright > 0 && (sun || brighter == 0), name + ": without the sun its half of the wall is darker, nothing brighter");
            // (light 1.5 and 0.65 before: at most 0.75, 0.84, 1.0 after; the shade under that cap stays as it is)
            if (!sun && defs.find("LightmapScale") != std::string::npos) check(most(s, game, false, 1) <= 1, name + ": the shade stays as the game painted it");
        }
        // the far city's sheet: its painted windows are the bluish ones
        if (!w.glass && !water && defs.find("LAYERED") == std::string::npos) {
            const float far_on[4] = {0.5f, 0, 0.85f, 1};
            const Pixels day = drawn(ours, t, v, vp, off, true), night = drawn(ours, t, v, vp, far_on, true);
            check(most(night, day, true) > 40 && most(night, day, false) == 0, name + ": the far city's painted windows shine, its walls do not");
        }
        ::glDeleteProgram(own), ::glDeleteProgram(ours), ::glDeleteProgram(whole);
    }
    // the next house with the same pictures, and the other side of the street: not the same rooms
    std::string log;
    const std::string defs = kWays[0].defs;
    const GLuint p = built(night::night_vertex(defs + g_vs), night::night_fragment(defs + g_fs), log);
    const float off[4] = {0, 0, 0, 0}, some[4] = {0.4f, 0, 0.85f, 0};
    int cut = 0;
    const std::vector<Vert> next = front(1230.0f + 9000.0f), across = front(1230.0f, 7100.0f);
    const std::vector<bool> l0 = rooms_lit(drawn(p, t, v, vp, some), drawn(p, t, v, vp, off), cut),
                            l1 = rooms_lit(drawn(p, t, next, straight_on(1230.0f + 9000.0f), some), drawn(p, t, next, straight_on(1230.0f + 9000.0f), off), cut),
                            l2 = rooms_lit(drawn(p, t, across, vp, some), drawn(p, t, across, vp, off), cut);
    long d1 = 0, d2 = 0;
    for (size_t i = 0; i < l0.size(); i++) d1 += l0[i] != l1[i], d2 += l0[i] != l2[i];
    check(d1 > 90 && d2 > 90, "the next house and the one across the street have others lit (" + std::to_string(d1) + ", " + std::to_string(d2) + " of 320 differ)");
    check(::glGetError() == GL_NO_ERROR, "no GL error");
}

// Through the layer: the rooms, the sun, and the far sheet's texture, frame by frame.
struct Ask {
    float rooms, no_sun;
    bool sheet;
};
constexpr Ask kAsk[] = {{0, 0, false}, {0.4f, 0, false}, {0.4f, 1, false}, {0.4f, 1, true}, {0, 1, false}, {0, 0, false}, {0, 0, true}, {0.2f, 0.5f, true}};
struct NightCase : Case {
    Prog front_p, sheet_p;
    std::vector<Vert> v;
    std::vector<GLushort> idx;
    GLuint pics[6] = {}, vb = 0, ib = 0;
    NightCase() { frames = static_cast<int>(std::size(kAsk)); }
    static std::string vs(Game& g, const char* defs) { return g.layer ? defs + g_vs : night::night_vertex(defs + g_vs); }
    static std::string fs(Game& g, const char* defs) { return g.layer ? defs + g_fs : night::night_fragment(sun_filter(defs + g_fs)); }
    void init(Game& g) override {
        front_p = g.program(vs(g, kWays[0].defs), fs(g, kWays[0].defs));
        sheet_p = g.program(vs(g, kWays[6].defs), fs(g, kWays[6].defs));
        const Color c[5] = {{26, 36, 44}, {0, 0, 0}, {200, 190, 180}, {70, 90, 120}, {120, 120, 120}};
        for (int i = 0; i < 5; i++) {
            pics[i] = g.texture(4, 4, c[i]);
            g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
        v = front();
        for (Vert& x : v) {  // (before the harness's camera)
            x.p[0] = (x.p[0] - 1230.0f) / 8000.0f * 16.0f - 8.0f, x.p[1] = -6.0f, x.p[2] = x.p[2] / 5600.0f * 10.0f - 5.0f;
            std::swap(x.p[1], x.p[2]);
            x.n[0] = 1, x.n[1] = x.n[2] = 0;  // (a wall for the shader: its normal level)
        }
        for (GLushort i = 0; i < 6; i++) idx.push_back(i);
        vb = g.buffer(GL_ARRAY_BUFFER, v.data(), v.size() * sizeof(Vert));
        ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
        for (const Prog* p : {&front_p, &sheet_p}) {
            g.use(*p);
            const auto at = [&](const char* n) { return g.gl.glGetUniformLocation(p->name, n); };
            const auto three = [&g](GLint l, float x, float y, float z) {
                const float v3[3] = {x, y, z};
                g.layer ? h_glUniform3fv(l, 1, v3) : ::glUniform3fv(l, 1, v3);
            };
            for (const char* n : {"world", "worldit", "viewt"}) g.matrix(at(n), Mat4::identity());
            three(at("EyePos"), 0, 0, 3);
            g.gl.glUniform1f(at("global_Fog_Start"), 100.0f), g.gl.glUniform1f(at("global_Fog_End"), 200.0f);
            three(at("global_ToneGain_Near"), 0.3f, 0.35f, 0.5f), three(at("global_ToneOffset_Near"), 0.01f, 0.01f, 0.01f);
            three(at("global_ToneGain_Far"), 0.1f, 0.1f, 0.1f), three(at("global_ToneOffset_Far"), 0, 0, 0);
            g.gl.glUniform1f(at("global_LightmapIntensity"), 1.5f);
            g.gl.glUniform1i(at("DiffuseMapSampler"), 1), g.gl.glUniform1i(at("LightMapSampler"), 2), g.gl.glUniform1i(at("AlphaMapSampler"), 3);
            g.gl.glUniform1i(at("EnvMapSampler"), 4);
        }
    }
    void before(Game&, Mat4*) override {
        const Ask a = kAsk[at_frame];
        set_night(a.rooms, a.no_sun, a.rooms > 0 ? night::kRoomLight : 0);
    }
    int at_frame = 0;
    void frame(Game& g) override {
        const Ask a = kAsk[g.frame];
        g.begin_scene();
        g_night.forget(pics[3]);
        if (g.layer && a.sheet) g_night.skyline[2] = pics[3];
        for (const Prog* p : {&front_p, &sheet_p}) {
            const bool sheet = p == &sheet_p;
            g.use(*p);
            const GLint vp = g.gl.glGetUniformLocation(p->name, "viewprojection");
            g.matrix(vp, (g.layer ? Mat4::identity() : g.corr) * g.view_projection() * move(sheet ? 2.0f : 0.0f, sheet ? 3.0f : 0.0f, sheet ? 1.0f : 0.0f));
            if (!g.layer) {
                const bool far_one = sheet && a.sheet && a.rooms > 0;
                g.gl.glUniform4f(g.gl.glGetUniformLocation(p->name, "vr_night"), a.rooms, a.no_sun, a.rooms > 0 ? night::kRoomLight : 0, far_one ? 1.0f : 0.0f);
            }
            for (int i = 0; i < 3; i++) {
                g.gl.glActiveTexture(GL_TEXTURE1 + static_cast<GLenum>(i));
                g.gl.glBindTexture(GL_TEXTURE_2D, pics[i == 0 ? (sheet ? 3 : 0) : i == 1 ? 2 : 1]);
            }
            g.gl.glActiveTexture(GL_TEXTURE0);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            const char* const names[4] = {"position", "normal", "texcoord0", "texcoord1"};
            const int size[4] = {3, 3, 2, 2}, off[4] = {0, 12, 24, 32};
            GLint loc[4];
            for (int i = 0; i < 4; i++) {
                loc[i] = ::glGetAttribLocation(p->name, names[i]);
                if (loc[i] < 0) continue;
                g.gl.glEnableVertexAttribArray(static_cast<GLuint>(loc[i]));
                g.gl.glVertexAttribPointer(static_cast<GLuint>(loc[i]), size[i], GL_FLOAT, GL_FALSE, sizeof(Vert), at_byte(static_cast<size_t>(off[i])));
            }
            g.gl.glDisable(GL_CULL_FACE);
            g.triangles(6);
            for (int i = 0; i < 4; i++) {
                if (loc[i] > 2) g.gl.glDisableVertexAttribArray(static_cast<GLuint>(loc[i]));
            }
            g.arrays();
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0), g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
        at_frame = (g.frame + 1) % frames;
        g.use(g.scene);
        g.end_scene();
    }
};
int frames_test() {
    if (!open_display(false)) return 2;
    {
        Run run;
        if (!run.open()) return 2;
        install(LoadedLib{});
    }
    const Entry e{"night", nullptr, false, nullptr, kAllowed};
    g_mv_on = false;
    check(run_case(e, "night_two_passes", [] { return std::unique_ptr<Case>(std::make_unique<NightCase>()); }), "each eye's own pass: rooms, sun and the far sheet as asked for");
    std::string text;
    const MvCheck m{"night_both_eyes_at_once", [] { return std::unique_ptr<Case>(std::make_unique<NightCase>()); }, "", 0, false, "s1111111", "two layers", false, ""};
    const bool ok = mv_check(m, text);
    check(ok, "both eyes at once: rooms, sun and the far sheet as asked for (" + text + ")");
    return g_failed != 0;
}
}  // namespace
}  // namespace tvr::glx

#ifndef NIGHT_PICTURES
int main(int argc, char** argv) {
    using namespace tvr::glx;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) return 2;
    g_vs = read_text(std::string(argv[2]) + "/lightmap_vp.glsl"), g_fs = read_text(std::string(argv[2]) + "/lightmap_fp.glsl");
    if (g_vs.empty() || g_fs.empty()) return 3;
    if (std::string(argv[1]) == "frames") return frames_test();
    if (!open_display(false)) return 2;
    texts(argc > 3 ? argv[3] : "");
    return g_failed != 0;
}
#endif
