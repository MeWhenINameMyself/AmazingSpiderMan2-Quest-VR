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
#include "vr/overlay.h"
#if __has_include("vr/people_blood.h")
#include "vr/people_blood.h"
#endif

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

// 1.0.1 (item 59 B): the fight's prompts (combat_marks.h) in the motion: where the overlay's picture of each eye shows a line of
// them, the motion image has their own step and depth; hidden behind a wall as there; every other dot as without them.
#ifdef TVR_WARP_MARKS
Overlay g_ov;
OverlayFrame g_of[2];
template <int F>
void marks_into_motion(int w, int h, int e) {
    const Pose eye{Vec3{kEyeX[e], 0, 0}, quest::Quat{0, 0, 0, 1}};
    g_ov.draw_marks_motion(g_of[F], w, h, eye, kFov, e);
}
OverlayFrame prompt(int kind, Vec3 at, float size) {
    OverlayFrame f;
    const WarpDepthRows r = rows();
    f.depth.valid = true;
    f.depth.p22 = r.p22, f.depth.p23 = r.p23, f.depth.p32 = r.p32, f.depth.p33 = r.p33;
    f.depth.forward = r.forward, f.depth.scale = r.scale;
    f.eye_depth[0] = g_scene_depth[0], f.eye_depth[1] = g_scene_depth[1];
    f.marks[0].kind = kind, f.marks[0].at = at, f.marks[0].size = size, f.marks[0].way = Vec3{0, -1, 0};
    f.marks[0].rgb = 0xffffff;
    f.mark_count = 1;
    return f;
}
void prompt_case(const char* what, const Result& base, int kind, Vec3 then, Vec3 now, bool same) {
    const float size = 0.15f, wall = 0.20f + 0.35f + 0.02f * 0.20f;
    g_of[0] = prompt(kind, then, size), g_of[1] = prompt(kind, now, size);
    // the eyes' pictures of this frame's prompt, on black
    std::vector<unsigned char> seen[2];
    for (int e = 0; e < 2; e++) {
        GLuint tex = 0, fb = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kW, kH);
        glGenFramebuffers(1, &fb);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindSampler(0, 0);
        const Pose eye{Vec3{kEyeX[e], 0, 0}, quest::Quat{0, 0, 0, 1}};
        g_ov.draw_eye(g_of[1], tex, kW, kH, eye, kFov, e);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        seen[e].resize(kW * kH * 4);
        glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, seen[e].data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fb);
        glDeleteTextures(1, &tex);
    }
    check(g_ov.draws_marks(), "the prompts' motion program is built");
    WarpWebs w1 = webs_of(WebStrand{}), w2 = w1;
    w1.marks = marks_into_motion<0>, w2.marks = marks_into_motion<1>;
    long a = 0, b = 0;
    g_ov.marks_motion(a, b);
    const Result got = run(&w1, &w2);
    g_ov.marks_motion(a, b);
    check(got.st == base.st, "the prompts leave the GL state as the pass does");
    check(same ? a == 2 && b == 2 : a == 0 && b == 4, "counted: moved on in both eyes, or new", a * 10 + b);
    const float ahead = -now.z, mark_depth = 1.0f - depth_of(ahead);
    float want[3] = {0, 0, 0};
    if (same) {
        want[0] = (now.x - then.x) / ahead, want[1] = (now.y - then.y) / ahead;
    }
    int lit = 0, missed = 0, mine = 0, far_off = 0, hidden = 0;
    for (int e = 0; e < 2; e++) {
        const float cx = ((now.x - kEyeX[e]) / ahead * 0.5f + 0.5f) * kW, cy = (now.y / ahead * 0.5f + 0.5f) * kH;
        const float half = size / ahead * 0.5f * kW;
        for (int i = 0; i < kW * kH; i++) {
            const float* g = &got.im.motion[e][i * 4];
            double m = 0;
            for (int k = 0; k < 3; k++) m = std::max(m, double(std::fabs(g[k] - want[k])));
            const bool as_mark = m < 2e-3 && g[3] == 0.0f && std::fabs(got.im.depth[e][i] - mark_depth) < 2e-5;
            const bool as_base = std::memcmp(g, &base.im.motion[e][i * 4], 4 * sizeof(float)) == 0 &&
                                 got.im.depth[e][i] == base.im.depth[e][i];
            const int x = i % kW, y = i / kW;
            const bool in = std::fabs(x + 0.5f - cx) < half + 1 && std::fabs(y + 0.5f - cy) < half + 1;
            const int dx = std::min(kDW - 1, static_cast<int>((x + 0.5f) / kW * kDW));
            const bool walled = scene_metres((dx + 0.5f) / kDW, 0) < 0.25f && ahead > wall;
            if (in && walled) hidden++;
            if (!as_base) {
                if (as_mark && in && !walled) mine++;
                else far_off++;
            }
            if (seen[e][i * 4 + 1] > 150) {
                lit++;
                missed += as_mark ? 0 : 1;
            }
        }
    }
    std::printf("%s: %d dots of its lines in the eyes' pictures, %d of them without its own movement; %d dots given it, %d "
                "others changed, %d behind the near wall\n", what, lit, missed, mine, far_off, hidden);
    check(lit > 60, "the prompt shows in the eyes", lit);
    check(missed == 0, "every dot of its lines moves with it", missed);
    check(far_off == 0, "nothing else changed", far_off);
    check(mine < 5 * lit, "its lines, not its whole square", mine);
    check(hidden > 20, "part of it lies behind the near wall", hidden);
}
// 1.0.1 (item 73): a bite's splash (people_blood.h): solid dark red dots in both eyes, all 40 of them, hidden by what stands before them.
#if __has_include("vr/people_blood.h")
void splash() {
    blood::Splashes s;
    double now = 5;
    s.add(Vec3{0.05f, 0, 0}, Vec3{0.7f, 0.2f, 0.6f}, 1.0f, Vec3{0, 0, 0}, now);
    s.add(Vec3{0.05f, 0, 0}, Vec3{-0.7f, 0.2f, 0.6f}, 1.0f, Vec3{0, 0, 0}, now);
    s.add(Vec3{0.05f, 0, 0}, Vec3{0.1f, 0.2f, 0.9f}, 1.0f, Vec3{0, 0, 0}, now);  // (the most drops there can be)
    for (int i = 0; i < 6; i++) now += 1 / 72.0, s.step(1 / 72.0f, now);
    OverlayFrame f = prompt(kMarkArrow, Vec3{0, 0, -0.45f}, 0.1f);
    f.mark_count = 0;

    s.each(now, [&](const Vec3& at, const Vec3& v, const blood::Drop& d, float solid) {
        CombatMark& m = f.blood[f.blood_count++];  // (the world's z up to the room's y up, half a metre ahead)
        m.kind = d.kind, m.at = Vec3{at.x, at.z, -0.45f - at.y}, m.way = Vec3{v.x, v.z, -v.y} * 0.01f;
        m.size = d.size, m.alpha = solid, m.pulse = d.seed, m.rgb = blood::kRim, m.line = blood::kInside;
    });
    // (item 99: a batch holds 32 now and 40 drops are the most there can be, people_blood.h kMost = kBloodMarksMax: two batches, the last one not full)
    static_assert(blood::kMost == kBloodMarksMax && kBloodMarksMax > kCombatMarksMax && kBloodMarksMax % kCombatMarksMax != 0);
    check(f.blood_count == s.count() && f.blood_count == kBloodMarksMax, "as many drops as there can be, more than one batch of marks", f.blood_count);
    const int all = f.blood_count;
    int red[4][2] = {}, other = 0, behind = 0;
    for (int pass = 0; pass < 4; pass++) {  // whole; the first batch alone; none; no depth of the game's known
        f.blood_count = pass == 1 ? kCombatMarksMax : pass == 2 ? 0 : all;
        f.depth.valid = pass != 3;
        if (pass == 3) f.eye_depth[0] = f.eye_depth[1] = 0;
        for (int e = 0; e < 2; e++) {
            GLuint tex = 0, fb = 0;
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kW, kH);
            glGenFramebuffers(1, &fb);
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
            glClearColor(0.5f, 0.6f, 0.5f, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            glBindSampler(0, 0);
            g_ov.draw_eye(f, tex, kW, kH, Pose{Vec3{kEyeX[e], 0, 0}, quest::Quat{0, 0, 0, 1}}, kFov, e);
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            std::vector<unsigned char> px(kW * kH * 4);
            glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            if (const char* out = std::getenv("SPLASH_OUT"); out != nullptr && pass != 2) {
                std::FILE* p = std::fopen((std::string(out) + "/splash" + std::to_string(pass) + std::to_string(e) + ".ppm").c_str(), "wb");
                if (p != nullptr) {
                    std::fprintf(p, "P6 %d %d 255\n", kW, kH);
                    for (int y = kH - 1; y >= 0; y--) for (int x = 0; x < kW; x++) std::fwrite(&px[static_cast<size_t>(y * kW + x) * 4], 1, 3, p);
                    std::fclose(p);
                }
            }
            for (int i = 0; i < kW * kH; i++) {
                const unsigned char* c = &px[static_cast<size_t>(i) * 4];
                const bool still = std::abs(c[0] - 128) < 3 && std::abs(c[1] - 153) < 3 && std::abs(c[2] - 128) < 3;
                const bool is = c[0] > 60 && c[1] < 40 && c[2] < 48;
                const int dx = std::min(kDW - 1, static_cast<int>((i % kW + 0.5f) / kW * kDW));
                if (is) red[pass][e]++;
                else if (!still && pass == 2) other++;
                if (is && pass == 0 && scene_metres((dx + 0.5f) / kDW, 0) < 0.25f) behind++;
            }
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &fb);
            glDeleteTextures(1, &tex);
        }
    }
    std::printf("a splash: %d drops, dots %d %d; the first batch %d %d; none %d %d; without the game's depth %d %d; %d before the near wall\n", all, red[0][0],
                red[0][1], red[1][0], red[1][1], red[2][0], red[2][1], red[3][0], red[3][1], behind);
    for (int e = 0; e < 2; e++) {
        check(red[0][e] > 60, "the splash shows in each eye", red[0][e]);
        check(red[0][e] > red[1][e], "... every batch of it", red[1][e]);
        check(red[2][e] == 0 && other == 0, "none: the eye's picture untouched", other);
        check(red[3][e] >= red[0][e], "... and without the game's depth it is all there", red[3][e]);
    }
    check(behind == 0, "nothing of it before what stands nearer", behind);
}
#else
void splash() {}
#endif
void prompts(const Result& base) {
    splash();
    const Vec3 now{0.08f, 0.02f, -0.6f};
    prompt_case("an arrow moved on", base, kMarkArrow, now - Vec3{0.03f, 0.015f, 0}, now, true);
    prompt_case("a strike circle moved on", base, kMarkCircle, now - Vec3{0.03f, 0.015f, 0}, now, true);
    prompt_case("a counter cue moved on", base, kMarkCue, now + Vec3{0.03f, 0, 0}, now, true);
    prompt_case("a new one (the last 0.7 m off)", base, kMarkArrow, now + Vec3{-0.7f, 0, 0}, now, false);
}
#else
void prompts(const Result&) { check(false, "the fight's prompts have no movement of their own in the made frames"); }
#endif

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
    prompts(base);
    std::printf(g_bad == 0 ? "ALL PASS\n" : "%d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
