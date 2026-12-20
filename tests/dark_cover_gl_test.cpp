// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.10 (vis67) the calm place under the game's black pictures, its GL pass (vr/dark_cover_gl.h) on a real GLES 3 driver
// (ANGLE, as tests/gl_stereo_test.cpp): an eye's picture weighted by a over the calm place, premultiplied as the headset's
// layer is laid over the cube layer by its alpha (rgb *= a, alpha = a), dot for dot: a = 1 the picture unchanged and
// opaque, a = 0 nothing of it (the calm place alone), a half way between; then the headset's composite (out = src +
// (1 - src.a) * calm) for a black picture and a drawn one; the GL state the pass leaves (blend off, the blend colour put
// back, all colour channels written); the coverage-only way (its program not built) setting the alpha alone; no texture:
// nothing done. Run by tools/test_dark_cover.py.
#include <cstdint>  // (EGL asks for intptr_t)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "vr/dark_cover_gl.h"

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    if (g_bad < 40) std::printf("FAIL: %s (%g)\n", what, v);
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

constexpr int kW = 64, kH = 48;

// An eye's picture: a pattern of colours (or black), opaque, as the game's blit leaves it.
GLuint picture(bool black) {
    std::vector<unsigned char> px(kW * kH * 4);
    for (int y = 0; y < kH; y++) {
        for (int x = 0; x < kW; x++) {
            unsigned char* p = &px[(y * kW + x) * 4];
            p[0] = black ? 0 : static_cast<unsigned char>(40 + 3 * x);
            p[1] = black ? 0 : static_cast<unsigned char>(20 + 4 * y);
            p[2] = black ? 0 : static_cast<unsigned char>((x * y) & 0xff);
            p[3] = 255;
        }
    }
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kW, kH, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

std::vector<unsigned char> read(GLuint tex) {
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    std::vector<unsigned char> px(kW * kH * 4);
    glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return px;
}

// The headset's composite of the eyes' layer (premultiplied, by its alpha) over the calm place's colour.
float composite(unsigned char src, unsigned char src_a, float calm) {
    return src / 255.0f + (1.0f - src_a / 255.0f) * calm;
}
}  // namespace

int main() {
    if (!open_gl()) {
        std::printf("dark_cover_gl_test: no OpenGL ES 3 context\n");
        return 2;
    }
    DarkCoverGl gl;
    const std::vector<unsigned char> drawn = read(picture(false));
    for (const float a : {1.0f, 0.0f, 0.5f, 0.25f}) {
        const GLuint t = picture(false);
        glBlendColor(0.1f, 0.2f, 0.3f, 0.4f);  // (a colour of the frame's other passes: put back)
        check(gl.pass(t, kW, kH, a), "the pass done", a);
        check(!gl.failed, "its program built");
        const std::vector<unsigned char> px = read(t);
        int worst = 0;
        for (std::size_t i = 0; i < px.size(); i++) {
            const int want = (i % 4 == 3) ? static_cast<int>(std::lround(255.0f * a))
                                          : static_cast<int>(std::lround(drawn[i] * a));
            worst = std::max(worst, std::abs(px[i] - want));
        }
        check(worst <= 1, "the picture weighted by a, colour and coverage (the most off, of 255)", worst);
        GLfloat bc[4] = {};
        glGetFloatv(GL_BLEND_COLOR, bc);
        check(std::fabs(bc[0] - 0.1f) < 1e-3f && std::fabs(bc[3] - 0.4f) < 1e-3f, "the blend colour put back", bc[0]);
        check(!glIsEnabled(GL_BLEND), "blend left off");
        GLboolean mask[4] = {};
        glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        check(mask[0] && mask[1] && mask[2] && mask[3], "every colour channel written after it");
        // the headset's composite over the calm place (a dusk blue, 0.20 0.25 0.45)
        const float calm[3] = {0.20f, 0.25f, 0.45f};
        float most = 0;
        for (int i = 0; i < kW * kH; i++) {
            for (int c = 0; c < 3; c++) {
                const float got = composite(px[i * 4 + c], px[i * 4 + 3], calm[c]);
                const float want = a * drawn[i * 4 + c] / 255.0f + (1.0f - a) * calm[c];
                most = std::fmax(most, std::fabs(got - want));
            }
        }
        check(most < 2.5f / 255.0f, "the composite a cross-fade of the picture and the calm place", most);
    }
    {  // a black picture, a = 0: the calm place alone; a = 0.6: the calm place at 40%, no other colour
        for (const float a : {0.0f, 0.6f}) {
            const GLuint t = picture(true);
            gl.pass(t, kW, kH, a);
            const std::vector<unsigned char> px = read(t);
            float most = 0;
            for (int i = 0; i < kW * kH; i++) {
                const float got = composite(px[i * 4], px[i * 4 + 3], 0.5f);
                most = std::fmax(most, std::fabs(got - (1.0f - a) * 0.5f));
            }
            check(most < 2.0f / 255.0f, "a black picture: the calm place shows by 1 - a", most);
        }
    }
    {  // no texture, no size: nothing done
        check(!gl.pass(0, kW, kH, 0.5f), "no texture: nothing");
        check(!gl.pass(picture(false), 0, kH, 0.5f), "no size: nothing");
    }
    {  // the coverage-only way (the program not built): the alpha set, the colour as it was
        DarkCoverGl only;
        only.tried = true;
        only.failed = true;
        const GLuint t = picture(false);
        check(only.pass(t, kW, kH, 0.25f), "the coverage-only pass done");
        const std::vector<unsigned char> px = read(t);
        int worst = 0;
        for (int i = 0; i < kW * kH; i++) {
            worst = std::max(worst, std::abs(px[i * 4 + 3] - 64));
            for (int c = 0; c < 3; c++) worst = std::max(worst, std::abs(px[i * 4 + c] - drawn[i * 4 + c]));
        }
        check(worst <= 1, "coverage only: alpha a, colour kept", worst);
        GLboolean mask[4] = {};
        glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        check(mask[0] && mask[1] && mask[2] && mask[3], "coverage only: every channel written after it");
    }
    check(glGetError() == GL_NO_ERROR, "no GL error");
    std::printf(g_bad == 0 ? "dark_cover_gl_test: every case holds\n" : "dark_cover_gl_test: %d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
