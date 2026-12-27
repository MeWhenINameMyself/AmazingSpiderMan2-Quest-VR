// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.9 cars and people in SpaceWarp's motion, on a real GLES 3 driver (ANGLE, as tests/gl_stereo_test.cpp): vr/space_warp.cpp
// (all of it, included here) draws both eyes' motion images and depths from two frames of a still world seen by a camera
// that moved, with and without the game's draws of a car driving by and a person moving (skinned: two bones, two ways),
// drawn again from their own GL buffers. Each dot the car or the person covers where the scene's depth is its own within
// 5 cm + 2% (a pole before the car hides it; a sticker 10 cm before the person does not; a hole in the car, dots the
// game's draw left out as an alpha test or the head cut does, shows the street behind: the world's motion there) carries
// its own motion (as space_warp_math.cpp warp_obj_vertex / warp_obj_motion say); every other dot, and the depth of every
// dot, is the same bit for bit as without; still things, no last frame, frames not one after the other, the option off
// and a cut leave both images exactly as without; a frame (two) the game drew nothing in between two drawn ones changes
// nothing (matched to the last drawn, as the world's motion is); the GL state after the pass is the same; upright and
// upside down scenes. Without them (0.6.8's way) the same dots carry the world's motion, off by the car's and the person's own: the
// judder this fixes (measured, said). Run by tools/test_warp_objects.py.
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
const float kEyeX[2] = {0.0f, 6.4f};  // game units
bool g_flip = false;                  // this run's scene upside down against the eye's picture

float depth_of(float metres) { return kFar * (metres - kNear) / (metres * (kFar - kNear)); }  // the game's window depth

// The world's surfaces this frame (game units): rectangles facing the camera at `d` ahead (z = -d), x0..x1, y0..y1
struct Rect {
    float x0, x1, y0, y1, d;
};
// The car now (a box's face 2 m wide, 1.6 m high, 5 m ahead), last frame 20 cm further left
constexpr float kCarX = -200.0f, kCarWas = -220.0f, kCarD = 500.0f;
const float kCarQuad[4] = {-100, 100, -80, 80};  // its model's x0, x1, y0, y1
// The person 4 m ahead: two halves, each its bone's: now the left up 10 cm, the right down 10 and right 5; last frame both
// at (150, 0)
constexpr float kManD = 400.0f;
const float kBoneNow[2][2] = {{150.0f, 10.0f}, {155.0f, -10.0f}}, kBoneWas[2] = {150.0f, 0.0f};
const float kHalf[2][4] = {{-60, -4, -100, 100}, {4, 60, -100, 100}};  // each half's model x0, x1, y0, y1
// The still world: a pole 2 m ahead before the car, a sticker 10 cm before the person, far behind all 50 m
const Rect kPole{-100, -80, -10000, 10000, 200};
const Rect kSticker{120, 130, -20, 20, 390};
constexpr float kBackD = 5000.0f;
// A hole in the car (its model's x0, x1, y0, y1): the game's draw left these dots out (an alpha test, a cut), the scene's
// depth there is the street's far behind
const float kCarHole[4] = {20, 80, -50, 50};

Rect car_now() { return {kCarX + kCarQuad[0], kCarX + kCarQuad[1], kCarQuad[2], kCarQuad[3], kCarD}; }
Rect hole_now() { return {kCarX + kCarHole[0], kCarX + kCarHole[1], kCarHole[2], kCarHole[3], kCarD}; }
Rect half_now(int h) {
    return {kBoneNow[h][0] + kHalf[h][0], kBoneNow[h][0] + kHalf[h][1], kBoneNow[h][1] + kHalf[h][2],
            kBoneNow[h][1] + kHalf[h][3], kManD};
}
bool inside(const Rect& r, float x, float y) { return x > r.x0 && x < r.x1 && y > r.y0 && y < r.y1; }
// within `dots` (of the motion image, seen from an eye at r.d ahead) of a rectangle's edge
bool near_edge(const Rect& r, float x, float y, float dots) {
    const float m = dots * r.d / (kW * 0.5f);
    const Rect out{r.x0 - m, r.x1 + m, r.y0 - m, r.y1 + m, r.d}, in{r.x0 + m, r.x1 - m, r.y0 + m, r.y1 - m, r.d};
    return inside(out, x, y) && !inside(in, x, y);
}

// The scene's depth (units ahead) eye e (at frame 11, the camera 3 units right) sees through its depth copy's texel
// u, v (0..1 across and up, the scene's way up)
float scene_d(int e, float u, float v) {
    const float ex = 3.0f + kEyeX[e];
    const float nx = u * 2 - 1, ny = (v * 2 - 1) * (g_flip ? -1.0f : 1.0f);
    float best = kBackD;
    int k = 0;
    for (const Rect& r : {car_now(), half_now(0), half_now(1), kPole, kSticker}) {
        const bool hole = k++ == 0 && inside(hole_now(), ex + nx * r.d, ny * r.d);  // (the car: not in its hole)
        if (r.d < best && !hole && inside(r, ex + nx * r.d, ny * r.d)) best = r.d;
    }
    return best;
}

struct FakeHeadset : quest::Headset {
    GLuint motion[2] = {}, depth[2] = {};
    quest::SpaceWarpFrame told;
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
    void space_warp(const quest::SpaceWarpFrame& w) override { told = w; }
};

Mat4 perspective() {
    Mat4 p;
    std::memset(p.m, 0, sizeof p.m);
    const float n = kNear * kScale, f = kFar * kScale;
    p.at(0, 0) = 1.0f;
    p.at(1, 1) = g_flip ? -1.0f : 1.0f;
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
WarpView view(long frame, float dx, long anchor) {
    WarpView v;
    v.valid = true;
    v.frame = frame;
    v.kind = 1;
    v.anchor = anchor;
    v.world_to_base = translate(-dx, 0, 0);
    for (int e = 0; e < 2; e++) v.base_to_clip[e] = perspective() * translate(-kEyeX[e], 0, 0);
    v.scale = kScale;
    v.near_m = kNear;
    v.far_m = kFar;
    v.flipped = g_flip;
    return v;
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
GLuint g_app_buffer = 0, g_app_vao = 0, g_app_elements = 0, g_app_ubo = 0;
GLuint g_car_vb = 0, g_man_vb = 0, g_man_ib = 0;  // the game's buffers
FakeHeadset g_head;
SpaceWarp g_warp;

void make_depth() {
    for (int e = 0; e < 2; e++) {
        std::vector<float> d(kDW * kDH);
        for (int y = 0; y < kDH; y++) {
            for (int x = 0; x < kDW; x++) d[y * kDW + x] = depth_of(scene_d(e, (x + 0.5f) / kDW, (y + 0.5f) / kDH) / kScale);
        }
        glBindTexture(GL_TEXTURE_2D, g_scene_depth[e]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, kDW, kDH, 0, GL_DEPTH_COMPONENT, GL_FLOAT, d.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

struct ManVtx {
    float p[3];
    std::uint8_t s[4], w[4];
};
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
        glGenTextures(1, &g_scene_depth[e]);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenBuffers(1, &g_app_buffer);
    glGenBuffers(1, &g_app_elements);
    glGenBuffers(1, &g_app_ubo);
    glBindBuffer(GL_UNIFORM_BUFFER, g_app_ubo);
    glBufferData(GL_UNIFORM_BUFFER, 256, nullptr, GL_STATIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glGenVertexArrays(1, &g_app_vao);
    glBindVertexArray(g_app_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_app_elements);
    glBindVertexArray(0);
    // the car: two triangles of its face (glDrawArrays), x y z each
    const float x0 = kCarQuad[0], x1 = kCarQuad[1], y0 = kCarQuad[2], y1 = kCarQuad[3];
    const float car[18] = {x0, y0, 0, x1, y0, 0, x1, y1, 0, x0, y0, 0, x1, y1, 0, x0, y1, 0};
    glGenBuffers(1, &g_car_vb);
    glBindBuffer(GL_ARRAY_BUFFER, g_car_vb);
    glBufferData(GL_ARRAY_BUFFER, sizeof car, car, GL_STATIC_DRAW);
    // the person: two halves, each its bone (slot 0 or 1, weight 255 of 255), indexed from the third index on
    ManVtx man[8];
    for (int h = 0; h < 2; h++) {
        const float* q = kHalf[h];
        const float c[4][2] = {{q[0], q[2]}, {q[1], q[2]}, {q[1], q[3]}, {q[0], q[3]}};
        for (int k = 0; k < 4; k++) {
            man[h * 4 + k] = ManVtx{{c[k][0], c[k][1], 0}, {static_cast<std::uint8_t>(h), 7, 0, 0}, {255, 0, 0, 0}};
        }
    }
    glGenBuffers(1, &g_man_vb);
    glBindBuffer(GL_ARRAY_BUFFER, g_man_vb);
    glBufferData(GL_ARRAY_BUFFER, sizeof man, man, GL_STATIC_DRAW);
    const std::uint16_t idx[14] = {3, 3, 0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    glGenBuffers(1, &g_man_ib);
    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_man_ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof idx, idx, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// A frame's draws of them as the GL layer keeps them (gl/object_draws.h): `moved` false: as last frame (still)
struct Things {
    std::vector<ObjDraw> d;
    std::vector<float> bones;
    ObjFrame f;
};
Things things(long frame, bool now) {
    Things t;
    ObjDraw car;
    car.program = 77;
    car.mode = GL_TRIANGLES;
    car.count = 6;
    car.pos = ObjAttrib{g_car_vb, 3, GL_FLOAT, false, 12, 0};
    const Mat4 w = translate(now ? kCarX : kCarWas, 0, -kCarD);
    std::memcpy(car.world, w.m, sizeof car.world);
    car.root[0] = w.m[12], car.root[1] = w.m[13], car.root[2] = w.m[14];
    ObjDraw man;
    man.program = 78;
    man.mode = GL_TRIANGLES;
    man.indexed = true;
    man.index_buffer = g_man_ib;
    man.index_type = GL_UNSIGNED_SHORT;
    man.index_offset = 4;
    man.count = 12;
    man.pos = ObjAttrib{g_man_vb, 3, GL_FLOAT, false, static_cast<int>(sizeof(ManVtx)), 0};
    man.skinned = true;
    man.slots = ObjAttrib{g_man_vb, 4, GL_UNSIGNED_BYTE, false, static_cast<int>(sizeof(ManVtx)), 12};
    man.weights = ObjAttrib{g_man_vb, 4, GL_UNSIGNED_BYTE, true, static_cast<int>(sizeof(ManVtx)), 16};
    man.bones = 2;
    man.bone_at = 0;
    for (int b = 0; b < 2; b++) {
        const Mat4 m = now ? translate(kBoneNow[b][0], kBoneNow[b][1], -kManD) : translate(kBoneWas[0], kBoneWas[1], -kManD);
        t.bones.insert(t.bones.end(), m.m, m.m + 16);
        for (int i = 0; i < 3; i++) man.root[i] += 0.5f * m.m[12 + i];
    }
    t.d = {car, man};
    t.f.valid = true;
    t.f.frame = frame;
    t.f.draws = t.d.data();
    t.f.count = 2;
    t.f.bones = t.bones.data();
    t.f.bone_count = 2;
    return t;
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
    GLint v[17] = {};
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
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &s.v[14]);
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, kObjBinding, &s.v[15]);
    // the app's vertex array: its element buffer as it was
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glBindVertexArray(g_app_vao);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.v[16]);
    glBindVertexArray(static_cast<GLuint>(vao));
    return s;
}

// Two frames through SpaceWarp (its last frame forgotten first): the camera moved 3 units; `o1`, `o2` each frame's draws
// of things (null: the option off); `anchor2` the second frame's recentre (another: a cut); `idle` frames the game drew
// nothing in between them (fresh false; the GL layer's frames for them: valid, no draws). The images after the second.
struct Result {
    Images im;
    State st;
    bool skip = false;
    WarpObjStats stats;
};
Result run(const ObjFrame* o1, const ObjFrame* o2, long anchor2 = 0, int idle = 0) {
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
    g_warp.none();
    g_warp.object_stats();
    const unsigned depth[2] = {g_scene_depth[0], g_scene_depth[1]};
    const auto app = [] {  // the app's own bindings before (the pass must leave them as it found them)
        glBindVertexArray(g_app_vao);
        glBindBuffer(GL_ARRAY_BUFFER, g_app_buffer);
        glBindBuffer(GL_UNIFORM_BUFFER, g_app_ubo);
    };
    app();
    g_warp.frame(g_head, view(10, 0.0f, 0), WarpBody{}, depth, true, nullptr, o1);
    for (int k = 0; k < idle; k++) {
        ObjFrame none;
        none.valid = true;
        none.frame = (o1 != nullptr ? o1->frame : 0) + 1 + k;
        app();
        g_warp.frame(g_head, view(10, 0.0f, 0), WarpBody{}, depth, false, nullptr, &none);
    }
    app();
    g_warp.frame(g_head, view(11, 3.0f, anchor2), WarpBody{}, depth, true, nullptr, o2);
    Result r;
    r.st = state();
    r.skip = g_head.told.skip;
    r.stats = g_warp.object_stats();
    r.im = read_images();
    return r;
}
bool same_bits(const Images& a, const Images& b) {
    for (int e = 0; e < 2; e++) {
        if (std::memcmp(a.motion[e].data(), b.motion[e].data(), a.motion[e].size() * sizeof(float)) != 0) return false;
        if (std::memcmp(a.depth[e].data(), b.depth[e].data(), a.depth[e].size() * sizeof(float)) != 0) return false;
    }
    return true;
}

// Each dot of both eyes: on the car or the person and not hidden: its own motion (the C++ steps of the pass); every other
// dot, and every depth, as `base`
void compare(const char* what, const Result& base, const Result& got, const Things& then, const Things& now) {
    const WarpMotion m = warp_motion(view(10, 0.0f, 0), view(11, 3.0f, 0), WarpBody{}, WarpBody{});
    int car_dots = 0, man_dots = 0, hidden = 0, holes = 0, sticker = 0, bad_own = 0, bad_other = 0, depth_changed = 0;
    int judder = 0;  // own-motion dots that 0.6.8's way (`base`) moves as the world, off by more than a third of a dot
    double worst = 0, judder_least = 1e9, judder_most = 0;
    for (int e = 0; e < 2; e++) {
        const float ex = 3.0f + kEyeX[e];
        for (int y = 0; y < kH; y++) {
            for (int x = 0; x < kW; x++) {
                const int i = y * kW + x;
                const float sx = (x + 0.5f) / kW, sy = (y + 0.5f) / kH;
                const float* g = &got.im.motion[e][i * 4];
                const float* b = &base.im.motion[e][i * 4];
                const bool as_base = std::memcmp(g, b, 4 * sizeof(float)) == 0;
                depth_changed += got.im.depth[e][i] == base.im.depth[e][i] ? 0 : 1;
                // which thing is at this dot (the nearest), its model's place
                int which = -1;  // 0 the car, 1 2 the person's halves
                bool edge = false;
                float d = 0;
                const Rect rects[3] = {car_now(), half_now(0), half_now(1)};
                for (int k = 0; k < 3; k++) {
                    const float px = ex + (sx * 2 - 1) * rects[k].d, py = (sy * 2 - 1) * rects[k].d;
                    edge = edge || near_edge(rects[k], px, py, 0.05f);
                    if (inside(rects[k], px, py) && (which < 0 || rects[k].d < d)) which = k, d = rects[k].d;
                }
                if (edge) continue;  // (too near an edge to say which way the driver rounds)
                if (which < 0) {
                    bad_other += as_base ? 0 : 1;
                    continue;
                }
                // the scene's depth at the dot's texel (the scene's way up)
                const float u = sx, v = ((sy * 2 - 1) * (g_flip ? -1.0f : 1.0f)) * 0.5f + 0.5f;
                const int tx = std::min(kDW - 1, static_cast<int>(u * kDW)), ty = std::min(kDH - 1, static_cast<int>(v * kDH));
                const float sd = scene_d(e, (tx + 0.5f) / kDW, (ty + 0.5f) / kDH);
                const float ahead = d / kScale, scene = sd / kScale, room = 0.05f + 0.02f * ahead;
                if (scene < ahead - room || scene > ahead + room) {  // (hidden by a nearer thing, or a hole: the street)
                    (scene < ahead ? hidden : holes)++;
                    bad_other += as_base ? 0 : 1;
                    continue;
                }
                if (sd < d) sticker++;
                // its own motion: the model's place under the dot
                const float wx = ex + (sx * 2 - 1) * d, wy = (sy * 2 - 1) * d;
                float pos[3], slots[4] = {0, 0, 0, 0};
                const float weights[4] = {1, 0, 0, 0};
                const ObjDraw& dn = now.d[which == 0 ? 0 : 1];
                const ObjDraw& dt = then.d[which == 0 ? 0 : 1];
                if (which == 0) {
                    pos[0] = wx - kCarX, pos[1] = wy, pos[2] = 0;
                    car_dots++;
                } else {
                    const int h = which - 1;
                    pos[0] = wx - kBoneNow[h][0], pos[1] = wy - kBoneNow[h][1], pos[2] = 0;
                    slots[0] = static_cast<float>(h);
                    man_dots++;
                }
                float cn[4], ct[4], want[3];
                warp_obj_vertex(m, e, dn, now.bones.data(), dt, then.bones.data(), pos, slots, weights, cn, ct);
                if (!warp_obj_motion(cn, ct, g_flip, want)) {
                    bad_own++;
                    continue;
                }
                double off = 0;
                for (int k = 0; k < 3; k++) off = std::max(off, double(std::fabs(g[k] - want[k])));
                if (off > 2e-4 || g[3] != 0.0f) {
                    bad_own++;
                    worst = std::max(worst, off);
                }
                // 0.6.8's way here: the world's motion, off by the thing's own (x, y: NDC)
                const double old = std::max(std::fabs(b[0] - want[0]), std::fabs(b[1] - want[1]));
                judder += old > 2.0 / (3.0 * kW) ? 1 : 0;
                judder_least = std::min(judder_least, old);
                judder_most = std::max(judder_most, old);
            }
        }
    }
    std::printf("%s: %d dots of the car, %d of the person (%d behind the sticker 10 cm nearer), %d hidden behind the pole, "
                "%d in the car's hole (the street's); %d of them wrong (motion off by %.5f), %d other dots changed, %d depths "
                "changed; 0.6.8's way: %d of the car's and the person's dots moved as the world, off by %.1f to %.1f dots "
                "(the judder)\n", what, car_dots, man_dots, sticker, hidden, holes, bad_own, worst, bad_other, depth_changed,
                judder, judder_least * kW * 0.5, judder_most * kW * 0.5);
    check(car_dots > 300, "the car covers dots in both eyes", car_dots);
    check(man_dots > 600, "the person covers dots in both eyes", man_dots);
    check(sticker > 10, "a sticker 10 cm nearer does not hide the person (5 cm + 2%)", sticker);
    check(hidden > 100, "a pole 3 m nearer hides the car", hidden);
    check(holes > 20, "dots the car's draw left out (its hole: the street far behind) keep the world's motion", holes);
    check(judder == car_dots + man_dots, "0.6.8's way moves every dot of the car and the person as the world (judder)",
          car_dots + man_dots - judder);
    check(bad_own == 0, "every dot of the car and the person: its own motion", bad_own);
    check(bad_other == 0, "every other dot: as without them, bit for bit", bad_other);
    check(depth_changed == 0, "every depth: as without them (the scene's own)", depth_changed);
}

// 1.0.1 (item 107, option warp_edges): the real shader against its C++ mirror (warp_pixel), dot by dot; at an edge the
// nearest of its five looks, everywhere else the image as with the option off, bit for bit. The pole is 13 dots wide, its
// edges and the car's and the person's lie before what is far behind them.
float depth_look(void* ctx, float u, float v) {
    const int x = std::min(kDW - 1, std::max(0, static_cast<int>(std::floor(u * kDW))));
    const int y = std::min(kDH - 1, std::max(0, static_cast<int>(std::floor(v * kDH))));
    return depth_of(scene_d(*static_cast<int*>(ctx), (x + 0.5f) / kDW, (y + 0.5f) / kDH) / kScale);
}
void edges(const Result& base) {
    g_warp.set_edges(true);
    const Result got = run(nullptr, nullptr);
    g_warp.set_edges(false);
    const Result off = run(nullptr, nullptr);
    check(same_bits(base.im, off.im), "clean edges off again: as before, bit for bit");
    check(base.st == got.st, "the GL state after the pass: the same with clean edges");
    const WarpMotion m = warp_motion(view(10, 0.0f, 0), view(11, 3.0f, 0), {}, {});
    int wider = 0, looked = 0, wrong = 0, nearer = 0, bent = 0;
    double worst = 0;
    for (int e = 0; e < 2; e++) {
        for (int y = 0; y < kH; y++) {
            for (int x = 0; x < kW; x++) {
                const int i = y * kW + x;
                const float d_was = base.im.depth[e][i], d_now = got.im.depth[e][i];  // (the headset's: nearer is more)
                const bool changed = std::memcmp(&base.im.motion[e][i * 4], &got.im.motion[e][i * 4], 16) != 0 || d_was != d_now;
                wider += changed ? 1 : 0;
                nearer += changed && d_now > d_was * 1.09f ? 1 : 0;
                bent += changed && !(d_now > d_was * 1.09f) ? 1 : 0;
                if (x % 4 == 0 || x % 4 == 3 || y % 8 == 0 || y % 8 == 7) continue;  // (a corner on the border of two texels: either)
                looked++;
                const WarpSample want = warp_pixel(m, e, x + 0.5f, y + 0.5f, kW, kH, g_flip, depth_look, &e, kWarpEdgeNearer);
                double off_by = std::fabs(double(d_now) - (1.0 - want.depth)) * 20;
                for (int k = 0; k < 3; k++) off_by = std::max(off_by, std::fabs(double(got.im.motion[e][i * 4 + k]) - want.motion[k]));
                worst = std::max(worst, off_by);
                wrong += off_by > 0.002 ? 1 : 0;
            }
        }
    }
    std::printf("clean edges%s: %d dots of both eyes' %d took a nearer corner's motion and depth; %d dots against the C++ steps: "
                "the worst %.6f off\n", g_flip ? " (upside down)" : "", wider, 2 * kW * kH, looked, worst);
    check(wrong == 0, "clean edges: the shader's dots are the C++ steps'", wrong);
    check(nearer > 300 && nearer < 2500 && bent == 0, "clean edges: only dots at an edge, each to what is nearer there", nearer);
}

void runs() {
    make_depth();
    const Things then = things(100, false), now = things(101, true), still = things(101, false);
    Things gap = things(102, true);
    Things now_other_frame = things(101, true);
    const Result base = run(nullptr, nullptr);
    check(!base.skip, "two frames a camera's step apart: motion given");
    {
        bool drawn = true;
        for (int e = 0; e < 2; e++) {
            for (int i = 0; i < kW * kH; i++) drawn = drawn && base.im.motion[e][i * 4] != 9.0f && base.im.depth[e][i] != 0.123f;
        }
        check(drawn, "the world's motion fills both images");
    }
    edges(base);
    // the car driven on, the person moved: their own motion where they show
    {
        const Result got = run(&then.f, &now.f);
        compare(g_flip ? "upside down" : "upright", base, got, then, now);
        check(base.st == got.st, "the GL state after the pass: the same with them as without");
        const WarpObjStats& s = got.stats;
        check(s.frames == 1 && s.seen == 2 && s.matched == 2 && s.moved == 2 && s.drawn == 2 && s.ambiguous == 0 &&
                  s.unmatched == 0 && s.capped == 0 && !s.failed && s.on,
              "counted: a frame, two seen, matched, moved, drawn again", s.drawn);
        // the same again (the palettes' buffer's next part; the program made once)
        const Result again = run(&then.f, &now.f);
        check(same_bits(got.im, again.im), "the same frames again: the same images");
        // a frame (two) the game drew nothing in between: the next drawn one matched to the last drawn one, as the world
        // pass's motion is (from its last drawn view): the same images
        for (const int idle : {1, 2}) {
            const Things later = things(101 + idle, true);
            const Result skipped = run(&then.f, &later.f, 0, idle);
            check(same_bits(got.im, skipped.im) && skipped.stats.drawn == 2 && base.st == skipped.st,
                  "a frame the game drew nothing in between: their own motion all the same", idle);
        }
    }
    // still things: the world's motion is theirs (none drawn again)
    {
        const Result got = run(&then.f, &still.f);
        check(same_bits(base.im, got.im), "still things: both images bit for bit as without");
        check(got.stats.matched == 2 && got.stats.moved == 0 && got.stats.drawn == 0, "still things: matched, not drawn");
    }
    // the option off (either frame), no last frame, frames not one after the other: as without
    {
        const Result off2 = run(&then.f, nullptr);
        check(same_bits(base.im, off2.im) && base.st == off2.st, "off this frame: as without (0.6.8's way)");
        check(!off2.stats.on && off2.stats.seen == 0, "off: nothing counted");
        const Result off1 = run(nullptr, &now.f);
        check(same_bits(base.im, off1.im), "no last frame's draws: as without");
        const Result g = run(&then.f, &gap.f);
        check(same_bits(base.im, g.im), "frames not one after the other: as without");
        ObjFrame invalid = now_other_frame.f;
        invalid.valid = false;
        const Result iv = run(&then.f, &invalid);
        check(same_bits(base.im, iv.im), "no frame kept (held, mono): as without");
        const Result cut_base = run(nullptr, nullptr, 7);
        const Result cut = run(&then.f, &now.f, 7);
        check(cut.skip && cut_base.skip, "a recentre: a cut");
        check(same_bits(cut_base.im, cut.im), "a cut: none drawn (the headset makes no frame from it)");
    }
}

}  // namespace

int main() {
    if (!open_gl()) {
        std::printf("warp_objects_gl: no GLES 3 context here: SKIPPED, nothing tested\n");
        return 0;
    }
    make_targets();
    for (const bool flip : {false, true}) {
        g_flip = flip;
        runs();
    }
    std::printf(g_bad == 0 ? "warp_objects_gl: ALL PASS\n" : "warp_objects_gl: %d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
