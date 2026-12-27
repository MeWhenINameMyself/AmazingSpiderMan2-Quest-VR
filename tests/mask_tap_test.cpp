// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57): his mask read from the game's own draws (gl/mask_tap.inl in gl/gl_layer.cpp, all of it included here), on a
// real GLES 3 driver: each suit's model from the game's files drawn as the game draws it (his body skinned on the chip, his lens
// piece placed in the world by the game, a frame before or after the body): its head's cloth and its lens come back in the bind
// pose, the lens in its hole, with the textures and the light of the draw; nothing with the option off. Run by tools/test_mask.py.
#include <cstdint>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include "gl/gl_layer.cpp"

#include <cstdarg>
#include <map>

#include "mask_egl.h"
#include "mask_game.h"

pid_t gettid() { return 1; }
namespace tvr {
void vlogf(int level, const char* fmt, va_list ap) {
    std::printf("      log %d: ", level);
    std::vprintf(fmt, ap);
    std::printf("\n");
}
void logf(int level, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vlogf(level, fmt, ap);
    va_end(ap);
}
double now_seconds() { return 0; }
int player_joint_matrices(const char* const*, int, float (*)[16], bool*, unsigned*) { return 0; }
int patch_import(const LoadedLib&, const char*, void*, void**) { return 1; }
namespace crash {
void set_phase(const char*) {}
const char* phase() { return ""; }
bool last_crash_in(const char*) { return false; }
}  // namespace crash
}  // namespace tvr

namespace tvr::glx {
namespace {
int g_bad = 0;
void check(bool ok, const char* suit, const char* what, double v = 0) {
    if (!ok && ++g_bad < 40) std::printf("FAIL %s: %s (%g)\n", suit, what, v);
}
GLuint make(const char* vs, const char* fs) {
    const GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        const GLuint s = glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        const char* t = i == 0 ? vs : fs;
        glShaderSource(s, 1, &t, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        check(ok != 0, "shaders", "compile");
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    return p;
}
void set(Program& p, const char* name, UniformFn fn, const void* data, size_t words) {
    const GLint l = glGetUniformLocation(p.name, name);
    if (l < 0) {
        check(false, name, "is a uniform");
        return;
    }
    if (p.uniforms.size() <= static_cast<size_t>(l)) p.uniforms.resize(static_cast<size_t>(l) + 1);
    UniformRec& u = p.uniforms[static_cast<size_t>(l)];
    u.fn = fn, u.count = fn == kM4 ? static_cast<GLsizei>(words / 16) : 1;
    u.data.resize(words);
    std::memcpy(u.data.data(), data, words * 4);
}
void feed(GLint loc, int size, const std::vector<float>& v) {
    AttribState& a = g_state.attrib[loc];
    a = AttribState{};
    a.enabled = true, a.size = size, a.pointer = v.data();
}
int tap_test(const std::string& dir) {
    Program body, lens, line;
    body.name = make("precision highp float; attribute vec3 position, normal; attribute vec2 texcoord0; attribute vec4 SkinIndices, SkinWeights;"
                     "uniform mat4 BoneMatrices[30]; varying vec2 v; varying vec3 n; void main(){ v = texcoord0; n = normal;"
                     "gl_Position = BoneMatrices[int(SkinIndices.x)] * vec4(position, 1.0) * SkinWeights.x; }",
                     "precision highp float; varying vec2 v; varying vec3 n; uniform sampler2D DiffuseMapSampler, NormalMapSampler; uniform vec3 LightDir,"
                     "CharDiffuseColor, CharBackDiffuseColor, AmbientCube_TopColor, AmbientCube_SideColor, AmbientCube_BottomColor; uniform float SunOcclusion;"
                     "void main(){ gl_FragColor = texture2D(DiffuseMapSampler, v) * dot(n, LightDir) * vec4(CharDiffuseColor + CharBackDiffuseColor + "
                     "AmbientCube_TopColor + AmbientCube_SideColor + AmbientCube_BottomColor, SunOcclusion) + texture2D(NormalMapSampler, v); }");
    const char* lv = "precision highp float; attribute vec3 position, normal; attribute vec2 texcoord0; uniform mat4 world; varying vec2 v; varying vec3 n;"
                     "void main(){ v = texcoord0; n = normal; gl_Position = world * vec4(position, 1.0); }";
    lens.name = make(lv, "precision highp float; varying vec2 v; varying vec3 n; uniform sampler2D DiffuseMapSampler, DiffuseMapSampler_alpha, FakeSSRMapSampler;"
                         "void main(){ gl_FragColor = texture2D(DiffuseMapSampler, v) + texture2D(DiffuseMapSampler_alpha, v) + texture2D(FakeSSRMapSampler, n.xy); }");
    line.name = make("precision highp float; attribute vec3 position, normal; uniform float SilhouetteSize; void main(){ gl_Position = vec4(position + normal * SilhouetteSize, 1.0); }",
                     "precision highp float; uniform vec3 SilhouetteColor; void main(){ gl_FragColor = vec4(SilhouetteColor, 1.0); }");
    line.outline_cpu = true;
    body.pos_attr = glGetAttribLocation(body.name, "position"), body.slot_attr = glGetAttribLocation(body.name, "SkinIndices");
    body.weight_attr = glGetAttribLocation(body.name, "SkinWeights"), body.bones_loc = glGetUniformLocation(body.name, "BoneMatrices");
    lens.lens_pos_attr = glGetAttribLocation(lens.name, "position"), lens.hide_loc = 0;
    const float sun[3] = {0.3f, 0.4f, 0.866f}, dif[3] = {0.9f, 0.8f, 0.7f}, back[3] = {0.1f, 0.2f, 0.3f}, top[3] = {0.5f, 0.5f, 0.6f}, side[3] = {0.3f, 0.3f, 0.3f},
                bottom[3] = {0.2f, 0.1f, 0.1f}, shade = 0.75f, ink[3] = {0.01f, 0.02f, 0.03f}, wide = 0.6f;
    set(body, "LightDir", kU3f, sun, 3), set(body, "CharDiffuseColor", kU3f, dif, 3), set(body, "CharBackDiffuseColor", kU3f, back, 3);
    set(body, "AmbientCube_TopColor", kU3f, top, 3), set(body, "AmbientCube_SideColor", kU3f, side, 3), set(body, "AmbientCube_BottomColor", kU3f, bottom, 3);
    set(body, "SunOcclusion", kU1f, &shade, 1), set(line, "SilhouetteColor", kU3f, ink, 3), set(line, "SilhouetteSize", kU1f, &wide, 1);
    Program ghost;  // (a pass of his body without the suit's picture)
    ghost.name = make("precision highp float; attribute vec3 position; attribute vec4 SkinIndices, SkinWeights; uniform mat4 BoneMatrices[30];"
                      "void main(){ gl_Position = BoneMatrices[int(SkinIndices.x)] * vec4(position, 1.0) * SkinWeights.x; }",
                      "precision highp float; void main(){ gl_FragColor = vec4(1.0); }");
    ghost.pos_attr = body.pos_attr, ghost.slot_attr = body.slot_attr, ghost.weight_attr = body.weight_attr;
    const std::uint32_t unit[4] = {0, 1, 2, 3};
    set(body, "DiffuseMapSampler", kU1i, &unit[0], 1), set(body, "NormalMapSampler", kU1i, &unit[1], 1);
    set(lens, "DiffuseMapSampler", kU1i, &unit[0], 1), set(lens, "DiffuseMapSampler_alpha", kU1i, &unit[2], 1), set(lens, "FakeSSRMapSampler", kU1i, &unit[3], 1);
    GLuint tex[4];
    glGenTextures(4, tex);
    for (int i = 0; i < 4; i++) g_state.tex2d[i] = tex[i];
    // off: not a thing is read (the hooks ask g_mt.on)
    check(!g_mt.on && mask_tapped().suit == 0, "off", "nothing");
    mask_tap(true);
    long suits = 0;
    for (const auto& s : mask_game::kSuits) {
        MaskMesh cl, le;
        check(mask_game::model(dir, s, cl, le), s.name, "its files are read");
        // his whole body: its head's vertices on the head's joint, as many more on another
        std::vector<float> pos = cl.pos, nrm = cl.nrm, uv = cl.uv, slot, weight;
        std::vector<std::uint32_t> idx = cl.idx;
        const auto base = static_cast<std::uint32_t>(cl.verts());
        pos.insert(pos.end(), cl.pos.begin(), cl.pos.end()), nrm.insert(nrm.end(), cl.nrm.begin(), cl.nrm.end()), uv.insert(uv.end(), cl.uv.begin(), cl.uv.end());
        for (const std::uint32_t i : cl.idx) idx.push_back(base + i);
        for (std::uint32_t v = 0; v < base * 2; v++) {
            const float sl[4] = {v < base ? (v % 3 == 0 ? 25.0f : 0.0f) : 7.0f, 3, 0, 0}, we[4] = {0.8f, 0.2f, 0, 0};
            slot.insert(slot.end(), sl, sl + 4), weight.insert(weight.end(), we, we + 4);
        }
        const auto body_draw = [&](const Mat4& head, bool suit = true) {
            std::vector<Mat4> pal(30, Mat4::identity());
            pal[0] = head;
            feed(body.pos_attr, 3, pos), feed(glGetAttribLocation(body.name, "normal"), 3, nrm), feed(glGetAttribLocation(body.name, "texcoord0"), 2, uv);
            feed(body.slot_attr, 4, slot), feed(body.weight_attr, 4, weight);
            skin::MeshKey key;
            key.pos_offset = reinterpret_cast<std::uintptr_t>(pos.data()), key.elem_offset = reinterpret_cast<std::uintptr_t>(idx.data()), key.count = static_cast<int>(idx.size());
            mask_tap_body(body, static_cast<GLsizei>(idx.size()), GL_UNSIGNED_INT, idx.data(), key, pal[0].m, 30, suit);
            mask_tap_body(ghost, static_cast<GLsizei>(idx.size()), GL_UNSIGNED_INT, idx.data(), key, pal[0].m, 30, suit);
        };
        const auto head_at = [](int frame) {  // he runs and turns, in a world 100 to the metre
            const float a = 0.2f * static_cast<float>(frame), c = std::cos(a), sn = std::sin(a);
            Mat4 m = Mat4::identity();
            m.at(0, 0) = c, m.at(0, 1) = -sn, m.at(1, 0) = sn, m.at(1, 1) = c;
            m.at(0, 3) = 51234.0f + 9.0f * static_cast<float>(frame), m.at(1, 3) = -20480.0f, m.at(2, 3) = 903.0f;
            return m;
        };
        for (const int late : {0, 1}) {  // the lens drawn from this frame's step, or the one's before
            mask_tap(false), mask_tap(true);
            const long was = mask_tapped().suit;
            for (int f = 0; f < 4; f++) {
                g_frame++;
                body_draw(head_at(f));
                if (s.lens == 0) continue;
                const Mat4 h = head_at(f - late);
                std::vector<float> wp(le.pos.size()), wn(le.pos.size());
                for (size_t v = 0; v < le.pos.size(); v += 3) {
                    for (int i = 0; i < 3; i++) {
                        wp[v + static_cast<size_t>(i)] = h.at(i, 0) * le.pos[v] + h.at(i, 1) * le.pos[v + 1] + h.at(i, 2) * le.pos[v + 2] + h.at(i, 3);
                        wn[v + static_cast<size_t>(i)] = h.at(i, 0) * le.nrm[v] + h.at(i, 1) * le.nrm[v + 1] + h.at(i, 2) * le.nrm[v + 2];
                    }
                }
                feed(lens.lens_pos_attr, 3, wp), feed(glGetAttribLocation(lens.name, "normal"), 3, wn), feed(glGetAttribLocation(lens.name, "texcoord0"), 2, le.uv);
                mask_tap_lens(lens, static_cast<GLsizei>(le.idx.size()), GL_UNSIGNED_INT, le.idx.data(), Mat4::identity().m);
                mask_tap_lens(line, static_cast<GLsizei>(le.idx.size()), GL_UNSIGNED_INT, le.idx.data(), Mat4::identity().m);
            }
            const MaskTap& t = mask_tapped();
            check(t.suit == was + 1, s.name, "read once as one suit", static_cast<double>(t.suit - was));
            check(t.cloth.tris() == cl.tris(), s.name, "its head's triangles, no other of his body", static_cast<double>(t.cloth.tris()));
            double off = 0;
            for (size_t i = 0; i < std::min(t.cloth.idx.size(), cl.idx.size()); i++) {
                for (size_t k = 0; k < 3; k++) off = std::max(off, std::fabs(static_cast<double>(t.cloth.pos[t.cloth.idx[i] * 3 + k] - cl.pos[cl.idx[i] * 3 + k])));
                for (size_t k = 0; k < 2; k++) off = std::max(off, std::fabs(static_cast<double>(t.cloth.uv[t.cloth.idx[i] * 2 + k] - cl.uv[cl.idx[i] * 2 + k])));
            }
            check(off < 1e-5, s.name, "in the bind pose as in its file", off);
            if (s.lens != 0) {
                check(t.lens_of == t.suit && t.lens_count == s.lens && t.lens_gap < 0.03f, s.name, late ? "its lens, a step late, in its hole" : "its lens in its hole", t.lens_gap);
                off = 0;
                for (size_t i = 0; i < std::min(t.lens.idx.size(), le.idx.size()); i++) {
                    for (size_t k = 0; k < 3; k++) off = std::max(off, std::fabs(static_cast<double>(t.lens.pos[t.lens.idx[i] * 3 + k] - le.pos[le.idx[i] * 3 + k])));
                }
                check(off < 0.05 && t.lens.idx.size() == le.idx.size(), s.name, "... its places the file's (cm)", off);
                check(t.tex.lens_colour == tex[0] && t.tex.lens_alpha == tex[2] && t.tex.sky == tex[3], s.name, "the lens's textures");
                check(t.outline[2] == ink[2] && t.outline_size == wide, s.name, "its outline's colour");
            } else {
                check(t.lens_of != t.suit && t.lens.idx.empty(), s.name, "the bag has none");
            }
            check(t.tex.colour == tex[0] && t.tex.bump == tex[1] && t.tex.shine == 0, s.name, "the suit's textures");
            check(t.light.ok && t.light.dir[2] == sun[2] && t.light.diffuse[0] == dif[0] && t.light.top[2] == top[2] && t.light.occlusion == shade, s.name, "the game's light");
            suits++;
        }
        // item 84: a character's body in his body's place: its draws give the light of this moment, and no suit is read of them, neither
        // one after another suit nor one before any
        for (const bool any : {true, false}) {
            if (!any) mask_tap(false), mask_tap(true);
            const long was = mask_tapped().suit, reads = mask_tapped().reads;
            const std::vector<float> kept = mask_tapped().cloth.pos;
            const float dusk[3] = {-0.6f, 0.0f, 0.8f};
            set(body, "LightDir", kU3f, dusk, 3);
            const std::vector<float> stay = pos;
            std::vector<float> other = pos;
            for (float& x : other) x *= 1.1f;
            pos.swap(other);  // (another mesh: its places lie elsewhere)
            g_frame++;
            body_draw(head_at(5), false);
            pos.swap(other);
            const MaskTap& t = mask_tapped();
            check(t.suit == was && t.reads == reads && t.cloth.pos == kept && kept.empty() == !any, s.name, "a character's body: no suit is read of it", static_cast<double>(t.suit - was));
            check(t.light.ok && t.light.dir[0] == dusk[0] && t.light.dir[2] == dusk[2], s.name, "... its light is", t.light.dir[0]);
            set(body, "LightDir", kU3f, sun, 3);
            check(pos == stay, s.name, "(as before)");
        }
    }
    // his other clothes change without the option being touched: the lens of the old one is not the new one's
    mask_tap(false);
    check(mask_tapped().cloth.idx.empty(), "off", "all of it forgotten");
    check(glGetError() == GL_NO_ERROR, "all", "no GL error");
    std::printf("mask_tap_test: %ld readings: %s\n", suits, g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
}  // namespace
}  // namespace tvr::glx

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    if (!start_gl()) {
        std::printf("mask_tap_test: no GL\n");
        return 1;
    }
    return tvr::glx::tap_test(argv[1]);
}
