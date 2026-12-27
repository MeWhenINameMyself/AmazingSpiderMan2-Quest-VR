// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 87, gl/web_paint.h): the game's own webs in his colour, the game's own shader of its see-through sheets (textured_vp /
// textured_fp, read from the game's files) on a real GLES 3 driver (ANGLE), and gl/gl_layer.cpp with tests/gl_stereo_test.cpp's
// fake game round it:
//  1. "rules": which draws are webs: each of the game's (its picture, colour and corners as measured in its meshes), and each
//     thing that shares a picture with one;
//  2. "text": every way the game builds that shader compiles with the paint in it; with its uniform 0 the picture is the game's to
//     the bit; on, the web has his colour and its own shape (the same see-through); only the piece that is web;
//  3. "frames": through the layer, in two passes and with both eyes at once: each eye's picture is the one a plain driver
//     draws with the values set by hand; off: the game's, and nothing sent.
// Run by tools/test_web_paint.py: web_gl_test <rules|text|frames> <folder of the game's shaders> [folder the texts are written to]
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
};
const Way kWays[] = {
    {"mesh", "#define USE_PCOLOR\n#define USE_UV_TILE_OFFSET\n#define Shader_Toned 1\n"},
    {"mesh, split alpha", "#define USE_PCOLOR\n#define USE_UV_TILE_OFFSET\n#define Shader_Toned 1\n#define Shader_SplitAlphaTex 1\n"},
    {"mesh, no tones", "#define USE_PCOLOR\n#define USE_UV_TILE_OFFSET\n#define DISABLE_TONE\n"},
    {"plain mesh", "#define USE_PCOLOR\n#define Shader_Toned 1\n"},
    {"rings", "#define USE_PCOLOR\n#define USE_UV_TILE_OFFSET\n#define DISABLE_TONE\n#define USE_FX0\n"},
    {"particle", "#define USE_VCOLOR\n#define Shader_Toned 1\n"},
    {"particle, no tones", "#define USE_VCOLOR\n#define DISABLE_TONE\n"},
    {"see-through object", "#define USE_PCOLOR\n#define USE_OBJECT_ALPHA\n#define Shader_Toned 1\n"},
    {"cut out", "#define USE_ALPHA_TEST\n#define Shader_Toned 1\n"},
    {"bias", "#define USE_PCOLOR\n#define Shader_UseTexBias 1\n#define Shader_Toned 1\n"},
    {"whole", "#define NO_ALPHA\n#define Shader_Toned 1\n"},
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


void rules() {
    using namespace webs;
    const Paint venom{true, 0x101014, 1, 0, false};
    const auto at = [](Kind k, int count, std::array<float, 3> c, float much, Paint p) {
        for (float& x : c) x *= much;
        return piece(k, count, c.data(), p);
    };
    const std::array<float, 3> white{1, 1, 1}, red{1, 0, 0};
    Paint symbiote = venom, scarlet = venom, flew = venom;
    symbiote.suit = kSymbiote, scarlet.suit = kScarlet, flew.flew = true;
    // his own webs
    check(at(kStrands, 300, white, 1, venom) == 1, "a strand is painted whole");
    check(at(kStrands, 726, {0.035f, 0.0f, 0.176f}, 1, venom) == 1, "... the Symbiote suit's dark spray too");
    check(at(kShot, 6, white, 1, venom) == 1, "the shot of a fight (one sheet) is painted");
    check(at(kShot, 300, white, 1, venom) == 3, "... the Symbiote's and the Scarlet's strands by their place");
    check(at(kBubble, 216, red, 2, venom) == 4 && at(kBubble, 216, white, 1, venom) == 4, "an enemy wrapped up, but never the speech bubble's corner");
    check(at(kBubble, 300, white, 0.2f, symbiote) == 4, "the Symbiote suit's web on the ground");
    check(at(kInk, 900, white, 0.5f, symbiote) == 5 && at(kInk, 216, red, 2, scarlet) == 5, "the Symbiote's and the Scarlet's web balls and wraps");
    check(at(kRed, 6, {0.69f, 0, 0}, 2, scarlet) == 1, "the Scarlet suit's shot");
    check(at(kIron, 6, white, 1, venom) == 1, "the Iron suit's shot");
    check(at(kWhole, 960, white, 1.5f, venom) == 1 && at(kUpper, 240, white, 1, venom) == 2 && at(kTile, 900, {0, 0, 0}, 1, venom) == 6 &&
              at(kRainbow, 216, white, 1, venom) == 7 && at(kStrip, 300, white, 1, venom) == 8, "the other suits' balls, twists and wraps");
    check(at(kPuff, 60, white, 1, flew) == 1, "the puff of a web that just flew");
    // everything else
    check(at(kStrands, 300, {0.02f, 0.035f, 0.094f}, 1, venom) == 0 && at(kStrands, 300, {0.047f, 0.063f, 0.102f}, 1, venom) == 0, "Venom's own blast stays");
    check(at(kShot, 12, white, 1, venom) == 3, "a bullet's trail (two sheets, right of 0.55) stays");
    check(at(kBubble, 300, white, 0.2f, venom) == 0, "Venom's own web round him stays");
    check(at(kInk, 300, white, 1, venom) == 0 && at(kInk, 6, red, 1, venom) == 0, "a knife's light, a laser, Venom's slime stay");
    check(at(kRed, 6, {0.071f, 0.004f, 0}, 1, venom) == 0 && at(kRed, 12, {0.259f, 0.004f, 0}, 1.2f, venom) == 0 && at(kRed, 6, white, 1, venom) == 0, "Kraven's blade stays");
    check(at(kIron, 6, white, 1.2f, venom) == 0 && at(kIron, 6, {1, 0.396f, 0.275f}, 2, venom) == 0, "Kraven's sword stays");
    check(at(kPuff, 60, white, 1, venom) == 0, "a bullet that hits him stays");
    check(at(kNone, 6, white, 1, flew) == 0, "any other picture stays");
    check(picture(0xf66bcf8c7d2d6b5aull) == kStrands && picture(1) == kNone, "pictures by their numbers");
    check(may_be(256, 256, 32768) && may_be(1024, 1024, 524288) && !may_be(2048, 2048, 2097152) && !may_be(512, 512, 262144) && !may_be(512, 256, 65536), "only pictures of those sizes are looked at");
}

constexpr int kSide = 200;
struct Pix {
    std::vector<std::uint8_t> v = std::vector<std::uint8_t>(kSide * kSide * 4);
    const std::uint8_t* at(int x, int y) const { return &v[static_cast<size_t>(y * kSide + x) * 4]; }
};
GLuint sheet_of(bool alpha) {  // a sheet of strands: see-through between them, light and dark along them
    std::vector<std::uint8_t> px;
    for (int y = 0; y < kSide; y++) {
        for (int x = 0; x < kSide; x++) {
            const int a = x % 10 < 6 ? 255 - 20 * std::abs(x % 10 - 3) : 0;
            const int c = 120 + y % 100;
            for (int k = 0; k < 3; k++) px.push_back(static_cast<std::uint8_t>(alpha ? a : c));
            px.push_back(static_cast<std::uint8_t>(alpha ? 255 : a));
        }
    }
    GLuint t = 0;
    ::glGenTextures(1, &t);
    ::glBindTexture(GL_TEXTURE_2D, t);
    ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kSide, kSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) ::glTexParameteri(GL_TEXTURE_2D, e, GL_NEAREST);
    for (GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) ::glTexParameteri(GL_TEXTURE_2D, e, GL_REPEAT);
    return t;
}
Pix drawn(GLuint p, GLuint sheet, GLuint alpha, const float* web, float v0) {
    static GLuint fb = 0, rt = 0;
    if (fb == 0) {
        ::glGenTextures(1, &rt), ::glBindTexture(GL_TEXTURE_2D, rt);
        ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kSide, kSide);
        ::glGenFramebuffers(1, &fb), ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
        ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt, 0);
    }
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
    ::glViewport(0, 0, kSide, kSide), ::glDisable(GL_BLEND), ::glDisable(GL_CULL_FACE), ::glDisable(GL_DEPTH_TEST), ::glDisable(GL_SCISSOR_TEST);
    ::glClearColor(0, 0, 0, 0), ::glClear(GL_COLOR_BUFFER_BIT);
    ::glUseProgram(p);
    const auto at = [p](const char* n) { return ::glGetUniformLocation(p, n); };
    const Mat4 one = Mat4::identity();
    for (const char* n : {"world", "worldit", "viewprojection", "wvp"}) ::glUniformMatrix4fv(at(n), 1, GL_FALSE, one.m);
    ::glUniform1f(at("global_Fog_Start"), 100), ::glUniform1f(at("global_Fog_End"), 200);
    ::glUniform3f(at("global_ToneGain_Near"), 0.5f, 0.5f, 0.5f), ::glUniform3f(at("global_ToneOffset_Near"), 0, 0, 0);
    ::glUniform3f(at("global_ToneGain_Far"), 0.5f, 0.5f, 0.5f), ::glUniform3f(at("global_ToneOffset_Far"), 0, 0, 0);
    ::glUniform3f(at("Color"), 0.9f, 0.9f, 0.9f), ::glUniform1f(at("ColorIntensity"), 1), ::glUniform1f(at("Alpha"), 0.8f), ::glUniform1f(at("ObjectAlpha"), 0.7f);
    ::glUniform2f(at("UVOffset"), 0, 0), ::glUniform2f(at("UVTile"), 1, 1);
    ::glUniform1f(at("FX0_Width"), 0.3f), ::glUniform1f(at("FX0_MoveDir"), 0.4f), ::glUniform1f(at("FX0_BaseIllum"), 0.3f);
    ::glUniform1i(at("DiffuseMapSampler"), 0), ::glUniform1i(at("DiffuseMapSampler_alpha"), 1);
    if (web != nullptr) ::glUniform4fv(at("vr_web"), 1, web);
    ::glActiveTexture(GL_TEXTURE1), ::glBindTexture(GL_TEXTURE_2D, alpha), ::glActiveTexture(GL_TEXTURE0), ::glBindTexture(GL_TEXTURE_2D, sheet);
    const float quad[] = {-1, -1, 0, 0, v0, 1, -1, 0, 1, v0, 1, 1, 0, 1, v0 + 1, -1, -1, 0, 0, v0, 1, 1, 0, 1, v0 + 1, -1, 1, 0, 0, v0 + 1};
    ::glBindBuffer(GL_ARRAY_BUFFER, 0), ::glBindVertexArray(0);
    const GLint pos = ::glGetAttribLocation(p, "position"), uv = ::glGetAttribLocation(p, "texcoord0"), col = ::glGetAttribLocation(p, "color0");
    ::glEnableVertexAttribArray(static_cast<GLuint>(pos)), ::glVertexAttribPointer(static_cast<GLuint>(pos), 3, GL_FLOAT, GL_FALSE, 20, quad);
    ::glEnableVertexAttribArray(static_cast<GLuint>(uv)), ::glVertexAttribPointer(static_cast<GLuint>(uv), 2, GL_FLOAT, GL_FALSE, 20, quad + 3);
    if (col >= 0) ::glDisableVertexAttribArray(static_cast<GLuint>(col)), ::glVertexAttrib4f(static_cast<GLuint>(col), 0.9f, 0.9f, 0.9f, 0.8f);
    ::glDrawArrays(GL_TRIANGLES, 0, 6);
    ::glDisableVertexAttribArray(static_cast<GLuint>(pos)), ::glDisableVertexAttribArray(static_cast<GLuint>(uv));
    Pix out;
    ::glReadPixels(0, 0, kSide, kSide, GL_RGBA, GL_UNSIGNED_BYTE, out.v.data());
    return out;
}
bool web_at(int piece, float u, float v) {  // (what gl/web_paint.h says of each piece, by hand)
    switch (piece) {
        case 2: return v < 0.5f;
        case 3: return u < 0.55f;
        case 4: return !(u > 0.5f && v > 0.5f);
        case 5: return u > 0.44f && v > 0.5f;
        case 6: return u > 0.74f && v > 0.6f && v < 0.76f;
        case 7: return (u > 0.745f && v > 0.125f && v < 0.63f) || (v > 0.74f && (u < 0.25f || u > 0.47f));
        case 8: return u < 0.25f;
        default: return true;
    }
}
void texts(const std::string& keep) {
    Run run;
    if (!run.open()) return check(false, "no context");
    const GLuint sheet = sheet_of(false), alpha = sheet_of(true);
    int n = 0;
    for (const Way& w : kWays) {
        const std::string name = w.name, defs = w.defs, vs = defs + g_vs, fs = defs + g_fs, with = webs::web_fragment(fs);
        std::string log;
        const GLuint own = built(vs, fs, log), ours = built(inject(night::night_vertex(vs)), webs::web_fragment(night::night_fragment(sun_filter(inject_fragment(fs)))), log),
                     bare = built(vs, with, log);
        check(with.size() > fs.size() && own != 0 && ours != 0 && bare != 0, name + ": the paint is in, and it compiles as the layer hands it over" + log);
        if (own == 0 || bare == 0) continue;
        if (!keep.empty()) {
            std::ofstream(keep + "/web_" + std::to_string(n) + ".vert", std::ios::binary) << vs;
            std::ofstream(keep + "/web_" + std::to_string(n++) + ".frag", std::ios::binary) << with;
        }
        const float off[4] = {0, 0, 0, 0}, blue[4] = {0.2f, 0.4f, 1.0f, 1.0f}, black[4] = {0.063f, 0.063f, 0.078f, 1.49f};
        const float v0 = 0;
        const Pix game = drawn(own, sheet, alpha, nullptr, v0), none = drawn(bare, sheet, alpha, off, v0);
        check(game.v == none.v, name + ": off, the game's picture to the bit");
        const Pix a = drawn(bare, sheet, alpha, blue, v0), b = drawn(bare, sheet, alpha, black, v0);
        long shape = 0, colour = 0, dark = 0, seen = 0, glint = 0;
        const bool tones = defs.find("DISABLE_TONE") == std::string::npos;
        for (int y = 0; y < kSide; y++) {
            for (int x = 0; x < kSide; x++) {
                const std::uint8_t *g = game.at(x, y), *p = a.at(x, y), *k = b.at(x, y);
                shape += p[3] != g[3] || k[3] != g[3];
                if (g[3] < 40) continue;
                seen++;
                colour += !(p[2] > p[1] && p[1] > p[0]) || std::abs(p[1] * 2 - (tones ? p[2] * 4 / 5 : p[2] * 4 / 5)) > 12;
                dark += std::max({k[0], k[1], k[2]}) < 60;
                glint += k[2] >= 45;
            }
        }
        check(seen > 5000 && shape == 0, name + ": the web keeps its shape (" + std::to_string(shape) + " places of another see-through)");
        check(colour < seen / 50, name + ": it has his colour (" + std::to_string(colour) + " of " + std::to_string(seen) + " places not)");
        check(dark > seen * 80 / 100, name + ": Venom's is black (" + std::to_string(dark * 100 / std::max(1L, seen)) + " %, wet glints " + std::to_string(glint * 100 / std::max(1L, seen)) + " %)");
        ::glDeleteProgram(own), ::glDeleteProgram(ours), ::glDeleteProgram(bare);
    }
    // the pieces, also where the game's tiled sheets count from the other end (v - 1)
    std::string log;
    const std::string defs = kWays[0].defs;
    const GLuint own = built(defs + g_vs, defs + g_fs, log), bare = built(defs + g_vs, webs::web_fragment(defs + g_fs), log);
    for (int piece = 1; piece <= 8; piece++) {
        for (const float v0 : {0.0f, 1.0f}) {
            const float web[4] = {0, 0, 1, static_cast<float>(piece)};
            const Pix g = drawn(own, sheet, alpha, nullptr, v0), p = drawn(bare, sheet, alpha, web, v0);
            long wrong = 0;
            for (int y = 0; y < kSide; y++) {
                for (int x = 0; x < kSide; x++) {
                    const float u = (static_cast<float>(x) + 0.5f) / kSide, v = (static_cast<float>(y) + 0.5f) / kSide;
                    const bool painted = p.at(x, y)[0] == 0 && p.at(x, y)[2] > 60, same = std::memcmp(p.at(x, y), g.at(x, y), 4) == 0;
                    wrong += web_at(piece, u, v) ? !painted : !same;
                }
            }
            check(wrong <= 2 * kSide, "piece " + std::to_string(piece) + (v0 > 0 ? ", the sheet's next turn" : "") + ": only the web in it (" + std::to_string(wrong) + " places wrong)");
        }
    }
    const std::string other = "void main()\n{\n\tgl_FragColor = vec4(1.0);\n}\n";
    check(webs::web_fragment(other) == other && webs::web_fragment(webs::web_fragment(defs + g_fs)) == webs::web_fragment(defs + g_fs), "another shader, and one that has it, are left as they are");
    check(::glGetError() == GL_NO_ERROR, "no GL error");
}

// Through the layer: a web, a bullet's trail, a strand of Venom's own, and a sheet with nothing of a web, frame by frame.
struct Ask {
    bool on;
    unsigned rgb;
    float sheen;
};
constexpr Ask kAsk[] = {{false, 0xffffff, 0}, {true, 0x101014, 1}, {true, 0x101014, 1}, {true, 0x86f59a, 0}, {false, 0x86f59a, 0}, {false, 0xffffff, 0}, {true, 0xffffff, 0}, {true, 0xff4040, 0}};
struct Sheet {
    webs::Kind kind;
    float colour[3], much;
    int corners;
};
constexpr Sheet kSheets[] = {{webs::kStrands, {1, 1, 1}, 1, 6}, {webs::kShot, {1, 1, 1}, 1, 12}, {webs::kStrands, {0.02f, 0.035f, 0.094f}, 1, 6}, {webs::kNone, {0.8f, 0.7f, 0.2f}, 1, 6}, {webs::kBubble, {1, 0, 0}, 1, 6}};
struct WebCase : Case {
    Prog p;
    GLuint pics[5] = {}, vb = 0, ib = 0;
    int at_frame = 0;
    WebCase() { frames = static_cast<int>(std::size(kAsk)); }
    static std::string fs(Game& g) { return g.layer ? kWays[0].defs + g_fs : webs::web_fragment(kWays[0].defs + g_fs); }
    void init(Game& g) override {
        p = g.program(kWays[0].defs + g_vs, fs(g));
        const Color c[5] = {{230, 230, 230}, {120, 120, 130}, {240, 240, 240}, {200, 100, 50}, {30, 80, 200}};
        for (int i = 0; i < 5; i++) pics[i] = g.texture(4, 4, c[i]);
        std::vector<float> v;
        std::vector<GLushort> idx;
        for (int q = 0; q < 2; q++) {
            const float up = 1.2f * static_cast<float>(q);
            for (const auto& k : {std::array<float, 2>{0, 0}, {1, 0}, {1, 1}, {0, 1}}) v.insert(v.end(), {0, k[0] * 2.4f - 1.2f, k[1] + up, k[0], k[1]});
            for (int i : {0, 1, 2, 0, 2, 3}) idx.push_back(static_cast<GLushort>(i + 4 * q));
        }
        for (float& x : v) x = std::isfinite(x) ? x : 0;
        vb = g.buffer(GL_ARRAY_BUFFER, v.data(), v.size() * 4), ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
        g.use(p);
        const auto at = [&](const char* n) { return g.gl.glGetUniformLocation(p.name, n); };
        const auto three = [&g](GLint l, float x, float y, float z) {
            const float v3[3] = {x, y, z};
            g.layer ? h_glUniform3fv(l, 1, v3) : ::glUniform3fv(l, 1, v3);
        };
        g.matrix(at("world"), Mat4::identity());
        g.gl.glUniform1f(at("global_Fog_Start"), 100.0f), g.gl.glUniform1f(at("global_Fog_End"), 200.0f);
        three(at("global_ToneGain_Near"), 0.5f, 0.5f, 0.5f), three(at("global_ToneOffset_Near"), 0.01f, 0.01f, 0.01f);
        three(at("global_ToneGain_Far"), 0.1f, 0.1f, 0.1f), three(at("global_ToneOffset_Far"), 0, 0, 0);
        g.gl.glUniform1f(at("Alpha"), 1.0f), g.gl.glUniform1i(at("DiffuseMapSampler"), 1);
        g.gl.glUniform2f(at("UVOffset"), 0, 0), g.gl.glUniform2f(at("UVTile"), 1, 1);
    }
    void before(Game&, Mat4*) override {
        const Ask a = kAsk[at_frame];
        set_web_paint({a.on, a.rgb, a.sheen, 0, false});
    }
    void frame(Game& g) override {
        const Ask a = kAsk[g.frame];
        g.begin_scene();
        const webs::Paint paint{a.on, a.rgb, a.sheen, 0, false};
        for (int i = 0; i < 5; i++) {
            if (g.layer) g_webs.forget(pics[i]);
            if (g.layer && kSheets[i].kind != webs::kNone) g_webs.keep(pics[i], kSheets[i].kind);
        }
        g.use(p);
        const auto at = [&](const char* n) { return g.gl.glGetUniformLocation(p.name, n); };
        for (int i = 0; i < 5; i++) {
            const Sheet& s = kSheets[i];
            g.matrix(at("viewprojection"), (g.layer ? Mat4::identity() : g.corr) * g.view_projection() * move(static_cast<float>(i) * 0.4f, static_cast<float>(i % 3) * 2.6f - 2.6f, i < 3 ? -2.5f : 0.4f));
            g.layer ? h_glUniform3fv(at("Color"), 1, s.colour) : ::glUniform3fv(at("Color"), 1, s.colour);
            g.gl.glUniform1f(at("ColorIntensity"), s.much);
            if (!g.layer) {
                const int piece = a.on ? webs::piece(s.kind, s.corners, s.colour, paint) : 0;
                const auto c = [&](int k) { return piece > 0 ? static_cast<float>((a.rgb >> k) & 255) / 255.0f : 0.0f; };
                g.gl.glUniform4f(at("vr_web"), c(16), c(8), c(0), piece > 0 ? static_cast<float>(piece) + 0.49f * a.sheen : 0.0f);
            }
            g.gl.glActiveTexture(GL_TEXTURE1), g.gl.glBindTexture(GL_TEXTURE_2D, pics[i]), g.gl.glActiveTexture(GL_TEXTURE0);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb), g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            const GLint pos = ::glGetAttribLocation(p.name, "position"), uv = ::glGetAttribLocation(p.name, "texcoord0");
            g.gl.glEnableVertexAttribArray(static_cast<GLuint>(pos)), g.gl.glEnableVertexAttribArray(static_cast<GLuint>(uv));
            g.gl.glVertexAttribPointer(static_cast<GLuint>(pos), 3, GL_FLOAT, GL_FALSE, 20, at_byte(0));
            g.gl.glVertexAttribPointer(static_cast<GLuint>(uv), 2, GL_FLOAT, GL_FALSE, 20, at_byte(12));
            for (GLint l = 0; l < 3; l++) {  // (the scene's own arrays: this program has no use for the others)
                if (l != pos && l != uv) g.gl.glDisableVertexAttribArray(static_cast<GLuint>(l));
            }
            g.gl.glDisable(GL_CULL_FACE);
            g.triangles(s.corners);
            for (GLuint l = 0; l < 3; l++) g.gl.glEnableVertexAttribArray(l);
            for (GLint l : {pos, uv}) {
                if (l > 2) g.gl.glDisableVertexAttribArray(static_cast<GLuint>(l));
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
    const Entry e{"webs", nullptr, false, nullptr, kAllowed};
    g_mv_on = false;
    check(run_case(e, "webs_two_passes", [] { return std::unique_ptr<Case>(std::make_unique<WebCase>()); }), "each eye's own pass: his webs in his colour, all else the game's");
    std::string text;
    const MvCheck m{"webs_both_eyes_at_once", [] { return std::unique_ptr<Case>(std::make_unique<WebCase>()); }, "", 0, false, "s1111111", "two layers", false, ""};
    const bool ok = mv_check(m, text);
    check(ok, "both eyes at once: the same (" + text + ")");
    return g_failed != 0;
}
}  // namespace
}  // namespace tvr::glx

#ifndef WEB_PICTURES
int main(int argc, char** argv) {
    using namespace tvr::glx;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) return 2;
    if (std::string(argv[1]) == "rules") return rules(), g_failed != 0;
    g_vs = read_text(std::string(argv[2]) + "/textured_vp.glsl"), g_fs = read_text(std::string(argv[2]) + "/textured_fp.glsl");
    if (g_vs.empty() || g_fs.empty()) return 3;
    if (std::string(argv[1]) == "frames") return frames_test();
    if (!open_display(false)) return 2;
    texts(argc > 3 ? argv[3] : "");
    return g_failed != 0;
}
#endif
