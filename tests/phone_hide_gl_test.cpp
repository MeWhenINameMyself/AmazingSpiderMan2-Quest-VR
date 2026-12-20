// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.10 the phone behind his hand, on a real GLES 3 driver (ANGLE, as tests/gl_stereo_test.cpp): the owner's 0.6.9 test:
// "the phone is drawn over my hand, over the finger I point with too". vr/phone.cpp (all of it, included here) draws the
// phone for both eyes over a scene whose depth copy holds a finger before the glass, another behind the phone, and a wall
// far off: the finger before it shows, dot by dot, where each eye sees it; the one behind does not; with nothing nearer
// the phone's picture is the same as with no depth at all, dot for dot; the count told in the log says what was drawn (a
// part hidden in both eyes, none, all of it); asked or not, the picture is the same. Run by tools/test_phone_hide.py.
#include <cstdint>  // (EGL asks for intptr_t)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

#include "vr/phone.cpp"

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
    if (ok) return;
    g_bad++;
    if (g_bad < 40) std::printf("FAIL: %s (%g)\n", what, v);
}

constexpr int kW = 256, kH = 256;  // an eye's picture; its depth copy half that, as the GL layer's
constexpr int kDW = kW / 2, kDH = kH / 2;
constexpr float kNear = 0.08f, kFar = 3000.0f, kScale = 100.0f;
constexpr float kPhoneAt = 0.40f;
const float kFov[4] = {-0.5f, 0.5f, 0.5f, -0.5f};
const float kEyeX[2] = {-0.032f, 0.032f};

float depth_of(float metres) { return kFar * (metres - kNear) / (metres * (kFar - kNear)); }

// A finger: an upright bar `half` wide about `x`, `z` metres ahead of the eyes (both eyes see the same one).
struct Bar {
    float x, z, half;
};
bool in_bar(const Bar& b, int e, float px, int width) {  // a dot's middle (0..width) across that eye's picture
    const float t = std::tan(0.5f), ndc = px / static_cast<float>(width) * 2.0f - 1.0f;
    const float at = kEyeX[e] + ndc * t * b.z;
    return std::fabs(at - b.x) < b.half;
}

GLuint depth_texture(int e, const std::vector<Bar>& bars, float wall) {
    std::vector<float> d(static_cast<size_t>(kDW) * kDH, depth_of(wall));
    for (int y = 0; y < kDH; y++) {
        for (int x = 0; x < kDW; x++) {
            float at = wall;
            for (const Bar& b : bars) {
                if (b.z < at && in_bar(b, e, static_cast<float>(x) + 0.5f, kDW)) at = b.z;
            }
            d[static_cast<size_t>(y) * kDW + x] = depth_of(at);
        }
    }
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, kDW, kDH, 0, GL_DEPTH_COMPONENT, GL_FLOAT, d.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

struct Picture {
    std::vector<unsigned char> p;
    const unsigned char* at(int x, int y) const { return &p[(static_cast<size_t>(y) * kW + x) * 4]; }
    bool world(int x, int y) const { return at(x, y)[0] == 255 && at(x, y)[1] == 0 && at(x, y)[2] == 255; }
};

// One eye of the phone straight ahead of the eyes, over a magenta world. `depth` 0: none.
Picture draw(PhoneRenderer& r, int e, GLuint depth, bool ask) {
    static GLuint tex = 0, fbo = 0;
    if (tex == 0) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kW, kH);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    PhoneRenderer::Draw d;
    d.pose.position = {0, 0, -kPhoneAt};
    d.hide = depth != 0;
    d.depth = depth;
    const float n = kNear * kScale, f = kFar * kScale;
    d.rows[0] = -(f + n) / (f - n), d.rows[1] = -2.0f * f * n / (f - n), d.rows[2] = -1.0f, d.rows[3] = 0.0f;
    d.forward = -1.0f;
    d.scale = kScale;
    d.eye = e;
    d.ask = ask;
    quest::Pose eye;
    eye.position = {kEyeX[e], 0, 0};
    check(r.draw_eye(d, tex, kW, kH, eye, kFov), "the phone was not drawn");
    Picture pic;
    pic.p.resize(static_cast<size_t>(kW) * kH * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, pic.p.data());  // (waits: the count's answers are there too)
    glFinish();
    return pic;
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
}  // namespace

int main() {
    if (!open_gl()) {
        std::printf("phone_hide_gl_test: no OpenGL ES 3 context\n");
        return 2;
    }
    PhoneRenderer r;
    const std::vector<Bar> before = {{0.010f, 0.385f, 0.007f}};                 // 1.5 cm before the glass (it presses near)
    const std::vector<Bar> behind = {{0.010f, 0.425f, 0.007f}};                 // round its back
    const std::vector<Bar> cover = {{0.0f, 0.20f, 0.30f}};                      // a wall right before it: all of it
    int shown[2] = {}, left_edge[2] = {kW, kW};
    for (int e = 0; e < 2; e++) {
        const GLuint far_off = depth_texture(e, {}, 50.0f), finger = depth_texture(e, before, 50.0f),
                     back = depth_texture(e, behind, 50.0f), wall = depth_texture(e, cover, 50.0f);
        const Picture none = draw(r, e, 0, false), away = draw(r, e, far_off, false), round_back = draw(r, e, back, false);
        const Picture with = draw(r, e, finger, false), asked = draw(r, e, finger, true), all = draw(r, e, wall, false);
        check(std::memcmp(none.p.data(), away.p.data(), none.p.size()) == 0, "nothing nearer: the phone's picture changed", e);
        check(std::memcmp(none.p.data(), round_back.p.data(), none.p.size()) == 0, "a finger behind it changed its picture", e);
        check(std::memcmp(with.p.data(), asked.p.data(), with.p.size()) == 0, "the count changed the picture", e);
        int phone_dots = 0, over_finger = 0, hole = 0, all_left = 0;
        for (int y = 0; y < kH; y++) {
            for (int x = 0; x < kW; x++) {
                const bool was = !none.world(x, y), is = !with.world(x, y);
                phone_dots += was ? 1 : 0;
                all_left += all.world(x, y) ? 0 : 1;
                const bool on = in_bar(before[0], e, (std::floor(static_cast<float>(x) / 2.0f) + 0.5f) * 2.0f, kW);
                if (was && on && is) over_finger++;          // the phone painted over the finger
                if (was && !on && !is) hole++;               // the phone gone where no finger is
                if (was && on) left_edge[e] = std::min(left_edge[e], x);
                if (is && std::memcmp(with.at(x, y), none.at(x, y), 4) != 0) hole++;
            }
        }
        shown[e] = phone_dots;
        check(phone_dots > 3000, "the phone is not seen", phone_dots);
        check(over_finger == 0, "dots of the phone drawn over the finger", over_finger);
        check(hole == 0, "dots of the phone lost or changed where no finger is", hole);
        check(all_left == 0, "a wall right before it: the phone still shows", all_left);
    }
    check(left_edge[0] != left_edge[1], "both eyes saw the finger at the same place: not from their own depth");
    // the count: two looks at the finger (the one above and one more), one at a wall, one at nothing nearer
    for (int e = 0; e < 2; e++) {
        draw(r, e, depth_texture(e, before, 50.0f), false);  // (takes the look above)
        check(r.hidden().looks[e] == 1 && r.hidden().part_hidden[e] == 1 && r.hidden().all_hidden[e] == 0,
              "the count after a look with a finger before it", static_cast<double>(r.hidden().looks[e]));
        draw(r, e, depth_texture(e, {}, 50.0f), true);
        draw(r, e, depth_texture(e, {}, 50.0f), false);
        check(r.hidden().looks[e] == 2 && r.hidden().part_hidden[e] == 1, "the count after a look with nothing nearer");
        draw(r, e, depth_texture(e, cover, 50.0f), true);
        draw(r, e, depth_texture(e, {}, 50.0f), false);
        check(r.hidden().looks[e] == 3 && r.hidden().part_hidden[e] == 2 && r.hidden().all_hidden[e] == 1,
              "the count after a look with all of it hidden");
        draw(r, e, 0, true);  // (no depth: nothing to ask)
        draw(r, e, 0, false);
        check(r.hidden().looks[e] == 3, "a look counted with no depth");
    }
    check(glGetError() == GL_NO_ERROR, "a GL error");
    std::printf("phone_hide_gl_test: the phone %d and %d dots in the eyes, the finger's edge on it at %d and %d: %s\n", shown[0],
                shown[1], left_edge[0], left_edge[1], g_bad == 0 ? "all holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
