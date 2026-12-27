// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 99): the fight's signs (vr/fight_signs.h, vr/combat_marks.h) drawn by the real shader of vr/overlay.cpp on a real GLES 3
// driver (ANGLE), as the headset's eyes see them (25 dots a degree): every sign shows in both eyes, near and far, by day and by night,
// keeps its size to the eye from 1 to 12 m, runs full as it should, stands out from what is behind it, and wears the button beside it.
// FIGHT_SIGNS_OUT: a folder the pictures go to (PPM; tools/test_fight_signs_gl.py makes PNGs of them). Run by that tool.
#include <cstdint>  // (EGL asks for intptr_t)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "vr/fight_arm.h"
#include "vr/fight_signs.h"
#include "vr/overlay.h"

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
void check(bool ok, const char* what, const char* who, double v = 0) {
    if (!ok && ++g_bad < 40) std::printf("FAIL: %s: %s (%g)\n", who, what, v);
}
constexpr int kCell = 640;                   // dots a side of a picture's cell
constexpr float kHalf = 0.2234f;             // rad: half of it (25 dots a degree)
const float kFov[4] = {-kHalf, kHalf, kHalf, -kHalf};
constexpr float kEye = 0.032f;

EGLDisplay g_dpy = EGL_NO_DISPLAY;
bool open_gl() {
    constexpr EGLint kPlatform = 0x3202, kType = 0x3203, kVulkan = 0x3450, kDevice = 0x3209, kSwift = 0x3487;
    const auto get_more = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYPROC>(eglGetProcAddress("eglGetPlatformDisplay"));
    static const char* const more[] = {"exposeNonConformantExtensionsAndVersions", "exposeES32ForTesting", nullptr};
    constexpr EGLAttrib kFeatures = 0x3466;
    const EGLAttrib swift[] = {kType, kVulkan, kDevice, kSwift, kFeatures, reinterpret_cast<EGLAttrib>(more), EGL_NONE};
    if (get_more == nullptr) return false;
    g_dpy = get_more(static_cast<EGLenum>(kPlatform), nullptr, swift);
    EGLint major = 0, minor = 0, n = 0;
    if (g_dpy == EGL_NO_DISPLAY || !eglInitialize(g_dpy, &major, &minor)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLConfig cfg = nullptr;
    const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_NONE};
    if (eglChooseConfig(g_dpy, want, &cfg, 1, &n) != EGL_TRUE || n < 1) return false;
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLSurface surface = eglCreatePbufferSurface(g_dpy, cfg, pb);
    EGLContext ctx = EGL_NO_CONTEXT;
    for (const int m : {2, 1, 0}) {
        const EGLint attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, m, EGL_NONE};
        ctx = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, attr);
        if (ctx != EGL_NO_CONTEXT) break;
    }
    return ctx != EGL_NO_CONTEXT && eglMakeCurrent(g_dpy, surface, surface, ctx) == EGL_TRUE;
}

struct Image {
    int w = 0, h = 0;
    std::vector<unsigned char> px;
    Image(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_ * h_) * 3) {}
    void put(const std::vector<unsigned char>& rgba, int x0, int y0) {
        for (int y = 0; y < kCell; y++) {
            for (int x = 0; x < kCell; x++) std::memcpy(&px[static_cast<size_t>((y0 + y) * w + x0 + x) * 3], &rgba[static_cast<size_t>((kCell - 1 - y) * kCell + x) * 4], 3);
        }
    }
    void save(const std::string& name) const {
        if (std::FILE* p = std::fopen(name.c_str(), "wb"); p != nullptr) {
            std::fprintf(p, "P6 %d %d 255\n", w, h);
            std::fwrite(px.data(), 1, px.size(), p);
            std::fclose(p);
        }
    }
};

Overlay g_ov;
// What stands behind: a street by day (light) or by night (dark, a lamp), an enemy of 1.8 m on it at `dist`.
void scene(std::vector<unsigned char>& px, bool night, float dist, Vec3 at, float eye_x, Vec3 look) {
    const float pitch = std::atan2(look.y, -look.z), yaw = std::atan2(-look.x, -look.z);
    for (int y = 0; y < kCell; y++) {
        for (int x = 0; x < kCell; x++) {
            const float ax = std::tan(kHalf) * ((x + 0.5f) / kCell * 2 - 1), ay = std::tan(kHalf) * ((y + 0.5f) / kCell * 2 - 1);
            const quest::Quat q = quest::yaw_quat(yaw) * quest::Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)};
            const Vec3 d = quest::rotate(q, Vec3{ax, ay, -1});
            const float s = dist / -d.z, wx = eye_x + d.x * s, wy = 1.62f + d.y * s;   // where that dot meets the wall of his depth
            float r, g, b;
            const bool brick = (static_cast<int>(std::floor(wy * 4)) + static_cast<int>(std::floor(wx * 2 + (static_cast<int>(std::floor(wy * 4)) & 1) * 0.5f))) % 2 == 0;
            if (night) r = brick ? 26.f : 20.f, g = brick ? 28.f : 22.f, b = brick ? 40.f : 34.f;
            else r = brick ? 205.f : 188.f, g = brick ? 196.f : 178.f, b = brick ? 178.f : 162.f;
            const float bx = wx - at.x, by = wy - at.y;
            const bool body = (std::fabs(bx) < 0.20f && by > 0.75f && by < 1.45f) || (std::hypot(bx, by - 1.62f) < 0.13f) ||
                              (std::fabs(std::fabs(bx) - 0.11f) < 0.08f && by > 0 && by <= 0.75f) || (std::fabs(std::fabs(bx) - 0.27f) < 0.06f && by > 0.8f && by < 1.42f);
            if (body) r = night ? 70.f : 60.f, g = night ? 60.f : 66.f, b = night ? 64.f : 82.f;
            if (std::hypot(bx, by - 1.62f) < 0.13f) r = night ? 120.f : 214.f, g = night ? 92.f : 170.f, b = night ? 74.f : 140.f;
            unsigned char* p = &px[static_cast<size_t>(y * kCell + x) * 4];
            p[0] = static_cast<unsigned char>(r), p[1] = static_cast<unsigned char>(g), p[2] = static_cast<unsigned char>(b), p[3] = 255;
        }
    }
}

struct Shown {
    int dots = 0;            // changed by the signs
    double contrast = 0;     // their mean step from what was there (0..255)
    int x0 = kCell, x1 = -1, y0 = kCell, y1 = -1;
    bool cut = false;        // it reaches the cell's edge
};
Shown draw(const OverlayFrame& f, const std::vector<unsigned char>& behind, float eye_x, Vec3 look, std::vector<unsigned char>& out) {
    GLuint tex = 0, fb = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kCell, kCell);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kCell, kCell, GL_RGBA, GL_UNSIGNED_BYTE, behind.data());
    glGenFramebuffers(1, &fb);
    const float pitch = std::atan2(look.y, -look.z), yaw = std::atan2(-look.x, -look.z);
    const quest::Quat q = quest::yaw_quat(yaw) * quest::Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)};
    g_ov.draw_eye(f, tex, kCell, kCell, Pose{Vec3{eye_x, 1.62f, 0}, q}, kFov, eye_x < 0 ? 0 : 1);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    out.resize(behind.size());
    glReadPixels(0, 0, kCell, kCell, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fb);
    glDeleteTextures(1, &tex);
    Shown s;
    for (int y = 0; y < kCell; y++) {
        for (int x = 0; x < kCell; x++) {
            const size_t i = static_cast<size_t>(y * kCell + x) * 4;
            const int step = std::max({std::abs(out[i] - behind[i]), std::abs(out[i + 1] - behind[i + 1]), std::abs(out[i + 2] - behind[i + 2])});
            if (step < 40) continue;
            s.dots++, s.contrast += step;
            s.x0 = std::min(s.x0, x), s.x1 = std::max(s.x1, x), s.y0 = std::min(s.y0, y), s.y1 = std::max(s.y1, y);
        }
    }
    s.contrast /= std::max(1, s.dots);
    s.cut = s.dots > 0 && (s.x0 == 0 || s.y0 == 0 || s.x1 == kCell - 1 || s.y1 == kCell - 1);
    return s;
}

#include "fight_signs_pics.h"  // (the signs: what stands on an enemy at `dist`)

// One picture: near and far beside each other for each eye, the day over the night.
void picture(const Pic& pic, const char* out) {
    Image im(kCell * 4 + 12, kCell * 2 + 4);
    double wide[2] = {0, 0};
    for (int night = 0; night < 2; night++) {
        for (int far = 0; far < 2; far++) {
            const float dist = far ? pic.far : pic.near;
            OverlayFrame f;
            Vec3 mid{0, 1.62f, -dist};
            const Vec3 at{0, 0, -dist};
            f.mark_count = pic.make(at, dist, f.marks, mid);
            fight_colours::paint(f.marks, f.mark_count, night ? fight_colours::Colours{0x3fd6ff, 0xffffff, 0xe3262e, 0xffffff} : fight_colours::Colours{0xe3262e, 0xffffff, 0x2a62ff, 0xffffff});
            check(f.mark_count > 0, "a sign is there", pic.name, f.mark_count);
            if (f.mark_count > 0) {  // (looked at in their middle)
                Vec3 lo = f.marks[0].at, hi = lo;
                for (int i = 1; i < f.mark_count; i++) {
                    const Vec3 a = f.marks[i].at;
                    lo = Vec3{std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)}, hi = Vec3{std::max(hi.x, a.x), std::max(hi.y, a.y), std::max(hi.z, a.z)};
                }
                mid = (lo + hi) * 0.5f;
            }
            const Vec3 look = mid - Vec3{0, 1.62f, 0};
            for (int e = 0; e < 2; e++) {
                std::vector<unsigned char> behind(static_cast<size_t>(kCell * kCell) * 4), seen;
                scene(behind, night != 0, dist, at, e == 0 ? -kEye : kEye, look);
                const Shown s = draw(f, behind, e == 0 ? -kEye : kEye, look, seen);
                check(s.dots > pic.least, far ? "far off it is seen" : "it is seen", pic.name, s.dots);
                check(s.contrast > 60, "it stands out from what is behind it", pic.name, s.contrast);
                check(!s.cut, "all of it in the picture", pic.name, s.x1);
                wide[far] = std::max(wide[far], static_cast<double>(s.x1 - s.x0));
                im.put(seen, (far * 2 + e) * (kCell + 4), night * (kCell + 4));
            }
        }
    }
    if (pic.keeps) check(wide[1] > 0.38 * wide[0], "its size to the eye is kept from near to far", pic.name, wide[1] / std::max(1.0, wide[0]));
    std::printf("%-26s near %.0f dots wide (%.1f degrees), far %.0f (%.1f degrees)\n", pic.name, wide[0], wide[0] / 25, wide[1], wide[1] / 25);
    if (out != nullptr) im.save(std::string(out) + "/" + pic.name + ".ppm");
}
// The glow of a sign ends round, as it is: nothing of it in the corners of its square (cut straight there it had four flat sides).
void round_case() {
    for (const int kind : {static_cast<int>(kMarkStraight), static_cast<int>(kMarkCue), static_cast<int>(kMarkFist), static_cast<int>(kMarkX), static_cast<int>(kMarkTime)}) {
        OverlayFrame f;
        CombatMark& m = f.marks[0];
        m.kind = kind, m.at = Vec3{0, 1.62f, -2}, m.size = 0.25f, m.alpha = 1, m.fill = 1;
        f.mark_count = 1;
        fight_colours::paint(f.marks, 1, fight_colours::Colours{0xe3262e, 0xffffff, 0x2a62ff, 0xffffff});
        std::vector<unsigned char> behind(static_cast<size_t>(kCell * kCell) * 4, 128), seen;
        draw(f, behind, 0, Vec3{0, 0, -1}, seen);
        const double whole = kCell * 0.5 / std::tan(static_cast<double>(kHalf)) * 0.25 / 2.0;  // dots from its middle to its square's side
        int out = 0, in = 0, most = 0;
        for (int y = 0; y < kCell; y++) {
            for (int x = 0; x < kCell; x++) {
                const size_t i = static_cast<size_t>(y * kCell + x) * 4;
                const int step = std::max({std::abs(seen[i] - 128), std::abs(seen[i + 1] - 128), std::abs(seen[i + 2] - 128)});
                const double r = std::hypot(x + 0.5 - kCell * 0.5, y + 0.5 - kCell * 0.5) / whole;
                if (step >= 6 && r > 1.01) out++, most = std::max(most, step);
                in += step >= 40 && r <= 1.0;
            }
        }
        check(in > 2000, "the sign is there", "round", in);
        check(out == 0, "its glow ends round, none in the corners of its square", "round", out);
        std::printf("round: sign %d, %d dots lit in its circle, %d beyond it (the most by %d)\n", kind, in, out, most);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (!open_gl()) {
        std::printf("fight_signs_gl: no GLES 3 context here: SKIPPED, nothing tested\n");
        return 0;
    }
    const char* out = std::getenv("FIGHT_SIGNS_OUT");
    if (argc < 2 || std::strstr("round", argv[1]) != nullptr) round_case();
    for (const Pic& p : kPics) {
        if (argc > 1 && std::strstr(p.name, argv[1]) == nullptr) continue;
        picture(p, out);
    }
    std::printf(g_bad ? "%d FAILED\n" : "ALL PASS\n", g_bad);
    return g_bad ? 1 : 0;
}
