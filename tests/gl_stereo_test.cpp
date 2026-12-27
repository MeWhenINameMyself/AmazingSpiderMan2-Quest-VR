// SPDX-License-Identifier: GPL-3.0-or-later
// The GL layer (gl/gl_layer.cpp, all of it, included here) on a real GLES 3 driver: both eyes' pictures against the truth.
//
// A small fake game (gl_stereo_game.h) draws frames the way TASM2 does: a scene framebuffer, buildings from static
// buffers, batches from its own memory, a shadow map, a full-screen pass, the interface; one case for each thing that can
// go wrong. The same frames are drawn three times, each in a GL context of its own: through the layer's hooks (its left
// eye live, its right eye replayed), and for each eye with plain GL calls, the eye's matrix multiplied into the game's.
// The pictures must be the same dot by dot (a few dots at edges aside: the two ways round their floats differently).
// Each case is run with the eyes' matrices the same (the two eyes must then be exactly alike, and the game's own picture)
// and each its own. The game's memory is overwritten after every draw, as the real game reuses its own.
// Run by tools/test_gl_stereo.py.
//
// 0.6.6: the driver's own calls of the layer (its draws, clears and copies: the game's it passes on and its own), each
// with the scissor the driver has then. The macros below turn gl_layer.cpp's calls of those four into the spies (after
// it the names are the driver's again). run_case: a frame with the eyes' areas asked for (as 0.6.5's port did) must be
// the same, call for call, as one without (gl_layer.h kEyeColumns: refused; the driver gets the game's own scissor, as
// in 0.6.4), and each eye's whole picture the truth's.
#include <GLES3/gl32.h>

#include <vector>
struct DriverCall {
    int kind = 0;       // 0 a draw, 1 a clear, 2 a copy
    int scissor = 0;    // the driver's scissor test then
    int box[4] = {};    // its box, while on
    int fb = 0;         // the framebuffer drawn into
    int rect[8] = {};   // a copy's rectangles
    unsigned bits = 0;  // a clear's or a copy's buffers
    bool operator==(const DriverCall&) const = default;
};
std::vector<DriverCall>* g_driver_calls = nullptr;
void spy_glDrawArrays(GLenum mode, GLint first, GLsizei count);
void spy_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices);
void spy_glClear(GLbitfield mask);
void spy_glBlitFramebuffer(GLint x0, GLint y0, GLint x1, GLint y1, GLint u0, GLint v0, GLint u1, GLint v1, GLbitfield mask,
                           GLenum filter);
#define glDrawArrays spy_glDrawArrays
#define glDrawElements spy_glDrawElements
#define glClear spy_glClear
#define glBlitFramebuffer spy_glBlitFramebuffer
void spy_glBindFramebuffer(GLenum target, GLuint fb);  // (0.6.9: the extension's resolve where the driver has none)
void spy_glDeleteFramebuffers(GLsizei n, const GLuint* names);  // (and its hidden samples gone with the framebuffer)
#define glBindFramebuffer spy_glBindFramebuffer
#define glDeleteFramebuffers spy_glDeleteFramebuffers
void spy_glFramebufferRenderbuffer(GLenum target, GLenum point, GLenum rbtarget, GLuint rb);  // (0.6.11: as attached)
#define glFramebufferRenderbuffer spy_glFramebufferRenderbuffer
#include "gl/gl_layer.cpp"
#ifdef TVR_GL_SPY_END  // (1.0.1 perf87: tests/gl_lean_test.cpp counts the layer's calls)
#include TVR_GL_SPY_END
#endif
#undef glFramebufferRenderbuffer
#undef glDrawArrays
#undef glDrawElements
#undef glClear
#undef glBlitFramebuffer
#undef glBindFramebuffer
#undef glDeleteFramebuffers
#include <array>
#include <map>
#include <memory>

#include "vr/overlay.h"  // (0.6.10 collide67: the hands' touch end to end, its GL and all)
void driver_call(int kind, unsigned bits, const int* rect) {
    if (g_driver_calls == nullptr) return;
    DriverCall c;
    c.kind = kind;
    c.bits = bits;
    c.scissor = ::glIsEnabled(GL_SCISSOR_TEST) ? 1 : 0;
    if (c.scissor != 0) ::glGetIntegerv(GL_SCISSOR_BOX, c.box);
    ::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &c.fb);
    for (int i = 0; i < 8 && rect != nullptr; i++) c.rect[i] = rect[i];
    g_driver_calls->push_back(c);
}
bool (*g_shim_lost)() = nullptr;  // (0.6.10: shim_depth_lost below)
void spy_glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    driver_call(0, 0, nullptr);
    ::glDrawArrays(mode, first, count);
}
void spy_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    driver_call(0, 0, nullptr);
    ::glDrawElements(mode, count, type, indices);
}
void spy_glClear(GLbitfield mask) {
    driver_call(1, mask, nullptr);
    ::glClear(mask);
}
void spy_glBlitFramebuffer(GLint x0, GLint y0, GLint x1, GLint y1, GLint u0, GLint v0, GLint u1, GLint v1, GLbitfield mask,
                           GLenum filter) {
    const int r[8] = {x0, y0, x1, y1, u0, v0, u1, v1};
    driver_call(2, mask, r);
    if ((mask & GL_DEPTH_BUFFER_BIT) != 0 && g_shim_lost != nullptr && g_shim_lost()) mask &= ~static_cast<GLbitfield>(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    ::glBlitFramebuffer(x0, y0, x1, y1, u0, v0, u1, v1, mask, filter);
}
// 0.6.9 (scene_msaa): EXT_multisampled_render_to_texture where the PC's driver has it not (ANGLE on SwiftShader): a
// texture attached with its samples gets a hidden 4x renderbuffer of its size in its place, resolved into the texture the
// moment its framebuffer is left as the one drawn into (as a tiler stores each tile), its samples kept for when it is
// drawn into again (the spec's "n values"); the extension's renderbuffers are ES 3.0's multisampled ones. The layer's own
// glBindFramebuffer calls come here (the macro above); the game's go through the layer's hook to it.
struct ShimFb {
    GLuint rb = 0, tex = 0;
    int w = 0, h = 0;
};
std::map<GLuint, ShimFb> g_shim;
long g_shim_resolves = 0;
void shim_resolve(GLuint fb) {
    const auto it = g_shim.find(fb);
    if (it == g_shim.end()) return;
    GLint draw = 0, read = 0, scissor = 0;
    ::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    ::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    ::glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
    GLint type = 0, name = 0;
    ::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    ::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    if (type == GL_RENDERBUFFER && static_cast<GLuint>(name) == it->second.rb) {
        GLuint to = 0;
        ::glGenFramebuffers(1, &to);
        ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
        ::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, it->second.tex, 0);
        scissor = ::glIsEnabled(GL_SCISSOR_TEST);
        GLboolean mask[4];
        ::glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        ::glDisable(GL_SCISSOR_TEST);
        ::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        ::glBlitFramebuffer(0, 0, it->second.w, it->second.h, 0, 0, it->second.w, it->second.h, GL_COLOR_BUFFER_BIT,
                            GL_NEAREST);
        ::glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (scissor) ::glEnable(GL_SCISSOR_TEST);
        ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        ::glDeleteFramebuffers(1, &to);
        g_shim_resolves++;
    } else {  // (another colour there now: the layer went back to the game's renderbuffer)
        ::glDeleteRenderbuffers(1, &it->second.rb);
        g_shim.erase(it);
    }
    ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    ::glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
}
void spy_glBindFramebuffer(GLenum target, GLuint fb) {
    if (!g_shim.empty() && target != GL_READ_FRAMEBUFFER) {
        GLint now = 0;
        ::glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &now);
        if (static_cast<GLuint>(now) != fb) shim_resolve(static_cast<GLuint>(now));
    }
    ::glBindFramebuffer(target, fb);
}
void spy_glDeleteFramebuffers(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n && !g_shim.empty(); i++) {
        const auto it = g_shim.find(names[i]);
        if (it == g_shim.end()) continue;
        ::glDeleteRenderbuffers(1, &it->second.rb);
        g_shim.erase(it);
    }
    ::glDeleteFramebuffers(n, names);
}
void GL_APIENTRY shim_fbtex2dms(GLenum target, GLenum point, GLenum textarget, GLuint tex, GLint level, GLsizei samples) {
    GLint fb = 0, rb_was = 0, tex_was = 0, w = 0, h = 0, format = 0;
    ::glGetIntegerv(target == GL_READ_FRAMEBUFFER ? GL_READ_FRAMEBUFFER_BINDING : GL_DRAW_FRAMEBUFFER_BINDING, &fb);
    ::glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb_was);
    ::glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex_was);
    ::glBindTexture(GL_TEXTURE_2D, tex);
    ::glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &w);
    ::glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &h);
    ::glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_INTERNAL_FORMAT, &format);
    ::glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_was));
    if (format == GL_RGBA) format = GL_RGBA8;
    ShimFb& s = g_shim[static_cast<GLuint>(fb)];
    if (s.rb == 0) ::glGenRenderbuffers(1, &s.rb);
    ::glBindRenderbuffer(GL_RENDERBUFFER, s.rb);
    ::glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, static_cast<GLenum>(format), w, h);
    ::glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(rb_was));
    ::glFramebufferRenderbuffer(target, point, GL_RENDERBUFFER, s.rb);
    s.tex = tex;
    s.w = w;
    s.h = h;
    (void)textarget;
}
// 0.6.11 (p68: run21's "status 0x8d56" on the Quest, the chip's proof having held): a driver on which a depth renderbuffer
// made again WHILE it is attached to the scene's framebuffer stays there of the kind it was attached as (the extension's
// or ES 3.0's): made again of the other kind there, it is modelled as made with no samples beside the colour's 4
// (INCOMPLETE_MULTISAMPLE); made again off it and attached again, as made.
bool g_shim_respec = false;
std::unordered_set<GLuint> g_shim_ext_rbs;  // the renderbuffers last made by the extension's function
std::unordered_map<GLuint, bool> g_shim_attached_ext;  // a depth renderbuffer as last attached: of the extension's kind
void spy_glFramebufferRenderbuffer(GLenum target, GLenum point, GLenum rbtarget, GLuint rb) {
    ::glFramebufferRenderbuffer(target, point, rbtarget, rb);
    if (rb != 0 && (point == GL_DEPTH_ATTACHMENT || point == GL_DEPTH_STENCIL_ATTACHMENT)) {
        g_shim_attached_ext[rb] = g_shim_ext_rbs.count(rb) != 0;
    }
}
tvr::glx::PFN_RbStorageMS g_shim_core = nullptr;  // ES 3.0's, as the runtime was given it
bool shim_on_scene_fb(GLuint rb) {
    if (tvr::glx::g_chip.ms_fb == 0 || rb == 0) return false;
    GLint read = 0, type = 0, name = 0;
    ::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    ::glBindFramebuffer(GL_READ_FRAMEBUFFER, tvr::glx::g_chip.ms_fb);
    ::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    ::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    ::glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
    return type == GL_RENDERBUFFER && static_cast<GLuint>(name) == rb;
}
GLsizei shim_respec_samples(GLenum target, GLsizei samples, bool ext) {
    GLint rb = 0, old = 0;
    ::glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb);
    ::glGetRenderbufferParameteriv(target, GL_RENDERBUFFER_WIDTH, &old);
    const auto u = static_cast<GLuint>(rb);
    if (ext) g_shim_ext_rbs.insert(u);
    else g_shim_ext_rbs.erase(u);
    if (!g_shim_respec || old <= 0 || !shim_on_scene_fb(u)) return samples;
    const auto as = g_shim_attached_ext.find(u);
    return (as != g_shim_attached_ext.end() && as->second) == ext ? samples : 0;
}
void GL_APIENTRY shim_rbms(GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h) {
    ::glRenderbufferStorageMultisample(target, shim_respec_samples(target, samples, true), format, w, h);
}
void GL_APIENTRY shim_rbms_core(GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h) {
    samples = shim_respec_samples(target, samples, false);
    if (g_shim_core != nullptr && g_shim_core != &shim_rbms_core) g_shim_core(target, samples, format, w, h);
    else ::glRenderbufferStorageMultisample(target, samples, format, w, h);
}
#include "vr/eye_frustum.h"  // (0.6.4: the eyes' matrices of the game's frustum, the port's own function)
#if __has_include("gl/head_cut.h")
#include "gl/head_cut.h"  // (0.6.8: the cut of his head at the eyes; GL_LAYER_SRC=0.6.7's: its dithered fade instead)
#include "gl/mv_twin.h"   // (0.6.9 multiview R2 groundwork: a program's multiview twin)
#endif

#include <EGL/eglext.h>

#include <cstdarg>
#include <functional>

// ---------------------------------------------------------------------------------------------------------------------
// What the layer asks of the rest of the port

static bool g_say = false;
static std::string g_layer_warnings;
pid_t gettid() { return 1; }
namespace tvr {
void vlogf(int level, const char* fmt, va_list ap) {
    char line[2048];
    std::vsnprintf(line, sizeof line, fmt, ap);
    if (g_say) std::printf("      [%d] %s\n", level, line);
    if (level >= kWarn) g_layer_warnings += std::string("      ") + line + "\n";
}
void logf(int level, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vlogf(level, fmt, ap);
    va_end(ap);
}
double now_seconds() { return 0; }
int player_joint_matrices(const char* const*, int, float (*)[16], bool*, unsigned*) { return 0; }  // (gl/skin_ik.cpp asks for it)
int patch_import(const LoadedLib&, const char*, void*, void**) { return 1; }
namespace crash {
void set_phase(const char*) {}
const char* phase() { return ""; }
}  // namespace crash
const char* g_test_crash = "";  // (1.0.1: what the last run crashed in, tests/program_cache_test.cpp)
namespace crash {
bool last_crash_in(const char* tag) { return tag != nullptr && std::strcmp(g_test_crash, tag) == 0; }
}  // namespace crash
}  // namespace tvr

namespace tvr::glx {
namespace {

#include "gl_stereo_game.h"

// ---------------------------------------------------------------------------------------------------------------------
// A case: what the game does. One object for each of the three runs (what it keeps is that run's).

struct Case {
    virtual ~Case() = default;
    int frames = 3;
    virtual void init(Game&) {}
    virtual void between(Game&) {}  // the game's work outside a frame (its init, its loads)
    virtual void before(Game&, Mat4*) {}  // 0.6.6: the port's matrices for begin_frame (corr[2]: the case's, to change)
    virtual void frame(Game&) = 0;
};
struct Entry {
    const char* name;
    std::unique_ptr<Case> (*make)();
    bool reshaped;             // the eyes' pictures of another shape than the game's screen
    CorrSource source;         // the port's callback (two cameras)
    int allowed;               // dots that may differ (see kAllowed)
};
constexpr int kAllowed = 150;  // dots (of 57600) at edges, rounded the other way; the least a case draws is 1500
std::vector<Entry>& cases() {
    static std::vector<Entry> v;
    return v;
}
struct Add {
    Add(const char* name, std::unique_ptr<Case> (*make)(), bool reshaped = false, CorrSource source = nullptr,
        int allowed = kAllowed) {
        cases().push_back({name, make, reshaped, source, allowed});
    }
};
#define CASE_AT2(T, line, name, ...) const Add k_##T##line(name, []() -> std::unique_ptr<Case> { return std::make_unique<T>(); }, ##__VA_ARGS__);
#define CASE_AT(T, line, name, ...) CASE_AT2(T, line, name, ##__VA_ARGS__)
#define CASE(T, name, ...) CASE_AT(T, __LINE__, name, ##__VA_ARGS__)

// --- geometry

struct StaticBuffers : Case {  // buildings: their own buffers, a matrix each
    GLuint vb[4] = {}, ib = 0;
    void init(Game& g) override {
        for (int i = 0; i < 4; i++) vb[i] = g.vertices(cells(i * 6, 6, i));
        const auto idx = quad_indices(6);
        ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
    }
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 4; i++) {
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb[i]);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            g.layout(nullptr);
            g.matrix(g.scene.world, move(0, 0.1f * static_cast<float>(i), -0.3f * static_cast<float>(i)));
            g.gl.glUniform4f(g.scene.tint, 1, i == 2 ? 0.5f : 1.0f, 1, 1);
            g.triangles(36);
        }
        g.matrix(g.scene.world, Mat4::identity());
        g.gl.glUniform4f(g.scene.tint, 1, 1, 1, 1);
        g.end_scene();
    }
};
CASE(StaticBuffers, "static_buffers")
CASE(StaticBuffers, "static_buffers_reshaped", true)

struct ClientBatches : Case {  // vertices and indices in the game's memory
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 6; i++) g.draw_batch(cells(i * 4, 4, i + g.frame));
        g.fill(cells(2, 1, 7, -5));  // glDrawArrays
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
        g.layout(g.batch.data());
        g.gl.glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
        g.reuse_memory();
        g.end_scene();
    }
};
CASE(ClientBatches, "client_vertices_client_indices")

struct ClientVertsBoundIndices : Case {  // findings B1: vertices in memory, the shared indices in a buffer
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 6; i++) {
            g.fill(cells(i * 4, 4, i + g.frame));
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.quad_ib);
            g.layout(g.batch.data());
            g.triangles(24);
            g.reuse_memory();
        }
        g.end_scene();
    }
};
CASE(ClientVertsBoundIndices, "B1_client_vertices_bound_indices")

struct ClientVertsDynamicIndices : Case {  // the same, the indices' buffer written again before each draw, each way
    GLuint ib = 0;
    void init(Game& g) override {
        const auto idx = quad_indices(8);
        ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2, GL_DYNAMIC_DRAW);
    }
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 8; i++) {
            g.fill(cells(i * 2 % 8, 16, i + g.frame, -6.0f + 0.1f * static_cast<float>(i)));
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            const auto idx = quad_indices(2, i + (g.frame & 1));
            if (i % 3 == 0) g.rewrite(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
            else if (i % 3 == 1) g.gl.glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(idx.size() * 2), idx.data());
            else {
                void* p = g.gl.glMapBufferOES(GL_ELEMENT_ARRAY_BUFFER, kWriteOnly);
                if (p != nullptr) std::memcpy(p, idx.data(), idx.size() * 2);
                g.gl.glUnmapBufferOES(GL_ELEMENT_ARRAY_BUFFER);
            }
            g.layout(g.batch.data());
            g.triangles(12);
            g.reuse_memory();
        }
        g.end_scene();
    }
};
CASE(ClientVertsDynamicIndices, "client_vertices_rewritten_indices")

struct RewrittenBuffer : Case {  // one vertex buffer written again between draws: 0 BufferData, 1 SubData, 2 mapped
    GLuint vb = 0;
    int how;
    explicit RewrittenBuffer(int h) : how(h) {}
    void init(Game& g) override { vb = g.vertices(cells(0, 6, 0)); }
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_buffer(vb, 3);  // the last frame's content first
        for (int i = 0; i < 4; i++) {
            const auto v = cells(i * 6, 6, i + g.frame, -5.5f);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb);
            if (how == 0) g.rewrite(v);
            else if (how == 1) g.gl.glBufferSubData(GL_ARRAY_BUFFER, 2 * 4 * 24, 4 * 4 * 24, &v[8]);
            else {
                auto* p = static_cast<Vtx*>(g.gl.glMapBufferOES(GL_ARRAY_BUFFER, kWriteOnly));
                if (p != nullptr) std::copy(v.begin(), v.begin() + 16, p);
                g.gl.glUnmapBufferOES(GL_ARRAY_BUFFER);
            }
            g.draw_buffer(vb, 6);
        }
        g.end_scene();
    }
};
struct Rewritten0 : RewrittenBuffer { Rewritten0() : RewrittenBuffer(0) {} };
struct Rewritten1 : RewrittenBuffer { Rewritten1() : RewrittenBuffer(1) {} };
struct Rewritten2 : RewrittenBuffer { Rewritten2() : RewrittenBuffer(2) {} };
CASE(Rewritten0, "buffer_rewritten_data")
CASE(Rewritten1, "buffer_rewritten_subdata")
CASE(Rewritten2, "buffer_rewritten_mapped")

struct GrowingBuffer : Case {  // buffers that change size between draws: the layer's copies are made in many sizes
    GLuint vb[2] = {};
    GrowingBuffer() { frames = 6; }
    void init(Game& g) override {
        for (GLuint& b : vb) b = g.vertices(cells(0, 1, 0));
    }
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 8; i++) {
            const GLuint b = vb[i & 1];
            const int quads = 1 + ((i * 5 + g.frame * 3) % 12);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, b);
            g.rewrite(cells(i * 3, quads, i, -6.0f + 0.1f * static_cast<float>(i)));
            g.draw_buffer(b, quads);
        }
        g.end_scene();
    }
};
CASE(GrowingBuffer, "buffer_changes_size")

struct RewrittenIndices : Case {  // an element buffer written again between draws of a static vertex buffer
    GLuint vb = 0, ib = 0;
    void init(Game& g) override {
        vb = g.vertices(cells(0, 24, 0));
        const auto idx = quad_indices(6);
        ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2, GL_DYNAMIC_DRAW);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
        g.layout(nullptr);
        for (int i = 0; i < 4; i++) {
            const auto idx = quad_indices(3 + i, i * 6 - (i > 2 ? 1 : 0));
            g.rewrite(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
            g.triangles(static_cast<int>(idx.size()));
        }
        g.end_scene();
    }
};
CASE(RewrittenIndices, "indices_rewritten")

struct ConstantAttributes : Case {  // a colour given once for a whole draw (glVertexAttrib4f), kept from frame to frame
    GLuint vb = 0;
    void init(Game& g) override {
        vb = g.vertices(cells(0, 24, 8));
        g.gl.glVertexAttrib4f(2, 0.2f, 0.9f, 0.4f, 1);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.gl.glDisableVertexAttribArray(2);
        g.draw_buffer(vb, 6);  // the last frame's colour
        g.gl.glVertexAttrib4f(2, 1, 0.1f * static_cast<float>(g.frame), 0.2f, 1);
        g.draw_buffer(vb, 6, 6);
        g.gl.glVertexAttrib4f(2, 0.1f, 0.3f, 1, 1);
        g.draw_buffer(vb, 6, 12);
        g.gl.glEnableVertexAttribArray(2);
        g.draw_buffer(vb, 6, 18);
        g.end_scene();
    }
};
CASE(ConstantAttributes, "constant_attributes")

// --- deletes

struct DeleteBoundBuffer : Case {  // findings B2: the buffer bound is deleted, the next arrays come from memory
    bool outside;
    GLuint dead = 0;
    explicit DeleteBoundBuffer(bool o) : outside(o) {}
    void kill(Game& g) {
        g.arrays();
        dead = g.vertices(cells(0, 6, 3));
        const auto idx = quad_indices(6);
        const GLuint ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
        g.layout(nullptr);
        if (!outside) g.triangles(36);
        const GLuint names[2] = {dead, ib};
        g.gl.glDeleteBuffers(2, names);  // (both are bound: both are unbound by it)
    }
    void from_memory(Game& g) {  // (the game knows 0 is bound: it does not say so)
        g.fill(cells(6, 12, g.frame));
        g.batch_idx = quad_indices(12);
        g.layout(g.batch.data());
        g.gl.glDrawElements(GL_TRIANGLES, 72, GL_UNSIGNED_SHORT, g.batch_idx.data());
        g.reuse_memory();
    }
    void between(Game& g) override {
        if (outside) kill(g);
    }
    void frame(Game& g) override {
        g.begin_scene();
        if (!outside) kill(g);
        from_memory(g);
        const GLuint again = g.vertices(cells(18, 6, 5));  // a new buffer (the driver may give the name again)
        g.draw_buffer(again, 6);
        g.gl.glDeleteBuffers(1, &again);
        g.end_scene();
    }
};
struct DeleteInside : DeleteBoundBuffer { DeleteInside() : DeleteBoundBuffer(false) {} };
struct DeleteOutside : DeleteBoundBuffer { DeleteOutside() : DeleteBoundBuffer(true) {} };
CASE(DeleteInside, "B2_bound_buffer_deleted_in_frame")
CASE(DeleteOutside, "B2_bound_buffer_deleted_between")

struct DeletedTexture : Case {  // a texture deleted while bound, its name perhaps used again
    GLuint tex = 0;
    void init(Game& g) override { tex = g.texture(8, 8, color_of(1)); }
    void frame(Game& g) override {
        g.begin_scene();
        g.gl.glBindTexture(GL_TEXTURE_2D, tex);
        g.draw_batch(cells(0, 8, 8));
        g.gl.glDeleteTextures(1, &tex);
        g.draw_batch(cells(8, 2, 8));  // (nothing bound: black)
        tex = g.texture(8, 8, color_of(g.frame + 2));
        g.draw_batch(cells(12, 8, 8));
        g.end_scene();
    }
};
CASE(DeletedTexture, "bound_texture_deleted")

struct DeletedFramebuffer : Case {  // a framebuffer whose attachment changed, deleted in the same frame; a new one
    GLuint fb = 0, a = 0, b = 0;
    void init(Game& g) override {
        a = g.empty_texture(64, 64);
        b = g.empty_texture(64, 64);
        fb = g.framebuffer(a, 0);
    }
    void paint(Game& g, float r, float gr, float bl) {
        g.gl.glViewport(0, 0, 64, 64);
        g.gl.glClearColor(r, gr, bl, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT);
    }
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.gl.glDisable(GL_SCISSOR_TEST);
        paint(g, 1, 0, 0.3f * static_cast<float>(g.frame));  // a red
        g.gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, b, 0);
        paint(g, 0, 1, 0);  // b green
        g.gl.glDeleteFramebuffers(1, &fb);
        g.begin_scene();
        g.gl.glBindTexture(GL_TEXTURE_2D, a);
        g.draw_batch(cells(0, 12, 8));
        g.gl.glBindTexture(GL_TEXTURE_2D, b);
        g.draw_batch(cells(12, 12, 8));
        g.end_scene();
        fb = g.framebuffer(a, 0);
    }
};
CASE(DeletedFramebuffer, "framebuffer_deleted_in_frame")

// --- textures

struct RewrittenTexture : Case {  // findings B3: a texture written again after it was drawn with
    enum { kImage, kSub, kCompressed, kCompressedSub, kCube, kMipmaps, kWays };
    int how;
    GLuint tex = 0;
    explicit RewrittenTexture(int h) : how(h) {}
    void write(Game& g, int n) {
        const Color c = color_of(n);
        if (how == kImage) g.image(GL_TEXTURE_2D, 0, 8, 8, c);
        else if (how == kSub) {
            g.gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 4, 2, 8, 12, GL_RGBA, GL_UNSIGNED_BYTE, Game::texels(8, 12, c).data());
        } else if (how == kCompressed) {
            const auto d = Game::blocks(16, 16, c);
            g.gl.glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB8_ETC2, 16, 16, 0, static_cast<GLsizei>(d.size()), d.data());
        } else if (how == kCompressedSub) {
            const auto d = Game::blocks(8, 12, c);
            g.gl.glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 4, 4, 8, 12, GL_COMPRESSED_RGB8_ETC2, static_cast<GLsizei>(d.size()), d.data());
        } else if (how == kCube) {
            g.image(GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, 8, 8, c);
        } else {
            g.image(GL_TEXTURE_2D, 0, 64, 64, c);
            g.gl.glGenerateMipmap(GL_TEXTURE_2D);
        }
    }
    GLenum target() const { return how == kCube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D; }
    void init(Game& g) override {
        g.gl.glGenTextures(1, &tex);
        g.gl.glBindTexture(target(), tex);
        if (how == kCube) {
            for (GLenum f = 0; f < 6; f++) g.image(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, 8, 8, color_of(static_cast<int>(f)));
        } else if (how == kSub) {
            g.image(GL_TEXTURE_2D, 0, 16, 16, {255, 255, 255});
        } else if (how == kCompressedSub) {
            const auto d = Game::blocks(16, 16, {255, 255, 255});
            g.gl.glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB8_ETC2, 16, 16, 0, static_cast<GLsizei>(d.size()), d.data());
        } else {
            write(g, 5);
        }
        g.params(target(), how == kMipmaps ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST);
        g.check("the texture made");
    }
    void frame(Game& g) override {
        g.begin_scene();
        const Prog& p = how == kCube ? g.cube : g.scene;
        g.use(p);
        g.camera_matrix(p);
        g.gl.glBindTexture(target(), tex);
        g.draw_batch(cells(0, 8, 8));  // the last frame's
        write(g, g.frame);
        g.draw_batch(cells(8, 8, 8));
        write(g, g.frame + 1);
        write(g, g.frame + 6);
        g.draw_batch(cells(16, 8, 8));
        g.end_scene();
    }
};
template <int K>
struct RewrittenTex : RewrittenTexture { RewrittenTex() : RewrittenTexture(K) {} };
using TexImage = RewrittenTex<RewrittenTexture::kImage>;
using TexSub = RewrittenTex<RewrittenTexture::kSub>;
using TexCompressed = RewrittenTex<RewrittenTexture::kCompressed>;
using TexCompressedSub = RewrittenTex<RewrittenTexture::kCompressedSub>;
using TexCube = RewrittenTex<RewrittenTexture::kCube>;
using TexMipmaps = RewrittenTex<RewrittenTexture::kMipmaps>;
CASE(TexImage, "B3_texture_teximage")
CASE(TexSub, "B3_texture_texsubimage")
CASE(TexCompressed, "B3_texture_compressed")
CASE(TexCompressedSub, "B3_texture_compressed_sub")
CASE(TexCube, "B3_texture_cube_face")
CASE(TexMipmaps, "B3_texture_mipmaps")

struct TextureParameters : Case {  // a texture's filter and wrap changed between draws
    GLuint tex = 0;
    void init(Game& g) override { tex = g.texture(2, 2, color_of(3)); }
    void wrapped(Game& g, int from) {
        auto v = cells(from, 8, 8);
        for (Vtx& p : v) p.u = p.u * 3 - 1;
        g.draw_batch(v);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.gl.glBindTexture(GL_TEXTURE_2D, tex);
        wrapped(g, 0);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        g.gl.glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        wrapped(g, 8);
        g.image(GL_TEXTURE_2D, 0, 2, 2, color_of(g.frame + 4));
        wrapped(g, 16);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        g.gl.glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        g.end_scene();
    }
};
CASE(TextureParameters, "texture_parameters")

// 0.6.8 (perf44; the owner: "not as crisp as I would prefer"): anisotropic filtering on the game's mipmapped textures. A
// street of a fine checker seen at a slant (mipmapped, LINEAR_MIPMAP_LINEAR) and walls of a texture without mipmaps. The
// option 4x in frame 0, 8x from frame 1 (changed between frames), off from frame 2; the game sets its own 2x on the street
// inside frame 1 (recorded: the right eye's replay must not put it back under the option's). The truth sets on its street
// what the layer is to: 4, 8 (the option's, higher than the game's 2), 2 (the game's own, kept with the option off), each
// at most the driver's most; the walls never. Both eyes' pictures must be the truth's, and the driver's values these.
// (0.6.7 and before: no such option; the street stays 1x: the values differ, and the pictures where the driver filters.)
struct Anisotropy : Case {
    GLuint street = 0, wall = 0;
    static float most() {
        GLfloat m = 0;
        ::glGetFloatv(0x84FF, &m);  // GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
        return m;
    }
    static float expect(int f) { return std::min(most(), f == 0 ? 4.0f : f == 1 ? 8.0f : 2.0f); }
    void init(Game& g) override {
        std::vector<std::uint8_t> d(64 * 64 * 4);
        for (int y = 0; y < 64; y++) {
            for (int x = 0; x < 64; x++) {
                const bool on = ((x / 2) + (y / 2)) % 2 == 0;
                std::uint8_t* p = &d[static_cast<size_t>(y * 64 + x) * 4];
                p[0] = on ? 240 : 20, p[1] = on ? 230 : 40, p[2] = on ? 200 : 70, p[3] = 255;
            }
        }
        g.gl.glGenTextures(1, &street);
        g.gl.glBindTexture(GL_TEXTURE_2D, street);
        g.gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, d.data());
        g.gl.glGenerateMipmap(GL_TEXTURE_2D);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        wall = g.texture(4, 4, color_of(5));
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
    }
    void between(Game& g) override {
        if (g.layer) {
#ifdef TVR_ANISOTROPY
            set_anisotropy(g.frame == 0 ? 4 : g.frame == 1 ? 8 : 1);
#endif
            return;
        }
        ::glBindTexture(GL_TEXTURE_2D, street);
        ::glTexParameterf(GL_TEXTURE_2D, 0x84FE, expect(g.frame));
        ::glBindTexture(GL_TEXTURE_2D, g.white);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.gl.glBindTexture(GL_TEXTURE_2D, street);
        if (g.frame == 1) {
            g.gl.glTexParameterf(GL_TEXTURE_2D, 0x84FE, 2.0f);  // the game's own
            if (!g.layer) ::glTexParameterf(GL_TEXTURE_2D, 0x84FE, expect(1));
        }
        const Color c{255, 255, 255};
        g.draw_batch({{-8, -2.5f, -3, 0, 0, c, 255}, {8, -2.5f, -3, 8, 0, c, 255}, {8, -2.5f, -80, 8, 77, c, 255},
                      {-8, -2.5f, -80, 0, 77, c, 255}});
        g.gl.glBindTexture(GL_TEXTURE_2D, wall);
        g.draw_batch(cells(0, 2, 3));
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        if (g.layer) {
            GLfloat on_street = 0, on_wall = 0;
            ::glBindTexture(GL_TEXTURE_2D, street);
            ::glGetTexParameterfv(GL_TEXTURE_2D, 0x84FE, &on_street);
            ::glBindTexture(GL_TEXTURE_2D, wall);
            ::glGetTexParameterfv(GL_TEXTURE_2D, 0x84FE, &on_wall);
            ::glBindTexture(GL_TEXTURE_2D, g.white);
            char t[200];
            if (most() < 2.0f) {
                std::snprintf(t, sizeof t, "the driver has no anisotropic filtering (at most %.0f): nothing proven", most());
            } else if (on_street != expect(g.frame) || on_wall != 1.0f) {
                std::snprintf(t, sizeof t, "frame %d: the street's anisotropy %.0f (want %.0f), the wall's %.0f (want 1)",
                              g.frame, on_street, expect(g.frame), on_wall);
            } else {
                t[0] = 0;
            }
            if (t[0] != 0 && g.error.empty()) g.error = t;
        }
        g.end_scene();
    }
};
CASE(Anisotropy, "anisotropy_on_the_game_textures")

// --- uniforms

struct KeptUniforms : Case {  // set once, kept; an array set whole, then one element, then fewer
    GLuint vb = 0;
    void extra(Game& g, int at, int n, float v) {
        std::vector<float> d(static_cast<size_t>(n) * 4);
        for (size_t i = 0; i < d.size(); i++) d[i] = v * static_cast<float>((i + static_cast<size_t>(at)) % 4) / 4;
        char name[32];
        std::snprintf(name, sizeof name, "Extra[%d]", at);
        g.gl.glUniform4fv(at == 0 ? g.scene.extra : g.gl.glGetUniformLocation(g.scene.name, name), n, d.data());
    }
    void init(Game& g) override {
        vb = g.vertices(cells(0, 24, 10));
        g.use(g.scene);
        g.gl.glUniform4f(g.scene.tint, 1, 0.8f, 0.6f, 1);
        extra(g, 0, 4, 0.2f);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_buffer(vb, 6);
        extra(g, 2, 1, 0.5f);  // one element
        g.draw_buffer(vb, 6, 6);
        extra(g, 0, 2, 0.6f);  // fewer than before
        g.gl.glUniform4f(g.scene.tint, 0.5f, 1, 1, 1);
        g.draw_buffer(vb, 6, 12);
        extra(g, 0, 4, 0.1f * static_cast<float>(g.frame + 1));
        g.draw_buffer(vb, 6, 18);
        g.end_scene();
    }
};
CASE(KeptUniforms, "uniforms_kept_and_array_elements")

struct NeverSetUniform : Case {  // a uniform no one set before, set after a draw
    void frame(Game& g) override {
        if (g.frame == 0) g.scene = g.program(Game::scene_vs(), Game::scene_fs()), g.start_values(g.scene);
        g.begin_scene();
        g.draw_batch(cells(0, 12, 10));
        const float v[16] = {0.3f, 0, 0, 0, 0, 0.2f, 0, 0, 0, 0, 0.4f, 0, 0.1f, 0.1f, 0, 0};
        g.gl.glUniform4fv(g.scene.extra, 4, v);
        g.draw_batch(cells(12, 12, 10));
        g.end_scene();
    }
};
CASE(NeverSetUniform, "uniform_first_set_after_a_draw")

struct ProgramsReplaced : Case {  // a program made, drawn with and deleted in a frame; another after it
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 2; i++) {
            Prog p = g.program(Game::scene_vs(), Game::scene_fs());
            g.start_values(p);
            g.camera_matrix(p);
            g.gl.glUniform4f(p.tint, i == 0 ? 1.0f : 0.3f, 1, 0.5f, 1);
            g.draw_batch(cells(i * 12, 12, 8));
            g.gl.glUseProgram(0);
            g.gl.glDeleteProgram(p.name);
        }
        g.end_scene();
    }
};
CASE(ProgramsReplaced, "programs_made_and_deleted")

// 0.6.5 (Spider-Man's lenses): the game's engine lists a program's uniforms, gives every one it knows no value for its
// default (a matrix: the identity, a vector: 0) and does it again with every material: between two draws of one program
// the layer's own matrix is overwritten. Both draws must still be each eye's.
float g_engine_keep_w = 0;  // (0.6.9 review: what the engine writes into vr_keep's w)
void engine_defaults(Game& g, const Prog& p, bool every_kind) {
    if (!g.layer) return;  // (the plain runs have none of the layer's uniforms)
    const GLint corr = g.gl.glGetUniformLocation(p.name, "vr_eye_corr");
    const GLint hide = g.gl.glGetUniformLocation(p.name, "vr_hide");
    if (corr >= 0) g.gl.glUniformMatrix4fv(corr, 1, GL_FALSE, Mat4::identity().m);
    if (hide >= 0 && every_kind) g.gl.glUniform4f(hide, 0, 0, 0, 0);
#ifndef TVR_NO_SELFIE_LIVE
    // (0.6.9 review: vr_keep, the selfie lens's, written by the engine too: a vector's default 0, or in the case below one
    // that is not; the eyes must never lose a piece for it)
    const GLint keep = g.gl.glGetUniformLocation(p.name, "vr_keep");
    if (keep >= 0 && every_kind) g.gl.glUniform4f(keep, 0, 0, 0, g_engine_keep_w);
#endif
    if (corr < 0 && g.error.empty()) g.error = "the layer's matrix is not in the program";
}
struct EngineDefaults : Case {
    GLuint vb = 0;
    void init(Game& g) override { vb = g.vertices(cells(0, 24, 3)); }
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 4; i++) {  // four materials of one program
            g.gl.glUniform4f(g.scene.tint, 1, 0.5f + 0.1f * static_cast<float>(i), 1, 1);
            engine_defaults(g, g.scene, true);
            g.draw_buffer(vb, 6, i * 6);
        }
        g.end_scene();
    }
};
CASE(EngineDefaults, "the_game_writes_its_default_over_the_eyes_matrix")
CASE(EngineDefaults, "the_game_writes_its_default_reshaped", true)

// The lenses' material (reflection_vp.glsl's names), skinned by the game: its own vertices, `wvp`, drawn after the body.
// `hide`: first person: the pieces within reach of his head joint are left out, the same material farther off stays.
struct Lenses : Case {
    Prog lens;
    GLint wvp = -1, world = -1;
    bool hide = false;
    static std::string vs() {
        return Game::head() +
               "#ifndef Shader_Android_GPUSkinning\n# define Shader_Android_GPUSkinning 0\n#endif\n"
               "uniform mat4 wvp; uniform mat4 world; uniform mat4 viewt;\n"
               "attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
               "varying vec2 vFakeSamplePoint;\n"
               "void main() { gl_Position = wvp * vec4(position, 1.0);\n"
               "  vFakeSamplePoint = (world * vec4(position, 1.0)).xy * 0.02 + 0.5; v_col = color; }\n";
    }
    static std::string fs() {
        return Game::head() + "varying vec2 vFakeSamplePoint;\n"
                              "void main() { gl_FragColor = vec4(v_col.rg, fract(vFakeSamplePoint.x * 4.0), 1.0); }\n";
    }
    void init(Game& g) override {
        lens = g.program(vs(), fs());
        wvp = g.gl.glGetUniformLocation(lens.name, "wvp");
        world = g.gl.glGetUniformLocation(lens.name, "world");
    }
    void piece(Game& g, int cell, float z) {  // one lens: its material set (the engine's defaults with it), then drawn
        const Mat4 w = move(0.3f, -0.2f, 0.1f);
        const Mat4 vp = g.layer ? g.view_projection() : g.corr * g.view_projection();
        g.matrix(wvp, vp * w);
        g.matrix(world, w);
        engine_defaults(g, lens, true);
        g.draw_quad(cell, color_of(cell), z);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 24, 3, -9.0f));
        g.use(lens);
        // (world places: cell 8's middle is (-1.0, 1.0) and cell 9's (1.6, 1.0) at z -6, moved by `w`)
        if (!hide || g.layer) piece(g, 8, -6.0f);
        if (!hide || g.layer) piece(g, 9, -6.0f);
        piece(g, 23, -6.0f);
        piece(g, 12, -6.0f);
        g.end_scene();
    }
};
CASE(Lenses, "his_masks_lenses")
CASE(Lenses, "his_masks_lenses_reshaped", true)
struct LensesHidden : Lenses {
    LensesHidden() { hide = true; }
    void frame(Game& g) override {
        Vtx q[2][4];
        cell_quad(q[0], 8, color_of(8));
        cell_quad(q[1], 9, color_of(9));
        // his head joint between the two, reach just over their corners
        const float at[3] = {0.5f * (q[0][0].x + q[1][1].x) + 0.3f, 0.5f * (q[0][0].y + q[0][2].y) - 0.2f, -5.9f};
        if (g.layer) set_hide_sphere(true, at, 2.9f);
        Lenses::frame(g);
        if (g.layer) set_hide_sphere(false, at, 0);
    }
};
CASE(LensesHidden, "his_masks_lenses_hidden_in_first_person")
#ifndef TVR_NO_SELFIE_LIVE
// 0.6.9 (review): the engine's default written into the selfie lens's vr_keep not zero (w 5: within 5 units of the world's
// origin alone): every piece of the reflective material must still be in both eyes, as the game draws them
struct LensesKeepWritten : Lenses {
    void frame(Game& g) override {
        g_engine_keep_w = 5.0f;
        Lenses::frame(g);
        g_engine_keep_w = 0;
    }
};
CASE(LensesKeepWritten, "his_masks_lenses_the_engine_writes_vr_keep")
#endif

// 0.6.9 (fix15; the owner's "shardy black shapes ... popping in and out" while swinging, logs_16; his 0.6.8 video: a band of
// pure black before the eyes): the lenses' material's second pass, its outline (silhouette_pass_vp/fp: the game's own
// vertices, `wvp`, no BoneMatrices; SilhouetteColor: black in the game). First person: the pieces within reach of his head
// joint (the lenses' frames) are left out whole as the lenses are, the same pass farther off stays; the head cut round
// where his head is drawn (set_fade) is elsewhere, as when the game's head stands off it. 0.6.8: only the head cut (drawn).
struct LensRims : Case {
    Prog rim;
    GLint wvp = -1, colour = -1;
    static std::string vs() {
        return Game::head() +
               "uniform mat4 wvp; uniform mat4 viewt; uniform float SilhouetteSize;\n"
               "attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
               "highp vec3 locP;\n"
               "void main() { locP = position; gl_Position = wvp * vec4(position, 1.0); v_col = color; }\n";
    }
    static std::string fs() {
        return Game::head() + "uniform vec4 SilhouetteColor;  // (the game's: a vec3)\n"
                              "void main() { gl_FragColor = vec4(SilhouetteColor.rgb * v_col.rgb, 1.0); }\n";
    }
    void init(Game& g) override {
        rim = g.program(vs(), fs());
        wvp = g.gl.glGetUniformLocation(rim.name, "wvp");
        colour = g.gl.glGetUniformLocation(rim.name, "SilhouetteColor");
        if ((wvp < 0 || colour < 0) && g.error.empty()) g.error = "no wvp or SilhouetteColor";
    }
    void piece(Game& g, int cell) {
        const Mat4 w = move(0.3f, -0.2f, 0.1f);
        const Mat4 vp = g.layer ? g.view_projection() : g.corr * g.view_projection();
        g.matrix(wvp, vp * w);
        g.gl.glUniform4f(colour, 1, 1, 1, 1);
        engine_defaults(g, rim, true);
        g.draw_quad(cell, color_of(cell), -6.0f);
    }
    void frame(Game& g) override {
        Vtx q[2][4];
        cell_quad(q[0], 8, color_of(8));
        cell_quad(q[1], 9, color_of(9));
        // his head joint as the game has it (LensesHidden's), reach just over the near pieces' corners
        const float at[3] = {0.5f * (q[0][0].x + q[1][1].x) + 0.3f, 0.5f * (q[0][0].y + q[0][2].y) - 0.2f, -5.9f};
        const float drawn[3] = {40.0f, 30.0f, -6.0f};  // where his head is drawn: off every piece
        const Mat4 view = camera_view(g.frame);
#ifdef TVR_HEAD_CUT
        if (g.layer) {
            Mat4 cut, ball;
            if (!head_cut_matrix(kProj, view, drawn, 0.5f, cut) && g.error.empty()) g.error = "no head cut made";
            set_fade(true, cut.m);
            if (!head_cut_matrix(kProj, view, at, 2.9f, ball) && g.error.empty()) g.error = "no lens ball made";
#ifdef TVR_LENS_BALL
            set_lens_ball(true, ball.m);
#endif
        }
#else
        (void)view;
        (void)at;
        (void)drawn;
#endif
        g.begin_scene();
        g.draw_batch(cells(0, 24, 3, -9.0f));
        g.use(rim);
        if (g.layer) piece(g, 8);
        if (g.layer) piece(g, 9);
        piece(g, 23);
        piece(g, 12);
        g.end_scene();
#ifdef TVR_HEAD_CUT
        if (g.layer) {
            set_fade(false, nullptr);
#ifdef TVR_LENS_BALL
            set_lens_ball(false, nullptr);
#endif
        }
#endif
    }
};
CASE(LensRims, "his_masks_lens_frames_hidden_in_first_person")
CASE(LensRims, "his_masks_lens_frames_hidden_in_first_person_reshaped", true)

// 0.6.8 the owner's "film grain" (0.6.7's video: a dot grid on the hand nearest his eyes). His body's programs (the
// game's character_vp: skinned into `locP`; character_fp: CharDiffuseColor) in first person: a hand 25 cm before the eyes
// (2.5 units here, 10 to a metre) is drawn WHOLE, every dot; what lies within the ball round his head joint (gl/head_cut.h)
// is left out whole, no dot of a pattern; the rest of the same draw stays. The truth leaves out the same ball by each
// fragment's own world place (another way to the same result); 0.6.7's layer thinned the hand out in a 4x4 dither.
struct HeadCut : Case {
    Prog body;
    GLint diffuse = -1, truth_cut = -1;
    bool on = true, defaults = false;
    static constexpr float kUnitsPerM = 10.0f;
    // his head joint and the ball's radius, in the camera's view space (units): a little below and ahead of the eye, so the
    // ball is in sight (in the game it is behind the eye's near plane but for his neck)
    static constexpr float kAt[3] = {0.0f, -0.55f, -1.4f};
    static constexpr float kR = 0.5f;
    static std::string vs(bool layer) {
        return Game::head() + "attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
                              "uniform mat4 ViewProjection; uniform mat4 World;\n" +
               std::string(layer ? "" : "varying highp vec3 v_world;\n") +
               "highp vec3 locP;\n"
               "void main() { locP = (World * vec4(position, 1.0)).xyz; gl_Position = ViewProjection * vec4(locP, 1.0);\n"
               "  v_uv = texcoord; v_col = color;" + std::string(layer ? "" : " v_world = locP;") + " }\n";
    }
    static std::string fs(bool layer) {
        return Game::head() + "uniform vec4 CharDiffuseColor;\n" +
               std::string(layer ? "void main() {"
                                 : "varying highp vec3 v_world; uniform highp vec4 Cut;\n"
                                   "void main() { if (Cut.w > 0.0 && distance(v_world, Cut.xyz) < Cut.w) discard;") +
               " gl_FragColor = v_col * CharDiffuseColor; }\n";
    }
    void init(Game& g) override {
        body = g.program(vs(g.layer), fs(g.layer));
        diffuse = g.gl.glGetUniformLocation(body.name, "CharDiffuseColor");
        truth_cut = g.gl.glGetUniformLocation(body.name, "Cut");
        if (diffuse < 0 && g.error.empty()) g.error = "no CharDiffuseColor";
        if (!g.layer && truth_cut < 0 && g.error.empty()) g.error = "no Cut in the truth's program";
    }
    // a quad in the camera's view space (x0..x1, y0..y1 at depth z) to the world
    static std::vector<Vtx> quad(const Mat4& to_world, float x0, float x1, float y0, float y1, float z, Color c) {
        std::vector<Vtx> v(4);
        const float at[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
        for (int k = 0; k < 4; k++) {
            const float p[4] = {at[k][0], at[k][1], z, 1};
            float w[3];
            for (int i = 0; i < 3; i++) w[i] = to_world.at(i, 0) * p[0] + to_world.at(i, 1) * p[1] + to_world.at(i, 2) * p[2] + to_world.at(i, 3);
            v[static_cast<size_t>(k)] = {w[0], w[1], w[2], static_cast<float>(k & 1), static_cast<float>(k >> 1), c, 255};
        }
        return v;
    }
    void frame(Game& g) override {
        const Mat4 view = camera_view(g.frame);
        Mat4 to_world;
        invert(view, to_world);
        float at[3];
        for (int i = 0; i < 3; i++) at[i] = to_world.at(i, 0) * kAt[0] + to_world.at(i, 1) * kAt[1] + to_world.at(i, 2) * kAt[2] + to_world.at(i, 3);
        if (g.layer) {
#ifdef TVR_HEAD_CUT
            Mat4 cut;
            const bool made = head_cut_matrix(kProj, view, at, kR, cut);
            if (!made && g.error.empty()) g.error = "head_cut_matrix refused the camera";
            set_fade(on && made, cut.m);
#else
            // 0.6.7's way (tasm2vr.cpp: window depths of 0.17 and 0.33 m straight ahead, the game's projection)
            const auto depth = [](float m) {
                const float vz = -m * kUnitsPerM;
                return 0.5f * (kProj.at(2, 2) * vz + kProj.at(2, 3)) / -vz + 0.5f;
            };
            set_fade(on, depth(0.17f), depth(0.33f));
#endif
        }
        g.begin_scene();
        g.draw_batch(cells(0, 24, 3, -9.0f));  // the city behind
        g.use(body);
        g.start_values(body);
        g.camera_matrix(body);
        g.gl.glUniform4f(diffuse, 1, 1, 1, 1);
        if (!g.layer) g.gl.glUniform4f(truth_cut, at[0], at[1], at[2], on ? kR : 0.0f);
        const auto engine = [&] {  // the engine's default for a matrix it has no value for: the identity, at each material
            if (!defaults || !g.layer) return;
            const GLint c = g.gl.glGetUniformLocation(body.name, "vr_cut");
            if (c >= 0) g.gl.glUniformMatrix4fv(c, 1, GL_FALSE, Mat4::identity().m);
        };
        // his neck and shoulders: through the ball (a disc of it left out)
        engine();
        g.draw_batch(quad(to_world, -0.9f, 0.9f, -1.15f, 0.05f, -1.4f, {200, 40, 40}));
        // his hand 25 cm before the eyes, and a forearm reaching to it
        engine();
        g.draw_batch(quad(to_world, 0.3f, 1.3f, 0.2f, 1.0f, -0.25f * kUnitsPerM, {230, 160, 50}));
        engine();
        g.draw_batch(quad(to_world, -1.4f, -0.4f, 0.3f, 1.1f, -0.22f * kUnitsPerM, {210, 30, 160}));
        g.end_scene();
        if (g.layer) {
#ifdef TVR_HEAD_CUT
            set_fade(false, nullptr);
#else
            set_fade(false, 0, 0);
#endif
        }
    }
};
CASE(HeadCut, "his_head_cut_at_the_eyes_hands_whole")
CASE(HeadCut, "his_head_cut_at_the_eyes_hands_whole_reshaped", true)
struct HeadCutOff : HeadCut {
    HeadCutOff() { on = false; }
};
CASE(HeadCutOff, "his_head_cut_off_all_of_him_drawn")
struct HeadCutDefaults : HeadCut {
    HeadCutDefaults() { defaults = true; }
};
CASE(HeadCutDefaults, "his_head_cut_the_game_writes_its_default_over_it")

// 0.6.8 (set_head_follow): the phone's selfie lens's own frame (held, drawn with no eye's matrix). skin_ik draws his head
// turned to the player's look; the lenses (this material, which the game skins at ITS head joint) are drawn moved as his
// head was: the pieces within reach of the game's head moved by the head's move, the same material farther off where it
// is. The truth: the near pieces drawn with the move in their world-view-projection (their `world`, which the material
// colours by, unmoved, as the layer leaves it).
struct LensesFollow : Lenses {
    static bool s_truth_moved;
    static Mat4 s_move;  // (world)
    static float s_at[3];
    static constexpr float kReach = 2.9f;
    // his head joint as the game has it: between the two near pieces (as LensesHidden's), reach just over their corners
    static void head_at(float at[3]) {
        Vtx q[2][4];
        cell_quad(q[0], 8, color_of(8));
        cell_quad(q[1], 9, color_of(9));
        at[0] = 0.5f * (q[0][0].x + q[1][1].x) + 0.3f;
        at[1] = 0.5f * (q[0][0].y + q[0][2].y) - 0.2f;
        at[2] = -5.9f;
    }
    void moved_piece(Game& g, int cell, bool near) {
        const Mat4 w = move(0.3f, -0.2f, 0.1f);
        const Mat4 vp = g.layer ? g.view_projection() : g.corr * g.view_projection();
        g.matrix(wvp, near && !g.layer && s_truth_moved ? vp * s_move * w : vp * w);
        g.matrix(world, w);
        engine_defaults(g, lens, true);
        g.draw_quad(cell, color_of(cell), -6.0f);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 24, 3, -9.0f));
        g.use(lens);
        moved_piece(g, 8, true);
        moved_piece(g, 9, true);
        moved_piece(g, 23, false);
        moved_piece(g, 12, false);
        g.end_scene();
    }
};
bool LensesFollow::s_truth_moved = false;
Mat4 LensesFollow::s_move = Mat4::identity();
float LensesFollow::s_at[3] = {0, 0, 0};

// The engine's plain textured material (an interface's names) in the scene, through the game's camera: the scene's.
struct InterfaceNamesInScene : Case {
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 12, 3));
        g.use(g.ui);
        g.camera_matrix(g.ui);
        g.draw_batch(cells(12, 12, 5));
        g.end_scene();
        g.draw_ui(20, 20, 40, {200, 30, 30}, 200);
    }
};
CASE(InterfaceNamesInScene, "a_program_named_as_the_interfaces_in_the_scene")

// The scene's depth copied for each eye (the hands' touch, the motion images): with the eyes' areas, of their columns.
struct DepthCopied : Case {
    void init(Game& g) override {  // (a sized depth format: ANGLE takes an unsized one for another than the copy's)
        GLuint rb = 0;
        g.gl.glGenRenderbuffers(1, &rb);
        g.gl.glBindRenderbuffer(GL_RENDERBUFFER, rb);
        g.gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, g.w, g.h);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 24; i++) g.draw_batch(cells(i, 1, i, -5.0f - 0.35f * static_cast<float>(i % 7)));
        g.end_scene();
    }
};
CASE(DepthCopied, "the_depth_copied_for_each_eye", true)

// --- passes and state

struct TwoCameras : Case {  // the port's callback gives each camera its matrices, the second one's last
    static Mat4 second() { return camera_view(0) * turn_y(0.5f); }
    static bool is_second(const Mat4& view) { return view.at(0, 2) > 0.3f; }
    static bool source(const Camera& cam, Mat4 corr[2]);
    static Mat4 pair(bool second_one, int eye) { return second_one ? move(eye == 0 ? 0.1f : -0.2f, 0, 0) : eye_matrix(eye); }
    static bool s_same;
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 12, 0));
        for (int part = 0; part < 2; part++) {
            Mat4 vp = kProj * second();
            if (!g.layer) vp = (s_same ? Mat4::identity() : pair(true, g_truth_eye)) * vp;
            g.matrix(g.scene.vp, vp);
            g.draw_batch(cells(part == 0 ? 12 : 6, 6, 4, -8));
            if (part == 1) break;
            g.camera_matrix(g.scene);
            g.draw_batch(cells(18, 3, 9));
        }
        g.end_scene();
    }
    static int g_truth_eye;
};
bool TwoCameras::s_same = false;
int TwoCameras::g_truth_eye = 0;
bool TwoCameras::source(const Camera& cam, Mat4 corr[2]) {
    for (int e = 0; e < 2; e++) corr[e] = s_same ? Mat4::identity() : pair(is_second(cam.view), e);
    return true;
}
CASE(TwoCameras, "two_cameras", false, &TwoCameras::source)

// 0.6.10 (body64; the owner on 0.6.9: "The dither fade on the body ... like Jak and Daxter, our port there"; his videos: torn
// red ribbons and blue thigh shells before the eyes): the near-eye fade (gl/head_cut.h near_fade_*, option near_fade) in his
// body's programs: each dot shown by its distance to THIS eye (gone under 10 cm, whole from 22 cm), the near plane's depth
// (0 there), the soft edge of his head's ball, ONE 4x4 ordered dither (the Jak and Daxter port's table). The truth works it
// out by each fragment's own world place and the eye's own place (the left eye 4 cm left of the camera, the right 4 cm
// right, both at the camera with one view), its threshold by a lookup of the table: both eyes, in two passes and (the
// "multiview_" entry) both eyes at once. Off (NearFadeOff): 0.6.9's hard cuts, the ball and 12 cm of depth.
struct NearFade : Case {
    Prog body;
    GLint diffuse = -1, u_ball = -1, u_eye = -1, u_reach = -1, u_cam = -1, u_fwd = -1;
    bool near_on = true, marked = false;
    // (1.0.0 body_parts hands only: gl/skin_ik.cpp kPartHideHands 20 on a tenth of the skin: hidden as kPartHide's 2 on all)
    float hide_mark = 2.0f, hide_weight = 1.0f;
    float ring_mark = 0;  // 1.0.0 (skin_ik.h TVR_ARM_RINGS): the mark [11], slot + 1 + q
    static constexpr float kUnitsPerM = 10.0f;
    static constexpr float kAt[3] = {0.0f, -0.55f, -1.4f};  // his head joint (the camera's view space), as HeadCut's
    static constexpr float kR = 0.5f;
    static constexpr float kH = 0.4f;  // the eyes' half offset (eye_matrix: the left eye's view moved right, the right's left)
    static std::string vs(bool layer) {
        return Game::head() + "attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
                              "uniform mat4 ViewProjection; uniform mat4 World;\n" +
               std::string(layer ? "" : "varying highp vec3 v_world;\n") +
               "highp vec3 locP;\n"
               "void main() { locP = (World * vec4(position, 1.0)).xyz; gl_Position = ViewProjection * vec4(locP, 1.0);\n"
               "  v_uv = texcoord; v_col = color;" + std::string(layer ? "" : " v_world = locP;") + " }\n";
    }
    static std::string fs(bool layer, bool near_on) {
        if (layer) return Game::head() + "uniform vec4 CharDiffuseColor;\nvoid main() { gl_FragColor = v_col * CharDiffuseColor; }\n";
        const std::string head = Game::head() + "uniform vec4 CharDiffuseColor;\nvarying highp vec3 v_world;\n"
                                 "uniform highp vec4 Ball; uniform highp vec4 EyeAt; uniform highp vec4 Reach;\n"
                                 "uniform highp vec4 CamAt; uniform highp vec4 Fwd;\n";
        if (!near_on) {  // 0.6.9: the ball and 12 cm of depth, both hard
            return head + "void main() { if (distance(v_world, Ball.xyz) < Ball.w || dot(v_world - CamAt.xyz, Fwd.xyz) < 1.2) discard;\n"
                          " gl_FragColor = v_col * CharDiffuseColor; }\n";
        }
        std::string table = "highp float thr(highp vec2 f) { highp vec2 o = mod(floor(f), 4.0); highp float i = o.x + 4.0 * o.y;\n";
        const int jak[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        for (int i = 0; i < 16; i++) {
            char t[96];
            std::snprintf(t, sizeof t, "  if (i < %d.5) return %d.5 / 16.0;\n", i, jak[i]);
            table += t;
        }
        table += "  return 2.0; }\n";
        return head + table +
               "void main() {\n"
               "  highp float s = clamp((distance(v_world, Ball.xyz) - Ball.w) / (0.3 * Ball.w), 0.0, 1.0);\n"
               "  s *= clamp((distance(v_world, EyeAt.xyz) - Reach.x) / (Reach.y - Reach.x), 0.0, 1.0);\n"
               "  s *= clamp((dot(v_world - CamAt.xyz, Fwd.xyz) - Reach.z) / (Reach.x - Reach.z), 0.0, 1.0);\n"
               "  if (s < 1.0 && s < thr(gl_FragCoord.xy)) discard;\n"
               "  gl_FragColor = v_col * CharDiffuseColor; }\n";
    }
    void init(Game& g) override {
        std::string vertex = vs(g.layer);
        // Synthetic skin. Only the far green quad has the hidden-part weight.
        char weights[96];
        std::snprintf(weights, sizeof weights, "#define SkinWeights vec4(step(0.7, color.g) * %.4f,0.,0.,0.)\n", hide_weight);
        if (marked && g.layer) vertex.insert(vertex.find("void main()"),
            "\n#define MEDIUMP mediump\nattribute MEDIUMP vec4 SkinIndices;\n"
            "uniform mat4 BoneMatrices[1];\n" + std::string(weights) +
            "#define WeightMask vec4(1.)\n");
        body = g.program(vertex, fs(g.layer, near_on));
        diffuse = g.gl.glGetUniformLocation(body.name, "CharDiffuseColor");
        u_ball = g.gl.glGetUniformLocation(body.name, "Ball");
        u_eye = g.gl.glGetUniformLocation(body.name, "EyeAt");
        u_reach = g.gl.glGetUniformLocation(body.name, "Reach");
        u_cam = g.gl.glGetUniformLocation(body.name, "CamAt");
        u_fwd = g.gl.glGetUniformLocation(body.name, "Fwd");
        if (diffuse < 0 && g.error.empty()) g.error = "no CharDiffuseColor";
        if (!g.layer && (u_ball < 0 || u_cam < 0 || u_fwd < 0) && g.error.empty()) g.error = "no truth's uniforms";
    }
    static std::vector<Vtx> quad4(const Mat4& to_world, const float (*at)[3], Color c) {  // 4 corners (view space)
        std::vector<Vtx> v(4);
        for (int k = 0; k < 4; k++) {
            float w[3];
            for (int i = 0; i < 3; i++) w[i] = to_world.at(i, 0) * at[k][0] + to_world.at(i, 1) * at[k][1] + to_world.at(i, 2) * at[k][2] + to_world.at(i, 3);
            v[static_cast<size_t>(k)] = {w[0], w[1], w[2], static_cast<float>(k & 1), static_cast<float>(k >> 1), c, 255};
        }
        return v;
    }
    void frame(Game& g) override {
        const Mat4 view = camera_view(g.frame);
        Mat4 to_world;
        invert(view, to_world);
        const auto world = [&](const float q[3], float w[3]) {
            for (int i = 0; i < 3; i++) w[i] = to_world.at(i, 0) * q[0] + to_world.at(i, 1) * q[1] + to_world.at(i, 2) * q[2] + to_world.at(i, 3);
        };
        float at[3];
        world(kAt, at);
        if (g.layer) {
            Mat4 cut, low{}, low2{};
            bool made = head_cut_matrix(kProj, view, at, kR, cut);
            if (near_on) {
#ifdef TVR_NEAR_FADE
                float gone = 0, full = 0;
                near_fade_reach(kProj, kUnitsPerM, gone, full);
                made = made && near_fade_params(cut, gone, full, kH, true) && near_fade_camera(view, kProj, at, 0.0f, low2);
#else
                made = false;
                if (g.error.empty()) g.error = "no near fade (gl/head_cut.h before 0.6.10)";
#endif
            } else {
                eye_clearance(cut, kProj, kUnitsPerM);  // (0.6.9's way, as tasm2vr.cpp makes it with near_fade off)
            }
            if (!made && g.error.empty()) g.error = "the cut's matrices refused the camera";
            set_fade(made, cut.m);
            set_low_fade(made && near_on, low.m, low2.m);
        }
        g.begin_scene();
        g.draw_batch(cells(0, 24, 3, -9.0f));  // the city behind
        g.use(body);
        g.start_values(body);
        g.camera_matrix(body);
        g.gl.glUniform4f(diffuse, 1, 1, 1, 1);
        if (!g.layer) {
            // the eye's own place: the left eye (0) 4 cm to the camera's left, the right one 4 cm to its right; one view: the camera
            const float ex = TwoCameras::s_same ? 0.0f : TwoCameras::g_truth_eye == 0 ? -kH : kH;
            const float eq[3] = {ex, 0, 0}, o[3] = {0, 0, 0}, f[3] = {0, 0, -1};
            float ew[3], cw[3], fw[3];
            world(eq, ew);
            world(o, cw);
            world(f, fw);
            g.gl.glUniform4f(u_ball, at[0], at[1], at[2], kR);
            if (u_eye >= 0) g.gl.glUniform4f(u_eye, ew[0], ew[1], ew[2], 0);
            // gone 10 cm, whole from 22 cm, the near plane (kProj's) 0.5: in units, 10 a metre
            if (u_reach >= 0) g.gl.glUniform4f(u_reach, 1.0f, 2.2f, 0.5f, 0);
            g.gl.glUniform4f(u_cam, cw[0], cw[1], cw[2], 0);
            g.gl.glUniform4f(u_fwd, fw[0] - cw[0], fw[1] - cw[1], fw[2] - cw[2], 0);
        }
        if (marked && g.layer) {
            Mat4 mark = Mat4::identity();
            mark.at(3,1) = hide_mark;
            mark.at(3,2) = ring_mark;
            const GLint bones = g.gl.glGetUniformLocation(body.name, "BoneMatrices[0]");
            if (bones < 0) g.error = "skin marks not injected";
            g.gl.glUniformMatrix4fv(bones, 1, GL_FALSE, mark.m);
        }
        // his neck and shoulders through his head's ball; a hand 16 cm before the eyes; a forearm from the near plane to
        // 30 cm; a band at the near plane's edge (6 cm, across the view's bottom); a hand at 30 cm (whole)
        const float neck[4][3] = {{-0.9f, -1.15f, -1.4f}, {0.9f, -1.15f, -1.4f}, {-0.9f, 0.05f, -1.4f}, {0.9f, 0.05f, -1.4f}};
        const float hand[4][3] = {{0.3f, 0.2f, -1.6f}, {1.3f, 0.2f, -1.6f}, {0.3f, 1.0f, -1.6f}, {1.3f, 1.0f, -1.6f}};
        const float arm[4][3] = {{-1.6f, 0.3f, -0.55f}, {-0.4f, 0.3f, -3.0f}, {-1.6f, 1.1f, -0.55f}, {-0.4f, 1.1f, -3.0f}};
        const float band[4][3] = {{-0.96f, -0.54f, -0.6f}, {0.96f, -0.54f, -0.6f}, {-0.96f, -0.3f, -0.6f}, {0.96f, -0.3f, -0.6f}};
        const float far[4][3] = {{-0.5f, -0.9f, -3.0f}, {0.2f, -0.9f, -3.0f}, {-0.5f, -0.4f, -3.0f}, {0.2f, -0.4f, -3.0f}};
        const std::pair<const float (*)[3], Color> parts[] = {
            {neck, {200, 40, 40}}, {hand, {230, 160, 50}}, {arm, {210, 30, 160}}, {band, {40, 60, 200}}, {far, {60, 200, 90}}};
        for (const auto& pc : parts) {
            if (marked && !g.layer && pc.first == far) continue;
            std::vector<Vtx> q = quad4(to_world, pc.first, pc.second);
            std::swap(q[2], q[3]);  // (corners 0 1 3 2: the batch's 0 1 2 0 2 3)
            g.draw_batch(q);
        }
        g.end_scene();
        if (g.layer) {
            set_fade(false, nullptr);
            set_low_fade(false, nullptr, nullptr);
        }
    }
};
struct MarkedFade : NearFade { MarkedFade() { marked = true; } };
struct MarkedHard : MarkedFade { MarkedHard() { near_on = false; } };
struct MarkedHands : MarkedFade { MarkedHands() { hide_mark = 20.0f, hide_weight = 0.1f; } };
struct MarkedHandsHard : MarkedHands { MarkedHandsHard() { near_on = false; } };
// 1.0.0: an arm's piece at the eyes (q at its least) is gone whole, by its bone's mark alone (its dots are 30 cm off)
struct MarkedRing : MarkedFade { MarkedRing() { hide_mark = 0.0f, ring_mark = 25.02f; } };
CASE(MarkedRing, "arm_rings_both_eyes")
CASE(MarkedFade, "body_parts_both_eyes")
CASE(MarkedHard, "body_parts_hard_both_eyes")
CASE(MarkedHands, "body_parts_hands_only_tenth_both_eyes")
CASE(MarkedHandsHard, "body_parts_hands_only_tenth_hard_both_eyes")
CASE(NearFade, "his_body_near_fade_both_eyes")
CASE(NearFade, "his_body_near_fade_both_eyes_reshaped", true)
struct NearFadeOff : NearFade {
    NearFadeOff() { near_on = false; }
};
CASE(NearFadeOff, "his_body_near_fade_off_the_hard_cuts")

// 0.6.4 (vr/eye_frustum.h): each eye the game's own frustum from the eye's place. The layer gets the port's matrices from
// the port's own function, made from the camera it split off the frame's view-projection (as on the headset: the
// callback, the projection's y sign found from the split view's up); the truth draws each eye with that eye's own camera,
// made directly (P T(-t) V: no matrix of the layer's in it). Walls at 1.5, 4 and 12 units; the sky drawn as the game's
// skybox is (its turn alone, xyww at the far plane): it must stay put between the eyes. A GL-like camera and one like
// TASM2's (looking along +Z, its projection turning y over). The eyes 50 units apart: up to 16 dots of parallax.
template <bool kTasm>
struct GameFrustum : Case {
    static constexpr float kHalf = 0.25f;  // an eye's offset from the camera (the game's units, along its x)
    Prog sky;
    std::vector<Vtx> walls[3], sky_cells;
    static Mat4 proj() {
        if (!kTasm) return kProj;
        const float n = 0.5f, f = 200.0f;
        Mat4 p{};
        p.at(0, 0) = 1 / 1.6f;
        p.at(1, 1) = -1 / 0.9f;
        p.at(2, 2) = (f + n) / (f - n);
        p.at(2, 3) = -2 * f * n / (f - n);
        p.at(3, 2) = 1;
        return p;
    }
    static Mat4 view(int frame, int eye) {  // eye -1: the camera itself
        Mat4 v = camera_view(frame);
        if (kTasm) {  // its view looks along +Z
            for (int c = 0; c < 4; c++) v.at(2, c) = -v.at(2, c);
        }
        return eye < 0 ? v : move(eye == 0 ? kHalf : -kHalf, 0, 0) * v;
    }
    static Mat4 turn_only(Mat4 v) {
        v.at(0, 3) = v.at(1, 3) = v.at(2, 3) = 0;
        return v;
    }
    static bool source(const Camera& cam, Mat4 corr[2]) {
        // the projection's y sign as learn_projection_y finds it: the split view's up against the camera's (the world's y:
        // the camera turns about y alone)
        const float proj_y = cam.view.at(1, 1) > 0 ? 1.0f : -1.0f;
        for (int e = 0; e < 2; e++) {
            const float off[3] = {e == 0 ? -kHalf : kHalf, 0, 0};  // (metres in the port; here 1 unit a metre)
            corr[e] = Mat4::identity();
            if (!TwoCameras::s_same && !game_frustum_correction(cam.projection, cam.forward, proj_y, off, 1.0f, corr[e])) {
                return false;
            }
        }
        return true;
    }
    void init(Game& g) override {
        sky = g.program(Game::head() + "attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
                                       "uniform mat4 WorldViewProjectionMatrix;\n"
                                       "void main() { vec4 p = WorldViewProjectionMatrix * vec4(position, 1.0);\n"
                                       "  gl_Position = p.xyww; gl_Position.z *= 0.99999; v_uv = texcoord; v_col = color; }\n",
                        Game::scene_fs());
        g.start_values(sky);
        walls[0] = cells(0, 24, 0, -12.0f);
        walls[1] = cells(3, 14, 4, -4.0f);
        walls[2] = cells(8, 6, 9, -1.5f);
        sky_cells = cells(0, 24, 2, -1.0f);
    }
    void frame(Game& g) override {
        const int eye = g.layer || TwoCameras::s_same ? -1 : TwoCameras::g_truth_eye;
        g.begin_scene();
        g.matrix(g.scene.vp, proj() * view(g.frame, eye));
        for (const auto& w : walls) g.draw_batch(w);
        g.use(sky);
        g.matrix(sky.vp, proj() * turn_only(view(g.frame, -1)));  // (the eye's turn is the camera's: the same sky)
        g.draw_batch(sky_cells);
        g.use(g.scene);
        g.end_scene();
    }
};
struct GameFrustumGl : GameFrustum<false> {};
struct GameFrustumTasm : GameFrustum<true> {};
CASE(GameFrustumGl, "game_frustum_eyes_gl", false, &GameFrustumGl::source)
CASE(GameFrustumTasm, "game_frustum_eyes_tasm2", false, &GameFrustumTasm::source)
CASE(GameFrustumTasm, "game_frustum_eyes_tasm2_reshaped", true, &GameFrustumTasm::source)

// 1.0.1 (item 2, small_draws_next): the game's camera and walls with one small thing ahead of the camera, above the view's
// middle: the layer's list must hold it (its 6 indices, its place in the world, its size, how far ahead) and no wall.
bool g_small_thing = false;  // (the layer's frame had it: run_layer looks for it)
struct SmallThing : GameFrustum<true> {
    static constexpr float kHalfSize = 0.04f, kAhead = 2.0f, kUp = 0.3f;
    static inline float s_at[3] = {0, 0, 0};
    void frame(Game& g) override {
        const int eye = g.layer || TwoCameras::s_same ? -1 : TwoCameras::g_truth_eye;
        g.begin_scene();
        g.matrix(g.scene.vp, proj() * view(g.frame, eye));
        for (const auto& w : walls) g.draw_batch(w);
        Mat4 back;  // (the camera's frame to the world)
        if (!invert(view(g.frame, -1), back)) return;
        std::vector<Vtx> quad = cells(0, 1, 5, 0.0f);
        const float c[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const float up = proj().at(1, 1) < 0 ? -1.0f : 1.0f;
        for (int i = 0; i < 4; i++) {
            const float v[4] = {c[i][0] * kHalfSize, up * (kUp + c[i][1] * kHalfSize), kAhead, 1};
            float w[3];
            for (int r = 0; r < 3; r++) w[r] = back.at(r, 0) * v[0] + back.at(r, 1) * v[1] + back.at(r, 2) * v[2] + back.at(r, 3);
            quad[static_cast<size_t>(i)].x = w[0], quad[static_cast<size_t>(i)].y = w[1], quad[static_cast<size_t>(i)].z = w[2];
        }
        for (int r = 0; r < 3; r++) s_at[r] = back.at(r, 1) * up * kUp + back.at(r, 2) * kAhead + back.at(r, 3);
        g.draw_batch(quad);
        g.end_scene();
        g_small_thing = g.layer;
    }
};
CASE(SmallThing, "small_thing_listed", false, &GameFrustum<true>::source)

// 0.6.9 (multiview R3, option eye_frustum): each eye drawn with its own off-axis frustum, its columns of the one frustum's
// picture (tasm2vr.cpp crop_eyes: gl/scene_size.h crop_map in front of the eye's matrix) over the whole of the scene's
// picture; the god rays' centre the game works out itself (its radial blur's `center`, texture space) mapped the same way by
// the layer for each eye, live and in the right eye's replay (set_eye_crop), whether the game set it this frame or not. The
// truth draws each eye with its own camera and its own frustum (S P T(-t) V), the centre mapped by hand.
struct EyeCrop : GameFrustum<true> {
    static constexpr int kUnion = 280;  // the one frustum's picture as 0.6.8 drew it: kSW columns of it each eye's
    static bool s_off;                  // the layer not told (the mutation: the centre must then be wrong)
    static void maps(float a[2], float b[2]) {
        crop_map(0, kSW, kUnion, a[0], b[0]);
        crop_map(kUnion - kSW, kUnion, kUnion, a[1], b[1]);
    }
    static Mat4 crop(int eye) {
        float a[2], b[2];
        maps(a, b);
        Mat4 s = Mat4::identity();
        s.at(0, 0) = a[eye];
        s.at(0, 3) = b[eye];
        return s;
    }
    static bool source(const Camera& cam, Mat4 corr[2]) {
        if (!GameFrustum<true>::source(cam, corr)) return false;
        float a[2], b[2];
        maps(a, b);
        if (TwoCameras::s_same) {
            set_eye_crop(false, nullptr, nullptr);
            return true;
        }
        for (int e = 0; e < 2; e++) corr[e] = crop(e) * corr[e];
        set_eye_crop(!s_off, a, b);
        return true;
    }
    Prog rays;
    GLint center = -1, strength = -1, wvp = -1;
    void init(Game& g) override {
        GameFrustum<true>::init(g);
        rays = g.program(Game::head() + "attribute vec3 position; attribute vec2 texcoord;\n"
                                        "uniform mat4 wvp; uniform vec2 center; uniform vec2 strength; varying highp vec2 v_c;\n"
                                        "void main() { gl_Position = wvp * vec4(position, 1.0); v_uv = texcoord; v_c = center;\n"
                                        "  v_col = vec4(strength.x * 0.0001); }\n",
                         Game::head() + "varying highp vec2 v_c;\n"
                                        "void main() { float d = distance(v_uv, v_c);\n"
                                        "  gl_FragColor = vec4(d < 0.08 ? 0.8 : 0.0, d < 0.04 ? 0.6 : 0.0, 0.0, 0.0) + v_col; }\n");
        center = g.gl.glGetUniformLocation(rays.name, "center");
        strength = g.gl.glGetUniformLocation(rays.name, "strength");
        wvp = g.gl.glGetUniformLocation(rays.name, "wvp");
        if (center < 0 || strength < 0 || wvp < 0) g.error = "the god rays' program has not its uniforms";
    }
    void frame(Game& g) override {
        const int eye = g.layer || TwoCameras::s_same ? -1 : TwoCameras::g_truth_eye;
        const Mat4 s = eye < 0 ? Mat4::identity() : crop(eye);
        g.begin_scene();
        g.matrix(g.scene.vp, s * proj() * view(g.frame, eye));
        for (const auto& w : walls) g.draw_batch(w);
        g.use(sky);
        g.matrix(sky.vp, s * proj() * turn_only(view(g.frame, -1)));
        g.draw_batch(sky_cells);
        // the god rays: their centre set by the game in some frames only (the others: the value it had)
        g.use(rays);
        if (g.frame % 2 == 0) {
            float c = 0.3f + 0.08f * static_cast<float>(g.frame);
            if (eye >= 0) {
                float a[2], b[2];
                maps(a, b);
                c = crop_u(c, a[eye], b[eye]);
            }
            g.gl.glUniform2f(center, c, 0.55f);
            g.gl.glUniform2f(strength, 0.5f, 0.5f);
        }
        g.matrix(wvp, Mat4::identity());
        g.gl.glDisable(GL_DEPTH_TEST);
        g.gl.glEnable(GL_BLEND);
        g.gl.glBlendFunc(GL_ONE, GL_ONE);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, g.post_vb);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.quad_ib);
        g.layout(nullptr);
        g.triangles(6);
        g.gl.glDisable(GL_BLEND);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        g.use(g.scene);
        g.end_scene();
    }
};
bool EyeCrop::s_off = false;
CASE(EyeCrop, "eye_frustum_crop_tasm2_reshaped", true, &EyeCrop::source)

// 0.6.6: draws that come before any that shows the frame's camera (a world-view-projection alone, as the game's people and
// shiny things have: the layer splits no camera off it) have begin_frame's matrices. The near plane and the frustum are
// others every frame (tasm2vr.cpp plan_camera, gl/scene_size.h SpareView), so those of last frame's camera put such a
// thing elsewhere; the port makes them from the projection the hook is about to give, while the engine is proven to make
// its camera as planned (eye_frustum.h EarlyLens, tasm2vr.cpp corr_before_draws). s_way: 0 the port's; 1 the plan always
// (stereo38's first way: wrong wherever the game makes its camera its own way, s_game_keeps); 2 last frame's camera, as
// until 0.6.5 (early_draws_before: the faults shown). s_still: the plan the same every frame (the port's way is then last
// frame's camera, bit for bit).
#ifndef TVR_NO_EARLY
struct EarlyDraws : Case {
    using G = GameFrustum<true>;
    static int s_way;
    static bool s_game_keeps, s_still;
    EarlyLens lens;
    Prog early;
    static float near_of(int f) { return s_still ? 0.5f : f % 3 == 0 ? 0.5f : f % 3 == 1 ? 0.75f : 0.25f; }
    static float tan_h(int f) { return s_still || f % 2 == 0 ? 1.6f : 2.1f; }
    static float tan_v(int f) { return s_still || f % 2 == 0 ? 0.9f : 1.2f; }
    static LensPlan plan(int f) { return LensPlan{true, tan_h(f), tan_v(f), near_of(f)}; }
    static Mat4 proj(int frame) {
        // (the game's own camera: none of the plans)
        const float n = s_game_keeps ? 0.4f : near_of(frame), f = 200.0f;
        Mat4 p{};
        p.at(0, 0) = 1 / (s_game_keeps ? 1.8f : tan_h(frame));
        p.at(1, 1) = -1 / (s_game_keeps ? 1.0f : tan_v(frame));
        p.at(2, 2) = (f + n) / (f - n);
        p.at(2, 3) = -2 * f * n / (f - n);
        p.at(3, 2) = 1;
        return p;
    }
    void init(Game& g) override {
        frames = 5;
        early = g.program(Game::head() + "attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
                                         "uniform mat4 wvp;\n"
                                         "void main() { gl_Position = wvp * vec4(position, 1.0); v_uv = texcoord; v_col = color; }\n",
                          Game::scene_fs());
        g.start_values(early);
    }
    void before(Game& g, Mat4* corr) override {
        if (TwoCameras::s_same || g.frame == 0) return;
        const Camera cam = camera();  // last frame's (made by last frame's plan, or the game's own)
        const float proj_y = cam.view.at(1, 1) > 0 ? 1.0f : -1.0f;
        Mat4 p = cam.projection;
        if (s_way == 0 && !lens.step(cam.projection, cam.forward, plan(g.frame - 1), plan(g.frame), p)) p = cam.projection;
        if (s_way == 1 && !planned_projection(cam.projection, cam.forward, tan_h(g.frame), tan_v(g.frame), near_of(g.frame), p)) {
            g.error = "no planned projection from the game's";
        }
        for (int e = 0; e < 2; e++) {
            const float off[3] = {e == 0 ? -G::kHalf : G::kHalf, 0, 0};
            game_frustum_correction(p, cam.forward, proj_y, off, 1.0f, corr[e]);
        }
    }
    void frame(Game& g) override {
        const int eye = g.layer || TwoCameras::s_same ? -1 : TwoCameras::g_truth_eye;
        const Mat4 vp = proj(g.frame) * G::view(g.frame, eye);
        const GLint loc = ::glGetUniformLocation(early.name, "wvp");
        g.begin_scene();
        const auto first = [&] {
            g.use(early);
            g.matrix(loc, vp);
            g.draw_batch(cells(2, 12, 9, -1.5f));
            g.use(g.scene);
        };
        if (g.frame > 0) first();
        g.matrix(g.scene.vp, vp);
        g.draw_batch(cells(0, 24, 0, -12.0f));
        g.draw_batch(cells(4, 10, 4, -4.0f));
        if (g.frame == 0) first();  // (no camera to go by yet)
        g.end_scene();
    }
};
int EarlyDraws::s_way = 0;
bool EarlyDraws::s_game_keeps = false, EarlyDraws::s_still = false;
CASE(EarlyDraws, "early_draws", false, &GameFrustumTasm::source)
CASE(EarlyDraws, "early_draws_reshaped", true, &GameFrustumTasm::source)
#endif

struct ShadowMap : Case {  // a light's pass (drawn once for both eyes), read by the scene
    GLuint tex = 0, depth = 0, fb = 0, vb = 0;
    void init(Game& g) override {
        tex = g.empty_texture(128, 128);
        depth = g.empty_texture(128, 128, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT);
        fb = g.framebuffer(tex, depth);
        vb = g.vertices(cells(0, 24, 8));
    }
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
        g.gl.glViewport(0, 0, 128, 128);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.gl.glClearColor(1, 1, 1, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        g.use(g.light);
        g.arrays();
        for (int i = 0; i < 6; i++) {
            Mat4 m = Mat4::identity();
            m.at(0, 0) = 0.12f;
            m.at(1, 1) = 0.2f;
            m.at(2, 2) = 0.1f;
            m.at(0, 3) = 0.1f * static_cast<float>(g.frame);
            g.matrix(g.light.vp, m);
            g.draw_buffer(vb, 1, i * 4 + 1);
        }
        g.begin_scene();
        g.use(g.shade);
        g.camera_matrix(g.shade);
        g.gl.glBindTexture(GL_TEXTURE_2D, tex);
        g.draw_buffer(vb, 24);
        g.end_scene();
    }
};
CASE(ShadowMap, "shadow_map")
CASE(ShadowMap, "shadow_map_reshaped", true)
struct PhoneShadow : ShadowMap {
    Prog caster, receiver;
    bool warm=false;
    virtual void cast(const float (*xyz)[3]) { phone_corners(xyz); }
    void init(Game& g) override {
        ShadowMap::init(g);
        caster=g.program(g.head()+
            "attribute vec3 position; attribute vec4 SkinWeights, SkinIndices; uniform vec4 WeightMask;"
            "uniform mat4 BoneMatrices[2], wvp; void main(){int index=int(SkinIndices.x);"
            "vec3 locP=SkinWeights.x*WeightMask.x*(BoneMatrices[index] * vec4(position.xyz, 1)).xyz;"
            "gl_Position = wvp*vec4(locP, 1.0);}",g.head()+"void main(){gl_FragColor=vec4(1.0);}");
        receiver=g.program(g.head()+
            "attribute vec3 position; attribute vec4 color; uniform mat4 ViewProjection;"
            "void main(){gl_Position=ViewProjection*vec4(position,1.0);v_uv=position.xy*vec2(0.06,0.1)+0.5;v_col=color;}",
            g.head()+"uniform sampler2D ShadowMap; void main(){gl_FragColor=v_col*(texture2D(ShadowMap,v_uv).r<0.6?0.3:1.0);}");
    }
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER,fb);
        g.gl.glViewport(0,0,128,128);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDisable(GL_BLEND);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        g.use(caster);
        g.arrays();
        g.gl.glBindBuffer(GL_ARRAY_BUFFER,vb);
        g.layout(nullptr);
        auto loc=[&](const char* n){return g.gl.glGetUniformLocation(caster.name,n);};
        g.matrix(loc("wvp"),Mat4::identity());
        g.gl.glUniform4f(loc("WeightMask"),1,1,1,1);
        Mat4 bones[]={Mat4::identity(),Mat4::identity()};
        g.gl.glUniformMatrix4fv(loc("BoneMatrices"),2,GL_FALSE,bones[0].m);
        float xyz[8][3];
        for(int i=0;i<8;i++) {
            xyz[i][0]=(i&1?.22f:-.22f);
            xyz[i][1]=(i&2?.46f:-.46f);
            xyz[i][2]=(i&4?.02f:-.02f);
        }
        if(g.layer) {
            cast(xyz);
            const auto prev=phone_cast;
            draw_shadow_phone(*g_cur_prog);
            if ((prev!=phone_cast)!=warm) g.error="phone shadow gate";
            unpose_skin(*g_cur_prog,2);
            cast(nullptr);
        } else if(warm) {
            g.use(g.light);
            g.matrix(g.light.vp,Mat4::identity());
            g.gl.glBindBuffer(GL_ARRAY_BUFFER,0);
            g.gl.glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,12,xyz);
            g.gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        }
        warm=true;
        g.begin_scene();
        g.use(receiver);
        g.camera_matrix(receiver);
        g.gl.glUniform1i(g.gl.glGetUniformLocation(receiver.name,"ShadowMap"),0);
        g.gl.glBindTexture(GL_TEXTURE_2D,depth);
        g.draw_buffer(vb,24);
        g.end_scene();
    }
};
CASE(PhoneShadow, "phone_shadow")
struct MaskShadow : PhoneShadow {  // 1.0.1 (item 57): the held mask's triangles in the same place cast the same shadow
    void cast(const float (*xyz)[3]) override {
        static const int k[6] = {0, 1, 2, 2, 1, 3};
        float tri[18];
        for (int i = 0; xyz != nullptr && i < 6; i++) std::memcpy(tri + i * 3, xyz[k[i]], 12);
        mask_shadow(xyz != nullptr ? tri : nullptr, xyz != nullptr ? 2 : 0);
    }
};
CASE(MaskShadow, "mask_shadow")

// 1.0.0 (shad74, gl/sun_shadow.h; the owner's videos: his shadow with big stair-steps): the game's one sun's map (a depth
// texture alone, nearest) and the one shader that receives it, its text as lightmap_fp has it. The layer makes the map
// finer (the game still draws it in its own dots, viewport and scissor) and reads it smoothly, live by the option; the
// truth does the same by plain GL, each eye alone. Another casts only where the scissor lets it.
constexpr int kSunDots = 64;
int g_sun_truth = -1;  // the truth's own map, this many times as fine, read the game's own hard way (the ideal shadow)
struct SunShadow : Case {
    Prog receiver;
    GLuint depth = 0, fb = 0, vb = 0, ground = 0;
    static int quality(int frame) {  // (by the frame: the option changed in play)
        static const int k[] = {2, 2, 2, 2, 0, 0, 1, 1, 3, 3, 2, 0};
        return s_fixed >= 0 ? s_fixed : k[frame % 12];
    }
    static int s_fixed;
    int made = kSunDots;
    SunShadow() { frames = 12; }
    static std::string receiver_fs() {
        return "#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define HIGHP highp\n#else\n#define HIGHP mediump\n#endif\n"
               "#define LOWP lowp\n#define MEDIUMP mediump\n#define USE_SHADOW_MAP 1\n"
               "varying HIGHP vec4 vP;\n"
               "#if USE_SHADOW_MAP\n\n"
               "uniform LOWP sampler2D global_ShadowMapSampler;\n"
               "uniform HIGHP mat4 global_LiSPMatrix;\n\n"
               " uniform LOWP float global_ShadowIntensity;\n uniform LOWP vec4 global_ShadowColorV;\n#define global_ShadowColor global_ShadowColorV.rgb\n\n"
               "// Return 1.0 if visible, 0.0 if occluded\n"
               "LOWP float computeVisibility(HIGHP vec4 worldPos)\n{\n"
               "\tconst HIGHP float bias = 0.005;\n\t\n\t// Compute vertex position in LS\n"
               "\tHIGHP vec4 posLS = global_LiSPMatrix * worldPos;\n\tposLS /= posLS.w;\n\t\n"
               "\tposLS.xy = posLS.xy * 0.5 + 0.5;\n\tposLS.y = 1.0 - posLS.y;\n"
               "\tposLS.z = clamp(posLS.z, -1.0, 1.0);\n\tposLS.z = posLS.z*0.5+0.5;\n\tposLS.z -= bias;\n\t\n"
               "\tHIGHP float currentDepth = texture2D(global_ShadowMapSampler, posLS.xy).r;\n\t\n"
               "\t//return float(currentDepth >= posLS.z);\n\treturn (currentDepth >= posLS.z)?1.0:0.0;\n}\n\n"
               "LOWP vec3 computeShadowColor(LOWP float NdotL, HIGHP vec4 worldPos)\n{\n"
               "\tLOWP float visibility = (NdotL > 0.0)?computeVisibility(worldPos):0.0;\n"
               "\tLOWP float shadowIntensity = min(1.0 - visibility, global_ShadowIntensity)*NdotL;\n"
               "\treturn mix(vec3(1.0, 1.0, 1.0), global_ShadowColor, shadowIntensity);\n}\n\n#endif\n"
               "void main() { gl_FragColor = vec4(vec3(0.8) * computeShadowColor(1.0, vP), 1.0); }\n";
    }
    void init(Game& g) override {
        g.gl.glGenTextures(1, &depth);
        g.gl.glBindTexture(GL_TEXTURE_2D, depth);
        g.gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, kSunDots, kSunDots, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        g.params(GL_TEXTURE_2D, GL_NEAREST);
        g.gl.glGenFramebuffers(1, &fb);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
        g.gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        const Vtx q[4] = {{-9, -5, -6, 0, 0, {255, 255, 255}, 255}, {9, -5, -6, 1, 0, {255, 255, 255}, 255},
                          {9, 5, -6, 1, 1, {255, 255, 255}, 255}, {-9, 5, -6, 0, 1, {255, 255, 255}, 255}};
        ground = g.buffer(GL_ARRAY_BUFFER, q, sizeof q);
        // what casts (in the light's own space): a slanted bar and fingers, then one the scissor cuts
        std::vector<Vtx> c(20);
        const auto bar = [&](int i, float x0, float y0, float x1, float y1, float half) {
            const float dx = x1 - x0, dy = y1 - y0, n = half / std::sqrt(dx * dx + dy * dy);
            const float at[4][2] = {{x0 - dy * n, y0 + dx * n}, {x0 + dy * n, y0 - dx * n}, {x1 + dy * n, y1 - dx * n}, {x1 - dy * n, y1 + dx * n}};
            for (int k = 0; k < 4; k++) c[static_cast<size_t>(i * 4 + k)] = {at[k][0], at[k][1], -0.5f, 0, 0, {255, 255, 255}, 255};
        };
        bar(0, -0.75f, -0.6f, 0.2f, -0.05f, 0.14f);
        for (int i = 0; i < 3; i++) bar(1 + i, 0.15f, -0.1f + 0.12f * static_cast<float>(i), 0.7f, 0.1f + 0.22f * static_cast<float>(i), 0.035f);
        bar(4, -0.9f, 0.2f, 0.9f, 0.9f, 0.1f);
        vb = g.vertices(c);
        receiver = g.program("attribute vec3 position; uniform mat4 ViewProjection; varying highp vec4 vP;\n"
                             "void main() { vP = vec4(position, 1.0); gl_Position = ViewProjection * vP; }\n",
                             g.layer || g_sun_truth >= 0 ? receiver_fs() : filtered());
    }
    static std::string filtered() {
#if __has_include("gl/sun_shadow.h")
        return sun_filter(receiver_fs());
#else
        return receiver_fs();
#endif
    }
    void between(Game& g) override {
        const int q = quality(g.frame);
        if (g.layer) {
#if __has_include("gl/sun_shadow.h")
            set_shadow_quality(q);
#endif
            return;
        }
        // (the layer knows the map from the first frame's draws that read it: finer from the second on)
        const int times = g_sun_truth >= 0 ? g_sun_truth : g.frame == 0 || q < 2 ? 1 : q == 3 ? 4 : 2;
        if (kSunDots * times == made) return;
        made = kSunDots * times;
        GLint was = 0;
        ::glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
        ::glBindTexture(GL_TEXTURE_2D, depth);
        ::glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, made, made, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        ::glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(was));
    }
    void frame(Game& g) override {
        const int k = g.layer ? 1 : made / kSunDots;
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
        g.gl.glViewport(0, 0, kSunDots * k, kSunDots * k);
        g.gl.glDisable(GL_SCISSOR_TEST);
        g.gl.glDisable(GL_BLEND);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glClearDepthf(1.0f);
        g.gl.glClear(GL_DEPTH_BUFFER_BIT);
        g.use(g.light);
        g.arrays();
        Mat4 m = Mat4::identity();  // (he moves a little each frame)
        m.at(0, 3) = 0.01f * static_cast<float>(g.frame % 5);
        g.matrix(g.light.vp, m);
        g.draw_buffer(vb, 4);
        g.gl.glEnable(GL_SCISSOR_TEST);
        g.gl.glScissor(20 * k, 10 * k, 24 * k, 50 * k);
        g.draw_buffer(vb, 1, 4);
        g.gl.glDisable(GL_SCISSOR_TEST);
        g.begin_scene();
        g.use(receiver);
        g.camera_matrix(receiver);
        const auto loc = [&](const char* n) { return g.gl.glGetUniformLocation(receiver.name, n); };
        Mat4 l = Mat4::identity();  // the world to the light's clip, its y turned round as the game's is
        l.at(0, 0) = 1.0f / 8.0f;
        l.at(1, 1) = -1.0f / 4.5f;
        l.at(2, 2) = 0.0f;
        l.at(2, 3) = 0.2f;
        g.matrix(loc("global_LiSPMatrix"), l);
        g.gl.glUniform1f(loc("global_ShadowIntensity"), 0.8f);
        g.gl.glUniform4f(loc("global_ShadowColorV"), 0.1f, 0.15f, 0.3f, 1.0f);
        g.gl.glUniform1i(loc("global_ShadowMapSampler"), 0);
#if __has_include("gl/sun_shadow.h")
        if (!g.layer && loc("vr_sun") >= 0) {
            float v[4];
            sun_constants(v, made, quality(g.frame));
            ::glUniform4fv(loc("vr_sun"), 1, v);
        }
#endif
        g.gl.glBindTexture(GL_TEXTURE_2D, depth);
        g.draw_buffer(ground, 1);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.end_scene();
    }
};
int SunShadow::s_fixed = -1;
CASE(SunShadow, "sun_shadow")
CASE(SunShadow, "sun_shadow_reshaped", true)


struct States : Case {  // blending, depth, stencil, culling, masks, scissor, viewport: changed in the frame, some left so
    GLuint vb = 0;
    void init(Game& g) override { vb = g.vertices(cells(0, 24, 0)); }
    void frame(Game& g) override {
        g.gl.glEnable(GL_CULL_FACE);  // (the last frame left GL_FRONT)
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glEnable(GL_SCISSOR_TEST);
        g.gl.glScissor(g.w / 4, g.h / 4, g.w / 2, g.h / 2);
        g.gl.glClearColor(0.9f, 0.2f, 0.2f, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT);
        g.begin_scene();
        g.gl.glCullFace(GL_BACK);
        g.draw_buffer(vb, 3);
        g.gl.glCullFace(GL_FRONT);
        g.draw_buffer(vb, 3, 3);
        g.gl.glFrontFace(GL_CW);
        g.draw_buffer(vb, 3, 6);
        g.gl.glFrontFace(GL_CCW);
        g.gl.glDisable(GL_CULL_FACE);
        g.gl.glEnable(GL_BLEND);
        g.gl.glBlendFunc(GL_ONE, GL_ONE);
        g.draw_buffer(vb, 3, 9);
        g.gl.glBlendColor(0.3f, 0.3f, 0.3f, 0.3f);
        g.gl.glBlendFuncSeparate(GL_CONSTANT_COLOR, GL_ONE, GL_ONE, GL_ZERO);
        g.gl.glDepthFunc(GL_LEQUAL);
        g.draw_buffer(vb, 3, 9);
        g.gl.glDisable(GL_BLEND);
        g.gl.glColorMask(GL_TRUE, GL_FALSE, GL_TRUE, GL_FALSE);
        g.draw_buffer(vb, 3, 12);
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.gl.glDepthMask(GL_FALSE);
        g.draw_buffer(vb, 3, 15);
        g.gl.glEnable(GL_SCISSOR_TEST);
        g.gl.glScissor(g.w / 2, g.h * 3 / 4, g.w / 4, g.h / 4);
        g.draw_quad(22, color_of(8), -5);
        g.gl.glViewport(0, g.h / 2, g.w / 2, g.h / 2);
        g.gl.glScissor(0, g.h / 2, g.w / 2, g.h / 2);
        g.draw_buffer(vb, 3, 18);
        g.end_scene();
        g.gl.glEnable(GL_BLEND);  // left for the next frame, as the rest
        g.gl.glCullFace(GL_FRONT);
        g.gl.glDepthFunc(GL_GREATER);
    }
};
CASE(States, "states")
CASE(States, "states_reshaped", true)

// 1.0.1 (the review, session 88; option lean_gl): two textures on two units, bound in every order, the unit in use left on either
// or on a third one: the right eye's replay sends each binding late, on its own unit
struct TextureUnits : Case {
    GLuint tex[4] = {};
    Prog two;
    TextureUnits() { frames = 6; }
    void init(Game& g) override {
        two = g.program(Game::scene_vs(), Game::head() + "uniform sampler2D Tex; uniform sampler2D Other; uniform vec4 Tint; uniform vec4 Extra[4];\n"
                        "void main() { gl_FragColor = v_col * Tint * texture2D(Tex, v_uv) * 0.6 + 0.4 * texture2D(Other, v_uv) + 0.0 * Extra[1]; }\n");
        g.start_values(two);
        g.gl.glUniform1i(g.gl.glGetUniformLocation(two.name, "Other"), 2);
        const std::uint8_t of[4][4] = {{255, 255, 255, 255}, {255, 40, 40, 255}, {40, 255, 40, 255}, {40, 40, 255, 255}};
        g.gl.glActiveTexture(GL_TEXTURE0);
        for (int i = 0; i < 4; i++) {
            tex[i] = g.empty_texture(1, 1);
            g.gl.glBindTexture(GL_TEXTURE_2D, tex[i]);
            g.gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, of[i]);
        }
    }
    void frame(Game& g) override {
        Rng r(static_cast<std::uint32_t>(900 + g.frame));
        g.begin_scene();
        g.use(two);
        g.camera_matrix(two);
        g.arrays();
        for (int i = 0; i < 24; i++) {
            for (int n = r.below(4); n > 0; n--) {
                g.gl.glActiveTexture(r.one_in(2) ? GL_TEXTURE0 : GL_TEXTURE2);
                g.gl.glBindTexture(GL_TEXTURE_2D, tex[r.below(4)]);
            }
            if (r.one_in(3)) g.gl.glActiveTexture(GL_TEXTURE1);
            g.draw_batch(cells(i, 1, i));
        }
        g.gl.glActiveTexture(GL_TEXTURE0);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.end_scene();
    }
};
CASE(TextureUnits, "texture_units_by_turns")

struct Interface : Case {  // the interface between and after the scene's draws on the screen itself
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 24, g.frame));
        g.end_scene();
        g.draw_ui(10, 10, 60, color_of(3), 255);
        g.draw_ui(50, 40, 60, color_of(5), 120);
        g.use(g.scene);  // a 3D thing over it, with the interface's blending left on
        g.camera_matrix(g.scene);
        auto v = cells(8, 2, 1, -5);
        for (Vtx& p : v) p.a = 128;
        g.draw_batch(v);
        g.draw_ui(200, 100, 50, color_of(6), 200, false);
    }
};
CASE(Interface, "interface")

struct InterfaceSheets : Case {  // the red of a hit over the whole screen: not on the HUD; icons in its corners: yes
    GLuint vb = 0;
    static std::vector<Vtx> box(float x, float y, float w, float h, Color c, std::uint8_t a) {
        return {{x, y, 0, 0, 0, c, a}, {x + w, y, 0, 1, 0, c, a}, {x + w, y + h, 0, 1, 1, c, a}, {x, y + h, 0, 0, 1, c, a}};
    }
    void init(Game& g) override { vb = g.vertices(box(-4, -4, kW + 8, kH + 8, {0, 0, 0}, 90)); }
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 24, g.frame));
        g.end_scene();
        g.draw_ui(box(0, 0, kW, kH, {255, 0, 0}, 100), true, 0, false);
        g.gl.glActiveTexture(GL_TEXTURE0);
        g.gl.glBindTexture(GL_TEXTURE_2D, 0);
        g.draw_ui(box(40, 8, 120, 36, color_of(3), 255), true, 0, false);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);  // the next icons must still appear
        auto corners = box(0, 0, 30, 30, color_of(1), 200);
        const auto more = box(kW - 30, kH - 30, 30, 30, color_of(2), 200);
        corners.insert(corners.end(), more.begin(), more.end());
        g.draw_ui(corners, true);
        g.draw_ui(box(0, 0, kW, 40, color_of(4), 80), true);  // a bar
        g.draw_ui(box(-4, -4, kW + 8, kH + 8, {0, 0, 0}, 90), true, vb, false);  // a dimming, from a buffer
    }
};
CASE(InterfaceSheets, "interface_sheets")

struct Passes : Case {  // the scene to a texture, taken as a picture, anti-aliased, its attachments swapped
    GLuint grab = 0, half = 0, half_fb = 0, ms_fb = 0, ms_color = 0, ms_depth = 0, other = 0;
    void init(Game& g) override {
        grab = g.empty_texture(g.w, g.h);
        half = g.empty_texture(g.w / 2, g.h / 2);
        half_fb = g.framebuffer(half, 0);
        other = g.empty_texture(g.w, g.h);
        g.gl.glGenFramebuffers(1, &ms_fb);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
        g.gl.glGenRenderbuffers(1, &ms_color);
        g.gl.glBindRenderbuffer(GL_RENDERBUFFER, ms_color);
        g.gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, g.w, g.h);
        g.gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_color);
        g.gl.glGenRenderbuffers(1, &ms_depth);
        g.gl.glBindRenderbuffer(GL_RENDERBUFFER, ms_depth);
        g.gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, g.w, g.h);
        g.gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ms_depth);
    }
    void frame(Game& g) override {
        g.begin_scene();
        g.draw_batch(cells(0, 18, g.frame));
        g.gl.glBindTexture(GL_TEXTURE_2D, grab);  // the picture so far
        g.gl.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, g.w, g.h);
        g.draw_batch(cells(18, 2, 8, -5));
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, half_fb);
        g.gl.glViewport(0, 0, g.w / 2, g.h / 2);
        g.full_screen(g.scene_tex, 1, 0.7f, 0.7f);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);  // the same framebuffer, another picture
        g.gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, other, 0);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.full_screen(grab, 0.5f, 0.5f, 1);
        g.gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.scene_tex, 0);
        // RedMemories' way: the scene in renderbuffers, resolved into the game's framebuffer
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.full_screen(other);
        g.use(g.scene);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glClear(GL_DEPTH_BUFFER_BIT);
        g.gl.glBindTexture(GL_TEXTURE_2D, half);
        g.draw_batch(cells(20, 4, 8, -4));
        g.gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, ms_fb);
        g.gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.scene_fb);
        g.gl.glBlitFramebuffer(0, 0, g.w, g.h, 0, 0, g.w, g.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        g.end_scene();
    }
};
CASE(Passes, "passes")
// (its half-size texture keeps the game's shape in the layer, has the eye's in the truth: more dots at its edges)
CASE(Passes, "passes_reshaped", true, nullptr, 800)

// --- 0.6.9 (msaa): RedMemories' anti-aliased scene (its host's framebuffer of two 4x renderbuffers, resolved by a blit
// of COLOR|DEPTH into the game's own framebuffer as the game leaves it) drawn ON THE CHIP by the layer (scene_msaa: the
// colour straight into the game's texture through EXT_multisampled_render_to_texture, the depth a 4x renderbuffer made by
// the extension and resolved by the game's blit, DEPTH alone). Each eye's picture must be the truth's, which keeps the
// renderbuffers and the blit: the colour read by a pass elsewhere right after the resolve (drawn back into the scene),
// the scene drawn into again after its resolve (its depth must still hide what is behind), and a draw in the game's own
// framebuffer tested against the resolved depth texture (as the port's hands and webs). The option goes Off at frame 3
// (0.6.8's way, live) and On again at 5; the layer must be on the chip in every other frame from 1 (g_chip_frames: what it
// was; the PC's driver offers no EXT_multisampled_render_to_texture: the shim above is it). With the Resolution changed
// between frames (resolution_changed_, resolution_50_changes_): off at each change, on the chip again at the next frame.
std::string g_chip_frames;
struct SceneMsaa : Case {
    GLenum depth_format;
    GLuint ms_fb = 0, ms_color = 0, ms_depth = 0, depth_tex = 0, half = 0, half_fb = 0;
    static inline bool s_one = false;  // (0.6.9 multiview R2: one sample in the layer's run too: nothing on the chip)
    explicit SceneMsaa(GLenum format = GL_DEPTH24_STENCIL8) : depth_format(format) { frames = 7; }
    GLenum point() const { return depth_format == GL_DEPTH24_STENCIL8 ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT; }
    void init(Game& g) override {
        if (g.layer) g_chip_frames.clear();
        // the game's own framebuffer: its colour texture and a depth texture of the renderbuffer's format (the blit's)
        g.gl.glGenTextures(1, &depth_tex);
        g.gl.glBindTexture(GL_TEXTURE_2D, depth_tex);
        const bool ds = depth_format == GL_DEPTH24_STENCIL8;
        g.gl.glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(depth_format), g.w, g.h, 0,
                          ds ? GL_DEPTH_STENCIL : GL_DEPTH_COMPONENT, ds ? GL_UNSIGNED_INT_24_8 : GL_UNSIGNED_INT, nullptr);
        g.params(GL_TEXTURE_2D, GL_NEAREST);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        g.gl.glFramebufferTexture2D(GL_FRAMEBUFFER, point(), GL_TEXTURE_2D, depth_tex, 0);
        // the host's: two 4x renderbuffers
        g.gl.glGenFramebuffers(1, &ms_fb);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
        g.gl.glGenRenderbuffers(1, &ms_color);
        g.gl.glBindRenderbuffer(GL_RENDERBUFFER, ms_color);
        g.gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, g.w, g.h);
        g.gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_color);
        g.gl.glGenRenderbuffers(1, &ms_depth);
        g.gl.glBindRenderbuffer(GL_RENDERBUFFER, ms_depth);
        g.gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, depth_format, g.w, g.h);
        g.gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, point(), GL_RENDERBUFFER, ms_depth);
        half = g.empty_texture(g.w, g.h);  // (the screen's size: the eye's shape in both runs when reshaped)
        half_fb = g.framebuffer(half, 0);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
        g.check("the anti-aliased scene's surfaces");
    }
    void between(Game& g) override {
        if (!g.layer) return;
        set_scene_msaa(g.frame != 3 && g.frame != 4);  // (Off at 3, on again at 5: live, between frames)
        set_scene_fov(true);
    }
    // A part of the scene in the host's framebuffer: a cleared one, or drawn on (`z_far`: each odd cell's depth).
    void scene_part(Game& g, bool clear, int from, int count, float z_near, float z_far, GLuint tex) {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glDisable(GL_SCISSOR_TEST);
        g.gl.glDisable(GL_BLEND);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        if (clear) {
            g.gl.glClearColor(30.0f / 255, 40.0f / 255, 60.0f / 255, 1);
            g.gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | (depth_format == GL_DEPTH24_STENCIL8 ? GL_STENCIL_BUFFER_BIT : 0));
        }
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.gl.glActiveTexture(GL_TEXTURE0);
        g.gl.glBindTexture(GL_TEXTURE_2D, tex);
        g.arrays();
        for (int i = 0; i < count; i++) g.draw_batch(cells(from + i, 1, from + i + g.frame, i % 2 == 0 ? z_near : z_far));
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
    }
    void resolve(Game& g) {
        g.gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, ms_fb);
        g.gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.scene_fb);
        g.gl.glBlitFramebuffer(0, 0, g.w, g.h, 0, 0, g.w, g.h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    void frame(Game& g) override {
        if (g.layer && !s_one) {
            g_chip_frames += g_chip.on ? '1' : '0';
            const bool want_on = g.frame >= 1 && g.frame != 3 && g.frame != 4;  // (and after 6 in the longer runs)
            if (g_chip.on != want_on && g.error.empty()) {
                g.error = "the anti-aliasing on the chip was " + std::string(g_chip.on ? "on" : "off") + " in frame " +
                          std::to_string(g.frame) + " (frames so far " + g_chip_frames + "; " + g_chip.why + ")";
            }
        }
        scene_part(g, true, 0, 16, -5.0f, -5.0f, g.white);
        resolve(g);
        // a pass elsewhere that reads the scene right after its resolve (the game's bloom, its copies)
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, half_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.full_screen(g.scene_tex, 1, 0.8f, 0.8f);
        // back into the scene, no clear: the even cells nearer (drawn), the odd ones behind (hidden by its depth); they
        // wear that pass's picture
        scene_part(g, false, 4, 12, -4.6f, -5.4f, half);
        resolve(g);
        // in the game's own framebuffer, against the resolved depth: drawn where the scene is at 5.0, hidden by 4.6 and
        // by its odd ones further still
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_FALSE);
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.arrays();
        for (int i = 0; i < 10; i++) g.draw_batch(cells(2 + i, 1, 11 + i, i % 3 == 0 ? -4.8f : i % 3 == 1 ? -5.3f : -4.4f));
        g.gl.glDepthMask(GL_TRUE);
        g.end_scene();
    }
};
struct SceneMsaaDepth : SceneMsaa {
    SceneMsaaDepth() : SceneMsaa(GL_DEPTH_COMPONENT24) {}
};
// 0.6.11 (p68): the same on a driver that keeps a renderbuffer made again in the other way where it is attached as it was
// attached (the Quest's 0x8d56, run21): the depth made again off the scene's framebuffer, on the chip and back (frames 3,
// 4: Off; 5: On again), never an incomplete framebuffer (0.6.10: refused at once, "not possible")
struct SceneMsaaRespec : SceneMsaa {
    SceneMsaaRespec() : SceneMsaa(GL_DEPTH_COMPONENT24) {}
    ~SceneMsaaRespec() override {
        if (r_rbms[0] == &shim_rbms_core) r_rbms[0] = g_shim_core;
        g_shim_respec = false;
        g_shim_ext_rbs.clear();
        g_shim_attached_ext.clear();
    }
    void init(Game& g) override {
        g_shim_ext_rbs.clear();
        g_shim_attached_ext.clear();
        g_shim_respec = g.layer;
        SceneMsaa::init(g);
    }
    void between(Game& g) override {
        if (g.layer && r_rbms[0] != &shim_rbms_core) {
            g_shim_core = r_rbms[0];
            r_rbms[0] = &shim_rbms_core;
        }
        SceneMsaa::between(g);
    }
};
// 1.0.1: the scene drawn on after its resolve wears the scene's own picture (the owner's program 347 at 34.6 s of every run):
// the picture as last resolved, as with the renderbuffers, and the anti-aliasing stays on the chip
struct SceneMsaaReadsItself : SceneMsaa {
    SceneMsaaReadsItself() : SceneMsaa(GL_DEPTH_COMPONENT24) {}
    void frame(Game& g) override {
        half = g.scene_tex;
        SceneMsaa::frame(g);
    }
};
// (1.0.1: the picture kept for it is sampled as the game's texture is: a nearest one above, a linear one here)
struct SceneMsaaReadsItselfLinear : SceneMsaaReadsItself {
    void init(Game& g) override {
        SceneMsaaReadsItself::init(g);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.scene_tex);
        g.params(GL_TEXTURE_2D, GL_LINEAR);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
    }
};
CASE(SceneMsaaReadsItself, "scene_msaa_on_the_chip_reads_its_own_picture")
CASE(SceneMsaaReadsItselfLinear, "scene_msaa_on_the_chip_reads_its_own_picture_linear")
CASE(SceneMsaa, "scene_msaa_on_the_chip")
CASE(SceneMsaaDepth, "scene_msaa_on_the_chip_depth24")
CASE(SceneMsaaRespec, "scene_msaa_on_the_chip_made_again_where_attached")
CASE(SceneMsaa, "scene_msaa_on_the_chip_reshaped", true)

// --- everything at once, at random: the same numbers in all three runs

struct Random : Case {
    struct Vb { GLuint name; int quads; };
    Rng r{1};
    std::vector<Vb> vb;
    std::vector<GLuint> ib, tex;
    std::vector<int> tex_w;
    int unit0 = 0;
    explicit Random(std::uint32_t seed) : r(seed) { frames = 5; }
    std::vector<Vtx> geometry(int quads) {
        std::vector<Vtx> v(static_cast<size_t>(quads) * 4);
        for (int i = 0; i < quads; i++) cell_quad(&v[static_cast<size_t>(i) * 4], r.below(24), color_of(r.below(12)), r.between(-7, -5));
        return v;
    }
    std::vector<std::uint16_t> indices() {
        std::vector<std::uint16_t> d;
        for (int i = 0; i < 6; i++) {
            const auto q = quad_indices(1, r.below(8));
            d.insert(d.end(), q.begin(), q.end());
        }
        return d;
    }
    void init(Game& g) override {
        for (int i = 0; i < 4; i++) vb.push_back({g.vertices(geometry(8)), 8});
        for (int i = 0; i < 3; i++) {
            const auto d = indices();
            ib.push_back(g.buffer(GL_ELEMENT_ARRAY_BUFFER, d.data(), d.size() * 2));
        }
        for (int i = 0; i < 5; i++) {
            tex.push_back(g.texture(8, 8, color_of(i)));
            tex_w.push_back(8);
        }
    }
    void draw(Game& g) {
        const int way = r.below(5);
        const auto b = static_cast<size_t>(r.below(4));
        const auto e = static_cast<size_t>(r.below(3));
        const int first = r.below(4), count = 1 + r.below(2);
        g.gl.glBindTexture(GL_TEXTURE_2D, tex[static_cast<size_t>(r.below(5))]);
        if (way == 0) return g.draw_batch(geometry(1 + r.below(3)));
        if (way == 1) g.fill(geometry(8));
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, way == 1 ? 0 : vb[b].name);
        g.layout(way == 1 ? g.batch.data() : nullptr);
        if (way == 2) {
            g.batch_idx = quad_indices(count, first);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            g.gl.glDrawElements(GL_TRIANGLES, count * 6, GL_UNSIGNED_SHORT, g.batch_idx.data());
        } else if (way == 3) {
            g.gl.glDrawArrays(GL_TRIANGLE_FAN, first * 4, 4);
        } else {
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib[e]);
            g.triangles(count * 6, static_cast<size_t>(first) * 12);
        }
        if (way != 3) g.reuse_memory();
    }
    void write_buffer(Game& g) {
        Vb& b = vb[static_cast<size_t>(r.below(4))];
        const int way = r.below(5);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, b.name);
        if (way == 0) {
            b.quads = 8 + r.below(20);
            g.rewrite(geometry(b.quads));
        } else if (way == 1) {
            const auto v = geometry(2);
            g.gl.glBufferSubData(GL_ARRAY_BUFFER, r.below(6) * 96, 192, v.data());
        } else if (way == 2) {
            const auto v = geometry(4);
            if (void* p = g.gl.glMapBufferOES(GL_ARRAY_BUFFER, kWriteOnly)) std::memcpy(p, v.data(), v.size() * sizeof(Vtx));
            g.gl.glUnmapBufferOES(GL_ARRAY_BUFFER);
        } else if (way == 3) {
            const auto d = indices();
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib[static_cast<size_t>(r.below(3))]);
            if (r.one_in(2)) g.rewrite(GL_ELEMENT_ARRAY_BUFFER, d.data(), d.size() * 2);
            else g.gl.glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 12, 24, d.data());
        } else {
            const bool still_bound = r.one_in(2);
            if (!still_bound) g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb[0].name == b.name ? vb[1].name : vb[0].name);
            g.gl.glDeleteBuffers(1, &b.name);
            if (still_bound) {  // (0 is bound now, the game knows)
                g.fill(geometry(2));
                g.batch_idx = quad_indices(2);
                g.layout(g.batch.data());
                g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                g.gl.glDrawElements(GL_TRIANGLES, 12, GL_UNSIGNED_SHORT, g.batch_idx.data());
                g.reuse_memory();
            }
            b = {g.vertices(geometry(8)), 8};
        }
    }
    void write_texture(Game& g) {
        const auto t = static_cast<size_t>(r.below(5));
        const Color c = color_of(r.below(12));
        g.gl.glBindTexture(GL_TEXTURE_2D, tex[t]);
        const int way = r.below(5);
        if (way == 0) {
            tex_w[t] = 4 << r.below(3);
            g.image(GL_TEXTURE_2D, 0, tex_w[t], tex_w[t], c);
        } else if (way == 1 && tex_w[t] > 0) {
            g.gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 1, 0, 3, 4, GL_RGBA, GL_UNSIGNED_BYTE, Game::texels(3, 4, c).data());
        } else if (way == 2) {
            tex_w[t] = 0;  // (a compressed one)
            const auto d = Game::blocks(16, 16, c);
            g.gl.glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB8_ETC2, 16, 16, 0, static_cast<GLsizei>(d.size()), d.data());
        } else if (way == 3) {
            g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, r.one_in(2) ? GL_LINEAR : GL_NEAREST);
        } else {
            g.gl.glDeleteTextures(1, &tex[t]);
            tex[t] = g.texture(8, 8, c);
            tex_w[t] = 8;
        }
    }
    void state(Game& g) {
        switch (r.below(9)) {
            case 0: r.one_in(2) ? g.gl.glEnable(GL_BLEND) : g.gl.glDisable(GL_BLEND); break;
            case 1: g.gl.glBlendFunc(GL_ONE, r.one_in(2) ? GL_ONE : GL_ZERO); break;
            case 2: g.gl.glDepthFunc(r.one_in(2) ? GL_LESS : GL_ALWAYS); break;
            case 3: g.gl.glDepthMask(r.one_in(3) ? GL_FALSE : GL_TRUE); break;
            case 4: g.gl.glColorMask(GL_TRUE, r.one_in(3) ? GL_FALSE : GL_TRUE, GL_TRUE, GL_TRUE); break;
            case 5: g.gl.glUniform4f(g.scene.tint, r.unit(), r.unit(), r.unit(), 1); break;
            case 6: {
                const float v[8] = {r.unit() * 0.3f, 0, 0, 0, 0, r.unit() * 0.3f, 0, 0};
                g.gl.glUniform4fv(g.scene.extra, 1 + r.below(2), v);
                break;
            }
            case 7: g.matrix(g.scene.world, move(r.between(-1, 1), r.between(-1, 1), r.between(-0.3f, 0.3f))); break;
            default:
                r.one_in(2) ? g.gl.glDisableVertexAttribArray(2) : g.gl.glEnableVertexAttribArray(2);
                g.gl.glVertexAttrib4f(2, r.unit(), r.unit(), r.unit(), 1);
                break;
        }
    }
    void frame(Game& g) override {
        g.begin_scene();
        for (int i = 0; i < 60; i++) {
            const int what = r.below(10);
            if (what < 5) draw(g);
            else if (what < 7) write_buffer(g);
            else if (what < 8) write_texture(g);
            else state(g);
        }
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.end_scene();
    }
};

// ---------------------------------------------------------------------------------------------------------------------
// Running

EGLDisplay g_dpy = EGL_NO_DISPLAY;
EGLConfig g_cfg = nullptr;

struct Picture {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
};
#ifdef TVR_NO_DOTS  // (an older layer, GL_LAYER_SRC: no dots_begin)
constexpr int kDotGrid = 64;
struct DotCount {
    int lit = 0, total = 0;
    float mean = 0;
};
#endif

struct Shots {
    std::vector<Picture> eye[2], hud, depth[2];
    std::vector<DriverCall> calls;  // 0.6.6: the driver's, every frame (begin_frame to end_frame)
    DotCount dots[2];               // 0.6.6: the layer's count of each eye's last picture (dots_begin)
    bool dots_ok = false;
};

Picture read(GLuint fb, int w, int h) {
    Picture p;
    p.w = w;
    p.h = h;
    p.rgba.resize(static_cast<size_t>(w * h) * 4);
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
    ::glPixelStorei(GL_PACK_ALIGNMENT, 1);
    ::glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p.rgba.data());
    return p;
}

Picture read_depth(Target t);
bool e_depth(const std::string& name) { return name.find("depth_copied") != std::string::npos; }

void GL_APIENTRY driver_says(GLenum, GLenum type, GLuint, GLenum, GLsizei, const GLchar* text, const void*) {
    if (type == GL_DEBUG_TYPE_ERROR) std::printf("      driver: %s\n", text);
}

struct Run {
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
    bool open() {
        const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        surface = eglCreatePbufferSurface(g_dpy, g_cfg, pb);
        for (const int minor : {2, 1}) {
            const EGLint attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, minor, EGL_NONE};
            ctx = eglCreateContext(g_dpy, g_cfg, EGL_NO_CONTEXT, attr);
            if (ctx != EGL_NO_CONTEXT) break;
        }
        if (ctx == EGL_NO_CONTEXT || eglMakeCurrent(g_dpy, surface, surface, ctx) != EGL_TRUE) return false;
#ifdef TVR_LENS_WHOLE
        // 0.6.11 (v72) a Run is another fake game: the last Run's last frame is not this one's frame before. The layer's frame
        // count runs on from Run to Run, so lens_left_out took the hide sphere of the case before (selfie_lens_live's held frame:
        // 2.9 round its head, the lens cases' is 0.7) as this one's frame before and left out its far piece in frame 0. In play
        // the VR side's spheres are all the same ball (0.32 x world scale) round the game's own head joint (tasm2vr.cpp).
        g_hide_frame = -10;
        std::fill(std::begin(g_hide_now), std::end(g_hide_now), 0.0f);
        std::fill(std::begin(g_hide_before), std::end(g_hide_before), 0.0f);
#endif
        const auto say = reinterpret_cast<PFNGLDEBUGMESSAGECALLBACKPROC>(eglGetProcAddress("glDebugMessageCallbackKHR"));
        if (g_say && say != nullptr) {
            say(&driver_says, nullptr);
            ::glEnable(GL_DEBUG_OUTPUT);
            ::glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        }
        return true;
    }
    ~Run() {
        eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (ctx != EGL_NO_CONTEXT) eglDestroyContext(g_dpy, ctx);
        if (surface != EGL_NO_SURFACE) eglDestroySurface(g_dpy, surface);
    }
};

// The port's own GL work between frames (swapchain copies, the headset's layers): it leaves the context in any state.
void port_work() {
    ::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    ::glViewport(0, 0, 3, 3);
    ::glEnable(GL_SCISSOR_TEST);
    ::glScissor(1, 1, 1, 1);
    ::glDisable(GL_DEPTH_TEST);
    ::glDepthMask(GL_FALSE);
    ::glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_TRUE);
    ::glEnable(GL_CULL_FACE);
    ::glCullFace(GL_FRONT_AND_BACK);
    ::glUseProgram(0);
    for (GLenum u = 0; u < 2; u++) {
        ::glActiveTexture(GL_TEXTURE0 + u);
        ::glBindTexture(GL_TEXTURE_2D, 0);
    }
    ::glBindBuffer(GL_ARRAY_BUFFER, 0);
    ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (GLuint i = 0; i < 3; i++) {
        ::glDisableVertexAttribArray(i);
        ::glVertexAttrib4f(i, 9, 9, 9, 9);
    }
}

// 0.6.5 (set_eye_area): each eye drawn in its own columns alone, told from the camera's callback as the port did, in
// 0.6.5's shares of the scene (2044 of 2544 dots each, the right eye's from 500). 0.6.6: refused (gl_layer.h
// kEyeColumns): each eye's whole picture must be the truth's, and the driver get what it gets without them.
constexpr int kSeen[2][2] = {{0, 180}, {44, kSW}};
bool g_areas = false;
CorrSource g_case_source = nullptr;
bool area_source(const Camera& cam, Mat4 corr[2]) {
    const bool changed = g_case_source != nullptr && g_case_source(cam, corr);
    set_eye_area(true, kSeen[0], kSeen[1]);
    set_hand_columns(true, kSeen[0], kSeen[1]);  // 0.6.6: what the port asks for: the depth copies' part alone
    return changed;
}

int g_truth_w = 0, g_truth_h = 0;  // 0.6.7: the plain run's eye size when not 0 (another Resolution's)
bool g_mv_on = true;  // 0.6.9 (multiview R2): the layer's runs draw the scene's eyes at once (the option's default)
int g_mv_depth = 0;
long g_mv_seen[5] = {};  // the layer's runs: frames at once whole, begun at once, in two passes; draws once, twice
std::string g_mv_last;   // the last run's status
std::string g_mv_run, g_mv_split_said;  // the last run, a letter a frame ('1' at once, 's' ended in two passes, '2' two)
long g_mv_run_draws[2] = {};            // its draws: once for both eyes, in two passes
bool g_mv_known = false;                // the scene's framebuffer told from the start (as after a few frames of play)
bool g_mv_shim = false;                 // the chip's way offered (shim_ms_multiview)
bool g_mv_flat_first = false;           // a flat frame (a menu's) before the 3D: the twins made ahead in it
void GL_APIENTRY shim_ms_multiview(GLenum target, GLenum point, GLuint tex, GLint level, GLsizei samples, GLint base, GLsizei views);
// 0.6.10 (the owner's 0.6.9 test: his hands touched nothing, the phone over his fingers, an old picture's shape in the fog):
// the Quest's driver keeps the depth of a multisampled-render-to-texture framebuffer for the next pass INTO it, yet what
// is read out of its texture is not this frame's. The shim's drivers: the depth stored in the texture (what the PC had
// until 0.6.9); kept in samples of its own, read only through the framebuffer it was drawn by; never read out at all; so
// only at the scene's size (the proof on its small square surfaces sees nothing of it).
enum { kDepthStored = 0, kDepthInSamples = 1, kDepthLost = 2, kDepthLostInPlay = 3 };
int g_shim_depth = kDepthStored;
bool shim_depth_lost();
bool g_mv_shim_exact = false;  // multisampled 2D arrays offered (one sample here)
struct ShimSamples {
    GLuint tex = 0;
    GLint w = 0, h = 0, format = 0;
};
std::map<GLuint, ShimSamples> g_shim_samples;  // a depth texture's samples
void GL_APIENTRY shim_storage_ms(GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h, GLsizei layers, GLboolean fixed);
extern void (*g_before_frame)(int frame);
extern std::vector<int> g_frames_undrawn;
extern int g_hold_at;
extern int g_layer_scene[2];

// 0.6.10 (collide67): the port's work after each frame of the layer's (its reads of the depth copies), before port_work
void (*g_after_frame)(Game& g) = nullptr;

long g_small_asked = 0, g_small_read = 0, g_small_found = 0;  // 1.0.1 (small_draws_next): frames asked, draws read, small ones
bool run_layer(const Entry& e, std::unique_ptr<Case> c, const Mat4 corr[2], Shots& out, std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    set_game_size(kW, kH);
    g_scaled_tex.clear();  // (a new context's: the size may be another)
    g_scaled_rb.clear();
    if (g_layer_scene[0] > 0) set_scene_size(g_layer_scene[0], g_layer_scene[1]);  // (res42: another Resolution's)
    else set_scene_size(e.reshaped ? kSW : 0, e.reshaped ? kSH : 0);
    set_share_passes(true);
    g_depth_off = false;
    g_depth_fails = 0;
    set_want_depth(e_depth(e.name) ? 2 : 0);
    g_case_source = e.source;
    set_corr_source(g_areas ? &area_source : e.source);
    // 0.6.9 (scene_msaa): each run as the game's first (the driver's proof made again: the same calls in every way)
    set_scene_msaa(true);
    set_scene_fov(true);
    g_chip.probe = g_chip.fov_probe = 0;
    g_chip.refused = g_chip.fov_refused = false;
    g_chip.colour_blits_saved = g_chip.feedback = 0;
    // 0.6.9 (multiview R2): both eyes at once as asked (g_mv_on: the Quest's default, on), each run as the game's first
    // (the driver's proofs made again: the same calls in every way)
    set_multiview(g_mv_on || g_mv_known, g_mv_depth);  // (g_mv_known: the multiview checks, whatever the rest is run with)
    g_mv.offered = 0;
    g_mv.fb_ms_mv = nullptr;
    for (int w = 0; w < kMvWays; w++) {
        g_mv.probed[w] = 0;
        g_mv.probed_fov[w] = false;
    }
    g_shim.clear();  // (the last context's)
    p_chip_fbtex = nullptr;
    r_rbms[kRbmsOwnExt] = nullptr;
    if (!gl_has_extension("GL_EXT_multisampled_render_to_texture")) {
        p_chip_fbtex = &shim_fbtex2dms;
        r_rbms[kRbmsOwnExt] = &shim_rbms;
    }
    if (g_mv_shim && mv_offered()) g_mv.fb_ms_mv = &shim_ms_multiview;
    g_shim_samples.clear();  // (0.6.10: the last context's)
    g_shim_lost = &shim_depth_lost;
#ifdef TVR_MV_DEPTH
    g_mv.ms_target = kTex2DMsArray;
    if (g_mv_shim_exact && mv_offered()) {
        g_mv.ms_target = GL_TEXTURE_2D_ARRAY;
        g_mv.storage_ms = &shim_storage_ms;
    }
#endif
    g_mv_run.clear();
    g_mv_split_said.clear();
    g_mv_run_draws[0] = g_mv_run_draws[1] = 0;
    multiview_status();  // (its counts from here)
    Game g;
    g.layer = true;
    enter_gl_thread();
    g.init();
    if (g_mv_known) {
        g_fov.scene = g.scene_fb;
        g_fov.scene_valid = true;
    }
    c->init(g);
    if (g_mv_flat_first) {
        enter_gl_thread();
        begin_frame(Mode::kFlat, corr[0], corr[1]);
        end_frame();
        port_work();
        restore_game_state();
        multiview_status();
    }
    for (g.frame = 0; g.frame < c->frames; g.frame++) {
        enter_gl_thread();
        if (g_before_frame != nullptr) g_before_frame(g.frame);
        c->between(g);
        Mat4 begun[2] = {corr[0], corr[1]};
        c->before(g, begun);
#ifdef TVR_SMALL_DRAWS
        small_draws_next();  // 1.0.1 (item 2): every frame asked for its small draws: the pictures to the dot as before
#endif
        g_driver_calls = &out.calls;
        begin_frame(Mode::kStereo, begun[0], begun[1]);
        // (res42: a frame the game draws nothing in, and a held one: the eyes keep their pictures)
        const bool undrawn = std::find(g_frames_undrawn.begin(), g_frames_undrawn.end(), g.frame) != g_frames_undrawn.end();
        if (!undrawn) c->frame(g);
        g.check("the layer's frame");
        const FrameResult r = end_frame();
        g_driver_calls = nullptr;
#ifdef TVR_SMALL_DRAWS
        g_small_asked++, g_small_read += small_draws().read, g_small_found += static_cast<long>(small_draws().found.size());
        if (g_small_thing && error.empty()) {
            const auto& l = small_draws().found;
            const bool held = l.size() == 1 && l[0].count == 6 && std::fabs(l[0].ahead - SmallThing::kAhead) < 0.01f &&
                              std::fabs(l[0].size - SmallThing::kHalfSize * 2.828f) < 0.01f &&
                              std::fabs(l[0].at[0] - SmallThing::s_at[0]) < 0.01f && std::fabs(l[0].at[1] - SmallThing::s_at[1]) < 0.01f &&
                              std::fabs(l[0].at[2] - SmallThing::s_at[2]) < 0.01f;
            if (!held) {
                error = "the small thing is not the one draw listed: " + std::to_string(l.size()) + " listed of " +
                        std::to_string(small_draws().draws) + " (" + std::to_string(small_draws().read) + " read)";
                if (!l.empty()) error += ", the first " + std::to_string(l[0].count) + " of size " + std::to_string(l[0].size);
            }
        }
        g_small_thing = false;
#endif
        if (!r.replayed && !undrawn && g.frame != g_hold_at && error.empty()) error = "the right eye was not drawn";
        if (r.replay_errors != 0 && error.empty()) error = "GL errors in the replay";
        for (int k = 0; k < 2; k++) {
            const Target t = static_cast<Target>(k);
            out.eye[k].push_back(read(target_framebuffer(t), target_width(t), target_height(t)));
        }
        out.hud.push_back(read(target_framebuffer(kHud), kW, kH));
        for (int k = 0; k < 2 && e_depth(e.name); k++) out.depth[k].push_back(read_depth(static_cast<Target>(k)));
#ifndef TVR_NO_DOTS
        if (g.frame + 1 == c->frames) {  // 0.6.6: the eyes' drawn dots as the port counts them (its 10 s line)
            const unsigned tex[2] = {g_tex[kLeft], g_tex[kRight]};
            if (dots_begin(tex, target_width(kLeft), target_height(kLeft))) {
                ::glFinish();
                out.dots_ok = dots_ready(out.dots);
            }
        }
#endif
        if (g_after_frame != nullptr) g_after_frame(g);  // (0.6.10 collide67: the hands' touch reads the depth)
        port_work();
        restore_game_state();
        g.check("after the frame");
        const MultiviewStatus ms = multiview_status();
        g_mv_run += ms.frames_one > 0 ? '1' : ms.frames_split > 0 ? 's' : '2';
        g_mv_run_draws[0] += ms.draws_one;
        g_mv_run_draws[1] += ms.draws_two;
        if (ms.last_split[0] != 0) g_mv_split_said += std::string(ms.last_split) + "; ";
        g_mv_seen[0] += ms.frames_one;
        g_mv_seen[1] += ms.frames_split;
        g_mv_seen[2] += ms.frames_two;
        g_mv_seen[3] += ms.draws_one;
        g_mv_seen[4] += ms.draws_two;
        g_mv_last = std::string(ms.why) + (ms.last_split[0] != 0 ? std::string(" / last split: ") + ms.last_split : "");
    }
    if (error.empty()) error = g.error;
    return error.empty();
}

// 0.6.6: an eye picture's dots that are not black, on dots_begin's grid (its blit's NEAREST: each grid dot's middle).
int grid_lit(const Picture& p) {
    int lit = 0;
    for (int gy = 0; gy < kDotGrid; gy++) {
        for (int gx = 0; gx < kDotGrid; gx++) {
            const int x = static_cast<int>((gx + 0.5) * p.w / kDotGrid), y = static_cast<int>((gy + 0.5) * p.h / kDotGrid);
            const auto* d = &p.rgba[static_cast<size_t>(y * p.w + x) * 4];
            lit += (d[0] | d[1] | d[2]) != 0 ? 1 : 0;
        }
    }
    return lit;
}
int g_dot_checks = 0, g_dot_least = 1 << 30, g_dot_most = 0, g_dot_off = 0;
long g_driver_compared = 0, g_driver_scissored = 0;

bool run_truth(const Entry& e, std::unique_ptr<Case> c, int eye, const Mat4& corr, Shots& out, std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    Game g;
    g_truth = &g;
    TwoCameras::g_truth_eye = eye;
    g.w = g_truth_w > 0 ? g_truth_w : e.reshaped ? kSW : kW;  // (the eye's own shape: this game is told of it, the real one is not)
    g.h = g_truth_h > 0 ? g_truth_h : e.reshaped ? kSH : kH;
    g.corr = corr;
    g.init();
    c->init(g);
    for (g.frame = 0; g.frame < c->frames; g.frame++) {
        c->between(g);
        // the HUD's picture starts each frame empty (its colour alone: the state the game left stays)
        GLint fb = 0;
        ::glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
        ::glBindFramebuffer(GL_FRAMEBUFFER, g.hud);
        const GLboolean scissor = ::glIsEnabled(GL_SCISSOR_TEST);
        GLboolean mask[4];
        ::glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        ::glDisable(GL_SCISSOR_TEST);
        ::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        const float none[4] = {0, 0, 0, 0};
        ::glClearBufferfv(GL_COLOR, 0, none);
        ::glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (scissor) ::glEnable(GL_SCISSOR_TEST);
        ::glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(fb));
        c->frame(g);
        g.check("the plain frame");
        ::glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
        out.eye[eye].push_back(read(g.screen, g.w, g.h));
        if (eye == 0) out.hud.push_back(read(g.hud, g.w, g.h));
        ::glPixelStorei(GL_PACK_ALIGNMENT, 4);
        ::glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(fb));
    }
    if (!g.error.empty()) error = "the fake game itself is wrong: " + g.error;
    return g.error.empty();
}

// Dots that differ by more than `least`.
int differ(const Picture& a, const Picture& b, int least, const int* columns = nullptr) {
    if (a.w != b.w || a.h != b.h) return a.w * a.h;
    int n = 0;
    for (size_t i = 0; i < a.rgba.size(); i += 4) {
        const int x = static_cast<int>(i / 4) % a.w;
        if (columns != nullptr && (x < columns[0] || x >= columns[1])) continue;
        int most = 0;
        for (size_t k = 0; k < 3; k++) most = std::max(most, std::abs(a.rgba[i + k] - b.rgba[i + k]));
        if (most > least) n++;
    }
    return n;
}

std::string g_out;
bool g_save_last = false;  // 1.0.1 (item 84, tests/roster_gl_test.cpp --pictures): each case's last frame saved, to be looked at
void save(const std::string& name, const Picture& a, const Picture& b) {  // the layer's, the truth's, side by side
    if (g_out.empty() || a.h != b.h) return;
    FILE* f = std::fopen((g_out + "/" + name + ".ppm").c_str(), "wb");
    if (f == nullptr) return;
    std::fprintf(f, "P6\n%d %d\n255\n", a.w + b.w, a.h);
    for (int y = a.h - 1; y >= 0; y--) {
        for (const Picture* p : {&a, &b}) {
            for (int x = 0; x < p->w; x++) std::fwrite(&p->rgba[static_cast<size_t>(y * p->w + x) * 4], 1, 3, f);
        }
    }
    std::fclose(f);
}

int g_most_allowed = 0;       // seen in a case that held

// The layer's depth copy of an eye as a picture (its own size; none: empty).
Picture read_depth(Target t) {
    Picture p;
    const GLuint tex = target_depth(t);
    if (tex == 0) return p;
    const DepthCopy& d = g_depth_of[t];
    static const char* const vs = "#version 300 es\nvoid main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));"
                                  " gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }";
    static const char* const fs = "#version 300 es\nprecision highp float; uniform highp sampler2D d; out vec4 o;"
                                  " void main() { float z = texelFetch(d, ivec2(gl_FragCoord.xy), 0).r;"
                                  " o = vec4(z, fract(z * 32.0), z < 1.0 ? 1.0 : 0.0, 1.0); }";
    const auto compile = [](GLenum type, const char* text) {
        const GLuint s = ::glCreateShader(type);
        ::glShaderSource(s, 1, &text, nullptr);
        ::glCompileShader(s);
        return s;
    };
    const GLuint prog = ::glCreateProgram();
    ::glAttachShader(prog, compile(GL_VERTEX_SHADER, vs));
    ::glAttachShader(prog, compile(GL_FRAGMENT_SHADER, fs));
    ::glLinkProgram(prog);
    GLuint to = 0, fb = 0, vao = 0;
    ::glGenTextures(1, &to);
    ::glActiveTexture(GL_TEXTURE0);
    ::glBindTexture(GL_TEXTURE_2D, to);
    ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, d.w, d.h);
    ::glGenFramebuffers(1, &fb);
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
    ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
    ::glGenVertexArrays(1, &vao);
    ::glBindVertexArray(vao);
    ::glUseProgram(prog);
    ::glBindTexture(GL_TEXTURE_2D, tex);
    for (const GLenum c : {GL_DEPTH_TEST, GL_BLEND, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST}) ::glDisable(c);
    ::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    ::glViewport(0, 0, d.w, d.h);
    ::glDrawArrays(GL_TRIANGLES, 0, 3);
    p = read(fb, d.w, d.h);
    ::glBindVertexArray(0);
    ::glDeleteVertexArrays(1, &vao);
    ::glDeleteFramebuffers(1, &fb);
    ::glDeleteTextures(1, &to);
    ::glDeleteProgram(prog);
    return p;
}

bool run_case(const Entry& e, const std::string& name, const std::function<std::unique_ptr<Case>()>& make) {
    bool good = true;
    std::vector<Picture> whole_depth[2];
    std::vector<DriverCall> whole_calls;
    for (const int way : {0, 1, 2}) {  // one view for both eyes; two; two, each eye's unseen columns left out
        const bool same = way == 0;
        g_areas = way == 2;
        if (g_areas && !e.reshaped) continue;
        const Mat4 corr[2] = {same ? Mat4::identity() : eye_matrix(0), same ? Mat4::identity() : eye_matrix(1)};
        TwoCameras::s_same = same;
        Shots mine, truth;
        std::string text;
        g_layer_warnings.clear();
        bool ok = run_layer(e, make(), corr, mine, text);
        std::string error;
        if (!run_truth(e, make(), 0, corr[0], truth, error) || !run_truth(e, make(), 1, corr[1], truth, error)) {
            text = error;
            ok = false;
        }
        const auto compare = [&](const char* what, const std::vector<Picture>& a, const std::vector<Picture>& b, int least, int allowed) {
            const int* columns = nullptr;  // (0.6.6: the whole of each picture, the eyes' areas asked for or not)
            for (size_t f = 0; f < a.size() && f < b.size(); f++) {
                const int n = differ(a[f], b[f], least, columns);
                if (n <= allowed) {
                    if (allowed == kAllowed) g_most_allowed = std::max(g_most_allowed, n);
                    continue;
                }
                char t[200];
                std::snprintf(t, sizeof t, "%s%s, frame %d: %.1f%% of the picture differs", text.empty() ? "" : "; ", what,
                              static_cast<int>(f), 100.0 * n / (a[f].w * a[f].h));
                text += t;
                ok = false;
                save(name + (g_areas ? "_areas_" : same ? "_same_" : "_eyes_") + (what[0] == 't' ? "twins" : what) + std::to_string(f), a[f], b[f]);
                break;
            }
        };
        if (g_save_last && way == 1 && !mine.eye[0].empty() && !truth.eye[0].empty()) save(name + "_last", mine.eye[0].back(), truth.eye[0].back());
        // (a case that shows its whole picture again small shows the unseen columns in it: more dots there)
        const int allowed = e.allowed;
        compare("LEFT", mine.eye[0], truth.eye[0], 10, allowed);
        compare("RIGHT", mine.eye[1], truth.eye[1], 10, allowed);
        if (same) compare("the two eyes", mine.eye[1], mine.eye[0], 0, 0);
        if (!e.reshaped) compare("HUD", mine.hud, truth.hud, 10, kAllowed);
        // the areas' depth copies are those columns of the whole ones
        for (int e = 0; e < 2 && way > 0 && e_depth(name); e++) {
            if (way == 1) whole_depth[e] = mine.depth[e];
            for (size_t f = 0; f < mine.depth[e].size(); f++) {
                const Picture& a = mine.depth[e][f];
                // (0.6.6: the whole depth; with the columns each eye is handed, those of it)
                const int from = way == 1 ? 0 : kSeen[e][0] / 2, want = way == 1 ? kSW / 2 : (kSeen[e][1] - kSeen[e][0]) / 2;
                int lit = 0, off = a.w == want && a.h == kSH / 2 ? 0 : 1000000;
                for (int y = 0; y < a.h && off < 1000000; y++) {
                    for (int x = 0; x < a.w; x++) {
                        const auto* p = &a.rgba[static_cast<size_t>(y * a.w + x) * 4];
                        const auto* q = &whole_depth[e][f].rgba[static_cast<size_t>(y * whole_depth[e][f].w + x + from) * 4];
                        lit += p[2] > 128 ? 1 : 0;
                        if (std::abs(p[0] - q[0]) > 1 || p[2] != q[2]) off++;
                    }
                }
                if (off > 20 || lit < 500) {
                    char t[160];
                    std::snprintf(t, sizeof t, "%sthe depth of eye %d, frame %d: %dx%d, %d dots off, %d lit", text.empty() ? "" : "; ",
                                  e, static_cast<int>(f), a.w, a.h, off, lit);
                    text += t;
                    ok = false;
                    break;
                }
            }
        }
        // 0.6.6: with the eyes' areas asked for, the driver gets what it gets without them, call for call (the game's own
        // scissor alone: 0.6.4's), every frame
        if (way == 1) whole_calls = mine.calls;
        if (way == 2) {
            size_t i = 0;
            // (the layer's own depth copies are of the handed columns: the same call but for its rectangles)
            const auto alike = [](DriverCall x, const DriverCall& y) {
                if (x.kind == 2 && x.bits == GL_DEPTH_BUFFER_BIT && y.kind == 2 && y.bits == GL_DEPTH_BUFFER_BIT) {
                    std::copy(std::begin(y.rect), std::end(y.rect), std::begin(x.rect));
                }
                return x == y;
            };
            while (i < mine.calls.size() && i < whole_calls.size() && alike(mine.calls[i], whole_calls[i])) i++;
            if (i != mine.calls.size() || i != whole_calls.size()) {
                const DriverCall none;
                const DriverCall& a = i < mine.calls.size() ? mine.calls[i] : none;
                const DriverCall& b = i < whole_calls.size() ? whole_calls[i] : none;
                char t[300];
                std::snprintf(t, sizeof t, "the driver's calls with the eyes' areas asked for are not the ones without: %zu "
                              "and %zu calls, the first other the %zu-th (kind %d, scissor %d box %d %d %d %d against kind %d, "
                              "scissor %d box %d %d %d %d)", mine.calls.size(), whole_calls.size(), i, a.kind, a.scissor,
                              a.box[0], a.box[1], a.box[2], a.box[3], b.kind, b.scissor, b.box[0], b.box[1], b.box[2], b.box[3]);
                text += (text.empty() ? "" : "; ") + std::string(t);
                ok = false;
            } else {
                g_driver_compared += static_cast<long>(mine.calls.size());
                for (const DriverCall& c : mine.calls) g_driver_scissored += c.scissor;
            }
        }
        // 0.6.6: both eyes' pictures the same size, and drawn where the truth's are: the layer's own count of them (the
        // port's 10 s line) the same as this test's of the same dots
        if (!mine.eye[0].empty() && !mine.eye[1].empty() && !truth.eye[0].empty() && !truth.eye[1].empty()) {
            const Picture &l = mine.eye[0].back(), &r = mine.eye[1].back();
            if ((l.w != r.w || l.h != r.h) && ok) {
                text += (text.empty() ? "" : "; ") + std::string("the eyes' pictures are not the same size");
                ok = false;
            }
            for (int k = 0; k < 2 && ok; k++) {
                const int lit = grid_lit(mine.eye[k].back()), want = grid_lit(truth.eye[k].back());
                const int gpu = mine.dots_ok ? mine.dots[k].lit : lit;
                g_dot_checks++;
                g_dot_least = std::min(g_dot_least, gpu);
                g_dot_most = std::max(g_dot_most, gpu);
                g_dot_off = std::max(g_dot_off, std::max(std::abs(gpu - lit), std::abs(lit - want)));
                if (std::abs(gpu - lit) > 40 || std::abs(lit - want) > 80 || (want > 0 && gpu == 0)) {
                    char t[200];
                    std::snprintf(t, sizeof t, "eye %d's drawn dots: the layer counts %d of %d, this test %d, the truth %d", k,
                                  gpu, kDotGrid * kDotGrid, lit, want);
                    text += (text.empty() ? "" : "; ") + std::string(t);
                    ok = false;
                }
            }
        }
        if (!ok) {
            good = false;
            std::printf("FAIL  %-36s %s: %s\n", name.c_str(), g_areas ? "(areas)    " : same ? "(one view) " : "(two views)", text.c_str());
            if (!g_layer_warnings.empty()) std::printf("%.400s", g_layer_warnings.c_str());
        }
    }
    if (good) std::printf("ok    %s\n", name.c_str());
    std::fflush(stdout);
    return good;
}

bool open_display(bool d3d11) {
    // (EGL_ANGLE_platform_angle's values)
    constexpr EGLint kPlatform = 0x3202, kType = 0x3203, kVulkan = 0x3450, kD3D11 = 0x3208, kDevice = 0x3209, kSwift = 0x3487;
    // (with every extension it has: the headset's driver is ES 3.2)
    const auto get_more = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYPROC>(eglGetProcAddress("eglGetPlatformDisplay"));
    static const char* const more[] = {"exposeNonConformantExtensionsAndVersions", "exposeES32ForTesting", nullptr};
    constexpr EGLAttrib kFeatures = 0x3466;  // EGL_FEATURE_OVERRIDES_ENABLED_ANGLE
    const EGLAttrib swift[] = {kType, kVulkan, kDevice, kSwift, kFeatures, reinterpret_cast<EGLAttrib>(more), EGL_NONE};
    const EGLAttrib direct[] = {kType, kD3D11, kFeatures, reinterpret_cast<EGLAttrib>(more), EGL_NONE};
    if (get_more == nullptr) return false;
    g_dpy = get_more(static_cast<EGLenum>(kPlatform), nullptr, d3d11 ? direct : swift);
    EGLint major = 0, minor = 0;
    if (g_dpy == EGL_NO_DISPLAY || !eglInitialize(g_dpy, &major, &minor)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    return eglChooseConfig(g_dpy, want, &g_cfg, 1, &n) == EGL_TRUE && n > 0;
}

// 0.6.7 (the owner: "I switched it to 150% ... no noticeable difference"; the Resolution now changes at once in the
// headset's VR menu, tasm2vr.cpp apply_resolution): the scene's size told again between two frames, up to 200% and back
// down. Every frame after a change is the plain GL picture at the new size in both eyes (the game's surfaces at the scene's
// size, its renderbuffers, the copies into them and the eyes' targets all made again), the same size in both, nothing
// black. 0.6.6 kept the first size for the whole run: its pictures stayed at it.
// res42: and between the change and the next frame the eyes' targets are already the new size holding their last
// pictures (scaled): a frame that shows them again before the game draws (the Quest menu up, a frame it drew nothing in,
// the phone's selfie lens) is never black; the depth copies (SpaceWarp's and the hands' depth) are the new size's, the
// same as a run at that size from the start; 50 changes up and down leave no GL object behind; a change asked for in a
// frame is refused and changes nothing.
// The sizes a frame is drawn at: 100%, 150%, 200% (the owner's most), 100% again, two frames each.
constexpr int kResized[4][2] = {{kSW, kSH}, {kSW * 3 / 2, kSH * 3 / 2}, {kSW * 2, kSH * 2}, {kSW, kSH}};
constexpr int kResizeFrames = 8;
int g_live_before = -1, g_live_after = -1;
int live_objects() {  // the GL objects alive (textures, renderbuffers, framebuffers): what a change could leave behind
    int n = 0;
    for (GLuint name = 1; name < 4096; name++) {
        n += (glIsTexture(name) ? 1 : 0) + (glIsRenderbuffer(name) ? 1 : 0) + (glIsFramebuffer(name) ? 1 : 0);
    }
    // (0.6.9 multiview R2: not the scene's layers as they are now, made or not by this frame; one left behind is counted)
    for (const GLuint t : {g_mv.col, g_mv.dep}) n -= t != 0 ? 1 : 0;
    for (const GLuint f : {g_mv.m, g_mv.dd[0], g_mv.dd[1], g_mv.dr[0] != g_mv.dd[0] ? g_mv.dr[0] : 0u,
                           g_mv.dr[1] != g_mv.dd[1] ? g_mv.dr[1] : 0u, g_mv.unfold}) {
        n -= f != 0 ? 1 : 0;
    }
    return n;
}
// set_scene_size's answer (0.6.6's layer, GL_LAYER_SRC=base, answers nothing: taken as yes)
template <typename F>
bool tell_size(F fn, int w, int h) {
    if constexpr (std::is_void_v<decltype(fn(w, h))>) {
        fn(w, h);
        return true;
    } else {
        return fn(w, h);
    }
}
// What GL's GL_LINEAR blit makes of `a` at w x h (each dot's middle sampled, the edges clamped).
Picture scaled_picture(const Picture& a, int w, int h) {
    Picture p;
    p.w = w;
    p.h = h;
    p.rgba.assign(static_cast<size_t>(w * h) * 4, 0);
    if (a.w <= 0 || a.h <= 0) return p;
    for (int y = 0; y < h; y++) {
        const double sy = std::clamp((y + 0.5) * a.h / h - 0.5, 0.0, a.h - 1.0);
        const int y0 = static_cast<int>(sy), y1 = std::min(y0 + 1, a.h - 1);
        const double fy = sy - y0;
        for (int x = 0; x < w; x++) {
            const double sx = std::clamp((x + 0.5) * a.w / w - 0.5, 0.0, a.w - 1.0);
            const int x0 = static_cast<int>(sx), x1 = std::min(x0 + 1, a.w - 1);
            const double fx = sx - x0;
            for (int k = 0; k < 4; k++) {
                const auto at = [&](int xx, int yy) { return a.rgba[static_cast<size_t>(yy * a.w + xx) * 4 + k]; };
                const double v = (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
                p.rgba[static_cast<size_t>(y * w + x) * 4 + k] = static_cast<std::uint8_t>(std::lround(v));
            }
        }
    }
    return p;
}

// The test's own hooks into run_layer: the port's work between two frames, frames the game draws nothing in, a held one.
void (*g_before_frame)(int frame) = nullptr;  // (j_step, before begin_frame)
std::vector<int> g_frames_undrawn;            // the game draws nothing in these (begin_frame, end_frame alone)
int g_hold_at = -1;                           // this frame held (hold_eyes: the phone's selfie lens)
int g_layer_scene[2] = {0, 0};                // the scene's size the run starts with, when not 0 (another Resolution's)
struct LiveShots {                            // what a check reads between frames
    std::vector<Picture> kept[2];             // each eye's target just after a change (before the next frame)
    std::vector<int> kept_frame;
    std::vector<int> told;                    // set_scene_size's answers
    std::string error;
};
LiveShots g_live;
void read_kept(int frame) {  // each eye's target as it is now (between frames), the game's GL state put back after
    for (int k = 0; k < 2; k++) {
        const Target t = static_cast<Target>(k);
        g_live.kept[k].push_back(read(target_framebuffer(t), target_width(t), target_height(t)));
    }
    g_live.kept_frame.push_back(frame);
    ::glPixelStorei(GL_PACK_ALIGNMENT, 4);
    restore_game_state();
}

void resize_between(int frame) {
    if (frame == 2) g_live_before = live_objects();
    if (frame == kResizeFrames - 1) g_live_after = live_objects();
    if (frame % 2 == 0 && frame > 0) {
        g_live.told.push_back(tell_size(&set_scene_size, kResized[frame / 2][0], kResized[frame / 2][1]) ? 1 : 0);
        read_kept(frame);
    }
}

// The kept pictures (read just after the change before `frame`): each eye's the new size, its last picture (`last`)
// scaled to it as GL's blit does, never black.
bool kept_holds(const Shots& mine, int at, int frame, int w, int h, std::string& error) {
    for (int k = 0; k < 2; k++) {
        if (static_cast<size_t>(at) >= g_live.kept[k].size() || frame < 1 || static_cast<size_t>(frame - 1) >= mine.eye[k].size()) {
            error = "a kept picture is missing";
            return false;
        }
        const Picture& kept = g_live.kept[k][at];
        const Picture& last = mine.eye[k][frame - 1];
        const Picture want = scaled_picture(last, w, h);
        const int n = differ(kept, want, 24), lit = grid_lit(kept), lit_last = grid_lit(last);
        if (kept.w != w || kept.h != h || n > w * h / 50 || (lit_last > 0 && lit == 0) || std::abs(lit - lit_last) > 120) {
            char t[300];
            std::snprintf(t, sizeof t, "eye %d just after the change before frame %d (told %dx%d): its target %dx%d, %d dots "
                          "differ from its last picture scaled (%d allowed), %d of %d grid dots drawn (the last picture %d): "
                          "a frame showing it again would be %s", k, frame, w, h, kept.w, kept.h, n, w * h / 50, lit,
                          kDotGrid * kDotGrid, lit_last, lit == 0 ? "BLACK" : "wrong");
            error = t;
            save("resolution_kept_" + std::to_string(frame) + (k == 0 ? "_left" : "_right"), kept, want);
            return false;
        }
    }
    return true;
}

bool resize_check(const std::string& which, std::string& error) {
    const Entry* pick = nullptr;
    for (const Entry& c : cases()) {
        if (which == c.name) pick = &c;
    }
    if (pick == nullptr) {
        error = "no case " + which;
        return false;
    }
    const Entry& e = *pick;
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    TwoCameras::s_same = false;
    g_areas = false;
    const auto frames = [&e]() {
        std::unique_ptr<Case> c = e.make();
        c->frames = kResizeFrames;
        return c;
    };
    Shots mine, truth[3], fixed[3];
    g_layer_warnings.clear();
    g_live = LiveShots{};
    g_before_frame = &resize_between;
    g_live_before = g_live_after = -1;
    std::string text;
    bool ok = run_layer(e, frames(), corr, mine, text);
    g_before_frame = nullptr;
    std::string err;
    for (int k = 0; k < 3 && ok; k++) {
        g_truth_w = kResized[k][0];
        g_truth_h = kResized[k][1];
        ok = run_truth(e, frames(), 0, corr[0], truth[k], err) && run_truth(e, frames(), 1, corr[1], truth[k], err);
        if (ok && e_depth(e.name)) {  // the layer at that size from the start: the depth copies' truth
            g_layer_scene[0] = kResized[k][0];
            g_layer_scene[1] = kResized[k][1];
            ok = run_layer(e, frames(), corr, fixed[k], err);
            g_layer_scene[0] = g_layer_scene[1] = 0;
        }
    }
    g_truth_w = g_truth_h = 0;
    if (!ok) {
        error = text.empty() ? err : text;
        return false;
    }
    for (const int t : g_live.told) {
        if (t == 0) {
            error = "a change between frames was refused";
            return false;
        }
    }
    for (int f = 0; f < kResizeFrames; f++) {
        const int w = kResized[f / 2][0], h = kResized[f / 2][1];
        const Shots& want = truth[f / 2 == 3 ? 0 : f / 2];
        if (f % 2 == 0 && f > 0 && !kept_holds(mine, f / 2 - 1, f, w, h, error)) return false;
        for (int k = 0; k < 2; k++) {
            if (static_cast<size_t>(f) >= mine.eye[k].size() || static_cast<size_t>(f) >= want.eye[k].size()) {
                error = "a frame's picture is missing";
                return false;
            }
            const Picture &a = mine.eye[k][f], &b = want.eye[k][f];
            const int allowed = static_cast<int>(static_cast<long long>(e.allowed) * w * h / (kSW * kSH));
            const int n = differ(a, b, 10), lit = grid_lit(a), lit_want = grid_lit(b);
            if (a.w != w || a.h != h || n > allowed || (lit_want > 0 && lit == 0) || std::abs(lit - lit_want) > 80 ||
                mine.eye[0][f].w != mine.eye[1][f].w || mine.eye[0][f].h != mine.eye[1][f].h) {
                char t[260];
                std::snprintf(t, sizeof t, "eye %d, frame %d (the scene told %dx%d): the picture %dx%d, %d dots differ from the "
                              "plain GL one at that size (%d allowed), %d of %d grid dots drawn (the plain one %d)", k, f, w, h,
                              a.w, a.h, n, allowed, lit, kDotGrid * kDotGrid, lit_want);
                error = t;
                save("resolution_" + which + "_" + std::to_string(f) + (k == 0 ? "_left" : "_right"), a, b);
                return false;
            }
            if (e_depth(e.name)) {  // the depth copies: the new size's, as a run at that size from the start has them
                const Shots& same = fixed[f / 2 == 3 ? 0 : f / 2];
                const Picture& d = mine.depth[k][f];
                const Picture& dw = same.depth[k][f];
                if (d.w != w / 2 || d.h != h / 2 || differ(d, dw, 0) != 0) {
                    char t[200];
                    std::snprintf(t, sizeof t, "eye %d, frame %d: the depth copy %dx%d (%d dots off the run at %dx%d from the "
                                  "start, its %dx%d)", k, f, d.w, d.h, differ(d, dw, 0), w, h, dw.w, dw.h);
                    error = t;
                    return false;
                }
            }
        }
    }
    if (g_live_before < 0 || g_live_after != g_live_before) {
        error = "GL objects alive before the changes " + std::to_string(g_live_before) + ", after them (the same size "
                "again) " + std::to_string(g_live_after) + ": left behind";
        return false;
    }
    return true;
}

// res42: right after a change, a frame the game draws nothing in, then (after another) a held frame (the phone's selfie
// lens: the right eye kept, no replay): each eye the new size and its last picture, never black; the held frame's depth
// copies none or the new size's; the frames the game draws after: the plain picture at the new size.
// Frames: 0, 1 at 100%; 150% before 2; 2 drawn nothing; 3 drawn; 200% before 4; 4 held; 5 drawn; 100% before 6; 6, 7 drawn.
constexpr int kHoldSizes[8] = {0, 0, 1, 1, 2, 2, 0, 0};  // (kResized's)
void hold_between(int frame) {
    if (frame == 2 || frame == 4 || frame == 6) {
        const int* s = kResized[kHoldSizes[frame]];
        g_live.told.push_back(tell_size(&set_scene_size, s[0], s[1]) ? 1 : 0);
        read_kept(frame);
    }
    hold_eyes(frame == g_hold_at);
}
bool live_hold_check(const std::string& which, std::string& error) {
    const Entry* pick = nullptr;
    for (const Entry& c : cases()) {
        if (which == c.name) pick = &c;
    }
    if (pick == nullptr) {
        error = "no case " + which;
        return false;
    }
    const Entry& e = *pick;
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    TwoCameras::s_same = false;
    g_areas = false;
    const auto frames = [&e]() {
        std::unique_ptr<Case> c = e.make();
        c->frames = 8;
        return c;
    };
    Shots mine, truth[3];
    g_live = LiveShots{};
    g_before_frame = &hold_between;
    g_frames_undrawn = {2};
    g_hold_at = 4;
    std::string text;
    bool ok = run_layer(e, frames(), corr, mine, text);
    g_before_frame = nullptr;
    g_frames_undrawn.clear();
    g_hold_at = -1;
    hold_eyes(false);
    std::string err;
    for (int k = 0; k < 3 && ok; k++) {
        g_truth_w = kResized[k][0];
        g_truth_h = kResized[k][1];
        ok = run_truth(e, frames(), 0, corr[0], truth[k], err) && run_truth(e, frames(), 1, corr[1], truth[k], err);
    }
    g_truth_w = g_truth_h = 0;
    if (!ok) {
        error = text.empty() ? err : text;
        return false;
    }
    for (const int t : g_live.told) {
        if (t == 0) {
            error = "a change between frames was refused";
            return false;
        }
    }
    for (int at = 0; at < 3; at++) {
        const int f = 2 + 2 * at, *s = kResized[kHoldSizes[f]];
        if (!kept_holds(mine, at, f, s[0], s[1], error)) return false;
    }
    for (int f = 0; f < 8; f++) {
        const int* s = kResized[kHoldSizes[f]];
        for (int k = 0; k < 2; k++) {
            if (static_cast<size_t>(f) >= mine.eye[k].size()) {
                error = "a frame's picture is missing";
                return false;
            }
            const Picture& a = mine.eye[k][f];
            // drawn nothing: both kept; held: the right eye kept (the left drawn, as the plain one)
            const bool kept = f == 2 || (f == 4 && k == 1);
            const Picture& b = kept ? g_live.kept[k][f / 2 - 1] : truth[kHoldSizes[f]].eye[k][f];
            const int n = differ(a, b, kept ? 0 : 10), lit = grid_lit(a), lit_want = grid_lit(b);
            const int allowed = kept ? 0 : static_cast<int>(static_cast<long long>(e.allowed) * s[0] * s[1] / (kSW * kSH));
            if (a.w != s[0] || a.h != s[1] || n > allowed || (lit_want > 0 && lit == 0)) {
                char t[300];
                std::snprintf(t, sizeof t, "eye %d, frame %d (%s, the scene %dx%d): the picture %dx%d, %d dots differ from %s "
                              "(%d allowed), %d of %d grid dots drawn (%d wanted)", k, f,
                              f == 2 ? "the game drew nothing" : f == 4 ? "held: the selfie lens" : "drawn", s[0], s[1], a.w,
                              a.h, n, kept ? "its kept picture" : "the plain GL one", allowed, lit, kDotGrid * kDotGrid, lit_want);
                error = t;
                save("resolution_hold_" + which + "_" + std::to_string(f) + (k == 0 ? "_left" : "_right"), a, b);
                return false;
            }
        }
    }
    for (int k = 0; k < 2 && e_depth(e.name); k++) {  // the held frame's depth: none (made again) or the new size's
        const Picture& d = mine.depth[k][4];
        if (!d.rgba.empty() && (d.w != kResized[2][0] / 2 || d.h != kResized[2][1] / 2)) {
            error = "the held frame after a change gave a depth copy of " + std::to_string(d.w) + "x" + std::to_string(d.h) +
                    " (the old size's)";
            return false;
        }
        const Picture& d5 = mine.depth[k][5];
        if (d5.w != kResized[2][0] / 2 || d5.h != kResized[2][1] / 2) {
            error = "the frame drawn after the held one has no depth copy of the new size";
            return false;
        }
    }
    return true;
}

// res42: 50 changes up and down between frames, a frame drawn after each (under 100% too), back to 100%: each eye's
// picture the new size and drawn after every change (not black), the last the plain picture, and as many GL objects
// alive as before the first change. A change asked for inside a frame is refused and changes nothing.
constexpr int kLeakChanges = 50;
constexpr int kLeakPercents[8] = {150, 200, 120, 60, 170, 80, 130, 100};
int leak_size(int i, int k) {  // change i (1..50): the scene's size (the last: 100%)
    const int p = i == kLeakChanges ? 100 : kLeakPercents[(i - 1) % 8];
    return std::max(64, (k == 0 ? kSW : kSH) * p / 100);
}
std::vector<std::pair<int, int>> g_leak_sizes;  // each frame's told size
void leak_between(int frame) {
    if (frame == 2) g_live_before = live_objects();
    if (frame >= 2 && frame < 2 + kLeakChanges) {
        const int i = frame - 1;
        g_live.told.push_back(tell_size(&set_scene_size, leak_size(i, 0), leak_size(i, 1)) ? 1 : 0);
    }
    if (frame == 3 + kLeakChanges) g_live_after = live_objects();
}
bool live_leak_check(const std::string& which, std::string& error) {
    const Entry* pick = nullptr;
    for (const Entry& c : cases()) {
        if (which == c.name) pick = &c;
    }
    if (pick == nullptr) {
        error = "no case " + which;
        return false;
    }
    const Entry& e = *pick;
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    TwoCameras::s_same = false;
    g_areas = false;
    const int count = 5 + kLeakChanges;
    const auto frames = [&e]() {
        std::unique_ptr<Case> c = e.make();
        c->frames = 5 + kLeakChanges;
        return c;
    };
    Shots mine, truth;
    g_live = LiveShots{};
    g_before_frame = &leak_between;
    g_live_before = g_live_after = -1;
    std::string text;
    bool ok = run_layer(e, frames(), corr, mine, text);
    g_before_frame = nullptr;
    std::string err;
    ok = ok && run_truth(e, frames(), 0, corr[0], truth, err) && run_truth(e, frames(), 1, corr[1], truth, err);
    if (!ok) {
        error = text.empty() ? err : text;
        return false;
    }
    if (static_cast<int>(g_live.told.size()) != kLeakChanges) {
        error = "not every change was asked for";
        return false;
    }
    for (int i = 1; i <= kLeakChanges; i++) {
        if (g_live.told[i - 1] == 0) {
            error = "change " + std::to_string(i) + " between frames was refused";
            return false;
        }
    }
    for (int f = 0; f < count; f++) {
        const int i = std::clamp(f - 1, 0, kLeakChanges);  // (the change before frame f: f - 1; none before 2)
        const int w = f < 2 ? kSW : leak_size(i, 0), h = f < 2 ? kSH : leak_size(i, 1);
        for (int k = 0; k < 2; k++) {
            const Picture& a = mine.eye[k][f];
            const int lit = grid_lit(a), lit_want = grid_lit(truth.eye[k][f]);
            if (a.w != w || a.h != h || lit * 5 < lit_want * 4) {
                error = "eye " + std::to_string(k) + ", frame " + std::to_string(f) + " (told " + std::to_string(w) + "x" +
                        std::to_string(h) + "): the picture " + std::to_string(a.w) + "x" + std::to_string(a.h) + ", " +
                        std::to_string(lit) + " grid dots drawn (the plain one at 100% " + std::to_string(lit_want) + ")";
                return false;
            }
            if (f >= 1 + kLeakChanges) {  // back at 100%: the plain picture
                const int n = differ(a, truth.eye[k][f], 10);
                if (n > e.allowed) {
                    error = "eye " + std::to_string(k) + ", frame " + std::to_string(f) + " back at 100%: " + std::to_string(n) +
                            " dots differ from the plain picture";
                    save("resolution_leak_" + which + "_" + std::to_string(f) + (k == 0 ? "_left" : "_right"), a, truth.eye[k][f]);
                    return false;
                }
            }
        }
    }
    if (g_live_before < 0 || g_live_after != g_live_before) {
        error = "GL objects alive before the 50 changes " + std::to_string(g_live_before) + ", after them (100% again) " +
                std::to_string(g_live_after) + ": left behind";
        return false;
    }
    return true;
}

// A change asked for inside a frame (between begin_frame and end_frame) is refused: false, nothing changed.
struct RefusedInFrame : Case {
    std::unique_ptr<Case> inner;
    bool* answer = nullptr;
    void init(Game& g) override { inner->init(g); }
    void between(Game& g) override { inner->between(g); }
    void before(Game& g, Mat4* m) override { inner->before(g, m); }
    void frame(Game& g) override {
        if (g.frame == 1) *answer = tell_size(&set_scene_size, kSW * 3 / 2, kSH * 3 / 2);
        inner->frame(g);
    }
};
bool live_refused_check(const std::string& which, std::string& error) {
    const Entry* pick = nullptr;
    for (const Entry& c : cases()) {
        if (which == c.name) pick = &c;
    }
    if (pick == nullptr) {
        error = "no case " + which;
        return false;
    }
    const Entry& e = *pick;
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    TwoCameras::s_same = false;
    g_areas = false;
    bool answer = true;
    auto c = std::make_unique<RefusedInFrame>();
    c->inner = e.make();
    c->frames = 3;
    c->answer = &answer;
    Shots mine, truth;
    std::string text, err;
    bool ok = run_layer(e, std::move(c), corr, mine, text);
    const auto plain = [&e]() {
        std::unique_ptr<Case> p = e.make();
        p->frames = 3;
        return p;
    };
    ok = ok && run_truth(e, plain(), 0, corr[0], truth, err) && run_truth(e, plain(), 1, corr[1], truth, err);
    if (!ok) {
        error = text.empty() ? err : text;
        return false;
    }
    if (answer) {
        error = "a change asked for inside a frame was not refused";
        return false;
    }
    for (int f = 0; f < 3; f++) {
        for (int k = 0; k < 2; k++) {
            const Picture& a = mine.eye[k][f];
            if (a.w != kSW || a.h != kSH || differ(a, truth.eye[k][f], 10) > e.allowed) {
                error = "eye " + std::to_string(k) + ", frame " + std::to_string(f) + ": a refused change changed the picture";
                return false;
            }
        }
    }
    return true;
}

// 0.6.5 hold_eyes (the phone's selfie lens): a held frame replays no right eye (its picture stays the last frame's, dot
// for dot), keeps camera(), copies no depth (target_depth gives the last frame's copies), and holds that frame only.
bool hold_check(std::string& error) {
    const Entry* pick = nullptr;
    for (const Entry& c : cases()) {
        if (e_depth(c.name)) {
            pick = &c;
            break;
        }
    }
    if (pick == nullptr) {
        error = "no case with the depth copied";
        return false;
    }
    const Entry& e = *pick;
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    set_game_size(kW, kH);
    g_scaled_tex.clear();
    g_scaled_rb.clear();
    set_scene_size(e.reshaped ? kSW : 0, e.reshaped ? kSH : 0);
    set_share_passes(true);
    g_depth_off = false;
    g_depth_fails = 0;
    set_want_depth(2);
    g_case_source = e.source;
    set_corr_source(e.source);
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    TwoCameras::s_same = false;
    std::unique_ptr<Case> c = e.make();
    Game g;
    g.layer = true;
    enter_gl_thread();
    g.init();
    c->init(g);
    constexpr int kHeld = 2;
    Picture right_before;
    long cam_before = -1;
    GLuint depth_before[2] = {0, 0};
    for (g.frame = 0; g.frame < std::min(c->frames, 4); g.frame++) {
        enter_gl_thread();
        c->between(g);
        const bool hold = g.frame == kHeld;
        hold_eyes(hold);
        begin_frame(Mode::kStereo, corr[0], corr[1]);
        if (eyes_held() != hold && error.empty()) error = "eyes_held() is not the frame's own";
        c->frame(g);
        const FrameResult r = end_frame();
        const Picture right = read(target_framebuffer(kRight), target_width(kRight), target_height(kRight));
        if (hold) {
            if (r.replayed && error.empty()) error = "a held frame replayed the right eye";
            if (differ(right, right_before, 0) != 0 && error.empty()) error = "a held frame changed the right eye's picture";
            if (camera().frame != cam_before && error.empty()) error = "a held frame changed the camera";
            for (int k = 0; k < 2; k++) {
                if (target_depth(static_cast<Target>(k)) != depth_before[k] && error.empty()) {
                    error = "a held frame did not give the last frame's depth";
                }
            }
        } else {
            if (!r.replayed && error.empty()) error = "a frame after the held one was not replayed";
            if (g.frame > kHeld && camera().frame == cam_before && error.empty()) error = "the camera stayed held";
        }
        right_before = right;
        cam_before = camera().frame;
        for (int k = 0; k < 2; k++) depth_before[k] = target_depth(static_cast<Target>(k));
        if (g.frame == kHeld - 1 && (depth_before[0] == 0 || depth_before[1] == 0) && error.empty()) {
            error = "no depth copied before the held frame";
        }
        port_work();
        restore_game_state();
    }
    hold_eyes(false);
    if (error.empty()) error = g.error;
    return error.empty();
}

// 0.6.8 (set_head_follow): four frames of LensesFollow through the layer: 0 one view (the identity) not held, 1 the two
// eyes, 2 HELD with the identity (the selfie lens's own frame), 3 the two eyes. `way`: 0 off, 1 on, 2 on with no move
// known. Each eye's picture after each frame.
constexpr int kFollowHeld = 2;
bool g_follow_known = true;
#ifndef TVR_NO_FOLLOW
bool follow_move(float r[9], float from[3], float to[3]) {  // (the harness's skin::head_move)
    if (!g_follow_known) return false;
    for (int i = 0; i < 9; i++) r[i] = 0;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) r[i * 3 + j] = LensesFollow::s_move.at(i, j);
    }
    for (int i = 0; i < 3; i++) from[i] = LensesFollow::s_at[i];
    // x -> R (x - from) + to: `to` is where the move puts `from` (R from + T)
    for (int i = 0; i < 3; i++) {
        to[i] = LensesFollow::s_move.at(i, 3) + r[i * 3] * from[0] + r[i * 3 + 1] * from[1] + r[i * 3 + 2] * from[2];
    }
    return true;
}
#endif
bool keep_matrices(const Camera&, Mat4*) { return false; }  // (the port's callback: the camera known, the matrices kept)
bool follow_run(int way, std::vector<Picture> eyes[2], std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    set_game_size(kW, kH);
    g_scaled_tex.clear();
    g_scaled_rb.clear();
    set_scene_size(0, 0);
    set_share_passes(true);
    g_depth_off = false;
    g_depth_fails = 0;
    set_want_depth(0);
    set_corr_source(&keep_matrices);
#ifndef TVR_NO_FOLLOW
    g_head_move = &follow_move;
    g_follow_known = way != 2;
    set_head_follow(way != 0, LensesFollow::kReach);
#endif
    LensesFollow::s_truth_moved = false;
    std::unique_ptr<Case> c = std::make_unique<LensesFollow>();
    Game g;
    g.layer = true;
    enter_gl_thread();
    g.init();
    c->init(g);
    for (g.frame = 0; g.frame < 4; g.frame++) {
        enter_gl_thread();
        const bool hold = g.frame == kFollowHeld, one = hold || g.frame == 0;
        hold_eyes(hold);
        begin_frame(Mode::kStereo, one ? Mat4::identity() : eye_matrix(0), one ? Mat4::identity() : eye_matrix(1));
        c->frame(g);
        g.check("the layer's frame");
        const FrameResult r = end_frame();
        if (r.replay_errors != 0 && error.empty()) error = "GL errors in the replay";
        for (int k = 0; k < 2; k++) {
            const Target tg = static_cast<Target>(k);
            eyes[k].push_back(read(target_framebuffer(tg), target_width(tg), target_height(tg)));
        }
        port_work();
        restore_game_state();
        g.check("after the frame");
    }
    hold_eyes(false);
#ifndef TVR_NO_FOLLOW
    set_head_follow(false, 0);
    g_head_move = &skin::head_move;
    g_follow_known = true;
#endif
    set_corr_source(nullptr);
    if (error.empty()) error = g.error;
    return error.empty();
}

// The plain truth of frame kFollowHeld (the identity: the game's own picture), his lenses moved or not.
bool follow_truth(bool moved, Picture& out, std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    Game g;
    g_truth = &g;
    g.corr = Mat4::identity();
    g.init();
    std::unique_ptr<Case> c = std::make_unique<LensesFollow>();
    c->init(g);
    LensesFollow::s_truth_moved = moved;
    g.frame = kFollowHeld;
    c->frame(g);
    LensesFollow::s_truth_moved = false;
    out = read(g.screen, g.w, g.h);
    ::glPixelStorei(GL_PACK_ALIGNMENT, 4);
    if (!g.error.empty()) error = "the fake game itself is wrong: " + g.error;
    return g.error.empty();
}

bool follow_check(std::string& error, std::string& told) {
#ifdef TVR_NO_FOLLOW
    error = "this layer has no set_head_follow: in the selfie lens's frame his mask's lenses stay at the game's head while "
            "his head is drawn elsewhere (0.6.7: see-through eye holes)";
    told.clear();
    return false;
#else
    LensesFollow::head_at(LensesFollow::s_at);
    // his head's move: turned 18 degrees about (0.3, 1, 0.2), then 0.35 right, 0.25 up, 0.3 nearer (world units)
    {
        const float ax[3] = {0.3f, 1.0f, 0.2f};
        const float n = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        const float x = ax[0] / n, y = ax[1] / n, z = ax[2] / n, a = 18.0f * 3.14159265f / 180.0f;
        const float c = std::cos(a), s = std::sin(a), k = 1 - c;
        const float R[3][3] = {{c + x * x * k, x * y * k - z * s, x * z * k + y * s},
                               {y * x * k + z * s, c + y * y * k, y * z * k - x * s},
                               {z * x * k - y * s, z * y * k + x * s, c + z * z * k}};
        const float* at = LensesFollow::s_at;
        const float shift[3] = {0.35f, 0.25f, 0.3f};
        Mat4 m = Mat4::identity();
        for (int i = 0; i < 3; i++) {
            float t = at[i] + shift[i];
            for (int j = 0; j < 3; j++) {
                m.at(i, j) = R[i][j];
                t -= R[i][j] * at[j];
            }
            m.at(i, 3) = t;  // x -> R (x - at) + at + shift
        }
        LensesFollow::s_move = m;
    }
    std::vector<Picture> off[2], on[2], none[2];
    Picture moved, still;
    if (!follow_run(0, off, error) || !follow_run(1, on, error) || !follow_run(2, none, error) ||
        !follow_truth(true, moved, error) || !follow_truth(false, still, error)) {
        return false;
    }
    char t[400];
    // every frame but the held one, and the held one's right eye (not drawn): the same to the dot, on or off
    for (int k = 0; k < 2; k++) {
        for (int f = 0; f < 4; f++) {
            if (f == kFollowHeld && k == 0) continue;
            for (const auto* other : {&on[k], &none[k]}) {
                const int n = differ((*other)[static_cast<size_t>(f)], off[k][static_cast<size_t>(f)], 0);
                if (n != 0) {
                    std::snprintf(t, sizeof t, "frame %d (%s), eye %d: %d dots other than with it off", f,
                                  f == 0 ? "one view, not held" : f == kFollowHeld ? "held" : "two eyes", k, n);
                    error = t;
                    save("follow_frame" + std::to_string(f) + "_eye" + std::to_string(k), (*other)[static_cast<size_t>(f)],
                         off[k][static_cast<size_t>(f)]);
                    return false;
                }
            }
        }
    }
    const Picture& held_on = on[0][kFollowHeld];
    const Picture& held_off = off[0][kFollowHeld];
    const Picture& held_none = none[0][kFollowHeld];
    const int on_moved = differ(held_on, moved, 10), off_still = differ(held_off, still, 10),
              none_still = differ(held_none, still, 10), apart = differ(moved, still, 10), lit = grid_lit(held_on);
    std::snprintf(t, sizeof t, "the held frame: on %d dots off the truth with the lenses moved, off %d off the truth unmoved, "
                  "no move known %d; the move shows in %d dots; %d of %d grid dots drawn", on_moved, off_still, none_still,
                  apart, lit, kDotGrid * kDotGrid);
    told = t;
    if (on_moved > kAllowed || off_still > kAllowed || none_still > kAllowed || apart < 4 * kAllowed || lit < kDotGrid * kDotGrid / 2) {
        error = told;
        save("follow_held_on", held_on, moved);
        save("follow_held_off", held_off, still);
        return false;
    }
    return true;
#endif
}

// 0.6.9 (selfie_live; the owner's 0.6.8: the selfie view "starts running at like a low choppy frame rate ... make sure they
// both run equally"): the phone's selfie lens drawn LIVE in the eyes' own frames. His skinned draw (BoneMatrices: the game
// sets its palette once, the layer's harness gives his palette for the lens: his head elsewhere) and his mask's lenses (the
// reflective material from buffers: two pieces at his head, two far off) are kept as drawn for the left eye and drawn once
// more after the right eye's replay into the lens's own picture (set_lens: `s_lens` its matrix). Every frame, both eyes the
// same to the dot as with it off (and the frames after: the programs' uniforms and the state put back); the lens's picture
// the truth's: his body by the lens palette through the lens, the near pieces moved with his head, the far ones left out.
struct SelfieLive : Case {
    Prog body, lens;
    GLint b_wvp = -1, b_bones = -1, l_wvp = -1, l_world = -1;
    GLuint vb = 0, lvb = 0;
    static Mat4 s_lens;           // the frame's camera's clip space to the lens's
    static bool s_truth_lens;     // the truth: the lens's picture alone (his draws through s_lens, his lens palette)
    static bool s_without;        // the truth of a held frame for the backdrop: his body and his mask's near pieces left out
    static Mat4 s_move;           // his head's move (world), round s_at
    static float s_at[3];
    static constexpr float kReach = 2.9f;
    // 0.6.11 (v68) his mask's lenses as the game has them: skinned on the CPU, so their vertices are in the world already and
    // the draw's matrix is the world's own (its place: the world's origin, not near his head). s_count: 0 the pieces above;
    // else three draws: s_count indices at his head, s_count far off, and 6 more at his head (no lens of his: not kept).
    // s_way: 0 vertices and indices in the game's memory, 1 the vertices there, 2 both in buffers.
    static int s_count, s_way;
    // 0.6.11 (v68, lens_whole_*): the piece of skinned_pieces not drawn (-1: all drawn); the eyes' hide sphere's centre off his
    // head joint (the game's head drawn a step off his lenses); every other frame 3 above (s_jump: the head a frame before
    // near); s_third: no hide sphere (third person, a cutscene)
    static int s_skip;
    static float s_hide_off[3];
    static bool s_jump, s_third;
    static float reach() { return s_count > 0 ? 0.7f : kReach; }
    static constexpr int kLensW = 96, kLensH = 160;
    static void palette(bool for_lens, float out[48]) {
        const Mat4 b[3] = {Mat4::identity(), for_lens ? move(-0.6f, 0.7f, 0.4f) * turn_y(0.35f) : move(0.0f, 0.25f, 0.0f),
                           Mat4::identity()};
        for (int i = 0; i < 3; i++) std::copy(b[i].m, b[i].m + 16, out + i * 16);
    }
    static std::string vs() {
        return Game::head() + "uniform mat4 wvp; uniform mat4 BoneMatrices[3];\n"
                              "attribute vec3 position; attribute vec2 SkinIndices; attribute vec4 SkinWeights;\n"
                              "void main() { gl_Position = wvp * (BoneMatrices[int(SkinIndices.x + 0.5)] * vec4(position, 1.0));\n"
                              "  v_col = SkinWeights; v_uv = SkinIndices; }\n";
    }
    static std::string fs() { return Game::head() + "void main() { gl_FragColor = vec4(v_col.rgb, 1.0); }\n"; }
    Prog skinned(Game& g) {
        Prog p;
        p.name = g.gl.glCreateProgram();
        g.gl.glBindAttribLocation(p.name, 1, "SkinIndices");
        g.gl.glBindAttribLocation(p.name, 2, "SkinWeights");
        g.link(p, vs(), fs());
        return p;
    }
    void init(Game& g) override {
        body = skinned(g);
        b_wvp = g.gl.glGetUniformLocation(body.name, "wvp");
        b_bones = g.gl.glGetUniformLocation(body.name, "BoneMatrices");
        lens = g.program(Lenses::vs(), Lenses::fs());
        l_wvp = g.gl.glGetUniformLocation(lens.name, "wvp");
        l_world = g.gl.glGetUniformLocation(lens.name, "world");
        // his body: a quad on bone 0 (his chest), one on bone 1 (his head), before the wall
        std::vector<Vtx> v = cells(13, 2, 4, -4.0f);
        for (size_t k = 4; k < 8; k++) v[k].u = 1.0f;
        for (size_t k = 0; k < 4; k++) v[k].u = 0.0f;
        for (Vtx& x : v) x.v = 0.0f;
        vb = g.vertices(v);
        // his mask's lenses: cells 8 and 9 at his head, 23 and 12 far off (as LensesFollow's)
        std::vector<Vtx> l(16);
        const int at[4] = {8, 9, 23, 12};
        for (int i = 0; i < 4; i++) cell_quad(&l[static_cast<size_t>(i) * 4], at[i], color_of(at[i]), -6.0f);
        lvb = g.vertices(l);
        g.use(body);
        float pal[48];
        palette(s_truth_lens, pal);
        g.gl.glUniformMatrix4fv(b_bones, 3, GL_FALSE, pal);  // (once: the game's palette stays set)
    }
    void frame(Game& g) override {
        const Mat4 vp = g.view_projection();
        const Mat4 to = s_truth_lens ? s_lens : g.layer ? Mat4::identity() : g.corr;
        if (!s_truth_lens) {
            g.begin_scene();
            for (int i = 0; i < 24; i++) g.draw_quad(i, color_of(i), -9.0f);  // (the scene's framebuffer: 20 camera draws)
        }
        const bool without = s_without && !g.layer;
        g.use(body);
        g.matrix(b_wvp, to * vp);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.quad_ib);
        g.layout(nullptr);
        g.arrays();
        if (!without) g.triangles(12);
        g.use(lens);
        if (s_count > 0) {
            skinned_pieces(g, to * vp);
            if (!s_truth_lens) g.end_scene();
            return;
        }
        const Mat4 w = move(0.3f, -0.2f, 0.1f);
        for (int i = 0; i < 4; i++) {
            if (s_truth_lens && i >= 2) break;  // (the far pieces: none in the lens's picture)
            if (without && i < 2) continue;      // (the near ones: none in the backdrop)
            g.matrix(l_wvp, to * vp * (s_truth_lens ? s_move * w : w));
            g.matrix(l_world, w);
            engine_defaults(g, lens, true);
            g.draw_buffer(lvb, 1, i);
        }
        if (!s_truth_lens) g.end_scene();
    }
    // `count` indices over a rectangle about his head joint (from x0 to x1, 0.9 high), `off` to its side
    static std::vector<Vtx> skinned_mesh(int count, float x0, float x1, float off, Color c) {
        const int n = count / 6;
        std::vector<Vtx> v(static_cast<size_t>(n) * 4);
        const auto y = [n](int i) { return s_at[1] - 0.45f + 0.9f * static_cast<float>(i) / static_cast<float>(n); };
        for (int i = 0; i < n; i++) {
            const float l = s_at[0] + x0 + off, r = s_at[0] + x1 + off;
            Vtx* q = &v[static_cast<size_t>(i) * 4];
            q[0] = {l, y(i), s_at[2], 0, 0, c, 255}, q[1] = {r, y(i), s_at[2], 1, 0, c, 255};
            q[2] = {r, y(i + 1), s_at[2], 1, 1, c, 255}, q[3] = {l, y(i + 1), s_at[2], 0, 1, c, 255};
        }
        return v;
    }
    void skinned_pieces(Game& g, const Mat4& vp) {
        for (int i = 0; i < 3; i++) {
            if (s_truth_lens && i > 0) break;  // (the far one and the other count: none in the lens's picture)
            if (i == s_skip) continue;
            const int count = i == 2 ? s_count + 6 : s_count;
            const std::vector<Vtx> v = i == 2 ? skinned_mesh(count, 0.05f, 0.45f, 0, color_of(5))
                                              : skinned_mesh(count, -0.45f, -0.05f, i == 1 ? 2.5f : 0.0f, color_of(8 + i));
            g.matrix(l_wvp, s_truth_lens ? vp * s_move : vp);
            g.matrix(l_world, Mat4::identity());
            engine_defaults(g, lens, true);
            if (s_way == 0) {
                g.draw_batch(v);  // (the game's memory holds something else at once: the copies alone are right)
                continue;
            }
            if (sk_vb[i] == 0) {
                sk_vb[i] = g.vertices(v);
                const std::vector<std::uint16_t> idx = quad_indices(count / 6);
                sk_ib[i] = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
            }
            if (s_way == 1) g.fill(v);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, s_way == 1 ? 0 : sk_vb[i]);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sk_ib[i]);
            g.layout(s_way == 1 ? g.batch.data() : nullptr);
            g.triangles(count);
            if (s_way == 1) g.reuse_memory();
        }
    }
    GLuint sk_vb[3] = {}, sk_ib[3] = {};
};
// 1.0.1 (item 73, vr/people_bites.h): a bitten body among others: the four shaders that skin by `locP`, by the game's own words. The truth
// moves each vertex itself (bites::moved) and reddens it. A palette of 2 matrices of 16 (the pieces need all 16), beside a whole body drawn
// by the same program before and after, and nobody bitten in the first two frames and the last.
#if __has_include("vr/people_bites.h")
struct BittenBody : Case {
    Prog body;
    GLint u_vp = -1, u_bones = -1, u_mask = -1, u_tint = -1;
    GLuint vb[2] = {};
    BittenBody() { frames = 7; }
    static bites::Drawn drawn() {
        bites::Drawn d;
        d.middle[0] = -1.2f, d.middle[1] = 0.1f, d.middle[2] = -6.0f;
        d.hips[2] = 97.0f, d.head[2] = 500.0f;
        const float v[4][10] = {{0, 0.6f, 0, 0, 1.4f, 0, 0, 0.6f, 0, 0.4f},               // the head
                                {0.3f, 0.2f, 0, 0.9f, 0.1f, 0, 0.3f, 0.2f, 0, 0.25f},    // an arm
                                {0.7f, 0.1f, 0, 0.9f, -0.9f, 0, 0.3f, 0.2f, 0, 0.25f},   // ... and on
                                {-0.4f, -0.2f, 0, -0.4f, -0.2f, 0, 1, 0, 0, -0.35f}};    // a hollow in the trunk's side
        for (const auto& p : v) std::copy(p, p + 10, d.v + d.n), d.n += 10;
        return d;
    }
    static std::vector<Vtx> grid(float x, Color c, bool bitten) {
        std::vector<Vtx> v;
        const bites::Drawn d = drawn();
        for (int j = 0; j < 20; j++) {
            for (int i = 0; i < 12; i++) {
                const float at[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                for (const auto& k : at) {
                    bites::Vec3 p{x - 0.7f + 1.4f * (static_cast<float>(i) + k[0]) / 12, -1.2f + 2.4f * (static_cast<float>(j) + k[1]) / 20, -6.0f};
                    float red = 0;
                    if (bitten) p = bites::moved(p, d, red);
                    v.push_back({p.x, p.y, p.z, 0, red, c, 255});
                }
            }
        }
        return v;
    }
    static std::string vs(bool layer) {
        if (!layer) {
            return Game::head() + "uniform mat4 viewprojection; attribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
                                  "void main() { gl_Position = viewprojection * vec4(position, 1.0); v_uv = texcoord; v_col = color; }\n";
        }
        return "#define HIGHP highp\n#define MEDIUMP mediump\n#define LOWP lowp\n#define MAX_BONE_COUNT 16\n" + Game::head() +
               "uniform HIGHP mat4 viewprojection;\nattribute HIGHP vec3 position; attribute vec4 color;\nHIGHP vec3 locP;\n"
               "uniform HIGHP mat4 BoneMatrices[MAX_BONE_COUNT];\nuniform LOWP vec4 WeightMask;\n"
               "attribute HIGHP vec4 SkinWeights;\nattribute MEDIUMP vec4 SkinIndices;\n"
               "void main() { HIGHP vec4 w = SkinWeights * WeightMask; locP = w.w * (BoneMatrices[int(SkinIndices.x)] * vec4(position, 1.0)).xyz;\n"
               "  gl_Position = viewprojection*vec4(locP, 1.0); v_col = color; v_uv = vec2(0.0); }\n";
    }
    static std::string fs(bool layer) {
        return Game::head() + "uniform mediump vec4 CharDiffuseColor;\nvoid main() { gl_FragColor = vec4(v_col.rgb, 1.0) * CharDiffuseColor;\n" +
               (layer ? ""
                      : "  if (v_uv.y > 0.004) gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.42, 0.012, 0.02) * (0.4 + 0.6 * dot(gl_FragColor.rgb,\n"
                        "    vec3(0.334))), clamp(v_uv.y * 1.6, 0.0, 1.0));\n") +
               "}\n";
    }
    void init(Game& g) override {
        body.name = g.gl.glCreateProgram();
        if (g.layer) {  // (its weights by the colour's fourth number: 1; its index by the picture's place: 0)
            g.gl.glBindAttribLocation(body.name, 1, "SkinIndices");
            g.gl.glBindAttribLocation(body.name, 2, "color");
            g.gl.glBindAttribLocation(body.name, 3, "SkinWeights");
        }
        g.link(body, vs(g.layer), fs(g.layer));
        u_vp = g.gl.glGetUniformLocation(body.name, "viewprojection");
        u_tint = g.gl.glGetUniformLocation(body.name, "CharDiffuseColor");
        if (g.layer) {
            u_bones = g.gl.glGetUniformLocation(body.name, "BoneMatrices");
            u_mask = g.gl.glGetUniformLocation(body.name, "WeightMask");
            vb[0] = g.vertices(grid(-1.2f, {200, 160, 90}, false)), vb[1] = g.vertices(grid(1.2f, {90, 170, 200}, false));
        }
    }
    void draw(Game& g, int who, bool bitten) {
        if (g.layer) {
            Mat4 b[2] = {Mat4::identity(), Mat4::identity()};
            if (who == 1) b[0].m[13] = b[1].m[13] = 0.0f, b[0].m[14] = b[1].m[14] = 2.0f;  // (another's: his hips are not there)
            g.gl.glUniformMatrix4fv(u_bones, 2, GL_FALSE, b[0].m);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb[who]);
        } else {
            std::vector<Vtx> v = grid(who == 0 ? -1.2f : 1.2f, who == 0 ? Color{200, 160, 90} : Color{90, 170, 200}, who == 0 && bitten);
            if (who == 1) for (Vtx& x : v) x.z += 2.0f;
            GLuint b = g.vertices(v);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, b);
        }
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.quad_ib);
        g.layout(nullptr);
        g.arrays();
        if (g.layer) {
            g.gl.glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), at_byte(20));
            g.gl.glEnableVertexAttribArray(3);
        }
        for (int from = 0; from < 240; from += 40) g.triangles(240, static_cast<size_t>(from) * 12);
        if (g.layer) g.gl.glDisableVertexAttribArray(3);
    }
    void frame(Game& g) override {
        const bool bitten = g.frame >= 2 && g.frame < 6;
        const bites::Drawn d = drawn();
        if (g.layer) set_bites(&d, bitten ? 1 : 0, 1.0f);
        g.begin_scene();
        for (int i = 0; i < 24; i++) g.draw_quad(i, color_of(i), -9.0f);
        g.use(body);
        g.matrix(u_vp, g.layer ? g.view_projection() : g.corr * g.view_projection());
        g.gl.glUniform4f(u_tint, 1, 1, 1, 1);
        if (g.layer) g.gl.glUniform4f(u_mask, 1, 1, 1, 1);
        draw(g, 1, false), draw(g, 0, bitten), draw(g, 1, false);
        g.end_scene();
        if (g.layer && take_bitten_draws() != (bitten ? 6 : 0)) g.error = "the bitten body's draws not found (or another's marked)";
    }
};
CASE(BittenBody, "bitten_body")
CASE(BittenBody, "bitten_body_reshaped", true)
#endif
int SelfieLive::s_count = 0;
int SelfieLive::s_way = 0;
int SelfieLive::s_skip = -1;
float SelfieLive::s_hide_off[3] = {0, 0, 0};
bool SelfieLive::s_jump = false;
bool SelfieLive::s_third = false;
Mat4 SelfieLive::s_lens = Mat4::identity();
bool SelfieLive::s_truth_lens = false;
bool SelfieLive::s_without = false;
Mat4 SelfieLive::s_move = Mat4::identity();
float SelfieLive::s_at[3] = {0, 0, 0};

constexpr int kSelfieFrames = 6, kSelfieFirst = 3;  // (the scene's framebuffer is known after 3 frames)
#ifndef TVR_NO_SELFIE_LIVE
bool selfie_pal(float* out, int count) {  // (the harness's skin::lens_palette: every skinned draw is his)
    if (count != 3) return false;
    SelfieLive::palette(true, out);
    return true;
}
bool selfie_move(float r[9], float from[3], float to[3]) {  // (the harness's skin::lens_head_move)
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) r[i * 3 + j] = SelfieLive::s_move.at(i, j);
    }
    for (int i = 0; i < 3; i++) from[i] = SelfieLive::s_at[i];
    for (int i = 0; i < 3; i++) {
        to[i] = SelfieLive::s_move.at(i, 3) + r[i * 3] * from[0] + r[i * 3 + 1] * from[1] + r[i * 3 + 2] * from[2];
    }
    return true;
}
#endif
// kSelfieFrames frames of SelfieLive through the layer in stereo, the lens on (`on`) or off. Each eye's picture after each
// frame, and the lens's picture (on: from kSelfieFirst on).
bool selfie_run(bool on, std::vector<Picture> eyes[2], std::vector<Picture>& lens_pics, std::string& error, std::string& told) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    set_game_size(kW, kH);
    g_scaled_tex.clear();
    g_scaled_rb.clear();
    set_scene_size(0, 0);
    set_share_passes(true);
    g_depth_off = false;
    g_depth_fails = 0;
    set_want_depth(0);
    set_corr_source(&keep_matrices);
#ifndef TVR_NO_SELFIE_LIVE
    g_lens_pal_fn = &selfie_pal;
    g_lens_move_fn = &selfie_move;
#endif
    SelfieLive::s_truth_lens = false;
    std::unique_ptr<Case> c = std::make_unique<SelfieLive>();
    Game g;
    g.layer = true;
    enter_gl_thread();
    g.init();
    c->init(g);
    long made = 0;
    for (g.frame = 0; g.frame < kSelfieFrames; g.frame++) {
        enter_gl_thread();
        begin_frame(Mode::kStereo, eye_matrix(0), eye_matrix(1));
#ifndef TVR_NO_SELFIE_LIVE
        set_lens(on, SelfieLive::s_lens, SelfieLive::kLensW, SelfieLive::kLensH, SelfieLive::s_at, SelfieLive::reach());
#endif
        // (his lenses as the game has them: first person, the eyes' hide sphere on as the VR side sets it)
        if (SelfieLive::s_count > 0 && !SelfieLive::s_third) {
            float at[3];
            for (int i = 0; i < 3; i++) at[i] = SelfieLive::s_at[i] + SelfieLive::s_hide_off[i];
            if (SelfieLive::s_jump && g.frame % 2 == 1) at[1] += 3.0f;
            set_hide_sphere(true, at, SelfieLive::reach());
        }
        c->frame(g);
        g.check("the layer's frame");
        const FrameResult r = end_frame();
        if (r.replay_errors != 0 && error.empty()) error = "GL errors in the replay";
        for (int k = 0; k < 2; k++) {
            const Target tg = static_cast<Target>(k);
            eyes[k].push_back(read(target_framebuffer(tg), target_width(tg), target_height(tg)));
        }
#ifndef TVR_NO_SELFIE_LIVE
        const LensPicture pic = lens_picture();
        if (on && g.frame >= kSelfieFirst) {
            if (!pic.made || pic.color == 0 || pic.w != SelfieLive::kLensW || pic.h != SelfieLive::kLensH) {
                char t[200];
                std::snprintf(t, sizeof t, "frame %d: no lens picture (made %d, %d x %d, failed %d, kept %ld, skipped %ld)",
                              g.frame, pic.made ? 1 : 0, pic.w, pic.h, pic.failed ? 1 : 0, pic.kept, pic.skipped);
                if (error.empty()) error = t;
            } else {
                made++;
                GLuint fb = 0;
                ::glGenFramebuffers(1, &fb);
                ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
                ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pic.color, 0);
                lens_pics.push_back(read(fb, pic.w, pic.h));
                ::glBindFramebuffer(GL_FRAMEBUFFER, 0);
                ::glDeleteFramebuffers(1, &fb);
                char t[200];
                std::snprintf(t, sizeof t, "%d of his draws and %d of his mask's pieces in the lens's picture", pic.draws,
                              pic.pieces);
                told = t;
            }
        }
        if (!on && pic.made && error.empty()) error = "a lens picture made with the lens off";
#endif
        port_work();
        restore_game_state();
        g.check("after the frame");
    }
    if (SelfieLive::s_count > 0) set_hide_sphere(false, SelfieLive::s_at, 0);
#ifndef TVR_NO_SELFIE_LIVE
    set_lens(false, Mat4::identity(), 0, 0, SelfieLive::s_at, 0);
    g_lens_pal_fn = &skin::lens_palette;
    g_lens_move_fn = &skin::lens_head_move;
#endif
    set_corr_source(nullptr);
    if (on && made != kSelfieFrames - kSelfieFirst && error.empty()) error = "the lens's picture missing in a frame";
    if (error.empty()) error = g.error;
    return error.empty();
}

// The truth of the lens's picture in frame f: his body by the lens palette and his mask's near pieces (moved with his head)
// through s_lens, in a picture of the lens's size and formats, cleared to nothing (0, 0, 0, 0; depth 1).
bool selfie_truth(int f, Picture& out, std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    Game g;
    g_truth = &g;
    g.corr = Mat4::identity();
    g.init();
    SelfieLive::s_truth_lens = true;
    std::unique_ptr<Case> c = std::make_unique<SelfieLive>();
    c->init(g);
    GLuint t[2] = {0, 0}, fb = 0;
    ::glGenTextures(2, t);
    for (int k = 0; k < 2; k++) {
        ::glBindTexture(GL_TEXTURE_2D, t[k]);
        ::glTexStorage2D(GL_TEXTURE_2D, 1, k == 0 ? GL_RGBA8 : GL_DEPTH_COMPONENT24, SelfieLive::kLensW, SelfieLive::kLensH);
    }
    ::glGenFramebuffers(1, &fb);
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
    ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[0], 0);
    ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t[1], 0);
    ::glViewport(0, 0, SelfieLive::kLensW, SelfieLive::kLensH);
    ::glDisable(GL_SCISSOR_TEST);
    ::glDisable(GL_BLEND);
    ::glEnable(GL_DEPTH_TEST);
    ::glDepthFunc(GL_LESS);
    ::glDepthMask(GL_TRUE);
    ::glClearColor(0, 0, 0, 0);
    ::glClearDepthf(1);
    ::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    g.frame = f;
    c->frame(g);
    out = read(fb, SelfieLive::kLensW, SelfieLive::kLensH);
    ::glPixelStorei(GL_PACK_ALIGNMENT, 4);
    SelfieLive::s_truth_lens = false;
    if (!g.error.empty()) error = "the fake game itself is wrong: " + g.error;
    return g.error.empty();
}

// A held frame for the selfie's backdrop (hold_without_him; frame kSelfieFirst after three in stereo; the identity, the hide
// sphere round his head as the VR side sets it): the left eye's picture.
bool selfie_held_run(Picture& out, std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    set_game_size(kW, kH);
    g_scaled_tex.clear();
    g_scaled_rb.clear();
    set_scene_size(0, 0);
    set_share_passes(true);
    g_depth_off = false;
    g_depth_fails = 0;
    set_want_depth(0);
    set_corr_source(&keep_matrices);
#ifndef TVR_NO_SELFIE_LIVE
    g_lens_pal_fn = &selfie_pal;
#endif
    SelfieLive::s_truth_lens = SelfieLive::s_without = false;
    std::unique_ptr<Case> c = std::make_unique<SelfieLive>();
    Game g;
    g.layer = true;
    enter_gl_thread();
    g.init();
    c->init(g);
    for (g.frame = 0; g.frame <= kSelfieFirst; g.frame++) {
        enter_gl_thread();
        const bool held = g.frame == kSelfieFirst;
        hold_eyes(held);
#ifndef TVR_NO_SELFIE_LIVE
        hold_without_him(held);
#endif
        begin_frame(Mode::kStereo, held ? Mat4::identity() : eye_matrix(0), held ? Mat4::identity() : eye_matrix(1));
        set_hide_sphere(held, SelfieLive::s_at, SelfieLive::kReach);
        c->frame(g);
        g.check("the layer's frame");
        end_frame();
        if (held) out = read(target_framebuffer(kLeft), target_width(kLeft), target_height(kLeft));
        port_work();
        restore_game_state();
        g.check("after the frame");
    }
    hold_eyes(false);
    set_hide_sphere(false, SelfieLive::s_at, 0);
#ifndef TVR_NO_SELFIE_LIVE
    g_lens_pal_fn = &skin::lens_palette;
#endif
    set_corr_source(nullptr);
    if (error.empty()) error = g.error;
    return error.empty();
}
bool selfie_held_truth(Picture& out, std::string& error) {
    Run run;
    if (!run.open()) {
        error = "no GL context";
        return false;
    }
    Game g;
    g_truth = &g;
    g.corr = Mat4::identity();
    g.init();
    SelfieLive::s_without = true;
    std::unique_ptr<Case> c = std::make_unique<SelfieLive>();
    c->init(g);
    g.frame = kSelfieFirst;
    c->frame(g);
    SelfieLive::s_without = false;
    out = read(g.screen, g.w, g.h);
    ::glPixelStorei(GL_PACK_ALIGNMENT, 4);
    if (!g.error.empty()) error = "the fake game itself is wrong: " + g.error;
    return g.error.empty();
}

bool selfie_check(std::string& error, std::string& told) {
#ifdef TVR_NO_SELFIE_LIVE
    error = "this layer has no set_lens: the selfie lens is a whole frame of the game drawn from it now and then (0.6.8: "
            "1.5 a second, the eyes' frame held)";
    told.clear();
    return false;
#else
    // the lens: off to the side and nearer, turned (as an eye far from the camera); his head's move: about his head joint
    {
        Mat4 inv;
        invert(kProj, inv);
        SelfieLive::s_lens = kProj * turn_y(-0.3f) * move(0.9f, 0.3f, 1.5f) * inv;
        LensesFollow::head_at(SelfieLive::s_at);
        const float* a = SelfieLive::s_at;
        SelfieLive::s_move = move(a[0] + 0.35f, a[1] + 0.25f, a[2] + 0.3f) * turn_y(0.31f) * move(-a[0], -a[1], -a[2]);
    }
    std::vector<Picture> off[2], on[2], lens_on, lens_off;
    std::string said;
    if (!selfie_run(false, off, lens_off, error, said) || !selfie_run(true, on, lens_on, error, told)) return false;
    char t[400];
    for (int k = 0; k < 2; k++) {
        for (int f = 0; f < kSelfieFrames; f++) {
            const int n = differ(on[k][static_cast<size_t>(f)], off[k][static_cast<size_t>(f)], 0);
            if (n != 0) {
                std::snprintf(t, sizeof t, "frame %d, eye %d: %d dots other than with the lens off", f, k, n);
                error = t;
                save("selfie_frame" + std::to_string(f) + "_eye" + std::to_string(k), on[k][static_cast<size_t>(f)],
                     off[k][static_cast<size_t>(f)]);
                return false;
            }
        }
    }
    int worst = 0, lit_least = 1 << 30;
    for (int f = kSelfieFirst; f < kSelfieFrames; f++) {
        Picture truth;
        if (!selfie_truth(f, truth, error)) return false;
        const Picture& mine = lens_on[static_cast<size_t>(f - kSelfieFirst)];
        const int n = differ(mine, truth, 10);
        int lit = 0;
        for (size_t i = 0; i < truth.rgba.size(); i += 4) lit += (truth.rgba[i] | truth.rgba[i + 1] | truth.rgba[i + 2]) != 0;
        worst = std::max(worst, n);
        lit_least = std::min(lit_least, lit);
        if (n > 40 || lit < 1500) {
            std::snprintf(t, sizeof t, "frame %d: the lens's picture %d dots off the truth (%d of %d drawn in the truth)", f,
                          n, lit, truth.w * truth.h);
            error = t;
            save("selfie_lens_frame" + std::to_string(f), mine, truth);
            return false;
        }
    }
    // the backdrop's held frame: the world without him (his body and his mask's near pieces out, the far ones there)
    Picture held, held_truth;
    if (!selfie_held_run(held, error) || !selfie_held_truth(held_truth, error)) return false;
    const int held_off = differ(held, held_truth, 10);
    if (held_off > kAllowed || grid_lit(held) < kDotGrid * kDotGrid / 2) {
        std::snprintf(t, sizeof t, "the held frame without him: %d dots off the truth", held_off);
        error = t;
        save("selfie_held_without_him", held, held_truth);
        return false;
    }
    std::snprintf(t, sizeof t, "%s; the lens's picture at most %d dots off the truth (at least %d of %d drawn); the held frame "
                  "without him %d dots off its truth", told.c_str(), worst, lit_least,
                  SelfieLive::kLensW * SelfieLive::kLensH, held_off);
    told = t;
    return true;
#endif
}

// 0.6.11 (v68; the owner's 0.6.10: "the lens isn't showing in the selfie cam for the phone", every suit; his logs: "0 of his
// mask's pieces"): his mask's lenses of `count` indices as the game draws them (SelfieLive::s_count), in the selfie's picture
// moved with his head; the same far off and another count are not in it; both eyes to the dot as with the selfie off, his
// lenses hidden there. `eyes`: a sum of all the eyes' pictures (the same on every layer, printed).
bool selfie_suit_check(int count, int way, std::string& error, std::string& told, unsigned& eyes) {
#ifdef TVR_NO_SELFIE_LIVE
    error = "this layer has no set_lens";
    return false;
#else
    Mat4 inv;
    invert(kProj, inv);
    SelfieLive::s_lens = kProj * turn_y(-0.3f) * move(0.9f, 0.3f, 1.5f) * inv;
    LensesFollow::head_at(SelfieLive::s_at);
    const float* a = SelfieLive::s_at;
    SelfieLive::s_move = move(a[0] + 0.35f, a[1] + 0.25f, a[2] + 0.3f) * turn_y(0.31f) * move(-a[0], -a[1], -a[2]);
    struct Back {
        ~Back() { SelfieLive::s_count = SelfieLive::s_way = 0; }
    } back;
    SelfieLive::s_count = count, SelfieLive::s_way = way;
    std::vector<Picture> off[2], on[2], lens_on, lens_off;
    std::string said;
    if (!selfie_run(false, off, lens_off, error, said) || !selfie_run(true, on, lens_on, error, told)) return false;
    char t[520];
    int eyes_off = 0;
    std::string where;
    for (int k = 0; k < 2; k++) {
        for (size_t f = 0; f < static_cast<size_t>(kSelfieFrames); f++) {
            const int d = differ(on[k][f], off[k][f], 0);
            if (d != 0 && where.size() < 120) {
                where += " (frame " + std::to_string(f) + " eye " + std::to_string(k) + ": " + std::to_string(d) + ")";
                save("selfie_suit_" + std::to_string(count) + "_frame" + std::to_string(f) + "_eye" + std::to_string(k), on[k][f],
                     off[k][f]);
            }
            eyes_off += d;
            for (const auto b : on[k][f].rgba) eyes = (eyes ^ static_cast<unsigned>(b)) * 16777619u;
        }
    }
    Picture truth;
    if (!selfie_truth(kSelfieFirst, truth, error)) return false;
    const Picture& mine = lens_on.front();  // (frame kSelfieFirst)
    const int n = differ(mine, truth, 10);
    // his lenses' dots in the truth: their colour as the fake material draws it (red and green the vertices')
    const Color c = color_of(8);
    int lit = 0, have = 0;
    for (size_t i = 0; i + 3 < truth.rgba.size(); i += 4) {
        const auto is = [&](const Picture& p) {
            return std::abs(p.rgba[i] - c.r) <= 4 && std::abs(p.rgba[i + 1] - c.g) <= 4 && p.rgba[i + 3] != 0;
        };
        if (is(truth)) lit++, have += is(mine) ? 1 : 0;
    }
    std::snprintf(t, sizeof t, "%s; his lenses %d of their %d dots, the picture %d dots off the truth; the eyes %d dots off%s",
                  told.c_str(), have, lit, n, eyes_off, where.c_str());
    told = t;
    if (eyes_off != 0 || lit < 60 || have < lit - 4 || n > 12 || told.find(" 2 of his mask's pieces") == std::string::npos) {
        error = told;
        save("selfie_suit_" + std::to_string(count), mine, truth);
        return false;
    }
    return true;
#endif
}

// 0.6.11 (v68; the owner's small white triangle before walls, swinging and standing: a piece of his mask's lens past the ball
// round the game's head joint): first person, his lenses of `count` indices drawn by the game with the game's head drawn a step
// off them (half the ball's reach: some of their corners past it). Both eyes, every frame, must be to the dot as if his lenses
// were not drawn at all; the same size far off and another size at his head drawn as before (the ball cuts that one);
// variant 1: every other frame the head 3 above (the frame before's near); 2: third person (no hide sphere): his lenses drawn.
bool lens_whole_check(int count, int way, int variant, std::string& error, std::string& told) {
#ifdef TVR_NO_SELFIE_LIVE
    error = "this layer has no SelfieLive";
    return false;
#else
    struct Back {
        ~Back() {
            SelfieLive::s_count = SelfieLive::s_way = 0, SelfieLive::s_skip = -1;
            SelfieLive::s_hide_off[0] = SelfieLive::s_hide_off[1] = SelfieLive::s_hide_off[2] = 0;
            SelfieLive::s_jump = SelfieLive::s_third = false;
        }
    } back;
    LensesFollow::head_at(SelfieLive::s_at);
    SelfieLive::s_count = count, SelfieLive::s_way = way;
    SelfieLive::s_hide_off[2] = 0.5f;  // (his lenses' corners 0.51 to 0.81 off it: the ball is 0.7)
    SelfieLive::s_jump = variant == 1;
    SelfieLive::s_third = variant == 2;
    // the eyes with all three pieces, without his lenses, without the far one, without the other size
    std::vector<Picture> eyes[4][2];
    for (int k = 0; k < 4; k++) {
        std::vector<Picture> lens_pics;
        std::string said;
        SelfieLive::s_skip = k - 1;
        if (!selfie_run(false, eyes[k], lens_pics, error, said)) return false;
    }
    int off[4] = {};
    for (int k = 1; k < 4; k++) {
        for (int e = 0; e < 2; e++) {
            for (size_t f = 0; f < eyes[0][e].size() && f < eyes[k][e].size(); f++) off[k] += differ(eyes[0][e][f], eyes[k][e][f], 0);
        }
    }
    char t[400];
#ifdef TVR_LENS_WHOLE
    const LensWholeStats s = lens_whole_stats();
    std::snprintf(t, sizeof t, "the eyes %d dots off as without his lenses, %d without the far one, %d without the other size (the "
                  "layer: %ld left out whole so far, %ld with a point past the ball, %ld nearer the frame before's head)",
                  off[1], off[2], off[3], s.out, s.past_ball, s.older_head);
#else
    std::snprintf(t, sizeof t, "the eyes %d dots off as without his lenses, %d without the far one, %d without the other size (a "
                  "layer with no lens_whole_stats)", off[1], off[2], off[3]);
#endif
    told = t;
    const bool lenses_ok = variant == 2 ? off[1] > 40 : off[1] == 0;
    if (!lenses_ok || off[2] < 40 || off[3] < 40) {
        error = told;
        for (int e = 0; e < 2; e++) {
            const size_t f = eyes[0][e].size() - 1;
            if (f < eyes[1][e].size()) save("lens_whole_" + std::to_string(count) + "_eye" + std::to_string(e), eyes[0][e][f], eyes[1][e][f]);
        }
        return false;
    }
    return true;
#endif
}

// 0.6.6: the eyes never swapped. The truth each eye's picture is held to (game_frustum_eyes_*) is drawn from that eye's own
// camera: a point 1.5 units straight ahead must be further right in the left eye's picture than in the right's (the
// left eye on the camera's left), for a GL-like camera and for TASM2's.
template <bool kTasm>
bool disparity_right(float& left_x, float& right_x) {
    using G = GameFrustum<kTasm>;
    const float v[4] = {0, 0, kTasm ? 1.5f : -1.5f, 1};
    float x[2];
    for (int e = 0; e < 2; e++) {
        const Mat4 m = G::proj() * move(e == 0 ? G::kHalf : -G::kHalf, 0, 0);
        float cx = 0, cw = 0;
        for (int c = 0; c < 4; c++) cx += m.at(0, c) * v[c], cw += m.at(3, c) * v[c];
        x[e] = cw > 0 ? cx / cw : 0;
    }
    left_x = x[0], right_x = x[1];
    return x[0] > x[1] + 0.01f;
}

// 0.6.9 (multiview R2 groundwork, gl/mv_twin.h): a game-like GLSL ES 1.00 program as the layer injects it, and its
// multiview twin (GL_OVR_multiview2) drawing BOTH eyes in one submission into a 2-layer target: each layer must be dot for
// dot what the program draws for that eye alone (its eye matrix vr_eye_corr), the two layers far apart (each its own
// matrix by gl_ViewID_OVR). `skipped`: the GL here has no GL_OVR_multiview2 (nothing to prove).
bool mv_twin_draw_check(std::string& why, int& worst, int& apart, bool& skipped) {
    using FbMultiview = void(GL_APIENTRYP)(GLenum, GLenum, GLuint, GLint, GLint, GLsizei);
    const auto fb_multiview = reinterpret_cast<FbMultiview>(eglGetProcAddress("glFramebufferTextureMultiviewOVR"));
    skipped = fb_multiview == nullptr || !gl_has_extension("GL_OVR_multiview2");
    if (skipped) return true;
    const std::string vs = "attribute vec3 position; attribute vec4 color; uniform mat4 wvp; varying vec4 v_c;\n"
                           "void main() { v_c = color; gl_Position = wvp * vec4(position, 1.0); }\n";
    const std::string fs = "precision mediump float; varying vec4 v_c; uniform sampler2D texture;\n"
                           "void main() { gl_FragColor = v_c + 0.0 * texture2D(texture, vec2(0.5)); }\n";
    const std::string inj = inject(vs);
    const TwinText tv = multiview_twin(inj, true), tf = multiview_twin(fs, false);
    if (tv.text.empty() || tf.text.empty()) {
        why = "no twin: " + tv.why + tf.why;
        return false;
    }
    const auto build = [&](const std::string& v, const std::string& f) {
        GLuint p = ::glCreateProgram();
        for (const auto& [type, text] : {std::pair{GL_VERTEX_SHADER, v}, std::pair{GL_FRAGMENT_SHADER, f}}) {
            const GLuint s = ::glCreateShader(type);
            const char* t = text.c_str();
            ::glShaderSource(s, 1, &t, nullptr);
            ::glCompileShader(s);
            GLint ok = 0;
            ::glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                char log[512] = {};
                ::glGetShaderInfoLog(s, sizeof log, nullptr, log);
                why += log;
            }
            ::glAttachShader(p, s);
            ::glDeleteShader(s);
        }
        ::glBindAttribLocation(p, 0, "position");
        ::glBindAttribLocation(p, 2, "color");
        ::glLinkProgram(p);
        GLint linked = 0;
        ::glGetProgramiv(p, GL_LINK_STATUS, &linked);
        if (!linked) {
            ::glDeleteProgram(p);
            p = 0;
        }
        return p;
    };
    const GLuint one = build(inj, fs), twin = build(tv.text, tf.text);
    if (one == 0 || twin == 0) {
        why = "a program did not link: " + why;
        ::glDeleteProgram(one);
        ::glDeleteProgram(twin);
        return false;
    }
    std::vector<Vtx> quads = cells(0, 24, 0, -12.0f);
    for (const auto& w : {cells(3, 14, 4, -4.0f), cells(8, 6, 9, -1.5f)}) quads.insert(quads.end(), w.begin(), w.end());
    const auto idx = quad_indices(static_cast<int>(quads.size() / 4));
    const Mat4 wvp = GameFrustum<true>::proj() * GameFrustum<true>::view(2, -1);
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    GLuint black = 0;
    ::glGenTextures(1, &black);
    ::glBindTexture(GL_TEXTURE_2D, black);
    const std::uint8_t dot[4] = {0, 0, 0, 0};
    ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, dot);
    const auto draw = [&](GLuint prog) {
        for (const GLenum c : {GL_BLEND, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST}) ::glDisable(c);
        ::glEnable(GL_DEPTH_TEST);
        ::glDepthFunc(GL_LESS);
        ::glDepthMask(GL_TRUE);
        ::glViewport(0, 0, kSW, kSH);
        ::glClearColor(0.1f, 0.15f, 0.2f, 1);
        ::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ::glUseProgram(prog);
        ::glUniformMatrix4fv(::glGetUniformLocation(prog, "wvp"), 1, GL_FALSE, wvp.m);
        ::glActiveTexture(GL_TEXTURE0);
        ::glBindTexture(GL_TEXTURE_2D, black);
        ::glBindBuffer(GL_ARRAY_BUFFER, 0);
        ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        ::glEnableVertexAttribArray(0);
        ::glEnableVertexAttribArray(2);
        ::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), &quads[0].x);
        ::glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), &quads[0].c);
        ::glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(idx.size()), GL_UNSIGNED_SHORT, idx.data());
        ::glDisableVertexAttribArray(0);
        ::glDisableVertexAttribArray(2);
    };
    // each eye alone, as 0.6.8 draws it (twice)
    Picture alone[2];
    GLuint tex = 0, depth = 0, fb = 0;
    ::glGenTextures(1, &tex);
    ::glBindTexture(GL_TEXTURE_2D, tex);
    ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kSW, kSH);
    ::glGenRenderbuffers(1, &depth);
    ::glBindRenderbuffer(GL_RENDERBUFFER, depth);
    ::glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kSW, kSH);
    ::glGenFramebuffers(1, &fb);
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
    ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    ::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    for (int e = 0; e < 2; e++) {
        ::glUseProgram(one);
        ::glUniformMatrix4fv(::glGetUniformLocation(one, "vr_eye_corr"), 1, GL_FALSE, corr[e].m);
        draw(one);
        alone[e] = read(fb, kSW, kSH);
    }
    // both in one submission: a 2-layer colour and depth, the twin's matrices one per eye
    GLuint arr = 0, darr = 0, mfb = 0, rfb = 0;
    ::glGenTextures(1, &arr);
    ::glBindTexture(GL_TEXTURE_2D_ARRAY, arr);
    ::glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, kSW, kSH, 2);
    ::glGenTextures(1, &darr);
    ::glBindTexture(GL_TEXTURE_2D_ARRAY, darr);
    ::glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT24, kSW, kSH, 2);
    ::glGenFramebuffers(1, &mfb);
    ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mfb);
    fb_multiview(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, arr, 0, 0, 2);
    fb_multiview(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, darr, 0, 0, 2);
    const GLenum status = ::glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    Picture both[2];
    if (status == GL_FRAMEBUFFER_COMPLETE) {
        ::glUseProgram(twin);
        static_assert(sizeof(Mat4) == 16 * sizeof(float));  // (the two matrices one array)
        ::glUniformMatrix4fv(::glGetUniformLocation(twin, "vr_eye_corr_mv"), 2, GL_FALSE, corr[0].m);
        draw(twin);
        ::glGenFramebuffers(1, &rfb);
        for (int e = 0; e < 2; e++) {
            ::glBindFramebuffer(GL_FRAMEBUFFER, rfb);
            ::glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, arr, 0, e);
            both[e] = read(rfb, kSW, kSH);
        }
    }
    const GLenum err = ::glGetError();
    ::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (GLuint f : {fb, mfb, rfb}) ::glDeleteFramebuffers(1, &f);
    for (GLuint t : {tex, arr, darr, black}) ::glDeleteTextures(1, &t);
    ::glDeleteRenderbuffers(1, &depth);
    ::glDeleteProgram(one);
    ::glDeleteProgram(twin);
    if (status != GL_FRAMEBUFFER_COMPLETE || err != GL_NO_ERROR) {
        char t[96];
        std::snprintf(t, sizeof t, "the 2-layer target: status 0x%x, GL error 0x%x", status, err);
        why = t;
        return false;
    }
    worst = std::max(differ(alone[0], both[0], 10), differ(alone[1], both[1], 10));
    apart = differ(alone[0], alone[1], 10);
    if (worst > kAllowed / 4 || apart < 4 * kAllowed) {
        char t[128];
        std::snprintf(t, sizeof t, "the layers %d dots off each eye alone, the eyes %d dots apart", worst, apart);
        why = t;
        return false;
    }
    return true;
}

// 1.0.1 (item 59 B; gl/twin_look.h): what is cut out of a picture by its shader, in a scene of four samples a dot: a cut-out
// texture's edge and his body's near fade, each against the ideal (the share of the dot that should be there); and the
// reflections' EyePos, each eye's own. An older layer (no twin_look.h) is measured the same way: it must fail.
GLuint look_program(const std::string& v, const std::string& f, std::string& why) {
    GLuint p = ::glCreateProgram();
    for (const auto& [type, text] : {std::pair{GL_VERTEX_SHADER, v}, std::pair{GL_FRAGMENT_SHADER, f}}) {
        const GLuint s = ::glCreateShader(type);
        const char* t = text.c_str();
        ::glShaderSource(s, 1, &t, nullptr);
        ::glCompileShader(s);
        GLint ok = 0;
        ::glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512] = {};
            ::glGetShaderInfoLog(s, sizeof log, nullptr, log);
            why += log;
        }
        ::glAttachShader(p, s);
        ::glDeleteShader(s);
    }
    ::glLinkProgram(p);
    GLint linked = 0;
    ::glGetProgramiv(p, GL_LINK_STATUS, &linked);
    if (linked) return p;
    ::glDeleteProgram(p);
    return 0;
}

// The fragment text's twin as the layer makes it, drawn over kLook x kLook dots of four samples, resolved.
constexpr int kLook = 64;
constexpr float kLookWall = 1.0f - 0.08f / 1.2f;  // (the depth behind it: 1.2 m, the near plane at 8 cm; it is at 0.5: 16 cm)
bool look_draw(const std::string& fs, float smooth, Picture& out, std::string& why, Picture* digits = nullptr, float veil = 0, float comic = 0) {  // (smooth -1: 1.0.0's twin)
    TwinText t = multiview_twin(fs, false);
#ifdef TVR_TWIN_LOOK
    if (const std::string s = smooth_cut_twin(t.text); smooth >= 0 && !s.empty()) t.text = s;
#endif
    if (digits != nullptr) t.text = twin_pack_depth(t.text);
    const std::string vs = "#version 300 es\nout highp vec2 v_uv; out highp vec4 vr_cp; out highp vec3 vr_sk; out highp float vr_red;\n"
                           "void main() { v_uv = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); vr_red = 0.0;\n"
                           "  vr_cp = vec4(v_uv.x, 0.0, 0.01, 1.0); vr_sk = vec3(0.0, " + std::to_string(-veil) + " * v_uv.x + " + std::to_string(comic) + ", 0.0); gl_Position = vec4(v_uv * 2.0 - 1.0, 0.0, 1.0); }\n";
    const GLuint p = look_program(vs, t.text, why);
    if (p == 0) return false;
    GLuint rb[3] = {}, fb[2] = {}, vao = 0;
    ::glGenRenderbuffers(3, rb);
    ::glGenFramebuffers(2, fb);
    for (int i = 0; i < 2; i++) {
        ::glBindRenderbuffer(GL_RENDERBUFFER, rb[i]);
        ::glRenderbufferStorageMultisample(GL_RENDERBUFFER, i == 0 ? 4 : 0, GL_RGBA8, kLook, kLook);
        ::glBindFramebuffer(GL_FRAMEBUFFER, fb[i]);
        ::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[i]);
    }
    ::glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    ::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (digits != nullptr) {  // (its depth as a second colour, as on the Quest: kMvPacked; the wall's behind it)
        ::glBindRenderbuffer(GL_RENDERBUFFER, rb[2]);
        ::glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, kLook, kLook);
        ::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, rb[2]);
        const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        ::glDrawBuffers(2, both);
    }
    for (const GLenum c : {GL_BLEND, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST, GL_DEPTH_TEST}) ::glDisable(c);
    ::glViewport(0, 0, kLook, kLook);
    ::glClearColor(0, 0, 0, 0);
    ::glClear(GL_COLOR_BUFFER_BIT);
    if (digits != nullptr) {
        GLfloat wall[4];
        mv_pack_digits(kLookWall, wall);
        ::glClearBufferfv(GL_COLOR, 1, wall);
#ifdef TVR_TWIN_DIGITS
        g_mask1 = -1;
        mv_digits_state(smooth > 0 ? 2 : 1);  // (mv_draw's own for his body)
        g_mask1 = -1;
#endif
    }
    ::glUseProgram(p);
    Mat4 cut = Mat4::identity();
    cut.at(3, 1) = veil != 0 || comic != 0 ? 0.0f : 1.0f;  // (the near fade on, gone at 0 and whole at 1 from the eye: the share shown is v_uv.x)
    cut.at(3, 3) = 0.0f;
    ::glUniformMatrix4fv(::glGetUniformLocation(p, "vr_cut"), 1, GL_FALSE, cut.m);
    ::glUniform1f(::glGetUniformLocation(p, "vr_smooth"), smooth);
    ::glUniform1f(::glGetUniformLocation(p, "vr_smooth_cut"), smooth);
    ::glUniform4f(::glGetUniformLocation(p, "CharDiffuseColor"), 1, 1, 1, 1);
    ::glGenVertexArrays(1, &vao);
    ::glBindVertexArray(vao);
    ::glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    ::glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]);
    ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[1]);
    ::glBlitFramebuffer(0, 0, kLook, kLook, 0, 0, kLook, kLook, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    out = read(fb[1], kLook, kLook);
    if (digits != nullptr) {
        ::glDisable(GL_BLEND);
        ::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        ::glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]);
        ::glReadBuffer(GL_COLOR_ATTACHMENT1);
        ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[1]);
        ::glBlitFramebuffer(0, 0, kLook, kLook, 0, 0, kLook, kLook, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        *digits = read(fb[1], kLook, kLook);
    }
    ::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    ::glBindVertexArray(0);
    ::glDeleteVertexArrays(1, &vao);
    ::glDeleteFramebuffers(2, fb);
    ::glDeleteRenderbuffers(3, rb);
    ::glDeleteProgram(p);
    const GLenum err = ::glGetError();
    if (err != GL_NO_ERROR) why = "GL error " + std::to_string(err);
    return err == GL_NO_ERROR;
}

// 1.0.1 (item 79): the camouflage: a share of him rising over the picture's width is not drawn, the rest whole, its marks alone say so.
bool veil_check(std::string& text) {
    const std::string body = inject_fragment("uniform mediump vec4 CharDiffuseColor;\nvoid main() { gl_FragColor = CharDiffuseColor; }\n");
    Picture p;
    if (!look_draw(body, 0, p, text, nullptr, 1.0f)) return false;
    double worst = 0;
    for (int part = 0; part < 4; part++) {
        double shown = 0;
        for (int y = 0; y < kLook; y++) for (int x = part * 16; x < part * 16 + 16; x++) shown += p.rgba[static_cast<size_t>(y * kLook + x) * 4] / 255.0 / (16.0 * kLook);
        worst = std::max(worst, std::fabs(shown - (1.0 - (part + 0.5) / 4)));
    }
    float pal[3 * 16] = {};
    pal[7] = 0, pal[16 + 7] = 2, pal[32 + 7] = 0;
    set_veil(0.6f, 1.0), veil_marks(pal, 3), set_veil(0, 0);
    const bool marks = pal[7] < -0.3f && pal[7] >= -0.61f && pal[16 + 7] == 2 && pal[32 + 7] < -0.3f && take_veil_draws() == 1;  // (a part the options hide stays hidden)
    char t[160];
    std::snprintf(t, sizeof t, "; see-through: off by %.3f at most, his marks %s", worst, marks ? "right" : "WRONG");
    text += t;
    return worst < 0.05 && marks;
}

// 1.0.1 (item 79, C4): the comic look: a ramp of grey comes out in a few flat tones, never wholly black, brighter where it was brighter; a red
// stays red; without the mark every dot is the game's own.
bool comic_check(std::string& text) {
    const std::string ramp = inject_fragment("uniform mediump vec4 CharDiffuseColor;\nvoid main() { gl_FragColor = vec4(vec3(gl_FragCoord.x / 64.0), 1.0) + 0.0 * CharDiffuseColor; }\n");
    const std::string red = inject_fragment("uniform mediump vec4 CharDiffuseColor;\nvoid main() { gl_FragColor = vec4(0.5, 0.1, 0.1, 1.0) + 0.0 * CharDiffuseColor; }\n");
    Picture own, toned, reds;
    if (!look_draw(ramp, 0, own, text, nullptr, 0, 0.001f) || !look_draw(ramp, 0, toned, text, nullptr, 0, 0.2f) || !look_draw(red, 0, reds, text, nullptr, 0, 0.2f)) return false;
    std::vector<int> tones;
    int moved = 0, falls = 0, flat = 0, dark = 0;
    for (int x = 0; x < kLook; x++) {
        const int a = own.rgba[static_cast<size_t>(8 * kLook + x) * 4], b = toned.rgba[static_cast<size_t>(8 * kLook + x) * 4];
        moved += std::abs(a - 255 * (2 * x + 1) / (2 * kLook)) > 3, dark += a > 12 && b < 3;
        if (!tones.empty()) falls += b < tones.back() - 1, flat += std::abs(b - tones.back()) <= 1;
        tones.push_back(b);
    }
    const unsigned char* r = &reds.rgba[static_cast<size_t>(8 * kLook + 30) * 4];
    float pal[2 * 16] = {};
    pal[7] = 0, pal[16 + 7] = 2;
    comic_marks(pal, 2);
    const bool marks = pal[7] == 0.2f && pal[16 + 7] == 2 && take_comic_draws() == 1;
    char t[200];
    std::snprintf(t, sizeof t, "; comic: %d of %d steps flat, falls %d, black %d, own moved %d, a red %d %d %d, marks %s", flat, kLook - 1, falls, dark, moved, r[0], r[1], r[2], marks ? "right" : "WRONG");
    text += t;
    return marks && moved == 0 && falls == 0 && dark == 0 && flat > kLook / 2 && r[0] > 3 * r[1] && r[1] == r[2];
}

bool twin_look_check(std::string& text) {
    if (!gl_has_extension("GL_OES_sample_variables")) {
        text = "skipped, no GL_OES_sample_variables on this GL";
        return true;
    }
    // (a) a cut-out's edge: a slanted line, the alpha a ramp of 5 dots as a filtered texture's
    const std::string cut = "varying highp vec2 v_uv;\nvoid main() {\n highp float e = 64.0 * (v_uv.x - 0.5) + 0.31 * 64.0 * (v_uv.y - 0.5);\n"
                            " lowp vec4 diff = vec4(1.0, 1.0, 1.0, clamp(0.5 + 0.2 * e, 0.0, 1.0));\n\tif (diff.a < 0.5) discard;\n"
                            " gl_FragColor = vec4(1.0, 1.0, 1.0, 0.25); }\n";
    // (b) his body's near fade, the layer's own text; the share shown rises over the picture's width
    const std::string body = inject_fragment("uniform mediump vec4 CharDiffuseColor;\nvoid main() { gl_FragColor = CharDiffuseColor; }\n");
    double off[2][2] = {};
    int alpha_off = 0, changed = 0;
    for (int what = 0; what < 2; what++) {
        for (int on = 0; on < 2; on++) {
            Picture p;
            if (!look_draw(what == 0 ? cut : body, static_cast<float>(on), p, text)) {
                text = std::string(what == 0 ? "the cut-out: " : "the fade: ") + text;
                return false;
            }
            if (Picture was; on == 0) {  // (off: 1.0.0's twin's picture, every dot)
                if (!look_draw(what == 0 ? cut : body, -1, was, text)) return false;
                changed += differ(was, p, 0);
            }
            double sum = 0;
            long n = 0;
            for (int y = 0; y < kLook; y++) {
                for (int x = 0; x < kLook; x++) {
                    double ideal = 0;
                    if (what == 1) {
                        ideal = (x + 0.5) / kLook;
                    } else {
                        for (int k = 0; k < 256; k++) {
                            const double sx = x + (k % 16 + 0.5) / 16 - 32, sy = y + (k / 16 + 0.5) / 16 - 32;
                            ideal += sx + 0.31 * sy >= 0 ? 1.0 / 256 : 0;
                        }
                    }
                    const std::uint8_t* q = &p.rgba[static_cast<size_t>(y * kLook + x) * 4];
                    const double got = q[0] / 255.0;
                    if (on == 0 && got > 0.02 && got < 0.98) changed++;  // (off: whole dots, the game's own)
                    if (what == 0 && std::abs(q[3] - 0.25 * q[0]) > 2) alpha_off++;  // (the sun's mask: the game's own alpha)
                    if (what == 0 && (ideal <= 0 || ideal >= 1)) {
                        if (std::fabs(got - ideal) > 0.3) alpha_off++;  // (nothing but the edge changed)
                        continue;
                    }
                    sum += (got - ideal) * (got - ideal);
                    n++;
                }
            }
            off[what][on] = std::sqrt(sum / static_cast<double>(std::max(1L, n)));
        }
    }
    // (b2: the review, session 88) the same fade's depth where it is carried as a second colour, resolved with the picture:
    // his own or the wall's behind him, never one between them (the touch stopped at it, the made frames threw it about);
    // off: the same, dot for dot the game's cuts; his colour as without it
    int between[2] = {}, his_dots[2] = {}, colour_off = 0;
    for (int on = 0; on < 2; on++) {
        Picture alone, with, z;
        if (!look_draw(body, static_cast<float>(on), alone, text) || !look_draw(body, static_cast<float>(on), with, text, &z)) {
            text = "the fade's depth: " + text;
            return false;
        }
        colour_off += differ(alone, with, 2);
        for (size_t i = 0; i < z.rgba.size(); i += 4) {
            const double d = 1.0 - (z.rgba[i] / 255.0 + z.rgba[i + 1] / 255.0 / 255.0 + z.rgba[i + 2] / 255.0 / 65025.0);
            const bool his = std::fabs(d - 0.5) < 1e-4, wall = std::fabs(d - kLookWall) < 1e-4;
            his_dots[on] += his;
            between[on] += !his && !wall;
        }
    }
    // (b3) a cut-out on his fading body: a dot keeps the samples both leave it (the fewer of the two, never the last one's)
    int both_off = 0;
    {
        const std::string edge = " highp float e = 64.0 * (v_uv.y - 0.5) + 0.31 * 64.0 * (v_uv.x - 0.5);\n"
                                 " lowp vec4 diff = vec4(1.0, 1.0, 1.0, clamp(0.5 + 0.2 * e, 0.0, 1.0));\n\tif (diff.a < 0.5) discard;\n";
        const std::string head = "uniform mediump vec4 CharDiffuseColor;\nvarying highp vec2 v_uv;\nvoid main() {\n";
        Picture one, two, together;
        if (!look_draw(head + edge + " gl_FragColor = vec4(1.0); }\n", 1, one, text) || !look_draw(body, 1, two, text) ||
            !look_draw(inject_fragment(head + edge + " gl_FragColor = CharDiffuseColor; }\n"), 1, together, text)) {
            text = "a cut-out on his fading body: " + text;
            return false;
        }
        for (size_t i = 0; i < together.rgba.size(); i += 4) both_off += std::abs(together.rgba[i] - std::min(one.rgba[i], two.rgba[i])) > 2;
    }
    // (c) each eye's own EyePos, both layers in one draw
    int eye_off = -1;
    {
        const auto fb_multiview = reinterpret_cast<void(GL_APIENTRYP)(GLenum, GLenum, GLuint, GLint, GLint, GLsizei)>(
            eglGetProcAddress("glFramebufferTextureMultiviewOVR"));
        const std::string vs = "#define HIGHP highp\nattribute vec3 position; varying vec3 v_c; uniform mat4 ViewProjection;\n"
                               "uniform HIGHP vec3 EyePos;\nuniform HIGHP vec3 EyePosOs;\n"
                               "void main() { v_c = EyePos + 0.0 * EyePosOs; gl_Position = ViewProjection * vec4(position, 1.0); }\n";
        TwinText v = multiview_twin(inject(vs), true);
        const TwinText f = multiview_twin("precision highp float; varying vec3 v_c; void main() { gl_FragColor = vec4(v_c, 1.0); }\n", false);
#ifdef TVR_TWIN_LOOK
        if (const std::string s = eye_place_twin(v.text); !s.empty()) v.text = s;
#endif
        std::string why = v.why + f.why;
        const GLuint p = fb_multiview != nullptr ? look_program(v.text, f.text, why) : 0;
        if (p == 0) {
            text = "the reflections' twin: " + why;
            return false;
        }
        GLuint arr = 0, fb = 0, one = 0, vbo = 0;
        ::glGenTextures(1, &arr);
        ::glBindTexture(GL_TEXTURE_2D_ARRAY, arr);
        ::glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, 8, 8, 2);
        ::glGenFramebuffers(1, &fb);
        ::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
        fb_multiview(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, arr, 0, 0, 2);
        for (const GLenum c : {GL_BLEND, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST, GL_DEPTH_TEST}) ::glDisable(c);
        ::glViewport(0, 0, 8, 8);
        ::glClear(GL_COLOR_BUFFER_BIT);
        ::glUseProgram(p);
        const Mat4 id = Mat4::identity();
        const Mat4 both[2] = {id, id};
        const float eyes[6] = {-0.2f, 0.1f, 0.0f, 0.2f, 0.0f, 0.3f};
        ::glUniformMatrix4fv(::glGetUniformLocation(p, "ViewProjection"), 1, GL_FALSE, id.m);
        ::glUniformMatrix4fv(::glGetUniformLocation(p, "vr_eye_corr_mv"), 2, GL_FALSE, both[0].m);
        ::glUniform3f(::glGetUniformLocation(p, "EyePos"), 0.4f, 0.5f, 0.6f);
        ::glUniform3fv(::glGetUniformLocation(p, "vr_eye_off"), 2, eyes);
        const float quad[12] = {-1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0};
        ::glGenBuffers(1, &vbo);
        ::glBindBuffer(GL_ARRAY_BUFFER, vbo);
        ::glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
        const GLuint at = static_cast<GLuint>(::glGetAttribLocation(p, "position"));
        ::glEnableVertexAttribArray(at);
        ::glVertexAttribPointer(at, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
        ::glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        ::glDisableVertexAttribArray(at);
        ::glBindBuffer(GL_ARRAY_BUFFER, 0);
        ::glGenFramebuffers(1, &one);
        eye_off = 0;
        for (int e = 0; e < 2; e++) {
            ::glBindFramebuffer(GL_FRAMEBUFFER, one);
            ::glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, arr, 0, e);
            const Picture q = read(one, 8, 8);
            const float want[3] = {0.4f + eyes[3 * e], 0.5f + eyes[3 * e + 1], 0.6f + eyes[3 * e + 2]};
            for (int i = 0; i < 3; i++) {
                eye_off = std::max(eye_off, std::abs(q.rgba[4 * 36 + static_cast<size_t>(i)] - static_cast<int>(std::lround(255 * want[i]))));
            }
        }
        ::glBindFramebuffer(GL_FRAMEBUFFER, 0);
        ::glDeleteFramebuffers(1, &fb);
        ::glDeleteFramebuffers(1, &one);
        ::glDeleteTextures(1, &arr);
        ::glDeleteBuffers(1, &vbo);
        ::glDeleteProgram(p);
    }
    char t[640];
    std::snprintf(t, sizeof t, "rms off the ideal: a cut-out's edge %.3f (off: %.3f), his body's fade %.3f (off: %.3f); off: %d dots not "
                  "whole; %d dots with another alpha or off the edge; each eye's reflections %d levels off its own place; the fade's depth "
                  "as a second colour: %d of %d dots neither his nor the wall's (off: %d), %d his (off: %d), %d dots of another colour; a cut-out "
                  "on his fading body: %d dots wrong",
                  off[0][1], off[0][0], off[1][1], off[1][0], changed, alpha_off, eye_off, between[1], kLook * kLook, between[0], his_dots[1],
                  his_dots[0], colour_off, both_off);
    text = t;
    return off[0][1] < 0.12 && off[0][0] > 0.2 && off[1][1] < 0.14 && off[1][0] > 0.35 && changed == 0 && alpha_off == 0 &&
           eye_off >= 0 && eye_off <= 1 && between[0] == 0 && between[1] == 0 && his_dots[1] > 50 && his_dots[0] > 1000 && colour_off == 0 && both_off == 0;
}

// A picture drawn through the camera first (a mirror's), worn by the scene: each eye's own.
struct MvMirror : Case {
    GLuint mirror = 0, mirror_fb = 0;
    MvMirror() { frames = 5; }
    void init(Game& g) override {
        mirror = g.empty_texture(g.w, g.h);
        mirror_fb = g.framebuffer(mirror, 0);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, mirror_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glDisable(GL_DEPTH_TEST);
        g.gl.glClearColor(0.2f, 0.2f, 0.4f, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT);
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.gl.glActiveTexture(GL_TEXTURE0);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.arrays();
        for (int i = 0; i < 12; i++) g.draw_batch(cells(i * 2, 1, i + g.frame));
        g.begin_scene();
        for (int i = 0; i < 12; i++) g.draw_batch(cells(i, 1, i));
        g.gl.glBindTexture(GL_TEXTURE_2D, mirror);
        for (int i = 12; i < 24; i++) g.draw_batch(cells(i, 1, i));
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.end_scene();
    }
};
// 1.0.1 (the review, session 88) the same, its colours and places changed right before the draw that cannot be made at once (kept from
// the driver till then, option lean_gl), by the array and by the elements in turn, on the program and off another
struct MvMirrorChanged : MvMirror {
    MvMirrorChanged() { frames = 12; }
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, mirror_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glDisable(GL_DEPTH_TEST);
        g.gl.glClearColor(0.2f, 0.2f, 0.4f, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT);
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.gl.glActiveTexture(GL_TEXTURE0);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.arrays();
        for (int i = 0; i < 12; i++) g.draw_batch(cells(i * 2, 1, i + g.frame));
        g.begin_scene();
        const auto change = [&](int i) {
            g.gl.glUniform4f(g.scene.tint, 0.4f + 0.05f * static_cast<float>(i % 12), 1.0f - 0.04f * static_cast<float>(i % 9), 0.5f, 1);
            g.matrix(g.scene.world, move(0.02f * static_cast<float>(i % 7), 0.1f, 0));
        };
        for (int i = 0; i < 12; i++) change(i + g.frame), g.draw_batch(cells(i, 1, i));
        change(20 + g.frame);
        g.gl.glBindTexture(GL_TEXTURE_2D, mirror);
        if (g.frame % 2 == 0) {
            g.fill(cells(12, 1, 5));
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
            g.layout(g.batch.data());
            g.gl.glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
            g.reuse_memory();
        } else {
            g.draw_batch(cells(12, 1, 5));
        }
        for (int i = 13; i < 24; i++) g.draw_batch(cells(i, 1, i));
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.gl.glUniform4f(g.scene.tint, 1, 1, 1, 1);
        g.matrix(g.scene.world, Mat4::identity());
        g.end_scene();
    }
};
// 0.6.9 (multiview R2, option multiview "Draw both eyes at once"): the layer wired, against each eye drawn alone by plain
// GL. `g_mv_run`: the run just made, a letter a frame: '1' the scene drawn once for both eyes, 's' begun so and ended in
// two passes, '2' two passes (0.6.8's way).

// A scene whose picture goes on from frame to frame and is cleared in every way a game may: whole in one call, in two,
// in two with a scissored one between, its depth alone, not at all. Each eye goes on from its OWN last picture.
struct MvKept : Case {
    bool renderbuffer;   // its depth a renderbuffer (as RedMemories' scene's)
    bool elsewhere;      // its colour texture drawn into through another framebuffer, then the scene drawn into again
    bool cleared;        // every frame cleared whole, one way or another (what 0.6.8's one picture for both eyes needs)
    GLuint fb = 0, depth = 0, other_fb = 0;
    explicit MvKept(bool rb, bool e, bool c) : renderbuffer(rb), elsewhere(e), cleared(c) { frames = 12; }
    void init(Game& g) override {
        fb = g.scene_fb;
        if (renderbuffer) {
            g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
            g.gl.glGenRenderbuffers(1, &depth);
            g.gl.glBindRenderbuffer(GL_RENDERBUFFER, depth);
            g.gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, g.w, g.h);
            g.gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        }
        other_fb = g.framebuffer(g.scene_tex, 0);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    void clear(Game& g, GLbitfield mask, float r, float gr, float b) {
        g.gl.glClearColor(r, gr, b, 1);
        g.gl.glClear(mask);
    }
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glDisable(GL_SCISSOR_TEST);
        g.gl.glDisable(GL_BLEND);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.gl.glClearDepthf(1.0f);
        switch (g.frame % (cleared ? 3 : 6)) {
            case 0: clear(g, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, 0.1f, 0.2f, 0.3f); break;
            case 1:  // in two calls, each its own values
                clear(g, GL_COLOR_BUFFER_BIT, 0.3f, 0.1f, 0.2f);
                g.gl.glClearColor(1, 0, 1, 1);
                g.gl.glClear(GL_DEPTH_BUFFER_BIT);
                break;
            case 2:  // (a part cleared again before the depth is)
                clear(g, GL_COLOR_BUFFER_BIT, 0.1f, 0.3f, 0.1f);
                g.gl.glEnable(GL_SCISSOR_TEST);
                g.gl.glScissor(0, 0, g.w / 2, g.h / 2);
                clear(g, GL_COLOR_BUFFER_BIT, 0.6f, 0.6f, 0.2f);
                g.gl.glDisable(GL_SCISSOR_TEST);
                g.gl.glClear(GL_DEPTH_BUFFER_BIT);
                break;
            case 3: g.gl.glClear(GL_DEPTH_BUFFER_BIT); break;  // (its last picture stays behind)
            case 4: break;                                     // (and its depth)
            default:  // its depth first, then its colour without the red (the red of its last picture stays)
                g.gl.glClear(GL_DEPTH_BUFFER_BIT);
                g.gl.glColorMask(GL_FALSE, GL_TRUE, GL_TRUE, GL_TRUE);
                clear(g, GL_COLOR_BUFFER_BIT, 0.9f, 0.2f, 0.1f);
                g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                break;
        }
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.arrays();
        for (int i = 0; i < 22; i++) g.draw_batch(cells((i * 5 + g.frame * 3) % 24, 1, i + g.frame, !cleared && g.frame % 6 == 4 ? -6.5f + 0.05f * i : -6.0f));
        if (elsewhere && g.frame % 4 == 3) {
            g.gl.glBindFramebuffer(GL_FRAMEBUFFER, other_fb);
            g.gl.glDisable(GL_DEPTH_TEST);
            g.use(g.scene);
            g.draw_batch(cells(3, 4, 5, -5.0f));
            g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
            g.gl.glEnable(GL_DEPTH_TEST);
            g.draw_batch(cells(5, 4, 9, -5.5f));
        }
        g.end_scene();
    }
};

// RedMemories' anti-aliased scene (SceneMsaa) with one sample in the plain run: the layer's way "on the chip" under a
// driver that takes glFramebufferTextureMultisampleMultiviewOVR (the shim below draws its one sample).
struct MvChipScene : SceneMsaa {
    explicit MvChipScene(GLenum format) : SceneMsaa(format) { frames = 9; }
    void init(Game& g) override {
        SceneMsaa::init(g);
        if (!g.layer || s_one) {
            for (const auto& [rb, format] : {std::pair<GLuint, GLenum>{ms_color, GL_RGBA8}, {ms_depth, depth_format}}) {
                g.gl.glBindRenderbuffer(GL_RENDERBUFFER, rb);
                g.gl.glRenderbufferStorage(GL_RENDERBUFFER, format, g.w, g.h);
            }
        }
        if (g.layer) {
            g_fov.scene = ms_fb;  // (the scene's framebuffer known from the first frame)
            g_fov.scene_valid = true;
        }
    }
};

// A driver's depth that comes out of no read: asked by the blit's shim.
bool shim_depth_lost() {
    if (g_shim_depth < kDepthLost || g_shim_samples.empty()) return false;
    GLint type = 0, name = 0;
    ::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if (type != GL_TEXTURE) return false;
    ::glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    for (const auto& [t, s] : g_shim_samples) {
        if (s.tex == static_cast<GLuint>(name)) return true;
    }
    return false;
}
void GL_APIENTRY shim_storage_ms(GLenum target, GLsizei, GLenum format, GLsizei w, GLsizei h, GLsizei layers, GLboolean) {
    ::glTexStorage3D(target, 1, format, w, h, layers);
    ::glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    ::glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

void GL_APIENTRY shim_ms_multiview(GLenum target, GLenum point, GLuint tex, GLint level, GLsizei, GLint base, GLsizei views) {
    if (g_shim_depth != kDepthStored && point != GL_COLOR_ATTACHMENT0 && point != GL_COLOR_ATTACHMENT1 && tex != 0) {
        GLint was = 0;
        ShimSamples now;
        ::glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &was);
        ::glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
        ::glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &now.w);
        ::glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &now.h);
        ::glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &now.format);
        if (g_shim_depth != kDepthLostInPlay || now.w != now.h) {
            ShimSamples& s = g_shim_samples[tex];
            if (s.tex == 0 || s.w != now.w || s.h != now.h || s.format != now.format) {
                if (s.tex != 0) ::glDeleteTextures(1, &s.tex);
                ::glGenTextures(1, &now.tex);
                ::glBindTexture(GL_TEXTURE_2D_ARRAY, now.tex);
                ::glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, static_cast<GLenum>(now.format), now.w, now.h, 2);
                s = now;
            }
            tex = s.tex;
        }
        ::glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(was));
    }
    if (views > 1) g_mv.fb_mv(target, point, tex, level, base, views);
    else ::glFramebufferTextureLayer(target, point, tex, level, base);
}

// The same, left for good at its one resolve (as the game's: every frame whole at once): the pass tested against its depth.
struct MvChipOnce : MvChipScene {
    // (0.6.10 rev67) its colour and its depth resolved by two blits: no whole resolve, so the layer's marks (made just
    // before one) never come; the readers' copies are made as the game leaves its framebuffer, from the layers' depth
    bool apart = false;
    explicit MvChipOnce(int n = 9, bool two_blits = false) : MvChipScene(GL_DEPTH_COMPONENT24), apart(two_blits) { frames = n; }
    void frame(Game& g) override {
        scene_part(g, true, 0, 16, -5.0f, -5.0f - 0.1f * static_cast<float>(g.frame % 4), g.white);
        if (apart) {
            g.gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, ms_fb);
            g.gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.scene_fb);
            g.gl.glBlitFramebuffer(0, 0, g.w, g.h, 0, 0, g.w, g.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            g.gl.glBlitFramebuffer(0, 0, g.w, g.h, 0, 0, g.w, g.h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        } else {
            resolve(g);
        }
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_FALSE);
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.arrays();
        for (int i = 0; i < 10; i++) g.draw_batch(cells(2 + i, 1, 11 + i, i % 3 == 0 ? -4.8f : i % 3 == 1 ? -5.6f : -4.4f));
        g.gl.glDepthMask(GL_TRUE);
        g.end_scene();
    }
};

// 1.0.1 (the review, session 88; option lean_gl): what the layer remembers of the driver's state (the program in use, the
// second colour's mask, uniforms not sent yet) against all that changes it: programs by turns, uniforms in part, masks and
// blending, passes elsewhere with the same program in the middle of the scene, draws between the frames. Every pass elsewhere
// is shown at the frame's end. The same numbers in each run.
struct MvMixed : MvChipOnce {
    GLuint aux = 0, aux_fb = 0;
    Prog bent;
    Mat4 last_vp = Mat4::identity();
    bool elsewhere;  // (its scene in renderbuffers alone, so that it goes on at once after a pass elsewhere; else on the chip)
    explicit MvMixed(bool away) : MvChipOnce(48), elsewhere(away) {}
    void init(Game& g) override {
        MvChipOnce::init(g);
        aux = g.empty_texture(g.w, g.h);
        aux_fb = g.framebuffer(aux, 0);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        bent = g.program(Game::scene_vs(), Game::head() + "uniform sampler2D Tex; uniform vec4 Tint; uniform vec4 Extra[4];\n"
                         "void main() { gl_FragColor = v_col * Tint.bgra * texture2D(Tex, v_uv) + Extra[1] - Extra[2]; }\n");
        g.start_values(bent);
    }
    // (the scene's program as the frame left it, nothing set: what was kept from the driver must be there)
    void between(Game& g) override {
        if (g.layer) set_scene_msaa(!elsewhere);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, aux_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glDisable(GL_DEPTH_TEST);
        g.gl.glClearColor(0, 0, 0, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT);
        if (g.frame < 2) return g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const Prog& p = g.frame % 2 == 0 ? g.scene : bent;
        g.use(p);
        if (!g.layer) g.matrix(p.vp, last_vp);  // (no eye's matrix outside a frame)
        g.arrays();
        if (g.frame % 4 < 2) {
            g.draw_batch(cells(g.frame % 20, 3, 4, -6.0f));
        } else {
            g.fill(cells(g.frame % 20, 1, 7, -6.0f));
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
            g.layout(g.batch.data());
            g.gl.glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
            g.reuse_memory();
        }
        if (!g.layer) g.matrix(p.vp, g.corr * last_vp);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    void uniforms(Game& g, const Prog& p, Rng& r) {
        if (r.one_in(2)) g.gl.glUniform4f(p.tint, 0.5f + 0.5f * r.unit(), r.unit(), 0.5f + 0.5f * r.unit(), 1);
        if (r.one_in(2)) {
            const float v[8] = {0.2f * r.unit(), 0, 0, 0, 0, 0.2f * r.unit(), 0, 0};
            const int at = r.below(3);
            g.gl.glUniform4fv(p.extra >= 0 ? p.extra + at : -1, 1 + r.below(2), v);
        }
        if (r.one_in(3)) g.matrix(p.world, move(r.between(-0.5f, 0.5f), r.between(-0.5f, 0.5f), 0));
    }
    void draw(Game& g, Rng& r) {
        const auto v = cells(r.below(24), 1, r.below(12), r.between(-6.5f, -4.5f));
        if (r.one_in(3)) {
            g.fill(v);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
            g.layout(g.batch.data());
            g.gl.glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
            g.reuse_memory();
        } else {
            g.draw_batch(v);
        }
    }
    void frame(Game& g) override {
        Rng r(static_cast<std::uint32_t>(4200 + g.frame));
        last_vp = g.view_projection();
        const Prog* const progs[3] = {&g.scene, &bent, &g.shade};
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, half_fb);  // (the passes elsewhere of this frame: shown at its end)
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glClearColor(0, 0, 0, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT);
        scene_part(g, true, 0, 10, -5.5f, -5.8f, g.white);
        for (const Prog* p : progs) g.use(*p), g.camera_matrix(*p);
        const Prog* now = progs[2];
        for (int i = 0; i < 70; i++) {
            const int what = r.below(12);
            if (what < 5) {
                now = progs[r.below(3)];
                g.use(*now);
                uniforms(g, *now, r);
                draw(g, r);
            } else if (what < 7) {
                uniforms(g, *now, r);
                draw(g, r);
            } else if (what == 7) {
                r.one_in(2) ? g.gl.glEnable(GL_BLEND) : g.gl.glDisable(GL_BLEND);
                if (r.one_in(2)) g.gl.glBlendFunc(GL_ONE, r.one_in(2) ? GL_ONE : GL_ZERO);
                draw(g, r);
            } else if (what == 8) {
                g.gl.glDepthMask(r.one_in(3) ? GL_FALSE : GL_TRUE);
                draw(g, r);
            } else if (what == 9) {
                g.gl.glColorMask(GL_TRUE, r.one_in(2) ? GL_FALSE : GL_TRUE, GL_TRUE, GL_TRUE);
                draw(g, r);
            } else if (what == 10 && elsewhere) {  // with the program in use, or its uniforms changed first, or another's
                g.gl.glBindFramebuffer(GL_FRAMEBUFFER, half_fb);
                g.gl.glDisable(GL_DEPTH_TEST);
                if (r.one_in(3)) now = progs[r.below(3)], g.use(*now);
                if (r.one_in(2)) uniforms(g, *now, r);
                draw(g, r);
                if (r.one_in(2)) uniforms(g, *now, r);
                g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
                g.gl.glEnable(GL_DEPTH_TEST);
                draw(g, r);
            } else if (what == 11 && r.one_in(3)) {  // the depth cleared again, whole or in part, and drawn on
                if (r.one_in(2)) g.gl.glEnable(GL_SCISSOR_TEST), g.gl.glScissor(g.w / 4, 0, g.w / 2, g.h);
                g.gl.glClear(GL_DEPTH_BUFFER_BIT);
                g.gl.glDisable(GL_SCISSOR_TEST);
                draw(g, r);
            } else {  // (the program named again, then another and back without a draw)
                g.use(*progs[r.below(3)]);
                g.use(*now);
                uniforms(g, *now, r);
                draw(g, r);
            }
        }
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glDisable(GL_BLEND);
        resolve(g);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glViewport(0, 0, g.w / 4, g.h / 4);
        g.full_screen(half, 1, 1, 1);
        g.gl.glViewport(g.w - g.w / 4, 0, g.w / 4, g.h / 4);
        g.full_screen(aux, 1, 1, 1);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.end_scene();
    }
};

#ifdef TVR_TWIN_LOOK
// The layer end to end: a cut-out's program with EyePos in the anti-aliased scene; a driver that leaves the mask out (this
// PC's one sample a dot) is seen by the proof and the cuts stay the game's; taken as proven, the twin's switch goes on, and
// off with the option, live; each eye's place reaches the twin with the frame's matrices.
struct LookScene : MvChipOnce {
    Prog cut;
    GLint u_eye = -1;
    static inline std::string s_said;
    static inline int s_seen = 0;
    Prog body;  // (his, its fade of nothing here: the review, session 88: on the Quest's way its digits are written its own way)
    bool quest, plain;  // (plain: layers of one sample a dot: never cut by samples, whatever the driver can)
    explicit LookScene(bool on_quest, bool one = false) : MvChipOnce(12), quest(on_quest), plain(one) {}
    void init(Game& g) override {
        MvChipOnce::init(g);
        if (quest) body = g.program(NearFade::vs(true), NearFade::fs(true, true));
        if (plain && g.layer) g_fov.scene = g.scene_fb;
        cut = g.program(Game::head() + "#define HIGHP highp\nattribute vec3 position; attribute vec2 texcoord; attribute vec4 color;\n"
                        "uniform mat4 ViewProjection; uniform mat4 World;\nuniform HIGHP vec3 EyePos;\n"
                        "void main() { highp vec4 w = World * vec4(position, 1.0); v_uv = texcoord; v_col = color + 0.0 * vec4(EyePos, 0.0);"
                        " gl_Position = ViewProjection * w; }\n",
                        Game::head() + "void main() { vec4 diff = v_col; diff.a = v_uv.x + 0.5;\n if (diff.a < 0.5) discard;\n"
                        " gl_FragColor = v_col; }\n");
        if (g.layer) s_said.clear(), s_seen = s_digits[0] = s_digits[1] = 0;
    }
    void between(Game& g) override {
        if (!g.layer) return;
        g_mv.cuts_want = !(g.frame >= 9);  // (the option off from the 9th frame)
        if (g.frame == 5) g_mv.cuts_proof[0] = g_mv.cuts_proof[1] = 1;
        if (g.frame == 8) g_mv.cuts_proof[0] = g_mv.cuts_proof[1] = -1;  // (no longer cut by samples with the option still on: at once)
        const float place[6] = {0.1f * static_cast<float>(g.frame), 2, 3, 4, 5, 6};
        set_eye_places(place);
    }
    void frame(Game& g) override {
        if (plain) g.begin_scene();
        else scene_part(g, true, 0, 16, -5.0f, -5.2f, g.white);
        g.use(cut);
        g.camera_matrix(cut);
        g.arrays();
        g.draw_batch(cells(3, 1, 9, -4.0f));
        if (g.layer) look(g);
        if (quest) {
            digits(g, 1);
            g.use(body);
            g.camera_matrix(body);
            g.gl.glUniform4f(g.gl.glGetUniformLocation(body.name, "CharDiffuseColor"), 1, 1, 1, 1);
            g.draw_batch(cells(5, 1, 3, -3.5f));
            digits(g, g.frame >= 5 && g.frame < 8 ? 2 : 1);
            g.use(cut);
            g.draw_batch(cells(6, 1, 9, -3.0f));
            digits(g, 1);
        }
        if (!plain) resolve(g);
        g.end_scene();
    }
    // (1: the depth's digits as they are, 2: only where the dot is whole)
    void digits(Game& g, int want) {
        if (!g.layer || g_mv.phase != 1 || g_mv.packed == 0 || g.frame < 3) return;
        GLboolean m[4] = {};
        ::glGetBooleani_v(GL_COLOR_WRITEMASK, 1, m);
        const int now = !m[0] ? 0 : ::glIsEnabledi(GL_BLEND, 1) != GL_FALSE ? 2 : 1;
        s_digits[now == want]++;
        if (now != want && s_said.empty()) s_said = "frame " + std::to_string(g.frame) + ": the digits written " + std::to_string(now) + ", not " + std::to_string(want);
    }
    static inline int s_digits[2] = {};
    void look(Game& g) {
        const Program* p = program_for(cut.name, false);
        if (p == nullptr || p->twin_state != 1 || g.frame < 3) return;
        char t[200] = "";
        float smooth = -1, off[3] = {};
        if (g.frame >= 9) {  // (the review, session 88: off: its twin's text is 1.0.0's own, each eye's place still in it)
            if (p->twin_smooth_cut >= 0 || p->twin_cuts || p->twin_eye_off < 0) {
                std::snprintf(t, sizeof t, "frame %d: the option off: the twin still has the cuts in it (%d), or no eyes' places (%d)", g.frame,
                              p->twin_smooth_cut, p->twin_eye_off);
            }
        } else if (p->twin_smooth_cut < 0 || p->twin_eye_off < 0) {
            std::snprintf(t, sizeof t, "frame %d: the twin has no switch (%d) or no eyes' places (%d)", g.frame, p->twin_smooth_cut,
                          p->twin_eye_off);
        } else {
            ::glGetUniformfv(p->twin, p->twin_smooth_cut, &smooth);
            ::glGetUniformfv(p->twin, p->twin_eye_off, off);
            const float want = g.frame >= 5 && g.frame < 8 && !plain ? 1.0f : 0.0f;
            if (plain != (g_mv.way == kMvPlain)) std::snprintf(t, sizeof t, "frame %d: drawn in way %d, %d samples", g.frame, g_mv.way, static_cast<int>(g_mv.shape.samples));
            if (smooth != want || std::fabs(off[0] - 0.1f * static_cast<float>(g.frame)) > 1e-4f || off[1] != 2) {
                std::snprintf(t, sizeof t, "frame %d: the switch %.0f, not %.0f; the left eye at %.2f %.0f", g.frame, smooth, want, off[0], off[1]);
            }
        }
        if (t[0] != 0 && s_said.empty()) s_said = t;
        s_seen++;
    }
};
#endif

// 0.6.11 (p68: the packed way's frames begun without a whole clear): the anti-aliased scene left as the frame before left
// it (not cleared at all, or its depth alone) two frames in three; every third frame cleared whole and drawn into again
// after its resolve (nearer cells: the rest of that frame in two passes); then the game's own framebuffer drawn against
// the resolved depth (what an old depth shows)
struct MvChipHeld : MvChipScene {
    MvChipHeld() : MvChipScene(GL_DEPTH_COMPONENT24) { frames = 12; }
    void between(Game& g) override {  // (the scene's framebuffer as it is all along: its layers never made again)
        if (g.layer) set_scene_msaa(false);
    }
    void frame(Game& g) override {
        const int k = g.frame % 3;
        if (k == 2) {
            g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
            g.gl.glDisable(GL_SCISSOR_TEST);
            g.gl.glDepthMask(GL_TRUE);
            g.gl.glClearDepthf(1.0f);
            g.gl.glClear(GL_DEPTH_BUFFER_BIT);
        }
        scene_part(g, k == 0, 0, 16, -5.0f, -5.0f - 0.1f * static_cast<float>(g.frame % 4), g.white);
        resolve(g);
        if (k == 0) scene_part(g, false, 4, 12, -4.6f, -5.4f, g.white);
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, g.scene_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_FALSE);
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.arrays();
        for (int i = 0; i < 10; i++) g.draw_batch(cells(2 + i, 1, 11 + i, i % 3 == 0 ? -4.8f : i % 3 == 1 ? -5.6f : -4.4f));
        g.gl.glDepthMask(GL_TRUE);
        g.end_scene();
    }
};

int g_mv_mutate = 0;  // what is broken on purpose in the layer's runs (a check that then holds proves nothing)
std::string g_mv_toggle;  // the option frame by frame ('1' on, '0' off), the last one held; empty: on
void mv_before_frame(int frame) {
    if (!g_mv_toggle.empty()) {
        set_multiview(g_mv_toggle[std::min(static_cast<size_t>(frame), g_mv_toggle.size() - 1)] == '1', 0);
    }
    if (g_mv_mutate == 1 && g_mv.made) g_mv.dr[1] = g_mv.dr[0];  // the right eye reads the left's layer
    for (const auto& p : g_programs) {
        if (!p) continue;
        if (g_mv_mutate == 8 && p->twin_state == 1 && !p->twin_checked) {
            p->twin_corr = 0x7fffff;  // invalid uniform location on a valid program
            p->twin_corr_key = -99;
        }
        if (g_mv_mutate == 2) p->twin_corr = -1;  // the twins not told the eyes' matrices
        if (g_mv_mutate == 7) p->mv_samplers.clear();  // a draw at once reads what each eye drew for itself
        if (g_mv_mutate == 3 && p->twin_state == 0) p->mv_fs = "void main() { nonsense }";  // no twin compiles
        if (g_mv_mutate == 4 && p->twin_state == 1 && !p->twin_checked) {  // (a twin whose draw is a GL error)
            glDeleteProgram(p->twin);
            p->twin = 0x7fffff;
        }
    }
    if (g_mv_mutate == 5) {  // the driver fails every way's proof
        for (int w = 0; w < kMvWays; w++) {
            g_mv.probed[w] = -1;
            std::snprintf(g_mv.probe_why[w], sizeof g_mv.probe_why[w], "the test says so");
        }
    }
    if (g_mv_mutate == 6) g_mv.offered = -1;  // no GL_OVR_multiview2
}

// ---- 0.6.10 (collide67; the owner's 0.6.9: "I can't climb walls anymore. World collision in general seems ... unresponsive")
// The hands' touch END TO END on a real GL driver: the game's anti-aliased scene is a wall straight ahead of the camera
// (5 units: half a metre at a world scale of 10), drawn in 10 bands through the game's camera; the layer draws the eyes
// in each of the ways its fallbacks can end on (the chip's, the chip's with the samples' depth, exact, 0.6.8's two passes,
// the option off), copies the scene's depth for the readers, and the port's own touch (vr/overlay.cpp, its GL: probes
// drawn into its texture, read back through a buffer and a fence, planes fitted) reads the LEFT eye's copy as tasm2vr.cpp
// hands it over (target_depth(kLeft), the left eye's pose and field of view, the game's depth rows). His left palm is
// 2 cm into the wall: it must be held at it and touching (the climb's word); his right hand, 30 cm off, never. Then the
// wall steps back (8 units): the touch must let go within a few frames (this frame's depth, not an old one).
struct TouchWall : MvChipScene {
    static constexpr float kNear = 5.0f, kFar = 8.0f;
    int moved_at = 100;
    TouchWall() : MvChipScene(GL_DEPTH_COMPONENT24) { frames = 130; }
    float wall(int frame) const { return frame < moved_at ? kNear : kFar; }
    void between(Game& g) override {
        if (!g.layer) return;
        set_scene_msaa(true);  // (the default, every frame)
        set_scene_fov(true);
        set_want_depth(s_want);
    }
    static inline int s_want = 2;  // tasm2vr's: 2 with SpaceWarp on (the default), 1 the touch alone
    void frame(Game& g) override {
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, ms_fb);
        g.gl.glViewport(0, 0, g.w, g.h);
        g.gl.glDisable(GL_SCISSOR_TEST);
        g.gl.glDisable(GL_BLEND);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDepthFunc(GL_LESS);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.gl.glClearColor(30.0f / 255, 40.0f / 255, 60.0f / 255, 1);
        g.gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        g.use(g.scene);
        g.camera_matrix(g.scene);
        g.gl.glActiveTexture(GL_TEXTURE0);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        g.arrays();
        // the wall's corners in the camera's space, put in the world through this frame's camera (it turns each frame)
        Mat4 world_from_camera;
        invert(camera_view(g.frame), world_from_camera);
        const auto at = [&](float x, float y, float z) {
            const float* m = world_from_camera.m;
            return std::array<float, 3>{m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
                                        m[2] * x + m[6] * y + m[10] * z + m[14]};
        };
        const float w = wall(g.frame), half_x = 2.5f * w, half_y = 1.5f * w;
        for (int band = 0; band < 10; band++) {
            const float y0 = -half_y + 2 * half_y * static_cast<float>(band) / 10, y1 = y0 + 2 * half_y / 10;
            const float xy[4][2] = {{-half_x, y0}, {half_x, y0}, {half_x, y1}, {-half_x, y1}};
            std::vector<Vtx> q(4);
            for (int k = 0; k < 4; k++) {
                const auto p = at(xy[k][0], xy[k][1], -w);
                q[static_cast<size_t>(k)] = {p[0], p[1], p[2], k == 1 || k == 2 ? 1.0f : 0.0f, k >= 2 ? 1.0f : 0.0f,
                                             color_of(band), 255};
            }
            g.draw_batch(q);
        }
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        resolve(g);
        g.end_scene();
    }
};

struct TouchFrame {
    bool given = false;          // the left eye's depth handed to the touch this frame
    bool touching[2] = {false, false};
    int planes = 0;              // the left hand's kept surfaces
    float plane_z = 0, plane_nz = 0;
    float push_z = 0;            // the left hand held out of it (metres)
};
struct TouchRun {
    std::unique_ptr<tvr::Overlay> ov;
    tvr::HandInput tracked[2], shown[2];
    std::vector<TouchFrame> frames;
    long answers = 0;
};
TouchRun g_touch;

// The quaternion of the rotation whose columns are x, y, z (tests/overlay_touch_test.cpp's).
quest::Quat touch_axes(quest::Vec3 x, quest::Vec3 y, quest::Vec3 z) {
    const float m00 = x.x, m10 = x.y, m20 = x.z, m01 = y.x, m11 = y.y, m21 = y.z, m02 = z.x, m12 = z.y, m22 = z.z;
    const float tr = m00 + m11 + m22;
    if (tr > 0) {
        const float s = std::sqrt(tr + 1.0f) * 2;
        return {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    }
    if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2;
        return {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    }
    if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2;
        return {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    }
    const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2;
    return {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
}
// Hand h tracked with its wrist at `wrist` (metres; the room = the camera's space at a tenth), the palm toward the wall
// (-z), the fingers up, open (overlay_touch_test's hand_pose).
tvr::HandInput touch_hand(int h, quest::Vec3 wrist) {
    const quest::Vec3 back{0, 0, 1}, fingers{0, 1, 0};
    const quest::Vec3 gx = h == 0 ? back * -1.0f : back;  // (the left grip's +X is out of its palm)
    const quest::Vec3 gy = fingers * -1.0f;
    const quest::Vec3 gz{gx.y * gy.z - gx.z * gy.y, gx.z * gy.x - gx.x * gy.z, gx.x * gy.y - gx.y * gy.x};
    tvr::HandInput hi;
    hi.valid = true;
    hi.grip.orientation = touch_axes(gx, gy, gz);
    hi.grip.position = {0, 0, 0};
    quest::Vec3 w, f, b;
    tvr::glove_frame(hi.grip, h == 0, w, f, b);
    hi.grip.position = wrist - w;
    return hi;
}

constexpr float kTouchScale = 10.0f;  // the game's units in a metre here
constexpr float kTouchInto = 0.02f;   // the left palm's skin, tracked, into the wall

// After each of the layer's frames (run_layer): what tasm2vr.cpp does after end_frame: the touch's DepthSpace from the
// left eye's picture, prepare (the answers in: the surfaces fitted, touching), probe (this frame's asked); and before the
// next game frame touch_adjust (the hands held out of the surfaces).
void touch_after_frame(Game& g) {
    TouchRun& t = g_touch;
    if (g.frame == 0) {
        t.ov = std::make_unique<tvr::Overlay>();
        t.ov->set_back_bend(-0.1f);
        t.frames.clear();
        t.answers = 0;
    }
    const float wall_m = -TouchWall::kNear / kTouchScale;
    t.tracked[0] = touch_hand(0, {-0.10f, -0.05f, wall_m + 0.013f - kTouchInto});
    t.tracked[1] = touch_hand(1, {0.10f, -0.05f, wall_m + 0.30f});
    tvr::OverlayFrame f;
    for (int h = 0; h < 2; h++) f.hand[h] = t.tracked[h];
    f.touch = true;
    tvr::DepthSpace& d = f.depth;
    d.valid = true;
    // the left eye's picture: eye_matrix(0) = kProj * turn_y(0.02) * move(0.35, 0.06, 0) * kProj^-1: its view is
    // turn_y(0.02) * move(0.35, 0.06, 0) of the camera's; the eye in the camera's space (a tenth: metres)
    d.eye.position = {-0.35f / kTouchScale, -0.06f / kTouchScale, 0.0f};
    d.eye.orientation = {0.0f, std::sin(-0.01f), 0.0f, std::cos(-0.01f)};  // (turn_y(-0.02))
    d.fov[0] = std::atan(-1.6f), d.fov[1] = std::atan(1.6f), d.fov[2] = std::atan(0.9f), d.fov[3] = std::atan(-0.9f);
    Mat4 p = kProj;
    d.p22 = p.at(2, 2), d.p23 = p.at(2, 3), d.p32 = p.at(3, 2), d.p33 = p.at(3, 3);
    d.forward = -1.0f;
    d.scale = kTouchScale;
    d.depth_texture = target_depth(kLeft);
    for (int e = 0; e < 2; e++) f.eye_depth[e] = target_depth(static_cast<Target>(e));
    const long before = t.ov->stats().answers;
    const tvr::OverlayTouch tch = t.ov->prepare(f, g.frame / 72.0);
    t.answers += t.ov->stats().answers - before;
    t.ov->probe(f);
    ::glFinish();  // (the probes' fence signalled by the next frame, as the headset's frame time gives it)
    TouchFrame r;
    r.given = d.depth_texture != 0;
    r.touching[0] = tch.touching[0], r.touching[1] = tch.touching[1];
    const tvr::Overlay::Solids& so = t.ov->solids_at(0);
    r.planes = so.n;
    if (so.n > 0) r.plane_z = so.p[0].at.z, r.plane_nz = so.p[0].n.z;
    // the main loop, before the game's next frame
    for (int h = 0; h < 2; h++) {
        t.shown[h] = t.tracked[h];
        t.ov->touch_adjust(h, t.shown[h], 1.0f / 72.0f, false);
    }
    r.push_z = t.ov->push_of(0).z;
    t.frames.push_back(r);
}

struct TouchCheck {
    const char* name;
    bool multiview = true;
    bool chip = true;            // the driver offers the chip's way (the shim)
    int depth = kDepthStored;
    bool exact = true;
    int want = 2;
    const char* way = "";        // in the layer's own words (its status)
    const char* what = "";
    int mark_from = -1;          // 0.6.11 (p68): the layer's marks counted from this (each sixth its depth again), -1: as left
};

bool touch_check(const TouchCheck& c, std::string& text) {
    const Entry e{c.name, nullptr, false, nullptr, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    Shots mine;
    std::string error;
    g_layer_warnings.clear();
    g_mv_shim = c.chip;
    g_shim_depth = c.depth;
    g_mv_shim_exact = c.exact;
    g_mv_known = c.multiview;
    const bool on = g_mv_on;
    g_mv_on = c.multiview;
    g_before_frame = c.multiview ? &mv_before_frame : nullptr;
    g_after_frame = &touch_after_frame;
    TouchWall::s_want = c.want;
    if (c.mark_from >= 0) g_mv.mark_n = c.mark_from;
    auto wall = std::make_unique<TouchWall>();
    const int moved_at = wall->moved_at, frames = wall->frames;
    const bool ran = run_layer(e, std::move(wall), corr, mine, error);
    g_after_frame = nullptr;
    g_before_frame = nullptr;
    g_mv_on = on;
    g_mv_shim = g_mv_known = false;
    g_shim_depth = kDepthStored;
    g_mv_shim_exact = false;
    TouchWall::s_want = 2;
    const std::string said = g_mv_last;
    const std::vector<TouchFrame> fr = g_touch.frames;
    g_touch.ov.reset();
    if (!ran) {
        text = error.empty() ? "the run failed" : error;
        return false;
    }
    if (static_cast<int>(fr.size()) != frames) {
        text = "frames missing";
        return false;
    }
    // before the wall steps back: from the first frame the depth is handed on, the left hand touching within 6 frames and
    // from then on; its surface the wall (1.5 cm), facing him; held out of it
    int given = 0, first_given = -1, first_touch = -1, touching_then = 0, after_first = 0, wrong_plane = 0, right_touch = 0;
    float plane_most = 0, push_least = 1;
    for (int i = 0; i < moved_at; i++) {
        const TouchFrame& r = fr[static_cast<size_t>(i)];
        if (r.given && first_given < 0) first_given = i;
        given += r.given ? 1 : 0;
        if (r.touching[0] && first_touch < 0) first_touch = i;
        if (first_touch >= 0) {
            after_first++;
            touching_then += r.touching[0] ? 1 : 0;
            if (r.planes == 0 || std::fabs(r.plane_z + TouchWall::kNear / kTouchScale) > 0.015f || r.plane_nz < 0.99f) wrong_plane++;
            else plane_most = std::max(plane_most, std::fabs(r.plane_z + TouchWall::kNear / kTouchScale));
            if (r.touching[0]) push_least = std::min(push_least, r.push_z);
        }
        right_touch += r.touching[1] ? 1 : 0;
    }
    // after it stepped back (30 cm behind the palm): let go within 10 frames, never touching again; the surface the new one
    int late_touch = 0, late_right = 0, late_planes_wrong = 0;
    for (int i = moved_at + 10; i < frames; i++) {
        const TouchFrame& r = fr[static_cast<size_t>(i)];
        late_touch += r.touching[0] ? 1 : 0;
        late_right += r.touching[1] ? 1 : 0;
        if (r.planes > 0 && std::fabs(r.plane_z + TouchWall::kFar / kTouchScale) > 0.015f) late_planes_wrong++;
    }
    char t[600];
    std::snprintf(t, sizeof t, "%s; the left eye's depth handed on from frame %d (%d of %d frames before the wall moved); "
                  "the left palm touching from frame %d, then %d of %d frames, its surface %.1f mm off the wall at most (%d "
                  "frames another), held out %.1f mm at least; the right hand (30 cm off) touching %d frames; the wall 30 cm "
                  "back: %d frames still touching after 10, %d with an old surface; the touch's answers %ld",
                  said.c_str(), first_given, given, moved_at, first_touch, touching_then, after_first, plane_most * 1000,
                  wrong_plane, push_least * 1000, right_touch + late_right, late_touch, late_planes_wrong, g_touch.answers);
    text = t;
    const bool way_ok = said.find(c.way) != std::string::npos;
    if (!way_ok) text += std::string("; not the way wanted: \"") + c.way + "\"";
    return way_ok && first_given >= 0 && first_touch >= 0 && first_touch <= first_given + 6 && first_touch < moved_at - 20 &&
           touching_then == after_first && wrong_plane == 0 && push_least > kTouchInto * 0.5f && right_touch == 0 &&
           late_touch == 0 && late_right == 0 && late_planes_wrong == 0;
}

struct MvCheck {
    const char* name;
    std::function<std::unique_ptr<Case>()> make;
    std::string toggle;     // the option, frame by frame
    int mutate = 0;         // broken on purpose: the pictures must still be the truth's (a fallback), or not (fails)
    bool must_differ = false;
    const char* frames = "";  // what each frame must have been ('1', 's', '2'; '?': any), as far as it goes
    const char* why = "";     // in the layer's own words (its status, its last split)
    bool chip = false;        // the driver offers the chip's way (the shim)
    const char* what = "";
    bool flat_first = false;  // a menu's frame first
    int depth = kDepthStored;  // 0.6.10: what comes out of the chip's depth (the shim's driver)
    bool exact = false;        // the exact way offered
    int settled = 0;           // the first frame that must be right (a driver's fault seen in play takes a few)
    int allowed = kAllowed;    // dots (0.6.8's way has four samples where the truth has one: its edges)
    bool unchecked = false;    // (0.6.10 rev67) its depth cannot be checked in play: the layer must say so (else must not)
    bool quest = false;        // 1.0.1: the Quest's chip by its name: the way that holds there first, none tried before it
};

long g_mv_client[2] = {};  // 0.6.10 (feel64): the layer's run's replay copies of client arrays made, and left out
bool mv_check(const MvCheck& m, std::string& text) {
    const Entry e{m.name, nullptr, false, nullptr, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    TwoCameras::s_same = false;
    Shots mine, truth;
    std::string error;
    g_layer_warnings.clear();
    g_mv_toggle = m.toggle;
    g_mv_mutate = m.mutate;
    g_mv_shim = m.chip;
    g_mv_flat_first = m.flat_first;
    g_shim_depth = m.depth;
    g_mv_shim_exact = m.exact;
    g_mv.keeps_no_depth = m.quest ? 1 : 0;
    g_mv_known = true;
    g_before_frame = &mv_before_frame;
    g_client_copies = g_client_skipped = 0;
    const bool ran = run_layer(e, m.make(), corr, mine, error);
    const bool unknown = g_mv.mark_unknown;  // (0.6.10 rev67: its depth said not checkable in play)
    const int tried_first = std::abs(g_mv.probed[kMvChip]) + std::abs(g_mv.probed[kMvChipMs]) + std::abs(g_mv.probed[kMvExact]);
    g_mv.keeps_no_depth = 0;
    if (ran && m.quest && tried_first != 0) {  // 1.0.1
        text = "another way was tried before the one that holds on the Quest's chip";
        return false;
    }
    g_mv_client[0] = g_client_copies, g_mv_client[1] = g_client_skipped;
    g_before_frame = nullptr;
    g_mv_toggle.clear();
    g_mv_mutate = 0;
    g_mv_shim = g_mv_known = g_mv_flat_first = false;
    g_shim_depth = kDepthStored;
    g_mv_shim_exact = false;
    // (the layer's own depth copies, for the hands' touch and the motion: each eye's the one 0.6.8's two passes copy;
    // 0.6.10 collide67: from the FIRST frame: a copy handed to the readers is never an old one; a frame whose copy the
    // layer withheld (the way in use not yet shown right in play) is counted, the last frame's must be handed)
    int depth_off = 0, depth_frames = 0, depth_withheld = 0;
    bool depth_last = true;
    if (ran && e_depth(m.name)) {
        Shots two;
        std::string what;
        const std::string run = g_mv_run, said_split = g_mv_split_said, last = g_mv_last;
        const long draws[2] = {g_mv_run_draws[0], g_mv_run_draws[1]};
        const bool on = g_mv_on;
        g_mv_on = false;
        SceneMsaa::s_one = true;
        const bool held = run_layer(e, m.make(), corr, two, what);
        SceneMsaa::s_one = false;
        g_mv_on = on;
        if (!held) {
            text = "the run in two passes: " + what;
            return false;
        }
        g_mv_run = run;
        g_mv_split_said = said_split;
        g_mv_last = last;
        g_mv_run_draws[0] = draws[0], g_mv_run_draws[1] = draws[1];
        for (int k = 0; k < 2; k++) {
            const size_t n = std::min(mine.depth[k].size(), two.depth[k].size());
            for (size_t f = 0; f < n; f++) {
                const Picture &a = mine.depth[k][f], &b = two.depth[k][f];
                if (a.w == 0 && b.w == 0) continue;  // (none kept yet)
                if (a.w == 0) {
                    depth_withheld++;
                    if (f + 1 == n) depth_last = false;
                    continue;
                }
                depth_frames++;
                depth_off = std::max(depth_off, a.w != b.w || a.h != b.h ? 1000000 : differ(a, b, 2));
            }
        }
    }
    if (!ran || !run_truth(e, m.make(), 0, corr[0], truth, error) || !run_truth(e, m.make(), 1, corr[1], truth, error)) {
        text = error.empty() ? "a run failed" : error;
        return false;
    }
    int worst = 0, dark = 0;
    char t[400];
    std::string off;
    for (int k = 0; k < 2; k++) {
        for (size_t f = static_cast<size_t>(m.settled); f < truth.eye[k].size(); f++) {
            if (f >= mine.eye[k].size()) {
                text = "a frame's picture is missing";
                return false;
            }
            const int n = differ(mine.eye[k][f], truth.eye[k][f], 10);
            worst = std::max(worst, n);
            if (grid_lit(mine.eye[k][f]) < grid_lit(truth.eye[k][f]) - 80) dark++;
            if (n > m.allowed && off.empty()) {
                std::snprintf(t, sizeof t, "%s eye, frame %zu: %d dots differ from that eye drawn alone", k == 0 ? "left" : "right", f, n);
                off = t;
                save(std::string(m.name) + (k == 0 ? "_left" : "_right") + std::to_string(f), mine.eye[k][f], truth.eye[k][f]);
            }
        }
    }
    const std::string said = g_mv_last;
    bool as_wanted = true;
    for (size_t f = 0; m.frames[f] != 0; f++) {
        if (f >= g_mv_run.size() || (m.frames[f] != '?' && m.frames[f] != g_mv_run[f])) as_wanted = false;
    }
    const bool told = said.find(m.why) != std::string::npos || g_mv_split_said.find(m.why) != std::string::npos;
    std::snprintf(t, sizeof t, "%zu frames %s, %ld draws once for both eyes, %ld in two passes, %d dots at most off each eye "
                  "drawn alone", truth.eye[0].size(), g_mv_run.c_str(), g_mv_run_draws[0], g_mv_run_draws[1], worst);
    text = t;
    if (e_depth(m.name)) {
        std::snprintf(t, sizeof t, "; %d depth copies handed to the readers, %d dots at most off the two passes' own (from the "
                      "first frame), %d withheld while its way was not shown right in play%s", depth_frames, depth_off,
                      depth_withheld, depth_last ? "" : "; THE LAST FRAME'S WITHHELD");
        text += t;
        // (0.6.10 rev67: checked in play where it can be; said not checkable, and given unchecked, where it cannot)
        text += unknown ? "; its depth CANNOT be checked in play: given unchecked" : "";
        if (unknown != m.unchecked) {
            text += m.unchecked ? "; NOT SAID it cannot be checked" : "; said it cannot be checked where it can";
            return false;
        }
        if (depth_frames < 4 || depth_off > m.allowed || !depth_last) return false;
    }
    if (!off.empty()) text += "; " + off;
    if (!as_wanted) text += std::string("; the frames wanted ") + m.frames;
    if (!told) text += std::string("; not told \"") + m.why + "\" (it said: " + said + " | " + g_mv_split_said + ")";
    if (dark > 0) text += "; a picture with black in it";
    if (m.must_differ) return !off.empty() && as_wanted;
    return off.empty() && as_wanted && told && dark == 0;
}

// 0.6.9 (multiview R3): the most dots either eye's picture differs from the truth by in EyeCrop's frames (each eye its own
// frustum), with the layer told the crop (`off` false) or not (the god rays' centre then left as the game set it).
int crop_off_dots(bool off) {
    EyeCrop::s_off = off;
    TwoCameras::s_same = false;
    g_areas = false;
    const Entry e{"eye_frustum_crop", nullptr, true, &EyeCrop::source, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    Shots mine, truth;
    std::string error;
    int most = -1;
    if (run_layer(e, std::make_unique<EyeCrop>(), corr, mine, error) &&
        run_truth(e, std::make_unique<EyeCrop>(), 0, corr[0], truth, error) &&
        run_truth(e, std::make_unique<EyeCrop>(), 1, corr[1], truth, error)) {
        for (int k = 0; k < 2; k++) {
            for (size_t f = 0; f < mine.eye[k].size() && f < truth.eye[k].size(); f++) {
                most = std::max(most, differ(mine.eye[k][f], truth.eye[k][f], 10));
            }
        }
    }
    EyeCrop::s_off = false;
    return most;
}

// 1.0.0 (shad74): how blocky the sun's shadows are at the eyes: the dots of both eyes' pictures on the wrong side of the
// shadow's edge (lit where the ideal one, the truth's map 16 times as fine, is dark by more than half, or dark where it is
// lit), the layer's against the game's own way's; and the hard steps: neighbours whole light beside whole dark.
int sun_dark(const Picture& p, size_t i) { return std::clamp((204 - p.rgba[i]) * 100 / 160, 0, 100); }  // (how dark, %)
int sun_wrong_side(const Picture& a, const Picture& b) {
    int n = 0;
    for (size_t i = 0; i < a.rgba.size() && i < b.rgba.size(); i += 4) n += (sun_dark(a, i) > 50) != (sun_dark(b, i) > 50) ? 1 : 0;
    return n;
}
int sun_hard_steps(const Picture& p) {
    int n = 0;
    for (size_t i = 0; i + 4 < p.rgba.size(); i += 4) {
        if (p.rgba[i] < 40 || p.rgba[i + 4] < 40) continue;  // (the sky, beyond the ground's own edge)
        if ((static_cast<int>(i / 4) + 1) % p.w != 0 && std::abs(sun_dark(p, i) - sun_dark(p, i + 4)) > 80) n++;
    }
    return n;
}
struct SunEdges {
    int own = 0, layer = 0, dots = 0;  // `dots`: the ideal shadow's
    int own_steps = 0, steps = 0;
    std::string error;
};
SunEdges sun_edges(int quality) {
    SunEdges out;
    TwoCameras::s_same = false;
    const Entry e{"sun_shadow_edges", nullptr, false, nullptr, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    Shots mine, own, ideal;
    SunShadow::s_fixed = quality;
    bool ok = run_layer(e, std::make_unique<SunShadow>(), corr, mine, out.error);
    for (int k = 0; k < 2 && ok; k++) {
        g_sun_truth = 1;
        ok = run_truth(e, std::make_unique<SunShadow>(), k, corr[k], own, out.error);
        g_sun_truth = 16;
        ok = ok && run_truth(e, std::make_unique<SunShadow>(), k, corr[k], ideal, out.error);
    }
    g_sun_truth = -1;
    SunShadow::s_fixed = -1;
#if __has_include("gl/sun_shadow.h")
    set_shadow_quality(0);
#endif
    if (!ok) return out;
    for (int k = 0; k < 2; k++) {
        for (size_t f = 2; f < ideal.eye[k].size(); f++) {  // (finer from the second frame on)
            out.own += sun_wrong_side(own.eye[k][f], ideal.eye[k][f]);
            out.layer += sun_wrong_side(mine.eye[k][f], ideal.eye[k][f]);
            out.own_steps += sun_hard_steps(own.eye[k][f]);
            out.steps += sun_hard_steps(mine.eye[k][f]);
            const Picture& p = ideal.eye[k][f];
            for (size_t i = 0; i < p.rgba.size(); i += 4) out.dots += sun_dark(p, i) > 50 ? 1 : 0;
        }
        save(std::string("sun_shadow_edges_") + std::to_string(quality) + (k == 0 ? "_left" : "_right"), mine.eye[k][3], own.eye[k][3]);
    }
    return out;
}

// 0.6.9 (multiview R3): what an eye's own frustum draws (gl/scene_size.h crop_map in front of the camera's matrix, the
// picture as wide as the columns) IS those columns of the one frustum's picture, dot for dot: plain GL, the GameFrustum
// walls at three depths and their sky, drawn once kUnion wide and once for each of three column spans at its own width.
bool crop_same_check(std::string& why, int& worst) {
    const char* const vs = "#version 300 es\nlayout(location = 0) in vec3 position; layout(location = 2) in vec4 color;\n"
                           "uniform mat4 m; out vec4 c; void main() { gl_Position = m * vec4(position, 1.0); c = color; }";
    const char* const fs = "#version 300 es\nprecision highp float; in vec4 c; out vec4 o; void main() { o = c; }";
    const auto compile = [](GLenum type, const char* text) {
        const GLuint s = ::glCreateShader(type);
        ::glShaderSource(s, 1, &text, nullptr);
        ::glCompileShader(s);
        return s;
    };
    const GLuint prog = ::glCreateProgram();
    ::glAttachShader(prog, compile(GL_VERTEX_SHADER, vs));
    ::glAttachShader(prog, compile(GL_FRAGMENT_SHADER, fs));
    ::glLinkProgram(prog);
    const GLint m = ::glGetUniformLocation(prog, "m");
    std::vector<Vtx> quads = cells(0, 24, 0, -12.0f);
    for (const auto& w : {cells(3, 14, 4, -4.0f), cells(8, 6, 9, -1.5f)}) quads.insert(quads.end(), w.begin(), w.end());
    const auto idx = quad_indices(static_cast<int>(quads.size() / 4));
    const Mat4 vp = GameFrustum<true>::proj() * GameFrustum<true>::view(2, 0);
    const auto draw = [&](int w, const Mat4& mat) {
        GLuint tex = 0, depth = 0, fb = 0;
        ::glGenTextures(1, &tex);
        ::glBindTexture(GL_TEXTURE_2D, tex);
        ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, kSH);
        ::glGenRenderbuffers(1, &depth);
        ::glBindRenderbuffer(GL_RENDERBUFFER, depth);
        ::glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, kSH);
        ::glGenFramebuffers(1, &fb);
        ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
        ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        ::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        for (const GLenum c : {GL_BLEND, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST}) ::glDisable(c);
        ::glEnable(GL_DEPTH_TEST);
        ::glDepthFunc(GL_LESS);
        ::glDepthMask(GL_TRUE);
        ::glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        ::glViewport(0, 0, w, kSH);
        ::glClearColor(0.1f, 0.15f, 0.2f, 1);
        ::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ::glUseProgram(prog);
        ::glUniformMatrix4fv(m, 1, GL_FALSE, mat.m);
        ::glBindBuffer(GL_ARRAY_BUFFER, 0);
        ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        ::glEnableVertexAttribArray(0);
        ::glEnableVertexAttribArray(2);
        ::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), &quads[0].x);
        ::glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), &quads[0].c);
        ::glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(idx.size()), GL_UNSIGNED_SHORT, idx.data());
        ::glDisableVertexAttribArray(0);
        ::glDisableVertexAttribArray(2);
        Picture p = read(fb, w, kSH);
        ::glDeleteFramebuffers(1, &fb);
        ::glDeleteRenderbuffers(1, &depth);
        ::glDeleteTextures(1, &tex);
        return p;
    };
    const Picture whole = draw(EyeCrop::kUnion, vp);
    worst = 0;
    const int spans[3][2] = {{0, kSW}, {EyeCrop::kUnion - kSW, EyeCrop::kUnion}, {31, 31 + kSW}};
    for (const auto& sp : spans) {
        float a = 0, b = 0;
        if (!crop_map(sp[0], sp[1], EyeCrop::kUnion, a, b)) {
            why = "crop_map gave no map";
            return false;
        }
        Mat4 s = Mat4::identity();
        s.at(0, 0) = a;
        s.at(0, 3) = b;
        const Picture part = draw(sp[1] - sp[0], s * vp);
        Picture cut;
        cut.w = part.w, cut.h = part.h;
        for (int y = 0; y < cut.h; y++) {
            for (int x = 0; x < cut.w; x++) {
                for (int k = 0; k < 4; k++) {
                    cut.rgba.push_back(whole.rgba[static_cast<size_t>((y * whole.w + x + sp[0]) * 4 + k)]);
                }
            }
        }
        int lit = 0;
        for (size_t i = 0; i < part.rgba.size(); i += 4) lit += part.rgba[i] > 60 || part.rgba[i + 1] > 60 ? 1 : 0;
        const int n = differ(part, cut, 10);
        worst = std::max(worst, n);
        if (n > kAllowed / 4 || lit < part.w * part.h / 4) {
            char t[160];
            std::snprintf(t, sizeof t, "columns %d-%d: %d dots differ from the wide picture's (%d lit)", sp[0], sp[1], n, lit);
            why = t;
            ::glDeleteProgram(prog);
            return false;
        }
    }
    ::glDeleteProgram(prog);
    return true;
}

// 0.6.6: how many dots of a picture the draws before the camera put elsewhere (EarlyDraws), the most of its frames; `shots`
// (if given): the layer's pictures.
#ifndef TVR_NO_EARLY
int early_off(int way, bool game_keeps, bool still, Shots* shots = nullptr) {
    EarlyDraws::s_way = way;
    EarlyDraws::s_game_keeps = game_keeps;
    EarlyDraws::s_still = still;
    TwoCameras::s_same = false;
    g_areas = false;
    const Entry e{"early_draws", nullptr, false, &GameFrustumTasm::source, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    Shots mine, truth;
    std::string error;
    int most = -1;
    if (run_layer(e, std::make_unique<EarlyDraws>(), corr, mine, error) &&
        run_truth(e, std::make_unique<EarlyDraws>(), 0, corr[0], truth, error) &&
        run_truth(e, std::make_unique<EarlyDraws>(), 1, corr[1], truth, error)) {
        for (int k = 0; k < 2; k++) {
            for (size_t f = 1; f < mine.eye[k].size() && f < truth.eye[k].size(); f++) {
                most = std::max(most, differ(mine.eye[k][f], truth.eye[k][f], 10));
            }
        }
    }
    EarlyDraws::s_way = 0;
    EarlyDraws::s_game_keeps = EarlyDraws::s_still = false;
    if (shots != nullptr) *shots = std::move(mine);
    return most;
}

// The pure part of EarlyLens: what it takes and gives, frame by frame.
bool early_lens_holds(std::string& why) {
    const auto proj = [](float th, float tv, float n) {  // (as decompose() splits the game's: both scales above 0)
        const float f = 200.0f;
        Mat4 p{};
        p.at(0, 0) = 1 / th, p.at(1, 1) = 1 / tv, p.at(2, 2) = (f + n) / (f - n), p.at(2, 3) = -2 * f * n / (f - n);
        p.at(3, 2) = 1;
        return p;
    };
    const LensPlan a{true, 1.6f, 0.9f, 0.5f}, b{true, 2.1f, 1.2f, 0.75f}, none{};
    EarlyLens l;
    Mat4 out;
    if (l.step(proj(1.6f, 0.9f, 0.5f), 1.0f, none, a, out)) return why = "no camera of a plan seen yet: taken", false;
    if (!l.step(proj(1.6f, 0.9f, 0.5f), 1.0f, a, a, out) || std::memcmp(out.m, proj(1.6f, 0.9f, 0.5f).m, sizeof out.m) != 0) {
        return why = "the plan unchanged: not the camera's own projection bit for bit", false;
    }
    if (!l.step(proj(1.6f, 0.9f, 0.5f), 1.0f, a, b, out) || !made_as_planned(out, 1.0f, b) || made_as_planned(out, 1.0f, a)) {
        return why = "a new plan: not its projection", false;
    }
    // the game keeps a camera of its own (a held one): not proven, last frame's again; proven again by a planned one
    if (l.step(proj(1.8f, 1.0f, 0.4f), 1.0f, b, a, out) || l.proven) return why = "a camera not as planned: taken", false;
    if (l.step(proj(1.8f, 1.0f, 0.4f), 1.0f, none, a, out)) return why = "a camera of no plan proved it again", false;
    if (!l.step(proj(2.1f, 1.2f, 0.75f), 1.0f, b, a, out) || !made_as_planned(out, 1.0f, a)) {
        return why = "a planned camera again: not proven again", false;
    }
    // each part of the plan alone: the near plane (8 against 12 cm), across, up and down (6 against 13 degrees)
    const LensPlan parts[3] = {{true, 1.6f, 0.9f, 0.75f}, {true, 1.9f, 0.9f, 0.5f}, {true, 1.6f, 1.07f, 0.5f}};
    for (const LensPlan& q : parts) {
        if (made_as_planned(proj(1.6f, 0.9f, 0.5f), 1.0f, q)) return why = "a part of the plan not told apart", false;
    }
    // a GL-like camera (looking along -Z: row 3 is -z)
    Mat4 gl = proj(1.6f, 0.9f, 0.5f);
    gl.at(2, 2) = -gl.at(2, 2), gl.at(3, 2) = -1;
    if (!made_as_planned(gl, -1.0f, a) || made_as_planned(gl, -1.0f, b)) return why = "a GL-like camera", false;
    return true;
}
#endif

#ifdef TVR_WARP_OBJECTS  // (an older layer, GL_LAYER_SRC: none)
// 0.6.9 (warp_objects): what the layer keeps of a frame's draws for SpaceWarp's cars and people (object_frame). Each frame
// the game draws, through its camera: a building from its own buffers with a World that moves (kept: its key, its World
// bit for bit), the same blended (not: the scene's depth does not hold it), with no depth written (not), from a buffer
// written this frame (not: counted as written), from its memory (not), and a person skinned by a palette of 54 (kept: the
// palette bit for bit, its root, WeightMask, its slots' and weights' layout). Off: nothing kept.
struct ObjectsSeen : Case {
    struct SkinVtx {
        float p[3];
        std::uint8_t s[4], w[4];
    };
    GLuint vb = 0, ib = 0, vb_written = 0, skin_vb = 0, skin_ib = 0, scene_prog = 0;
    Prog skin;
    GLint skin_bones = -1, skin_mask = -1, at_slot = -1, at_weight = -1;
    std::vector<ObjFrame> seen;        // each frame's (its draws and palettes copied below)
    std::vector<std::vector<ObjDraw>> draws;
    std::vector<std::vector<float>> bones;
    ObjectsSeen() { frames = 6; }
    static Mat4 world(int f) { return move(0.05f * static_cast<float>(f), 0.02f, -0.4f); }
    static void palette(int f, float* out) {
        for (int k = 0; k < 54; k++) {
            const Mat4 m = move(0.3f + 0.01f * static_cast<float>(k % 3) + 0.04f * static_cast<float>(f), -0.2f, -0.8f);
            std::memcpy(out + k * 16, m.m, sizeof m.m);
        }
    }
    void keep() {
        const ObjFrame o = object_frame();
        seen.push_back(o);
        draws.emplace_back(o.draws, o.draws + (o.valid ? o.count : 0));
        bones.emplace_back(o.bones, o.bones + (o.valid ? o.bone_count * 16 : 0));
    }
    void init(Game& g) override {
        scene_prog = g.scene.name;
        vb = g.vertices(cells(0, 6, 1));
        const auto idx = quad_indices(6);
        ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
        vb_written = g.vertices(cells(6, 2, 2));
        skin = g.program(Game::head() + "attribute vec3 position; attribute vec4 SkinIndices; attribute vec4 SkinWeights;\n"
                                        "uniform mat4 ViewProjection; uniform mat4 BoneMatrices[54]; uniform vec4 WeightMask;\n"
                                        "void main() { vec4 w = SkinWeights * WeightMask; vec3 p = vec3(0.0);\n"
                                        "  for (int i = 0; i < 4; i++) p += w[i] * (BoneMatrices[int(SkinIndices[i])] * vec4(position, 1.0)).xyz;\n"
                                        "  gl_Position = ViewProjection * vec4(p, 1.0); v_uv = vec2(0.0); v_col = vec4(1.0); }\n",
                         Game::head() + "uniform vec4 Tint;\nvoid main() { gl_FragColor = v_col * Tint; }\n");
        skin_bones = g.gl.glGetUniformLocation(skin.name, "BoneMatrices");
        skin_mask = g.gl.glGetUniformLocation(skin.name, "WeightMask");
        at_slot = ::glGetAttribLocation(skin.name, "SkinIndices");
        at_weight = ::glGetAttribLocation(skin.name, "SkinWeights");
        const SkinVtx v[4] = {{{-0.1f, -0.1f, 0}, {0, 1, 0, 0}, {128, 127, 0, 0}},
                              {{0.1f, -0.1f, 0}, {1, 0, 0, 0}, {255, 0, 0, 0}},
                              {{0.1f, 0.1f, 0}, {2, 0, 0, 0}, {255, 0, 0, 0}},
                              {{-0.1f, 0.1f, 0}, {53, 0, 0, 0}, {255, 0, 0, 0}}};
        skin_vb = g.buffer(GL_ARRAY_BUFFER, v, sizeof v);
        const std::uint16_t si[8] = {7, 7, 0, 1, 2, 0, 2, 3};  // (its draw from the third: an offset of 4 bytes)
        skin_ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, si, sizeof si);
    }
    void between(Game& g) override {
        if (g.frame > 0) keep();  // (the last frame's, before the next begins)
    }
    void frame(Game& g) override {
        g.begin_scene();
        const auto building = [&](GLuint b, const Mat4& w) {
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, b);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            g.layout(nullptr);
            g.matrix(g.scene.world, w);
            g.triangles(b == vb ? 36 : 12);
        };
        building(vb, world(g.frame));                                  // kept
        g.gl.glEnable(GL_BLEND);
        g.gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        building(vb, move(0, 0.3f, -0.5f));                            // blended: not
        g.gl.glDisable(GL_BLEND);
        g.gl.glDepthMask(GL_FALSE);
        building(vb, move(0, -0.3f, -0.5f));                           // no depth written: not
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, vb_written);
        g.rewrite(cells(6, 2, 2 + g.frame % 3));
        building(vb_written, move(-0.2f, 0, -0.3f));                   // written this frame: not
        g.matrix(g.scene.world, Mat4::identity());
        g.draw_quad(9, {200, 100, 50});                                // from the game's memory: not
        // a person: skinned by a palette of 54
        g.use(skin);
        g.camera_matrix(skin);
        g.gl.glUniform4f(skin.tint, 1, 1, 1, 1);
        g.gl.glUniform4f(skin_mask, 1.0f, 0.5f, 1.0f, 1.0f);
        float pal[54 * 16];
        palette(g.frame, pal);
        g.gl.glUniformMatrix4fv(skin_bones, 54, GL_FALSE, pal);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, skin_vb);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, skin_ib);
        g.gl.glEnableVertexAttribArray(static_cast<GLuint>(at_slot));
        g.gl.glEnableVertexAttribArray(static_cast<GLuint>(at_weight));
        g.gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SkinVtx), at_byte(0));
        g.gl.glVertexAttribPointer(static_cast<GLuint>(at_slot), 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(SkinVtx), at_byte(12));
        g.gl.glVertexAttribPointer(static_cast<GLuint>(at_weight), 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SkinVtx), at_byte(16));
        g.gl.glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, at_byte(4));
        g.gl.glDisableVertexAttribArray(static_cast<GLuint>(at_slot));
        g.gl.glDisableVertexAttribArray(static_cast<GLuint>(at_weight));
        g.use(g.scene);
        g.end_scene();
    }
};

// One run of ObjectsSeen through the layer, the option `on` (each frame's kept in `s`); `at_once`: both eyes at once
bool objects_run(bool on, bool at_once, ObjectsSeen& s, Shots& shots, std::string& error) {
    struct Borrow : Case {
        ObjectsSeen* s;
        explicit Borrow(ObjectsSeen* p) : s(p) { frames = p->frames; }
        void init(Game& g) override { s->init(g); }
        void between(Game& g) override { s->between(g); }
        void frame(Game& g) override { s->frame(g); }
    };
    const Entry e{"objects_seen", nullptr, false, nullptr, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
    set_warp_objects(on);
    const bool mv = g_mv_on;
    g_mv_on = g_mv_known = at_once;
    const bool ok = run_layer(e, std::make_unique<Borrow>(&s), corr, shots, error);
    g_mv_on = mv;
    g_mv_known = false;
    s.keep();  // (the last frame's)
    set_warp_objects(false);  // (the layer's default: the other cases run as 0.6.8)
    return ok;
}

// `at_once`: the run that keeps them drawn with both eyes at once (multiview), against the two passes without the option
bool objects_check(bool at_once, std::string& error, std::string& told) {
    auto on_run = std::make_unique<ObjectsSeen>(), off_run = std::make_unique<ObjectsSeen>();
    ObjectsSeen* on = on_run.get();
    ObjectsSeen* off = off_run.get();
    Shots s_on, s_off;
    if (!objects_run(true, at_once, *on, s_on, error)) {
        if (error.empty()) error = "the frames did not run";
        return false;
    }
    if (at_once && g_mv_run != "s11111") return error = "both eyes at once: the frames were " + g_mv_run, false;
    if (!objects_run(false, false, *off, s_off, error)) {
        if (error.empty()) error = "the frames did not run";
        return false;
    }
    char t[400];
    // off: nothing kept, ever; and the pictures the same to the dot as on
    for (size_t f = 0; f < off->seen.size(); f++) {
        if (off->seen[f].valid || off->seen[f].count != 0) {
            std::snprintf(t, sizeof t, "off: frame %zu kept %d draws", f, off->seen[f].count);
            return error = t, false;
        }
    }
    for (int k = 0; k < 2; k++) {
        for (size_t f = 0; f < s_on.eye[k].size() && f < s_off.eye[k].size(); f++) {
            const int n = differ(s_on.eye[k][f], s_off.eye[k][f], 0);
            if (n != 0) {
                std::snprintf(t, sizeof t, "eye %d frame %zu: %d dots other with it on than off", k, f, n);
                return error = t, false;
            }
        }
    }
    // on: from the third frame (the buffers written at the start are some frames old), the building and the person
    int checked = 0;
    for (size_t f = 3; f < on->seen.size(); f++) {
        const ObjFrame& o = on->seen[f];
        const std::vector<ObjDraw>& d = on->draws[f];
        const std::vector<float>& b = on->bones[f];
        if (!o.valid || d.size() != 2) {
            std::snprintf(t, sizeof t, "frame %zu: %s, %zu draws kept (the building and the person: 2)", f,
                          o.valid ? "valid" : "not valid", d.size());
            return error = t, false;
        }
        if (f > 3 && o.frame != on->seen[f - 1].frame + 1) return error = "the frames kept are not numbered one by one", false;
        if (o.written < 1) return error = "the building from a buffer written this frame is not counted as written", false;
        const ObjDraw& r = d[0];
        const Mat4 w = ObjectsSeen::world(static_cast<int>(f));
        if (r.skinned || r.program != on->scene_prog || !r.indexed || r.count != 36 || r.index_type != GL_UNSIGNED_SHORT ||
            r.index_offset != 0 || r.index_buffer != on->ib || r.pos.buffer != on->vb || r.pos.size != 3 ||
            r.pos.type != GL_FLOAT || r.pos.stride != static_cast<int>(sizeof(Vtx)) || r.pos.offset != 0 ||
            std::memcmp(r.world, w.m, sizeof w.m) != 0 || r.root[0] != w.m[12] || r.root[1] != w.m[13] || r.root[2] != w.m[14]) {
            std::snprintf(t, sizeof t, "frame %zu: the building's draw is not as drawn (count %d, world x %g)", f, r.count,
                          r.world[12]);
            return error = t, false;
        }
        const ObjDraw& p = d[1];
        float pal[54 * 16];
        ObjectsSeen::palette(static_cast<int>(f), pal);
        double root[3] = {0, 0, 0};
        for (int k = 0; k < 54; k++) {
            for (int i = 0; i < 3; i++) root[i] += pal[k * 16 + 12 + i];
        }
        bool root_ok = true;
        for (int i = 0; i < 3; i++) root_ok = root_ok && std::fabs(p.root[i] - static_cast<float>(root[i] / 54)) < 1e-6f;
        if (!p.skinned || p.program != on->skin.name || p.bones != 54 || o.bone_count != 54 || p.bone_at != 0 ||
            b.size() != 54u * 16u || std::memcmp(b.data(), pal, sizeof pal) != 0 || !root_ok || p.mask[1] != 0.5f ||
            p.mask[0] != 1.0f || !p.indexed || p.count != 6 || p.index_offset != 4 || p.index_buffer != on->skin_ib ||
            p.pos.buffer != on->skin_vb || p.pos.stride != 20 || p.slots.buffer != on->skin_vb || p.slots.offset != 12 ||
            p.slots.type != GL_UNSIGNED_BYTE || p.slots.normalized || p.weights.offset != 16 || !p.weights.normalized) {
            std::snprintf(t, sizeof t, "frame %zu: the person's draw is not as drawn (bones %d, count %d, mask %g)", f, p.bones,
                          p.count, p.mask[1]);
            return error = t, false;
        }
        if (!obj_same_key(r, r) || obj_same_key(r, p) || obj_key_hash(r) == obj_key_hash(p)) {
            return error = "the draws' keys do not tell the building from the person", false;
        }
        if (f > 3 && !obj_same_key(on->draws[f - 1][0], r)) return error = "the building's key changed between frames", false;
        checked++;
    }
    std::snprintf(t, sizeof t, "%d frames: the building and the person kept as drawn (World, palette of 54, root, mask, "
                  "layouts), blended / no depth / written / memory draws not; off: nothing, pictures the same", checked);
    told = t;
    return checked >= 2;
}

// 1.0.1 (item 19, gl/obj_writes.h): draws from the game's pools, written piece by piece every frame, kept for SpaceWarp's
// own motion by the bytes each reads. Each frame, before its draws, the game writes piece 2 of a pool's vertices and of
// its indices (glBufferSubData) and a piece of a skinned pool; then draws: A (piece 0: kept; 1.0.0 left it out), B (piece
// 2, written this frame: not), C (piece 1, written right after its draw on every 3rd frame: not that frame, nor the next;
// kept the frame after), D (a buffer given whole each frame: not), E (a buffer mapped each frame: not), a person skinned
// from a pool whose other piece is written each frame and whose indices were given by a map at the start (read back once:
// kept); after its draws another write into piece 2 (A still kept: its own bytes untouched).
struct PoolSeen : Case {
    struct SkinVtx {
        float p[3];
        std::uint8_t s[4], w[4];
    };
    GLuint pool_vb = 0, pool_ib = 0, whole_vb = 0, map_vb = 0, skin_vb = 0, skin_ib = 0, scene_prog = 0, ib6 = 0;
    Prog skin;
    GLint skin_bones = -1, skin_mask = -1, at_slot = -1, at_weight = -1;
    std::vector<ObjFrame> seen;
    std::vector<std::vector<ObjDraw>> draws;
    PoolSeen() { frames = 8; }
    static Mat4 world(int f) { return move(0.05f * static_cast<float>(f), 0.02f, -0.4f); }
    static constexpr size_t kPiece1 = 24 * sizeof(Vtx), kPiece2 = 32 * sizeof(Vtx);  // pool_vb's pieces (bytes)
    // the layer's counts, taken each frame (its 900 frames' line zeroes them: `resets` such frames in the run, whose
    // counts are gone)
    long kept = 0, sub = 0, map = 0, whole = 0, unknown = 0, reads = 0;
    int resets = 0;
    void keep() {
#ifdef TVR_OBJ_BYTES
        kept += g_obj_kept_part, sub += g_obj_left_sub, map += g_obj_left_map, whole += g_obj_left_all;
        unknown += g_obj_left_unknown, reads += g_obj_idx_reads;
        g_obj_kept_part = g_obj_left_sub = g_obj_left_map = g_obj_left_all = g_obj_left_unknown = g_obj_idx_reads = 0;
        if (g_frame % 900 == 1) resets++;
#endif
        const ObjFrame o = object_frame();
        seen.push_back(o);
        draws.emplace_back(o.draws, o.draws + (o.valid ? o.count : 0));
    }
    void init(Game& g) override {
        scene_prog = g.scene.name;
        std::vector<Vtx> v = cells(0, 6, 1);
        const std::vector<Vtx> v1 = cells(6, 2, 2), v2 = cells(8, 2, 3);
        v.insert(v.end(), v1.begin(), v1.end());
        v.insert(v.end(), v2.begin(), v2.end());
        pool_vb = g.vertices(v);
        std::vector<std::uint16_t> idx = quad_indices(6);
        const auto i1 = quad_indices(2, 6), i2 = quad_indices(2, 8);
        idx.insert(idx.end(), i1.begin(), i1.end());
        idx.insert(idx.end(), i2.begin(), i2.end());
        pool_ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, idx.data(), idx.size() * 2);
        const auto q = quad_indices(2);
        ib6 = g.buffer(GL_ELEMENT_ARRAY_BUFFER, q.data(), q.size() * 2);
        whole_vb = g.vertices(cells(10, 2, 4));
        map_vb = g.vertices(cells(12, 2, 5));
        skin = g.program(Game::head() + "attribute vec3 position; attribute vec4 SkinIndices; attribute vec4 SkinWeights;\n"
                                        "uniform mat4 ViewProjection; uniform mat4 BoneMatrices[54]; uniform vec4 WeightMask;\n"
                                        "void main() { vec4 w = SkinWeights * WeightMask; vec3 p = vec3(0.0);\n"
                                        "  for (int i = 0; i < 4; i++) p += w[i] * (BoneMatrices[int(SkinIndices[i])] * vec4(position, 1.0)).xyz;\n"
                                        "  gl_Position = ViewProjection * vec4(p, 1.0); v_uv = vec2(0.0); v_col = vec4(1.0); }\n",
                         Game::head() + "uniform vec4 Tint;\nvoid main() { gl_FragColor = v_col * Tint; }\n");
        skin_bones = g.gl.glGetUniformLocation(skin.name, "BoneMatrices");
        skin_mask = g.gl.glGetUniformLocation(skin.name, "WeightMask");
        at_slot = ::glGetAttribLocation(skin.name, "SkinIndices");
        at_weight = ::glGetAttribLocation(skin.name, "SkinWeights");
        const SkinVtx sv[8] = {{{-0.1f, -0.1f, 0}, {0, 1, 0, 0}, {128, 127, 0, 0}}, {{0.1f, -0.1f, 0}, {1, 0, 0, 0}, {255, 0, 0, 0}},
                               {{0.1f, 0.1f, 0}, {2, 0, 0, 0}, {255, 0, 0, 0}},     {{-0.1f, 0.1f, 0}, {53, 0, 0, 0}, {255, 0, 0, 0}},
                               {{-0.2f, -0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}},   {{0.2f, -0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}},
                               {{0.2f, 0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}},     {{-0.2f, 0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}}};
        skin_vb = g.buffer(GL_ARRAY_BUFFER, sv, sizeof sv);
        // its indices: the buffer made empty, filled by a map (what it holds unknown to the layer: read back once)
        const std::uint16_t si[6] = {0, 1, 2, 0, 2, 3};
        skin_ib = g.buffer(GL_ELEMENT_ARRAY_BUFFER, nullptr, sizeof si);
        if (void* p = g.gl.glMapBufferOES(GL_ELEMENT_ARRAY_BUFFER, kWriteOnly)) std::memcpy(p, si, sizeof si);
        g.gl.glUnmapBufferOES(GL_ELEMENT_ARRAY_BUFFER);
    }
    void between(Game& g) override {
        if (g.frame > 0) keep();
    }
    void piece2(Game& g, int f) {  // the game's pool: piece 2 of its vertices and indices written
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, pool_vb);
        const std::vector<Vtx> v2 = cells(8, 2, 3 + f % 4);
        g.gl.glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(kPiece2), static_cast<GLsizeiptr>(v2.size() * sizeof(Vtx)), v2.data());
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pool_ib);
        const auto i2 = quad_indices(2, 8);
        g.gl.glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 96, static_cast<GLsizeiptr>(i2.size() * 2), i2.data());
    }
    void frame(Game& g) override {
        g.begin_scene();
        piece2(g, g.frame);
        const auto pool = [&](size_t first_byte, int count, const Mat4& w) {
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, pool_vb);
            g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pool_ib);
            g.layout(nullptr);
            g.matrix(g.scene.world, w);
            g.triangles(count, first_byte);
        };
        pool(0, 36, world(g.frame));                     // A: piece 0, kept
        pool(96, 12, move(0.1f, 0.3f, -0.5f));           // B: piece 2, written this frame: not
        pool(72, 12, move(-0.1f, -0.3f, -0.5f));         // C: piece 1
        if (g.frame % 3 == 0) {                          // ... written right after its draw on every 3rd frame
            const std::vector<Vtx> v1 = cells(6, 2, 2 + g.frame % 5);
            g.gl.glBindBuffer(GL_ARRAY_BUFFER, pool_vb);
            g.gl.glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(kPiece1), static_cast<GLsizeiptr>(v1.size() * sizeof(Vtx)), v1.data());
        }
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, whole_vb);    // D: given whole each frame: not
        g.rewrite(cells(10, 2, 4 + g.frame % 3));
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib6);
        g.layout(nullptr);
        g.matrix(g.scene.world, move(-0.2f, 0, -0.3f));
        g.triangles(12);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, map_vb);      // E: mapped each frame: not
        if (auto* p = static_cast<Vtx*>(g.gl.glMapBufferOES(GL_ARRAY_BUFFER, kWriteOnly))) {
            const std::vector<Vtx> v = cells(12, 2, 5 + g.frame % 3);
            std::memcpy(p, v.data(), v.size() * sizeof(Vtx));
        }
        g.gl.glUnmapBufferOES(GL_ARRAY_BUFFER);
        g.layout(nullptr);
        g.matrix(g.scene.world, move(0.2f, 0, -0.3f));
        g.triangles(12);
        // the person: its pool's other piece (vertices 4..7) written each frame, then drawn from vertices 0..3
        g.use(skin);
        g.camera_matrix(skin);
        g.gl.glUniform4f(skin.tint, 1, 1, 1, 1);
        g.gl.glUniform4f(skin_mask, 1.0f, 1.0f, 1.0f, 1.0f);
        float pal[54 * 16];
        ObjectsSeen::palette(g.frame, pal);
        g.gl.glUniformMatrix4fv(skin_bones, 54, GL_FALSE, pal);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, skin_vb);
        const SkinVtx other[4] = {{{-0.2f - 0.01f * static_cast<float>(g.frame), -0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}},
                                  {{0.2f, -0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}},
                                  {{0.2f, 0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}},
                                  {{-0.2f, 0.2f, 0}, {3, 0, 0, 0}, {255, 0, 0, 0}}};
        g.gl.glBufferSubData(GL_ARRAY_BUFFER, 4 * sizeof(SkinVtx), sizeof other, other);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, skin_ib);
        g.gl.glEnableVertexAttribArray(static_cast<GLuint>(at_slot));
        g.gl.glEnableVertexAttribArray(static_cast<GLuint>(at_weight));
        g.gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SkinVtx), at_byte(0));
        g.gl.glVertexAttribPointer(static_cast<GLuint>(at_slot), 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(SkinVtx), at_byte(12));
        g.gl.glVertexAttribPointer(static_cast<GLuint>(at_weight), 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SkinVtx), at_byte(16));
        g.gl.glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, at_byte(0));
        g.gl.glDisableVertexAttribArray(static_cast<GLuint>(at_slot));
        g.gl.glDisableVertexAttribArray(static_cast<GLuint>(at_weight));
        g.use(g.scene);
        piece2(g, g.frame + 1);  // after the draws: piece 2 again (A's own bytes untouched)
        g.end_scene();
    }
};

bool pool_check(bool at_once, std::string& error, std::string& told) {
    struct Borrow : Case {
        PoolSeen* s;
        explicit Borrow(PoolSeen* p) : s(p) { frames = p->frames; }
        void init(Game& g) override { s->init(g); }
        void between(Game& g) override { s->between(g); }
        void frame(Game& g) override { s->frame(g); }
    };
    auto run = std::make_unique<PoolSeen>();
    PoolSeen& s = *run;
    const Entry e{"objects_pool", nullptr, false, nullptr, kAllowed};
    const Mat4 corr[2] = {eye_matrix(0), eye_matrix(1)};
#ifdef TVR_OBJ_BYTES
    g_obj_kept_part = g_obj_left_sub = g_obj_left_map = g_obj_left_all = g_obj_left_unknown = g_obj_idx_reads = 0;
#endif
    set_warp_objects(true);
    const bool mv = g_mv_on;
    g_mv_on = g_mv_known = at_once;
    Shots shots;
    const bool ok = run_layer(e, std::make_unique<Borrow>(&s), corr, shots, error);
    g_mv_on = mv;
    g_mv_known = false;
    s.keep();
    set_warp_objects(false);
    if (!ok) {
        if (error.empty()) error = "the frames did not run";
        return false;
    }
    char t[400];
    int checked = 0;
    for (size_t f = 3; f < s.seen.size(); f++) {
        const ObjFrame& o = s.seen[f];
        const std::vector<ObjDraw>& d = s.draws[f];
        const bool c_kept = f % 3 == 2;
        const size_t want = c_kept ? 3 : 2;
        if (!o.valid || d.size() != want) {
            std::snprintf(t, sizeof t, "frame %zu: %s, %zu draws kept (want %zu: the pool's piece 0%s and the person; "
                          "1.0.0 kept none of them: their buffers written this frame in other pieces)", f,
                          o.valid ? "valid" : "not valid", d.size(), want, c_kept ? ", piece 1" : "");
            return error = t, false;
        }
        const ObjDraw& a = d[0];
        const Mat4 w = PoolSeen::world(static_cast<int>(f));
        if (a.skinned || a.program != s.scene_prog || a.count != 36 || a.index_offset != 0 || a.index_buffer != s.pool_ib ||
            a.pos.buffer != s.pool_vb || std::memcmp(a.world, w.m, sizeof w.m) != 0) {
            std::snprintf(t, sizeof t, "frame %zu: the first kept is not the pool's piece 0 as drawn (count %d at %llu)", f,
                          a.count, static_cast<unsigned long long>(a.index_offset));
            return error = t, false;
        }
        if (c_kept && (d[1].count != 12 || d[1].index_offset != 72 || d[1].pos.buffer != s.pool_vb)) {
            return error = "piece 1 (unwritten for two frames) not kept as drawn", false;
        }
        const ObjDraw& p = d.back();
        if (!p.skinned || p.pos.buffer != s.skin_vb || p.index_buffer != s.skin_ib || p.count != 6 || p.bones != 54) {
            std::snprintf(t, sizeof t, "frame %zu: the person from the skinned pool not kept as drawn", f);
            return error = t, false;
        }
        if (o.written < 3) {
            std::snprintf(t, sizeof t, "frame %zu: %d counted as written (piece 2, the whole buffer, the mapped one: 3 at least)", f,
                          o.written);
            return error = t, false;
        }
        checked++;
    }
#ifdef TVR_OBJ_BYTES
    const long n = checked - s.resets;  // (frames whose counts the layer's 900 frames' line zeroed: not counted)
    if (s.kept < n * 2 || s.sub < n || s.map < n || s.whole < n || s.unknown != 0 || s.reads > 1 ||
        (s.resets == 0 && s.reads != 1)) {
        std::snprintf(t, sizeof t, "the counts: kept %ld, by sub-data %ld, by a map %ld, whole %ld, unknown %ld, read back %ld "
                      "(%d frames zeroed by the layer's line)", s.kept, s.sub, s.map, s.whole, s.unknown, s.reads, s.resets);
        return error = t, false;
    }
#endif
    std::snprintf(t, sizeof t, "%d frames: from pools written piece by piece the draws whose own bytes are untouched kept "
                  "(piece 0, the person; piece 1 two frames after its write), the written piece, a whole and a mapped "
                  "buffer left out; the indices given by a map read back once", checked);
    told = t;
    return checked >= 4;
}
#endif

int test_main(int argc, char** argv) {
    bool d3d11 = false, list = false, early = false;
    int seeds = 12;
    std::vector<std::string> only;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--list") list = true;
        else if (a == "--early") early = true, only.push_back("(only the early draws)");  // (a part of the whole: tools/test_gl_stereo.py)
        else if (a == "--say") g_say = true;
        else if (a == "--no-multiview") g_mv_on = false;  // (0.6.9: every case in 0.6.8's two passes)
        else if (a == "--gl" && i + 1 < argc) d3d11 = std::string(argv[++i]) == "d3d11";
        else if (a == "--out" && i + 1 < argc) g_out = argv[++i];
        else if (a == "--seeds" && i + 1 < argc) seeds = std::atoi(argv[++i]);
        else only.push_back(a);
    }
    if (!open_display(d3d11)) {
        std::printf("gl_stereo_test: ANGLE gives no display (EGL 0x%x)\n", eglGetError());
        return 2;
    }
    {
        Run run;
        if (!run.open()) {
            std::printf("gl_stereo_test: ANGLE gives no GLES 3.1 context (EGL 0x%x)\n", eglGetError());
            return 2;
        }
        std::printf("on %s, %s\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                    reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
        // 0.6.9 (multiview R2): whether the GL here offers both eyes in one submission (what the PC can prove of it)
        {
            GLint n = 0, views = 0;
            glGetIntegerv(GL_NUM_EXTENSIONS, &n);
            bool mv = false, mv2 = false, msrtt = false;
            for (GLint i = 0; i < n; i++) {
                const char* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
                const std::string s = e != nullptr ? e : "";
                mv = mv || s == "GL_OVR_multiview";
                mv2 = mv2 || s == "GL_OVR_multiview2";
                msrtt = msrtt || s == "GL_OVR_multiview_multisampled_render_to_texture";
            }
            if (mv) glGetIntegerv(0x9631 /* GL_MAX_VIEWS_OVR */, &views);
            while (glGetError() != GL_NO_ERROR) {}
            std::printf("  (multiview here: GL_OVR_multiview %s, GL_OVR_multiview2 %s, its multisampled render to texture %s, "
                        "%d views at most)\n", mv ? "yes" : "no", mv2 ? "yes" : "no", msrtt ? "yes" : "no", views);
        }
        install(LoadedLib{});
    }
    int run = 0, bad = 0;
    const auto one = [&](const Entry& e, const std::string& name, const std::function<std::unique_ptr<Case>()>& make) {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || name.find(o) != std::string::npos;
        if (!wanted) return;
        if (list) {
            std::printf("%s\n", name.c_str());
            return;
        }
        run++;
        if (!run_case(e, name, make)) bad++;
    };
    for (const Entry& e : cases()) one(e, e.name, e.make);
    for (int s = 1; s <= seeds; s++) {
        const Entry e{"random", nullptr, s % 4 == 0, nullptr, kAllowed};
        one(e, "random_" + std::to_string(s), [s] { return std::make_unique<Random>(static_cast<std::uint32_t>(s)); });
    }
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("hold_eyes").find(o) != std::string::npos;
        if (wanted && list) std::printf("hold_eyes\n");
        if (wanted && !list) {
            run++;
            std::string error;
            if (hold_check(error)) {
                std::printf("ok    hold_eyes\n");
            } else {
                bad++;
                std::printf("FAIL  hold_eyes: %s\n", error.c_str());
            }
        }
    }
    // 1.0.0 (shad74): the sun's shadows' edges at the eyes, against the ideal shadow (sun_edges): the default (2) has at
    // most two fifths of the game's own dots on the wrong side of the edge, Smooth (1) less than the game's, the game's own
    // (0) the same; smooth ones have no hard step left
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("sun_shadow_edges").find(o) != std::string::npos;
        if (wanted && list) std::printf("sun_shadow_edges\n");
        if (wanted && !list) {
            run++;
            SunEdges q[4];
            bool ok = true;
            for (int k = 0; k < 4; k++) {
                q[k] = sun_edges(k);
                ok = ok && q[k].error.empty() && q[k].dots > 2000 && q[k].own > 1000;
            }
            ok = ok && std::abs(q[0].layer - q[0].own) <= kAllowed && q[1].layer * 10 <= q[1].own * 7 && q[2].layer * 5 <= q[2].own * 2 &&
                 q[3].layer * 5 <= q[3].own && q[2].steps * 20 <= q[2].own_steps;
            if (!ok) bad++;
            std::printf("%s  sun_shadow_edges (%d dots of shadow; on the wrong side of the ideal one's edge: the game's own way %d; the "
                        "layer's: the game's own %d, Smooth %d, Sharp and smooth %d, Finest %d; hard steps: the game's own way %d; the "
                        "layer's %d, %d, %d, %d)%s%s\n", ok ? "ok  " : "FAIL", q[0].dots, q[0].own, q[0].layer, q[1].layer, q[2].layer,
                        q[3].layer, q[0].own_steps, q[0].steps, q[1].steps, q[2].steps, q[3].steps, q[0].error.empty() ? "" : ": ",
                        q[0].error.c_str());
            std::fflush(stdout);
        }
    }
    // 0.6.9 (multiview R3, option eye_frustum): each eye's own frustum draws exactly its columns of the one frustum's
    // picture; the god rays' centre must follow it (the same case with the layer not told: far off)
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("eye_frustum_same_picture").find(o) != std::string::npos;
        if (wanted && list) std::printf("eye_frustum_same_picture\n");
        if (wanted && !list) {
            run++;
            std::string error;
            int worst = 0;
            const int on = crop_off_dots(false), off = crop_off_dots(true);
            Run r;
            const bool same = r.open() && crop_same_check(error, worst);
            if (same && on >= 0 && on <= kAllowed && off > 4 * kAllowed) {
                std::printf("ok    eye_frustum_same_picture (each eye's own frustum: its columns of the one frustum's picture, "
                            "at most %d dots at edges apart; the god rays' centre mapped for each eye: %d dots off the truth "
                            "at most, %d if the layer is not told)\n", worst, on, off);
            } else {
                bad++;
                std::printf("FAIL  eye_frustum_same_picture: %s; god rays' centre: %d dots off with the map, %d without (want "
                            "<= %d and > %d)\n", same ? "the picture the same" : error.c_str(), on, off, kAllowed, 4 * kAllowed);
            }
            std::fflush(stdout);
        }
    }
    // 0.6.9 (multiview R2 groundwork): a program's multiview twin (gl/mv_twin.h) draws both eyes in one submission, each
    // layer exactly that eye's picture
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("multiview_twin_both_eyes").find(o) != std::string::npos;
        if (wanted && list) std::printf("multiview_twin_both_eyes\n");
        if (wanted && !list) {
            run++;
            std::string error;
            int worst = 0, apart = 0;
            bool skipped = false;
            Run r;
            const bool ok = r.open() && mv_twin_draw_check(error, worst, apart, skipped);
            if (ok && skipped) {
                std::printf("ok    multiview_twin_both_eyes (skipped: no GL_OVR_multiview2 on this GL)\n");
            } else if (ok) {
                std::printf("ok    multiview_twin_both_eyes (a game-like program's GLSL ES 3.00 twin, both eyes in one draw into "
                            "a 2-layer target: each layer %d dots at most off that eye drawn alone; the eyes %d dots apart)\n",
                            worst, apart);
            } else {
                bad++;
                std::printf("FAIL  multiview_twin_both_eyes: %s\n", error.c_str());
            }
            std::fflush(stdout);
        }
    }
    // 1.0.1 (item 59 B): the smooth cuts and each eye's own reflections (gl/twin_look.h)
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("twin_look_edges_fade_reflections").find(o) != std::string::npos;
        if (wanted && list) std::printf("twin_look_edges_fade_reflections\n");
        if (wanted && !list) {
            run++;
            std::string text;
            Run r;
            const bool ok = r.open() && twin_look_check(text) && veil_check(text) && comic_check(text);
            if (!ok) bad++;
            std::printf("%s  twin_look_edges_fade_reflections (%s)\n", ok ? "ok  " : "FAIL", text.c_str());
            std::fflush(stdout);
        }
    }
    // 0.6.9 (multiview R2, option multiview): the layer's scene drawn once for both eyes, each eye's picture the one drawn
    // alone; its fallbacks (0.6.8's two passes) and the option live; broken on purpose, the check must fail
    {
        const auto busy = []() -> std::unique_ptr<Case> { return std::make_unique<MvKept>(false, false, false); };
        const auto busy_rb = []() -> std::unique_ptr<Case> { return std::make_unique<MvKept>(true, false, false); };
        const auto cleared = []() -> std::unique_ptr<Case> { return std::make_unique<MvKept>(true, false, true); };
        const auto elsewhere = []() -> std::unique_ptr<Case> { return std::make_unique<MvKept>(false, true, true); };
        const auto chip_ds = []() -> std::unique_ptr<Case> { return std::make_unique<MvChipScene>(GL_DEPTH24_STENCIL8); };
        const auto chip_d = []() -> std::unique_ptr<Case> { return std::make_unique<MvChipScene>(GL_DEPTH_COMPONENT24); };
        const auto once_long = []() -> std::unique_ptr<Case> { return std::make_unique<MvChipOnce>(90); };
        // (0.6.10 collide67: the depth cases long enough for the first check in play to be answered: the copies of a way
        // not yet shown right are withheld from the readers)
        const auto once_30 = []() -> std::unique_ptr<Case> { return std::make_unique<MvChipOnce>(30); };
        const auto chip_ds_30 = []() -> std::unique_ptr<Case> {
            auto c = std::make_unique<MvChipScene>(GL_DEPTH24_STENCIL8);
            c->frames = 30;
            return c;
        };
        const auto mirror = []() -> std::unique_ptr<Case> { return std::make_unique<MvMirror>(); };
        const std::vector<MvCheck> checks = {
            {"multiview_kept_pictures", busy, "", 0, false, "s11111111111", "two layers", false,
             "a scene cleared whole, in two calls, in part, its depth alone or not at all: each eye goes on from its own"},
            {"multiview_kept_pictures_renderbuffer", busy_rb, "", 0, false, "s11111111111", "two layers", false,
             "the same, its depth a renderbuffer"},
            {"multiview_drawn_elsewhere", elsewhere, "", 0, false, "s11s111s211s", "drawn into elsewhere", false,
             "its own picture drawn into through another framebuffer, then the scene again: handed back, then on in two passes"},
            {"multiview_mirror", mirror, "", 0, false, "sssss", "reads a picture drawn for each eye", false,
             "the scene wears a picture each eye drew for itself: the draws from there in two passes"},
            {"multiview_mirror_changed_before_it", [] { return std::make_unique<MvMirrorChanged>(); }, "", 0, false, "ssssssssssss",
             "reads a picture drawn for each eye", false, "the same, its uniforms changed right before that draw: what was kept is sent first"},
            {"multiview_on_the_chip", chip_ds, "", 0, false, "ssss", "", true,
             "the chip's way end to end (one sample here): the game's resolve blit, its copies and passes from each eye's layer"},
#ifdef TVR_TWIN_LOOK
            {"multiview_smooth_cuts_and_eye_places", [] { return std::make_unique<LookScene>(false); }, "", 0, false, "s1", "", true,
             "1.0.1 the proof sees a driver without the mask; the option live; each eye's place in the twin"},
            {"multiview_smooth_cuts_never_with_one_sample", [] { return std::make_unique<LookScene>(false, true); }, "", 0, false, "s1", "two layers", false,
             "the same with layers of one sample a dot: the game's own cuts, whatever the driver can"},
            {"multiview_smooth_cuts_quest_his_fades_digits", [] { return std::make_unique<LookScene>(true); }, "", 0, false, "s1", "second colour",
             true, "the same on the Quest's way: his body's digits only where its fade leaves a dot whole", false, kDepthLost, false, 0,
             16 * 16 + kAllowed, false, true},
#endif
            {"multiview_mixed_programs_and_passes", [] { return std::make_unique<MvMixed>(true); }, "", 0, false, "s11111111111", "", true,
             "1.0.1 programs, uniforms, masks and passes elsewhere by turns: what the layer keeps from the driver is there when needed"},
            {"multiview_mixed_quest_the_depth_copied", [] { return std::make_unique<MvMixed>(false); }, "", 0, false, "s11111111111",
             "second colour", true, "the same on the Quest's way: the depth's digits under every mask and blending", false, kDepthLost,
             false, 0, 16 * 16 + kAllowed, false, true},
            {"multiview_on_the_chip_depth24", chip_d, "", 0, false, "ssss", "", true, "the same, a depth without stencil"},
            {"multiview_the_depth_copied", cleared, "", 0, false, "s11111111111", "two layers", false,
             "the layer's depth copies for the hands' touch and the motion, from each eye's own layer"},
            {"multiview_on_the_chip_the_depth_copied", chip_ds_30, "", 0, false, "ssss", "", true, "the same on the chip's way"},
            // 0.6.10: a driver whose on-chip depth is not what its texture gives (the Quest's): the layer must see it by itself
            {"multiview_chip_depth_in_its_samples_the_depth_copied", once_30, "", 0, false, "s11111111", "read from its samples", true,
             "the depth comes out of its samples alone: read there, the colour on the chip as before", false, kDepthInSamples, true},
            {"multiview_chip_depth_lost_the_depth_copied", once_30, "", 0, false, "s11111111", "exact (", true,
             "the depth comes out of no read: the exact way", false, kDepthLost, true},
            // 0.6.11 (p68): no depth read out of the chip and no multisampled arrays (the Quest's): the depth carried as a
            // second colour (its mark in play: 16 x 16 dots of depth, as the kept way's)
            {"multiview_chip_depth_lost_no_exact_the_depth_copied", once_30, "", 0, false, "s11111111", "second colour", true,
             "no depth read out of the chip, no multisampled arrays: its depth carried as a second colour", false, kDepthLost,
             false, 0, 16 * 16 + kAllowed},
            {"multiview_quest_chip_way_first_the_depth_copied", once_30, "", 0, false, "s11111111", "second colour", true,
             "1.0.1 the Quest's chip: the way that holds there first, no other tried", false, kDepthLost, false, 0,
             16 * 16 + kAllowed, false, true},
            {"multiview_chip_depth_lost_no_exact_reentered", chip_d, "", 0, false, "ssss", "second colour", true,
             "the same, the scene drawn into again after its resolve: the rest of each frame on each layer's own depth", false,
             kDepthLost, false},
            {"multiview_chip_depth_lost_no_exact_held", [] { return std::make_unique<MvChipHeld>(); }, "", 0, false,
             "ss1ss1ss1ss1", "second colour", true,
             "the same, the scene begun without a whole clear (as the frame before left it): two passes from there", false,
             kDepthLost, false},
            {"multiview_chip_depth_lost_in_play_the_depth_copied", once_long, "", 0, false, "s11111111", "exact (", true,
             "the driver's proof holds, the scene's own depth is lost: seen in play, the next way", false, kDepthLostInPlay, true, 60},
            {"multiview_chip_depth_lost_reentered", chip_d, "", 0, false, "ssss", "exact (", true,
             "the scene drawn into again after its resolve, its depth lost on the chip", false, kDepthLost, true},
            {"multiview_chip_depth_kept_the_depth_copied", once_long, "", 0, false, "s11111111", "stored)", true,
             "a driver that stores it: on the chip as before, the marks in play (16 x 16 dots of depth) never drop it", false,
             kDepthStored, true, 0, 16 * 16 + kAllowed},
            // 0.6.10 (rev67): the readers never refused the layers' depth for good: a game whose colour and depth are
            // resolved by two blits is never marked (the marks come before a whole resolve): after 90 frames refused with no
            // check answered, its depth is said not checkable in play and given unchecked (the j67 layer: refused for ever)
            {"multiview_chip_resolved_apart_the_depth_copied", [] { return std::make_unique<MvChipOnce>(130, true); }, "", 0,
             false, "s11111111", "stored)", true,
             "its colour and depth resolved by two blits: no mark can be made: given unchecked after 90 frames, said so",
             false, kDepthStored, true, 0, kAllowed, true},
            // (0.6.9 joined: the selfie's vr_keep, his mask's lenses and their frames left out at the eyes, in the twins too)
            {"multiview_his_masks_lenses", [] { return std::make_unique<Lenses>(); }, "", 0, false, "s11", "two layers", false,
             "the reflective material, its defaults written by the engine"},
            {"multiview_his_masks_lenses_hidden", [] { return std::make_unique<LensesHidden>(); }, "", 0, false, "s11",
             "two layers", false, "first person: the pieces round his head left out of both eyes"},
            {"multiview_his_masks_lens_frames_hidden", [] { return std::make_unique<LensRims>(); }, "", 0, false, "s11",
             "two layers", false, "first person: the lenses' frames left out of both eyes"},
            {"multiview_body_parts", [] { return std::make_unique<MarkedFade>(); }, "", 0, false, "s11", "two layers",
             false, "body parts hidden in both eyes"},
            {"multiview_arm_rings", [] { return std::make_unique<MarkedRing>(); }, "", 0, false, "s11", "two layers",
             false, "body parts hidden in both eyes"},
            {"multiview_body_parts_hands_only", [] { return std::make_unique<MarkedHands>(); }, "", 0, false, "s11",
             "two layers", false, "1.0.0 hands only: a tenth of the trunk's skin hidden in both eyes"},
            {"multiview_his_body_near_fade", [] { return std::make_unique<NearFade>(); }, "", 0, false, "s11", "two layers",
             false, "first person (0.6.10): his body faded near each eye by its own place, one ordered dither"},
#ifndef TVR_NO_SELFIE_LIVE
            {"multiview_the_engine_writes_vr_keep", [] { return std::make_unique<LensesKeepWritten>(); }, "", 0, false, "s11",
             "two layers", false, "vr_keep written by the engine: no eye loses a piece"},
#endif
            {"multiview_sun_shadow", [] { return std::make_unique<SunShadow>(); }, "", 0, false, "s11111111111", "two layers", false,
             "1.0.0 the sun's shadows, their quality changed in play: both eyes the plain way's"},
            {"multiview_live_switch", cleared, "111000001111", 0, false, "s11222222111", "two layers", false,
             "the option turned off and on between frames"},
            {"multiview_twins_ahead", cleared, "", 0, false, "111111111111", "two layers", false,
             "the programs' twins made in a menu's frame: the 3D at once from its first frame", true},
            {"multiview_option_off", cleared, "0", 0, false, "222222222222", "off", false, "0.6.8's way"},
            {"multiview_no_twin", mirror, "", 3, false, "sssss", "no twin", false, "no program's twin compiles: two passes"},
            {"multiview_twin_draw_fails", mirror, "", 4, false, "ss", "failed its first draw", false,
             "a twin's first draw makes a GL error: drawn again, two passes from there"},
            {"multiview_twin_sync_fails", mirror, "", 8, false, "ss", "first draw (setup", false,
             "invalid eye uniform refuses the twin before drawing either eye"},
            {"multiview_no_way", mirror, "", 5, false, "22222", "the test says so", false, "the driver's proofs fail: 0.6.8's way"},
            {"multiview_not_offered", mirror, "", 6, false, "22222", "not offered", false, "no GL_OVR_multiview2: 0.6.8's way"},
            {"multiview_broken_layer", busy, "", 1, true, "", "", false, "broken on purpose (the right eye given the left's layer): it is seen"},
            {"multiview_broken_matrices", busy, "", 2, true, "", "", false, "broken on purpose (the twins without the eyes' matrices): it is seen"},
            {"multiview_broken_mirror", mirror, "", 7, true, "", "", false, "broken on purpose (the mirror not known each eye's): it is seen"},
        };
        bool offered = false;
        for (const MvCheck& m : checks) {
            bool wanted = only.empty();
            for (const std::string& o : only) wanted = wanted || std::string(m.name).find(o) != std::string::npos;
            if (!wanted) continue;
            if (list) {
                std::printf("%s\n", m.name);
                continue;
            }
            if (!offered) {
                Run r;
                g_mv.offered = 0;
                offered = r.open() && mv_offered();
            }
            run++;
            std::string text;
            bool ok = offered ? mv_check(m, text) : true;
#ifdef TVR_TWIN_LOOK
            if (ok && offered && std::string(m.name).rfind("multiview_smooth_cuts", 0) == 0) {  // 1.0.1
                const bool quest = std::string(m.name).find("quest") != std::string::npos;
                ok = LookScene::s_said.empty() && LookScene::s_seen >= 8 && (!quest || LookScene::s_digits[1] >= 20);
                text += "; " + (LookScene::s_said.empty() ? std::to_string(LookScene::s_seen) + " frames' twins right" : LookScene::s_said);
                if (quest) text += ", " + std::to_string(LookScene::s_digits[1]) + " draws' digits written as they should be";
                g_mv.cuts_want = true;
                set_eye_places(nullptr);
            }
#endif
            if (!ok) bad++;
            std::printf("%s  %s (%s%s%s)\n", ok ? "ok  " : "FAIL", m.name, m.what, offered ? ": " : "", offered ? text.c_str() : ": "
                        "skipped, no GL_OVR_multiview2 on this GL");
            if (!ok && !g_layer_warnings.empty()) std::printf("%.1200s", g_layer_warnings.c_str());
            std::fflush(stdout);
        }
    }
    // 0.6.10 (collide67): the hands' touch end to end (TouchWall): his palm at a wall gets "touching" and is held at it,
    // in every way the layer's fallbacks can end on, and lets go when the wall steps back (this frame's depth)
    {
        const std::vector<TouchCheck> touches = {
            {"touch_wall_multiview_on_the_chip", true, true, kDepthStored, true, 2, "ON THE CHIP",
             "the defaults: both eyes at once, the anti-aliasing on the chip, SpaceWarp's both eyes' depth"},
            {"touch_wall_multiview_on_the_chip_the_touch_alone", true, true, kDepthStored, true, 1, "ON THE CHIP",
             "the same, SpaceWarp off (the left eye's depth alone)"},
            {"touch_wall_multiview_depth_in_its_samples", true, true, kDepthInSamples, true, 2, "read from its samples",
             "a driver whose depth is in its samples alone (the Quest's, render64 believes)"},
            {"touch_wall_multiview_depth_lost_exact", true, true, kDepthLost, true, 2, "exact (",
             "a driver whose depth on the chip comes out of no read: the exact way"},
            {"touch_wall_multiview_depth_lost_no_exact", true, true, kDepthLost, false, 2, "second colour",
             "no native depth: the hand still touches the wall"},
            {"touch_wall_multiview_depth_lost_in_play", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the driver's proof holds, its depth lost in play: seen there, the next way (its copies withheld till then)"},
            // 0.6.11 (p68): the same with the marks' depths begun at each of their six: an old depth left in a copy that
            // equals one mark's is never taken for this frame's (0.6.10: from one offset, 26 frames of it handed on)
            {"touch_wall_multiview_depth_lost_in_play_marks_0", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the same, its marks from the first depth", 0},
            {"touch_wall_multiview_depth_lost_in_play_marks_1", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the same, from the second", 1},
            {"touch_wall_multiview_depth_lost_in_play_marks_2", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the same, from the third", 2},
            {"touch_wall_multiview_depth_lost_in_play_marks_3", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the same, from the fourth", 3},
            {"touch_wall_multiview_depth_lost_in_play_marks_4", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the same, from the fifth", 4},
            {"touch_wall_multiview_depth_lost_in_play_marks_5", true, true, kDepthLostInPlay, true, 2, "exact (",
             "the same, from the sixth", 5},
            {"touch_wall_multiview_off", false, false, kDepthStored, false, 2, "",
             "Draw both eyes at once Off: the anti-aliasing on the chip, two passes"},
        };
        bool offered = false, asked = false;
        for (const TouchCheck& c : touches) {
            bool wanted = only.empty();
            for (const std::string& o : only) wanted = wanted || std::string(c.name).find(o) != std::string::npos;
            if (!wanted) continue;
            if (list) {
                std::printf("%s\n", c.name);
                continue;
            }
            if (!asked) {
                Run r;
                g_mv.offered = 0;
                offered = r.open() && mv_offered();
                asked = true;
            }
            run++;
            std::string text;
            const bool skip = c.multiview && !offered;
            const bool ok = skip ? true : touch_check(c, text);
            if (!ok) bad++;
            std::printf("%s  %s (%s: %s)\n", ok ? "ok  " : "FAIL", c.name, c.what,
                        skip ? "skipped, no GL_OVR_multiview2 on this GL" : text.c_str());
            if (!ok && !g_layer_warnings.empty()) std::printf("%.1200s", g_layer_warnings.c_str());
            std::fflush(stdout);
        }
    }
    // 0.6.10 (feel64, the frame rate): a draw drawn for both eyes at once is left out of the right eye's replay, so its
    // client arrays and indices (22 batches a frame in the game's memory here) are not copied for it (0.6.9: all copied,
    // never read); both eyes' pictures still the ones drawn alone, every frame at once
    {
        const char* name = "multiview_client_arrays_not_copied_for_the_replay";
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string(name).find(o) != std::string::npos;
        if (wanted && list) std::printf("%s\n", name);
        if (wanted && !list) {
            Run r;
            g_mv.offered = 0;
            const bool offered = r.open() && mv_offered();
            run++;
            std::string text;
            bool ok = true;
            if (offered) {
                const MvCheck m{name, []() -> std::unique_ptr<Case> { return std::make_unique<MvKept>(true, false, true); }, "",
                                0, false, "111111111111", "two layers", false, "", true};
                ok = mv_check(m, text);
                char t[200];
                std::snprintf(t, sizeof t, "; the replay's client copies %ld, left out %ld", g_mv_client[0], g_mv_client[1]);
                text += t;
                if (ok && (g_mv_client[0] != 0 || g_mv_client[1] <= 0)) ok = false, text += " (copies made for draws at once)";
            }
            if (!ok) bad++;
            std::printf("%s  %s (%s)\n", ok ? "ok  " : "FAIL", name, offered ? text.c_str() : "skipped, no GL_OVR_multiview2 on this GL");
            std::fflush(stdout);
        }
    }
    // 0.6.8 the selfie lens's own frame: his mask's lenses where his head is drawn (set_head_follow)
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("lenses_follow_his_head").find(o) != std::string::npos;
        if (wanted && list) std::printf("lenses_follow_his_head\n");
        if (wanted && !list) {
            run++;
            std::string error, told;
            if (follow_check(error, told)) {
                std::printf("ok    lenses_follow_his_head (%s; every other frame, both eyes, the same to the dot as with it "
                            "off)\n", told.c_str());
            } else {
                bad++;
                std::printf("FAIL  lenses_follow_his_head: %s\n", error.c_str());
            }
            std::fflush(stdout);
        }
    }
#ifdef TVR_WARP_OBJECTS
    // 0.6.9 (warp_objects): the draws of cars and people kept for SpaceWarp, as drawn; off: none. (joined: in two passes, and
    // with both eyes at once)
    for (const bool at_once : {false, true}) {
        const std::string name = at_once ? "multiview_objects_kept_for_the_motion" : "objects_kept_for_the_motion";
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || name.find(o) != std::string::npos;
        if (wanted && list) std::printf("%s\n", name.c_str());
        if (wanted && !list) {
            run++;
            std::string error, told;
            if (objects_check(at_once, error, told)) {
                std::printf("ok    %s (%s)\n", name.c_str(), told.c_str());
            } else {
                bad++;
                std::printf("FAIL  %s: %s\n", name.c_str(), error.c_str());
            }
            std::fflush(stdout);
        }
    }
    // 1.0.1 (item 19): draws from pools written piece by piece kept by the bytes they read (in two passes, at once)
    for (const bool at_once : {false, true}) {
        const std::string name = at_once ? "multiview_pool_draws_kept_by_their_bytes" : "pool_draws_kept_by_their_bytes";
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || name.find(o) != std::string::npos;
        if (wanted && list) std::printf("%s\n", name.c_str());
        if (wanted && !list) {
            run++;
            std::string error, told;
            if (pool_check(at_once, error, told)) {
                std::printf("ok    %s (%s)\n", name.c_str(), told.c_str());
            } else {
                bad++;
                std::printf("FAIL  %s: %s\n", name.c_str(), error.c_str());
            }
            std::fflush(stdout);
        }
    }
#endif
    // 0.6.9 (selfie_live) the selfie lens drawn live: his draws once more into its own picture after the eyes'
    {
        bool wanted = only.empty();
        for (const std::string& o : only) wanted = wanted || std::string("selfie_lens_live").find(o) != std::string::npos;
        if (wanted && list) std::printf("selfie_lens_live\n");
        if (wanted && !list) {
            run++;
            std::string error, told;
            if (selfie_check(error, told)) {
                std::printf("ok    selfie_lens_live (%s; every frame, both eyes, the same to the dot as with it off)\n",
                            told.c_str());
            } else {
                bad++;
                std::printf("FAIL  selfie_lens_live: %s\n", error.c_str());
            }
            std::fflush(stdout);
        }
    }
    // 0.6.11 (v68) each suit's lenses, skinned by the game in its own memory, in the selfie's picture
    {
        const std::pair<int, const char*> suits[] = {{756, "his_own"},  {366, "bigtime"},   {204, "endofearth"},
                                                     {402, "future"},   {438, "iron"},      {672, "scarlet"},
                                                     {1362, "superior"}, {798, "symbiote"}, {1392, "ultimate"}};
        const char* ways[] = {"the game's memory", "its indices in a buffer", "buffers"};
        unsigned eyes = 2166136261u;
        int done = 0;
        for (size_t i = 0; i < std::size(suits); i++) {
            for (int way = 0; way < 3; way++) {
                if (way > 0 && i > 0) continue;  // (how the vertices come is the same for every suit)
                const std::string name = std::string("selfie_lenses_") + suits[i].second + (way > 0 ? std::to_string(way) : "");
                bool wanted = only.empty();
                for (const std::string& o : only) wanted = wanted || name.find(o) != std::string::npos;
                if (!wanted) continue;
                if (list) {
                    std::printf("%s\n", name.c_str());
                    continue;
                }
                run++, done++;
                std::string error, told;
                const bool ok = selfie_suit_check(suits[i].first, way, error, told, eyes);
                if (!ok) bad++;
                std::printf("%s  %s (%d indices, %s): %s\n", ok ? "ok  " : "FAIL", name.c_str(), suits[i].first, ways[way],
                            (ok ? told : error).c_str());
                std::fflush(stdout);
            }
        }
        if (done > 0) std::printf("      the eyes' pictures of these %d: %08x (the same on every layer)\n", done, eyes);
    }
    // 0.6.11 (v68) the white triangle: first person, his lenses left out of the eyes whole, never a piece past the ball
    {
        const std::pair<int, const char*> suits[] = {{756, "his_own"},  {366, "bigtime"},   {204, "endofearth"},
                                                     {402, "future"},   {438, "iron"},      {672, "scarlet"},
                                                     {1362, "superior"}, {798, "symbiote"}, {1392, "ultimate"}};
        const char* ways[] = {"the game's memory", "its indices in a buffer", "buffers"};
        const char* variants[] = {"", "_head_a_frame_before", "_third_person"};
        for (size_t i = 0; i < std::size(suits); i++) {
            for (int way = 0; way < 3; way++) {
                for (int variant = 0; variant < 3; variant++) {
                    if ((way > 0 || variant > 0) && i > 0) continue;  // (the same for every suit)
                    const std::string name = std::string("lens_whole_") + suits[i].second + (way > 0 ? std::to_string(way) : "") +
                                             variants[variant];
                    bool wanted = only.empty();
                    for (const std::string& o : only) wanted = wanted || name.find(o) != std::string::npos;
                    if (!wanted) continue;
                    if (list) {
                        std::printf("%s\n", name.c_str());
                        continue;
                    }
                    run++;
                    std::string error, told;
                    const bool ok = lens_whole_check(suits[i].first, way, variant, error, told);
                    if (!ok) bad++;
                    std::printf("%s  %s (%d indices, %s): %s\n", ok ? "ok  " : "FAIL", name.c_str(), suits[i].first, ways[way],
                                (ok ? told : error).c_str());
                    std::fflush(stdout);
                }
            }
        }
    }
    // 0.6.7 the Resolution changed between frames (res41; res42: the kept pictures, the depth copies, a frame drawn nothing
    // in, a held one, 50 changes, one refused in a frame)
    struct Live {
        const char* prefix;
        bool (*check)(const std::string&, std::string&);
        std::vector<const char*> which;
        const char* told;
    };
    const Live lives[] = {
        {"resolution_changed_", &resize_check,
         {"passes_reshaped", "states_reshaped", "shadow_map_reshaped", "static_buffers_reshaped",
          "game_frustum_eyes_tasm2_reshaped", "the_depth_copied_for_each_eye", "scene_msaa_on_the_chip_reshaped"},
         "100%, 150%, 200%, 100% again between frames: both eyes the plain picture each frame, the targets the new size "
         "holding their last pictures just after each change, the depth copies the new size's, no GL object left"},
        {"resolution_held_", &live_hold_check,
         {"passes_reshaped", "game_frustum_eyes_tasm2_reshaped", "the_depth_copied_for_each_eye"},
         "a frame drawn nothing in after 150%, a held frame (the selfie lens) after 200%: each eye its last picture at the "
         "new size, never black; the frames drawn after: the plain picture"},
        {"resolution_50_changes_", &live_leak_check,
         {"passes_reshaped", "the_depth_copied_for_each_eye", "scene_msaa_on_the_chip_reshaped"},
         "50 changes up and down (60% to 200%), a frame after each: both eyes drawn at the new size, back at 100% the plain "
         "picture, as many GL objects alive as before"},
        {"resolution_refused_in_a_frame_", &live_refused_check, {"states_reshaped"},
         "a change asked for inside a frame: refused, the pictures unchanged"},
    };
    for (const Live& l : lives) {
        for (const char* which : l.which) {
            const std::string name = std::string(l.prefix) + which;
            bool wanted = only.empty();
            for (const std::string& o : only) wanted = wanted || name.find(o) != std::string::npos;
            if (wanted && list) std::printf("%s\n", name.c_str());
            if (wanted && !list) {
                run++;
                std::string error;
                if (l.check(which, error)) {
                    std::printf("ok    %s (%s)\n", name.c_str(), l.told);
                } else {
                    bad++;
                    std::printf("FAIL  %s: %s\n", name.c_str(), error.c_str());
                }
                std::fflush(stdout);
            }
        }
    }
    if (list) return 0;
    {
        float l0 = 0, r0 = 0, l1 = 0, r1 = 0;
        const bool gl_ok = disparity_right<false>(l0, r0), tasm_ok = disparity_right<true>(l1, r1);
        run++;
        if (gl_ok && tasm_ok) {
            std::printf("ok    the_eyes_not_swapped (a point 1.5 ahead: x %+.3f in the left eye, %+.3f in the right; TASM2's "
                        "camera %+.3f, %+.3f)\n", l0, r0, l1, r1);
        } else {
            bad++;
            std::printf("FAIL  the_eyes_not_swapped: a near point is not further right in the left eye's picture\n");
        }
    }
#ifndef TVR_NO_EARLY
    if (only.empty() || early) {
        // the plan another every frame, the game's camera made as planned: the port's way, the plan always, last frame's
        const int now = early_off(0, false, false), plan = early_off(1, false, false), before = early_off(2, false, false);
        run++;
        bool good = now >= 0 && now <= kAllowed && plan >= 0 && plan <= kAllowed && before > 10 * kAllowed;
        bad += good ? 0 : 1;
        std::printf("%s  early_draws_before: draws before the frame's camera is seen: %d dots of %d elsewhere by the planned "
                    "camera (%d by the plan always), %d by last frame's (0.6.5's way)\n", good ? "ok  " : "FAIL", now, kW * kH,
                    plan, before);
        // the game makes its camera its own way, whatever the plan (as while the hook holds it)
        const int kept = early_off(0, true, false), kept_plan = early_off(1, true, false);
        run++;
        good = kept >= 0 && kept <= kAllowed && kept_plan > 10 * kAllowed;
        bad += good ? 0 : 1;
        std::printf("%s  early_draws_game_camera: the game's camera not as planned: %d dots elsewhere by the port (last "
                    "frame's camera), %d by the plan always\n", good ? "ok  " : "FAIL", kept, kept_plan);
        // the plan the same every frame: the port's pictures ARE last frame's camera's, dot for dot
        Shots a, b;
        const int still = early_off(0, false, true, &a), still_before = early_off(2, false, true, &b);
        int apart = a.eye[0].size() == b.eye[0].size() && a.eye[0].size() > 1 ? 0 : -1;
        for (int k = 0; k < 2 && apart >= 0; k++) {
            for (size_t f = 0; f < a.eye[k].size() && f < b.eye[k].size(); f++) apart += differ(a.eye[k][f], b.eye[k][f], 0);
        }
        std::string why;
        const bool pure = early_lens_holds(why);
        run++;
        good = still >= 0 && still <= kAllowed && still_before == still && apart == 0 && pure;
        bad += good ? 0 : 1;
        std::printf("%s  early_draws_still: the plan unchanged: %d dots elsewhere, %d dots apart from 0.6.5's pictures; "
                    "EarlyLens frame by frame: %s\n", good ? "ok  " : "FAIL", still, apart, pure ? "holds" : why.c_str());
    }
#endif
    std::printf("gl_stereo_test: %d cases, %d FAILED (dots at edges that differ where all is well: at most %d)\n", run, bad,
                g_most_allowed);
    std::printf("gl_stereo_test: 0.6.6 the eyes' areas asked for (0.6.5's shares): %ld driver calls the same as without them, "
                "%ld of them scissored (the game's own); the eyes' drawn dots (dots_begin, a %d x %d grid): %d pictures, "
                "%d to %d drawn, the layer's count and the truth's at most %d apart\n", g_driver_compared, g_driver_scissored,
                kDotGrid, kDotGrid, g_dot_checks, g_dot_least, g_dot_most, g_dot_off);
    std::printf("gl_stereo_test: 0.6.9 multiview (both eyes at once), the layer's runs: %ld 3D frames drawn at once whole, %ld "
                "begun at once and ended in two passes, %ld in two passes; %ld draws drawn once for both eyes, %ld in two "
                "passes; the last run: %s\n", g_mv_seen[0], g_mv_seen[1], g_mv_seen[2], g_mv_seen[3], g_mv_seen[4],
                g_mv_last.c_str());
    std::printf("gl_stereo_test: 1.0.1 the small draws asked for in every one of those frames (the white triangle's list): %ld "
                "frames, %ld draws read, %ld small ones found\n", g_small_asked, g_small_read, g_small_found);
    return bad == 0 && run > 0 ? 0 : 1;
}

}  // namespace
}  // namespace tvr::glx

int main(int argc, char** argv) { return tvr::glx::test_main(argc, argv); }
