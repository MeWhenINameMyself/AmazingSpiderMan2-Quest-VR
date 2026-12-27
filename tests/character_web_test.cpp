// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 87): vr/character_web.h's rules, and overlay.cpp's web shader (taken from its text by tools/test_character_web.py:
// web_shader.h) on a real GLES 3 driver (ANGLE): a web near, middling and far, before a night street, a dusk sky and a lit wall.
// Without the shine every picture is the old shader's bit for bit; Venom's web is black and still seen everywhere.
#include <cstdint>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "vr/character_web.h"
#include "web_shader.h"  // kVs, kFs, kOldFs

namespace {
int g_checks = 0, g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    g_checks++;
    if (!ok) g_bad++, std::printf("FAIL: %s (%g)\n", what, v);
}
constexpr int kW = 480, kH = 150;
GLuint program(const char* fs) {
    GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char* t = i ? fs : kVs;
        glShaderSource(s, 1, &t, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2000];
            glGetShaderInfoLog(s, sizeof log, nullptr, log);
            std::printf("%s\n", log);
        }
        check(ok != 0, "the shader compiles");
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    return p;
}
struct V { float clip[4], more[4]; };
// a web lying across the picture at height y (dots), half as thick as `half` dots, `metres` long
void web(GLuint prog, float y, float half, float metres, tvr::SilkLook look) {
    const float cy = y / kH * 2 - 1, hy = half / kH * 2;
    V v[4];
    for (int i = 0; i < 4; i++) {
        const float x = i < 2 ? -0.98f : 0.98f, side = (i & 1) ? 1.0f : -1.0f;
        const V one = {{x, cy + side * hy, 0, 1}, {1.0f, side, i < 2 ? 0.0f : metres, 1.0f}};
        v[i] = one;
    }
    glUseProgram(prog);
    glUniform3f(glGetUniformLocation(prog, "u_silk"), ((look.rgb >> 16) & 255) / 255.f, ((look.rgb >> 8) & 255) / 255.f, (look.rgb & 255) / 255.f);
    glUniform1f(glGetUniformLocation(prog, "u_sheen"), look.sheen);
    glUniform1f(glGetUniformLocation(prog, "u_lay"), 95.0f);  // (item 104: a web's own twist, as overlay.cpp sets it for all but the cable)
    glUniform1i(glGetUniformLocation(prog, "u_hide"), 0);
    glUniform1i(glGetUniformLocation(prog, "u_depth"), 0);
    glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0), glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(V), nullptr);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(V), reinterpret_cast<void*>(16));
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
const float kBacks[3][3] = {{0.035f, 0.040f, 0.060f}, {0.62f, 0.50f, 0.46f}, {0.30f, 0.27f, 0.24f}};  // night street, dusk sky, lit wall
const char* kBackNames[3] = {"night", "dusk", "wall"};
struct Place { float y, half, metres; };
const Place kPlaces[3] = {{112, 17, 0.32f}, {58, 5, 1.6f}, {20, 1.6f, 9.0f}};  // near the hand, some metres off, far
std::vector<unsigned char> draw(GLuint prog, int back, tvr::SilkLook look) {
    glClearColor(kBacks[back][0], kBacks[back][1], kBacks[back][2], 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    for (const Place& p : kPlaces) web(prog, p.y, p.half, p.metres, look);
    std::vector<unsigned char> px(kW * kH * 4);
    glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    return px;
}
float light(const std::vector<unsigned char>& px, int x, int y) {
    const unsigned char* p = &px[(y * kW + x) * 4];
    return (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
}
}  // namespace

int main(int argc, char** argv) {
    using tvr::silk_look;
    // the rules
    for (unsigned suit : {0xffffffu, 0x74d0ffu, 0xeeffacu, 0x762f2fu, 0xffd79du, 0xfff8a5u, 0xff0000u, 0x161640u}) {
        const auto s = silk_look(suit, false, 0x101014, 0);
        check(s.rgb == suit && s.sheen == 0.0f, "Spider-Man's suit keeps its web, no shine", suit);
        const auto v = silk_look(suit, true, 0x101014, 0);
        check(v.rgb == 0x101014 && v.sheen == 1.0f, "Venom's web is his black, whatever suit lies under it", suit);
        const auto g = silk_look(suit, true, 0xffffff, 0);
        check(g.rgb == 0xffffff && g.sheen == 0.0f, "a character without a colour has white webs, not the hidden suit's", suit);
    }
    check(silk_look(0xffffff, true, 0x202026, 0).sheen > 0.99f, "the Symbiote character's web shines too");
    for (int i = 1; i <= tvr::kWebTintCount; i++) {
        check(silk_look(0x161640, true, 0x101014, i).rgb == tvr::kWebTints[i - 1], "his own choice wins", i);
        check(silk_look(0x161640, false, 0, i).rgb == tvr::kWebTints[i - 1], "for Spider-Man too", i);
        check((silk_look(0, false, 0, i).sheen > 0) == (i == 10), "only black shines", i);
    }
    check(silk_look(0x74d0ff, false, 0, 11).rgb == 0x74d0ff && silk_look(0x74d0ff, false, 0, -1).rgb == 0x74d0ff, "a wrong number: automatic");
    // the pictures
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, nullptr, nullptr);
    const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                         EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLConfig cfg{};
    EGLint n = 0;
    eglChooseConfig(d, ca, &cfg, 1, &n);
    const EGLint pa[] = {EGL_WIDTH, kW, EGL_HEIGHT, kH, EGL_NONE};
    EGLSurface surf = eglCreatePbufferSurface(d, cfg, pa);
    const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, cfg, EGL_NO_CONTEXT, xa);
    if (!eglMakeCurrent(d, surf, surf, ctx)) return std::printf("no GL context\n"), 2;
    glViewport(0, 0, kW, kH);
    GLuint vao = 0, vbo = 0;
    glGenVertexArrays(1, &vao), glBindVertexArray(vao);
    glGenBuffers(1, &vbo), glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLuint now = program(kFs), old = program(kOldFs);
    for (int b = 0; b < 3; b++) {
        for (unsigned suit : {0xffffffu, 0x74d0ffu, 0x762f2fu, 0xff0000u, 0x161640u}) {
            check(draw(now, b, {suit, 0}) == draw(old, b, {suit, 0}), "without the shine: the old picture to the bit", suit);
        }
        const auto black = draw(now, b, silk_look(0xffffff, true, 0x101014, 0));
        const auto flat = draw(old, b, {0x101014, 0});
        const float back = 0.299f * kBacks[b][0] + 0.587f * kBacks[b][1] + 0.114f * kBacks[b][2];
        for (int k = 0; k < 3; k++) {
            const Place& p = kPlaces[k];
            const int y0 = static_cast<int>(p.y - p.half), y1 = static_cast<int>(p.y + p.half);
            float sum = 0, apart = 0, flat_apart = 0;
            int cnt = 0;
            for (int y = y0; y <= y1; y++) for (int x = 40; x < kW - 40; x++) {
                const float l = light(black, x, y), f = light(flat, x, y);
                sum += l, cnt++;
                apart += std::fabs(l - back), flat_apart += std::fabs(f - back);
            }
            sum /= cnt, apart /= cnt, flat_apart /= cnt;
            std::printf("  %-5s place %d: the web's light %.3f (behind it %.3f), apart %.3f (flat black %.3f)\n", kBackNames[b], k, sum, back, apart, flat_apart);
            check(sum < 0.20f || sum < back * 0.62f, "Venom's web is a dark one", sum);  // (far off its edges are half the sky)
            check(apart > 0.045f, "and it is seen", apart);
            if (b == 0) check(apart > flat_apart * 1.8f, "at night far better than a flat black", apart / flat_apart);
        }
    }
    check(glGetError() == GL_NO_ERROR, "no GL error");
    if (argc > 1) {  // the sheet to look at: rows white, Symbiote suit, flat black, Venom; columns the three backs
        const tvr::SilkLook looks[4] = {{0xffffff, 0}, {0x161640, 0}, {0x101014, 0}, silk_look(0, true, 0x101014, 0)};
        std::vector<unsigned char> sheet(kW * 3 * kH * 4 * 3);
        for (int r = 0; r < 4; r++) for (int b = 0; b < 3; b++) {
            const auto px = draw(now, b, looks[r]);
            for (int y = 0; y < kH; y++) for (int x = 0; x < kW; x++)
                std::memcpy(&sheet[((r * kH + kH - 1 - y) * kW * 3 + b * kW + x) * 3], &px[(y * kW + x) * 4], 3);
        }
        if (FILE* f = std::fopen(argv[1], "wb")) {
            std::fprintf(f, "P6\n%d %d\n255\n", kW * 3, kH * 4);
            std::fwrite(sheet.data(), 1, sheet.size(), f);
            std::fclose(f);
        }
    }
    std::printf("character_web_test: %d checks, %d failed\n", g_checks, g_bad);
    return g_bad ? 1 : 0;
}
