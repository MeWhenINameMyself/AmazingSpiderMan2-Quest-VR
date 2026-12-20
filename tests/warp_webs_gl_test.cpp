// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.8 his webs in SpaceWarp's motion, on a real GLES 3 driver (ANGLE, as tests/gl_stereo_test.cpp): vr/space_warp.cpp
// (all of it, included here) draws both eyes' motion images and depths from two frames of a still world seen by a camera
// that moved, with and without the port's strands. Each dot the strand covers and the scene does not hide by the overlay's
// rule (nearer by more than 3 cm + 1%) carries the strand's own motion and depth; every other dot of both images, and their
// depth, is the same bit for bit as without the strands; strands off (or a cut, or no web at all) leave both images and the
// GL state exactly as without; a new shot is still in the room; no last eye, no motion; the GL state after the pass is the
// same with the webs as without. Run by tools/test_warp_webs.py.
#include <cstdint>  // (EGL asks for intptr_t)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

#include "vr/space_warp.cpp"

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
}  // namespace tvr

using namespace tvr;
using quest::Pose;
using quest::Vec3;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (!ok) {
        g_bad++;
        if (g_bad < 40) std::printf("FAIL: %s (%g)\n", what, v);
    }
}

constexpr int kW = 128, kH = 128;    // the headset's motion images
constexpr int kDW = 96, kDH = 80;    // the scene's depth copies (another size: read by their 0..1 places)
constexpr float kNear = 0.08f, kFar = 3000.0f, kScale = 100.0f;
constexpr float kWebAt = 0.30f;      // the strand: level, 0.3 m ahead, 40 cm long, in front of both eyes
const float kFov[4] = {-0.78539816f, 0.78539816f, 0.78539816f, -0.78539816f};  // 90 degrees: tangents -1..1
const float kEyeX[2] = {0.0f, 0.064f};

float depth_of(float metres) { return kFar * (metres - kNear) / (metres * (kFar - kNear)); }  // the game's window depth

// The scene each eye's depth copy holds (by the dot's place 0..1 across and up): far (50 m) but for a wall at 0.2 m (the
// strand behind it by 10 cm: hidden) and one at 0.29 m (1 cm nearer: within 3 cm + 1%: the strand shows)
float scene_metres(float u, float v) {
    (void)v;
    if (u > 0.60f && u < 0.75f) return 0.20f;
    if (u > 0.25f && u < 0.35f) return 0.29f;
    return 50.0f;
}

struct FakeHeadset : quest::Headset {
    GLuint motion[2] = {}, depth[2] = {};
    quest::SpaceWarpFrame told;
    int tellings = 0;
    bool start(const quest::XrSettings&, std::string&) override { return true; }
    bool begin_frame(quest::FrameInfo&) override { return true; }
    void target_size(quest::Target, int& w, int& h) const override { w = kW, h = kH; }
    unsigned acquire(quest::Target) override { return 0; }
    void finish_frame(bool, bool, const quest::PanelLayer&) override {}
    void haptic(quest::Hand, float, float, float) override {}
    void show_notice(const char*) override {}
    void show_pointer(const quest::PointerLayers&) override {}
    bool wants_exit() const override { return false; }
    void stop() override {}
    bool makes_frames() const override { return true; }
    bool motion_target(int eye, quest::MotionTarget& out) override {
        out = {motion[eye], depth[eye], kW, kH};
        return true;
    }
    void space_warp(const quest::SpaceWarpFrame& w) override {
        told = w;
        tellings++;
    }
};

Mat4 perspective() {
    Mat4 p;
    std::memset(p.m, 0, sizeof p.m);
    const float n = kNear * kScale, f = kFar * kScale;
    p.at(0, 0) = 1.0f;
    p.at(1, 1) = 1.0f;
    p.at(2, 2) = -(f + n) / (f - n);
    p.at(2, 3) = -2.0f * f * n / (f - n);
    p.at(3, 2) = -1.0f;
    return p;
}
Mat4 translate(float x, float y, float z) {
    Mat4 m = Mat4::identity();
    m.at(0, 3) = x, m.at(1, 3) = y, m.at(2, 3) = z;
    return m;
}
// a frame's view: the camera (game units) moved by `dx` units; each eye 6.4 cm (6.4 units) apart
WarpView view(long frame, float dx, long anchor) {
    WarpView v;
    v.valid = true;
    v.frame = frame;
    v.kind = 1;
    v.anchor = anchor;
    v.world_to_base = translate(-dx, 0, 0);
    for (int e = 0; e < 2; e++) v.base_to_clip[e] = perspective() * translate(-kEyeX[e] * kScale, 0, 0);
    v.scale = kScale;
    v.near_m = kNear;
    v.far_m = kFar;
    return v;
}
WarpDepthRows rows() {
    const Mat4 p = perspective();
    WarpDepthRows r;
    r.valid = true;
    r.p22 = p.at(2, 2), r.p23 = p.at(2, 3), r.p32 = p.at(3, 2), r.p33 = p.at(3, 3);
    r.forward = -1.0f;
    r.scale = kScale;
    return r;
}
WebStrand strand(float dx, float dy) {
    WebStrand s;
    s.on = true;
    s.from = Vec3{-0.2f + dx, dy, -kWebAt};
    s.to = Vec3{0.2f + dx, dy, -kWebAt};
    return s;
}
WarpWebs webs_of(const WebStrand& left_hand) {
    WarpWebs w;
    w.valid = true;
    w.drawn = true;
    w.web[0] = left_hand;
    for (int e = 0; e < 2; e++) {
        w.eye[e] = Pose{Vec3{kEyeX[e], 0, 0}, quest::Quat{0, 0, 0, 1}};
        std::memcpy(w.fov[e], kFov, sizeof kFov);
    }
    w.depth = rows();
    return w;
}

EGLDisplay g_dpy = EGL_NO_DISPLAY;
EGLConfig g_cfg = nullptr;
bool open_gl() {
    constexpr EGLint kPlatform = 0x3202, kType = 0x3203, kVulkan = 0x3450, kDevice = 0x3209, kSwift = 0x3487;
    const auto get_more = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYPROC>(eglGetProcAddress("eglGetPlatformDisplay"));
    static const char* const more[] = {"exposeNonConformantExtensionsAndVersions", "exposeES32ForTesting", nullptr};
    constexpr EGLAttrib kFeatures = 0x3466;
    const EGLAttrib swift[] = {kType, kVulkan, kDevice, kSwift, kFeatures, reinterpret_cast<EGLAttrib>(more), EGL_NONE};
    if (get_more == nullptr) return false;
    g_dpy = get_more(static_cast<EGLenum>(kPlatform), nullptr, swift);
    EGLint major = 0, minor = 0;
    if (g_dpy == EGL_NO_DISPLAY || !eglInitialize(g_dpy, &major, &minor)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    if (eglChooseConfig(g_dpy, want, &g_cfg, 1, &n) != EGL_TRUE || n < 1) return false;
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLSurface surface = eglCreatePbufferSurface(g_dpy, g_cfg, pb);
    EGLContext ctx = EGL_NO_CONTEXT;
    for (const int m : {2, 1, 0}) {
        const EGLint attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, m, EGL_NONE};
        ctx = eglCreateContext(g_dpy, g_cfg, EGL_NO_CONTEXT, attr);
        if (ctx != EGL_NO_CONTEXT) break;
    }
    return ctx != EGL_NO_CONTEXT && eglMakeCurrent(g_dpy, surface, surface, ctx) == EGL_TRUE;
}

GLuint g_scene_depth[2] = {};
GLuint g_app_buffer = 0, g_app_vao = 0;
FakeHeadset g_head;
SpaceWarp g_warp;  // (one for every run, its last frame forgotten before each: the GL state after it comparable)

void make_targets() {
    for (int e = 0; e < 2; e++) {
        glGenTextures(1, &g_head.motion[e]);
        glBindTexture(GL_TEXTURE_2D, g_head.motion[e]);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, kW, kH);
        glGenTextures(1, &g_head.depth[e]);
        glBindTexture(GL_TEXTURE_2D, g_head.depth[e]);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH24_STENCIL8, kW, kH);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        // the scene's depth copy: as gl_layer's, a depth texture
        std::vector<float> d(kDW * kDH);
        for (int y = 0; y < kDH; y++) {
            for (int x = 0; x < kDW; x++) d[y * kDW + x] = depth_of(scene_metres((x + 0.5f) / kDW, (y + 0.5f) / kDH));
        }
        glGenTextures(1, &g_scene_depth[e]);
        glBindTexture(GL_TEXTURE_2D, g_scene_depth[e]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, kDW, kDH, 0, GL_DEPTH_COMPONENT, GL_FLOAT, d.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenBuffers(1, &g_app_buffer);
    glGenVertexArrays(1, &g_app_vao);
}

// Both eyes' motion (RGBA, floats) and depth (as sampled), read back
struct Images {
    std::vector<float> motion[2], depth[2];
};
GLuint g_read_prog = 0, g_read_fbo = 0, g_read_tex = 0, g_read_vao = 0;
void read_depth(GLuint tex, std::vector<float>& out) {
    if (g_read_prog == 0) {
        g_read_prog = link_program(kVs, R"(#version 300 es
precision highp float;
uniform highp sampler2D u_t;
layout(location = 0) out vec4 o;
void main() { o = vec4(texelFetch(u_t, ivec2(gl_FragCoord.xy), 0).r, 0.0, 0.0, 1.0); }
)");
        glGenFramebuffers(1, &g_read_fbo);
        glGenTextures(1, &g_read_tex);
        glBindTexture(GL_TEXTURE_2D, g_read_tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, kW, kH);
        glGenVertexArrays(1, &g_read_vao);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_read_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_read_tex, 0);
    glViewport(0, 0, kW, kH);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(g_read_prog);
    glBindVertexArray(g_read_vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBindSampler(0, 0);
    glUniform1i(glGetUniformLocation(g_read_prog, "u_t"), 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    std::vector<float> rgba(kW * kH * 4);
    glReadPixels(0, 0, kW, kH, GL_RGBA, GL_FLOAT, rgba.data());
    out.resize(kW * kH);
    for (int i = 0; i < kW * kH; i++) out[i] = rgba[i * 4];
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
Images read_images() {
    Images im;
    for (int e = 0; e < 2; e++) {
        GLuint fb = 0;
        glGenFramebuffers(1, &fb);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_head.motion[e], 0);
        im.motion[e].resize(kW * kH * 4);
        glReadPixels(0, 0, kW, kH, GL_RGBA, GL_FLOAT, im.motion[e].data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fb);
        read_depth(g_head.depth[e], im.depth[e]);
    }
    return im;
}

// The GL state the port's drawing after the pass meets
struct State {
    GLint v[14] = {};
    bool operator==(const State& o) const { return std::memcmp(v, o.v, sizeof v) == 0; }
};
State state() {
    State s;
    glGetIntegerv(GL_CURRENT_PROGRAM, &s.v[0]);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.v[1]);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.v[2]);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s.v[3]);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.v[4]);
    glGetIntegerv(GL_SAMPLER_BINDING, &s.v[5]);
    s.v[6] = glIsEnabled(GL_DEPTH_TEST);
    glGetIntegerv(GL_DEPTH_FUNC, &s.v[7]);
    glGetIntegerv(GL_DEPTH_WRITEMASK, &s.v[8]);
    s.v[9] = glIsEnabled(GL_BLEND);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s.v[10]);
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    s.v[11] = vp[2] * 10000 + vp[3];
    s.v[12] = glIsEnabled(GL_CULL_FACE);
    s.v[13] = glIsEnabled(GL_SCISSOR_TEST);
    return s;
}

// Two frames through a fresh SpaceWarp: the camera moved 3 cm; `w1`, `w2` each frame's webs (null: none); `anchor2` the
// second frame's recentre (another: a cut). The images after the second, and the state then.
struct Result {
    Images im;
    State st;
    bool skip = false;
    long web_frames = 0, moved = 0, still = 0;
};
Result run(const WarpWebs* w1, const WarpWebs* w2, long anchor2 = 0) {
    // the images cleared to a value nothing draws, so a dot the pass left alone shows
    for (int e = 0; e < 2; e++) {
        GLuint fb = 0;
        glGenFramebuffers(1, &fb);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_head.motion[e], 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, g_head.depth[e], 0);
        glViewport(0, 0, kW, kH);
        glClearColor(9, 9, 9, 9);
        glClearDepthf(0.123f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fb);
    }
    SpaceWarp& warp = g_warp;
    warp.none();
    {
        long a = 0, b = 0;
        warp.web_frames(a, b);
    }
    const unsigned depth[2] = {g_scene_depth[0], g_scene_depth[1]};
    // the app's own bindings before (the pass must leave the array buffer as it found it)
    glBindVertexArray(g_app_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_app_buffer);
    warp.frame(g_head, view(10, 0.0f, 0), WarpBody{}, depth, true, w1);
    glBindVertexArray(g_app_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_app_buffer);
    warp.frame(g_head, view(11, 3.0f, anchor2), WarpBody{}, depth, true, w2);
    Result r;
    r.st = state();
    r.skip = g_head.told.skip;
    r.web_frames = warp.web_frames(r.moved, r.still);
    r.im = read_images();
    return r;
}

// Which dots of eye `e`'s image the strand (its corners) covers: 1 inside, 0 out, -1 too near an edge to say
std::vector<int> covered(const WarpWebCorner* c, int n) {
    std::vector<int> cov(kW * kH, 0);
    for (int y = 0; y < kH; y++) {
        for (int x = 0; x < kW; x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            int best = 0;
            for (int k = 0; k + 2 < n; k++) {
                float vx[3], vy[3];
                for (int j = 0; j < 3; j++) {
                    vx[j] = (c[k + j].clip[0] / c[k + j].clip[3] * 0.5f + 0.5f) * kW;
                    vy[j] = (c[k + j].clip[1] / c[k + j].clip[3] * 0.5f + 0.5f) * kH;
                }
                const float area = (vx[1] - vx[0]) * (vy[2] - vy[0]) - (vy[1] - vy[0]) * (vx[2] - vx[0]);
                if (std::fabs(area) < 1e-6f) continue;
                bool in = true, edge = false;
                for (int j = 0; j < 3; j++) {
                    const int a = j, b = (j + 1) % 3;
                    const float ex = vx[b] - vx[a], ey = vy[b] - vy[a];
                    const float side = (ex * (py - vy[a]) - ey * (px - vx[a])) * (area > 0 ? 1.0f : -1.0f);
                    const float dist = side / std::sqrt(ex * ex + ey * ey);
                    if (dist < -0.02f) in = false;
                    else if (dist < 0.02f) edge = true;
                }
                if (in) best = edge && best != 1 ? -1 : 1;
            }
            cov[y * kW + x] = best;
        }
    }
    return cov;
}
// the overlay's rule at a dot: the scene nearer than the strand by more than 3 cm + 1%
bool hidden_at(int x, int y, float ahead) {
    const int dx = std::min(kDW - 1, static_cast<int>((x + 0.5f) / kW * kDW));
    const int dy = std::min(kDH - 1, static_cast<int>((y + 0.5f) / kH * kDH));
    const float far = scene_metres((dx + 0.5f) / kDW, (dy + 0.5f) / kDH);
    return ahead > far + 0.03f + 0.01f * far;
}
bool same_bits(const Images& a, const Images& b) {
    for (int e = 0; e < 2; e++) {
        if (std::memcmp(a.motion[e].data(), b.motion[e].data(), a.motion[e].size() * sizeof(float)) != 0) return false;
        if (std::memcmp(a.depth[e].data(), b.depth[e].data(), a.depth[e].size() * sizeof(float)) != 0) return false;
    }
    return true;
}

// The strand's dots in both eyes: each covered, not hidden: `want` motion and the strand's depth; every other dot as `base`
void compare(const char* what, const Result& base, const Result& got, const WarpWebs& w, const float want[3]) {
    int web_dots = 0, hidden_dots = 0, near_dots = 0, other_bad = 0, web_bad = 0;
    double worst_m = 0, worst_d = 0;
    const float web_depth = 1.0f - depth_of(kWebAt);
    for (int e = 0; e < 2; e++) {
        WarpWebCorner c[kWarpWebCorners];
        const int n = warp_web_corners(w.web[0], nullptr, w.eye[e], &w.eye[e], w.fov[e], kH, w.depth, c);
        check(n == kWarpWebCorners, "the strand is in front of the eye", n);
        const std::vector<int> cov = covered(c, n);
        for (int y = 0; y < kH; y++) {
            for (int x = 0; x < kW; x++) {
                const int i = y * kW + x;
                const float* g = &got.im.motion[e][i * 4];
                const float* b = &base.im.motion[e][i * 4];
                const bool as_base = std::memcmp(g, b, 4 * sizeof(float)) == 0 && got.im.depth[e][i] == base.im.depth[e][i];
                bool as_web = true;
                double m = 0;
                for (int k = 0; k < 3; k++) m = std::max(m, double(std::fabs(g[k] - want[k])));
                as_web = m < 2e-3 && g[3] == 0.0f && std::fabs(got.im.depth[e][i] - web_depth) < 2e-5;
                const int cv = cov[i];
                if (cv == 1 && hidden_at(x, y, kWebAt)) {
                    hidden_dots++;
                    other_bad += as_base ? 0 : 1;
                } else if (cv == 1) {
                    web_dots++;
                    const float u = (x + 0.5f) / kW;
                    if (u > 0.26f && u < 0.34f) near_dots++;
                    if (!as_web) {
                        web_bad++;
                        worst_m = std::max(worst_m, m);
                        worst_d = std::max(worst_d, double(std::fabs(got.im.depth[e][i] - web_depth)));
                    }
                } else if (cv == 0) {
                    other_bad += as_base ? 0 : 1;
                } else {
                    other_bad += as_base || as_web ? 0 : 1;
                }
            }
        }
    }
    std::printf("%s: %d dots of his web (%d before a wall 1 cm nearer), %d hidden behind the near wall; %d web dots wrong "
                "(motion off by %.4f, depth by %.6f), %d other dots changed\n", what, web_dots, near_dots, hidden_dots,
                web_bad, worst_m, worst_d, other_bad);
    check(web_dots > 150, "his web covers dots in both eyes", web_dots);
    check(near_dots > 4, "a wall 1 cm nearer does not hide it (the overlay's 3 cm + 1%)", near_dots);
    check(hidden_dots > 10, "a wall 10 cm nearer hides it", hidden_dots);
    check(web_bad == 0, "every dot of his web: its own motion and depth", web_bad);
    check(other_bad == 0, "every other dot: as without the webs, bit for bit", other_bad);
}

}  // namespace

int main() {
    if (!open_gl()) {
        std::printf("warp_webs_gl: no GLES 3 context here: SKIPPED, nothing tested\n");
        return 0;
    }
    make_targets();
    const WarpWebs held_then = webs_of(strand(-0.02f, -0.01f)), held_now = webs_of(strand(0.0f, 0.0f));
    WarpWebs off_then = held_then, off_now = held_now;
    off_then.web[0].on = off_now.web[0].on = false;
    // the strand's motion moved on: (2 x 2 cm, 2 x 1 cm) / (0.3 m x 2) in NDC, the same depth
    const float moved_on[3] = {0.04f / 0.6f, 0.02f / 0.6f, 0.0f};
    const float none[3] = {0.0f, 0.0f, 0.0f};

    const Result base = run(nullptr, nullptr);
    check(!base.skip, "two frames a camera's step apart: motion given");
    {
        bool drawn = true;  // the world's pass drew every dot of both eyes (nothing left at the clear's 9)
        for (int e = 0; e < 2; e++) {
            for (int i = 0; i < kW * kH; i++) drawn = drawn && base.im.motion[e][i * 4] != 9.0f && base.im.depth[e][i] != 0.123f;
        }
        check(drawn, "the world's motion fills both images");
        // and the world's motion is not the strand's (so the strand's dots tell)
        const float* m = &base.im.motion[0][(64 * kW + 64) * 4];
        check(std::fabs(m[0] - moved_on[0]) > 0.01f, "the world behind the strand moves otherwise", m[0]);
    }
    // no web at all, strands off, a cut: nothing of the pass changes (the images and the state after)
    {
        const Result off = run(&off_then, &off_now);
        check(same_bits(base.im, off.im), "strands off: both images bit for bit as with no webs");
        check(base.st == off.st, "strands off: the GL state after as with no webs");
        check(off.web_frames == 0, "strands off: no frame counted with webs", off.web_frames);
        const Result cut_base = run(nullptr, nullptr, 7);
        const Result cut = run(&held_then, &held_now, 7);
        check(cut.skip && cut_base.skip, "a recentre: a cut");
        check(same_bits(cut_base.im, cut.im), "a cut: no web drawn (the headset makes no frame from it)");
        WarpWebs no_rows = held_now;
        no_rows.depth.valid = false;
        const Result nr = run(&held_then, &no_rows);
        check(same_bits(base.im, nr.im), "no depth rows (nothing to hide them by): no web drawn");
        WarpWebs not_drawn = held_now;
        not_drawn.drawn = false;
        const Result nd = run(&held_then, &not_drawn);
        check(same_bits(base.im, nd.im), "the overlay draws no strands: none in the motion");
    }
    // the held web moved on: its own motion and depth where it shows, in both eyes; the rest as without
    {
        const Result got = run(&held_then, &held_now);
        compare("held web", base, got, held_now, moved_on);
        check(base.st == got.st, "the GL state after the pass: the same with the webs as without");
        check(got.web_frames == 1 && got.moved == 2 && got.still == 0, "counted: a frame with his web, moved on in both eyes",
              got.web_frames * 100 + got.moved * 10 + got.still);
    }
    // a new shot (last frame's off): still in the room (the eyes did not move: no motion), its own depth
    {
        const Result got = run(&off_then, &held_now);
        compare("new shot", base, got, held_now, none);
        check(got.moved == 0 && got.still == 2, "counted: a new web, still in the room in both eyes", got.still);
    }
    // no last eye (last frame gave no webs): no motion, its own depth
    {
        const Result got = run(nullptr, &held_now);
        compare("no last eye", base, got, held_now, none);
    }
    std::printf(g_bad == 0 ? "ALL PASS\n" : "%d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
