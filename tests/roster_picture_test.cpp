// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 84): gl/roster_picture.h, the reader of a character's picture on the processor, held against the graphics driver's own
// decoding (ANGLE): the same blocks given to both, every dot looked at. First blocks made at random, so many that each of the format's
// five ways comes thousands of times, then every picture and every size of it in the roster's folders. Run by tools/test_mask.py:
// roster_picture_test <folder of models>...
#include <cstdint>  // (EGL asks for intptr_t)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "gl/roster_picture.h"
#include "mask_egl.h"

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    std::printf("%s %s (%g)\n", ok ? "ok   " : "FAIL ", what, v);
    g_bad += ok ? 0 : 1;
}
GLuint program() {
    const auto shader = [](GLenum kind, const char* src) {
        const GLuint s = glCreateShader(kind);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        return s;
    };
    const GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, "#version 300 es\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n"));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, "#version 300 es\nprecision highp float;\nuniform highp sampler2D t;\nout vec4 c;\nvoid main() { c = vec4(texelFetch(t, ivec2(gl_FragCoord.xy), 0).rgb, 1.0); }\n"));
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok != 0 ? p : 0;
}
// One size of a picture as the driver has it, dot by dot. Empty: it was not taken.
std::vector<std::uint8_t> drivers(GLuint prog, bool etc2, int w, int h, const std::uint8_t* d, std::size_t bytes) {
    GLuint t[2], f = 0;
    glGenTextures(2, t);
    glBindTexture(GL_TEXTURE_2D, t[1]);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    glBindTexture(GL_TEXTURE_2D, t[0]);
    if (etc2) glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB8_ETC2, w, h, 0, static_cast<GLsizei>(bytes), d);
    else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, d);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[1], 0);
    glViewport(0, 0, w, h);
    glUseProgram(prog);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    if (glGetError() != GL_NO_ERROR) out.clear();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &f);
    glDeleteTextures(2, t);
    return out;
}
// the most any colour of any dot is apart, and how many dots are
int apart(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b, long& dots) {
    if (a.size() != b.size() || a.empty()) return 999;
    int most = 0;
    for (std::size_t i = 0; i < a.size(); i += 4) {
        int d = 0;
        for (std::size_t c = 0; c < 3; c++) d = std::max(d, std::abs(a[i + c] - b[i + c]));
        most = std::max(most, d), dots += d > 0;
    }
    return most;
}
}  // namespace

int main(int argc, char** argv) {
    using namespace tvr::glx::roster;
    if (!start_gl()) return std::printf("roster_picture_test: no GL\n"), 1;
    std::printf("roster_picture_test: %s\n", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    const GLuint prog = program();
    check(prog != 0, "the program that reads dots");
    std::mt19937 r(84);
    // blocks at random: a quarter of a block's bits decide its way, so all five come up (each counted by the format's own rule)
    long ways[5] = {}, dots = 0;
    int most = 0;
    for (int n = 0; n < 8; n++) {
        constexpr int kSide = 512;
        std::vector<std::uint8_t> b(kSide / 4 * kSide / 4 * 8);
        for (std::uint8_t& x : b) x = static_cast<std::uint8_t>(r() >> 11);
        for (std::size_t i = 0; i < b.size(); i += 8) {
            const auto over = [&](std::size_t c) { const int a = b[i + c] >> 3, d = b[i + c] & 7, e = a + (d > 3 ? d - 8 : d); return e < 0 || e > 31; };
            ways[(b[i + 3] & 2) == 0 ? 0 : over(0) ? 2 : over(1) ? 3 : over(2) ? 4 : 1]++;
        }
        Picture p;
        p.etc2 = true, p.sizes = {{kSide, kSide, 0, b.size()}};
        Texels t;
        if (!texels(b, p, 4096, t)) most = 999;
        most = std::max(most, apart(t.px, drivers(prog, true, kSide, kSide, b.data(), b.size()), dots));
    }
    std::printf("      blocks: two colours %ld, one and a step %ld, T %ld, H %ld, planar %ld\n", ways[0], ways[1], ways[2], ways[3], ways[4]);
    check(ways[0] > 1000 && ways[1] > 1000 && ways[2] > 1000 && ways[3] > 1000 && ways[4] > 1000, "blocks at random: each of the format's five ways");
    check(most == 0 && dots == 0, "... every dot as the driver has it", most);
    // the pictures there are
    int files = 0, sizes = 0, bad = 0;
    for (int k = 1; k < argc; k++) {
        for (const auto& e : std::filesystem::directory_iterator(argv[k])) {
            if (e.path().extension() != ".pic") continue;
            std::ifstream f(e.path(), std::ios::binary);
            const std::vector<std::uint8_t> d{std::istreambuf_iterator<char>(f), {}};
            Picture p;
            files++;
            if (!read_picture(d.data(), d.size(), p)) {
                bad++, std::printf("      %s: not read\n", e.path().filename().string().c_str());
                continue;
            }
            for (const Picture::Size& z : p.sizes) {
                Texels t;
                long off = 0;
                const bool read = texels(d, p, std::max(z.w, z.h), t) && t.w == z.w && t.h == z.h;
                const int far = read ? apart(t.px, drivers(prog, p.etc2, z.w, z.h, d.data() + z.at, z.bytes), off) : 999;
                sizes++;
                if (far != 0) bad++, std::printf("      %s at %d x %d: %ld dots apart, %d at most\n", e.path().filename().string().c_str(), z.w, z.h, off, far);
            }
        }
    }
    check(files > 20 && sizes > files && bad == 0, "every picture of the roster, every size: as the driver has it", sizes);
    std::printf("roster_picture_test: %d pictures, %d sizes: %s\n", files, sizes, g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
