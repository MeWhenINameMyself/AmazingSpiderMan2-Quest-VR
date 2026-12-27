// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89b): the powers mix as it is drawn: the draws tests/mix_glue_test.cpp wrote down (vr/mix_play.inl, vr/mix_body.inl as they
// are), by vr/props.cpp on a real OpenGL ES 3 driver, both eyes, before a bright sky and a dark street; pictures to look at, and what a
// picture can be asked: seen in both eyes, never in his way, a light that only adds, no flat white. tools/test_mix_pics.py
// Usage: mix_pics_gl <the draws> [<folder for pictures>]
#include <cstdint>
#include <cstddef>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "mask_egl.h"
#include "vr/mix_model.h"
#include "vr/powers_model.h"
#include "vr/props.cpp"

namespace tvr {
void logf(int level, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::printf("      log %d: ", level), std::vprintf(fmt, ap), std::printf("\n");
    va_end(ap);
}
double now_seconds() { return 0; }
}  // namespace tvr
using namespace tvr;
using quest::Pose;
using quest::Vec3;

namespace {
int g_bad = 0, g_checks = 0;
void check(bool ok, const std::string& what, double v = 0) {
    g_checks++;
    if (!ok) g_bad++, std::printf("FAIL %s (%g)\n", what.c_str(), v);
}
constexpr int kN = 1024;
const float kFov[4] = {-0.80f, 0.80f, 0.80f, -0.80f};
using Px = std::vector<unsigned char>;
GLuint g_eye = 0, g_fbo = 0;
Px get() {
    Px p(static_cast<size_t>(kN) * kN * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_eye, 0);
    glReadPixels(0, 0, kN, kN, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return p;
}
void save(const std::string& dir, const std::string& name, const Px& p) {
    if (dir.empty()) return;
    std::ofstream f(dir + "/" + name + ".ppm", std::ios::binary);
    f << "P6 " << kN << " " << kN << " 255\n";
    for (int y = kN - 1; y >= 0; y--) for (int x = 0; x < kN; x++) f.write(reinterpret_cast<const char*>(&p[static_cast<size_t>(y * kN + x) * 4]), 3);
}
struct Scene {
    std::string name;
    Vec3 hand[2], man;
    int has = 0;
    std::vector<PropDraw> d;
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string pics = argc > 2 ? argv[2] : "";
    if (!start_gl()) return std::printf("mix_pics_gl: NO GL HERE\n"), 1;
    glGenTextures(1, &g_eye), glGenFramebuffers(1, &g_fbo);
    glBindTexture(GL_TEXTURE_2D, g_eye);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kN, kN);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    PropsView view;
    std::map<int, int> id;
    namespace mm = mix_model;
    const auto add = [&](int k, PropMesh m) { id[k] = view.add(std::move(m)); };
    add(0, mm::orb()), add(1, mm::puff(0)), add(2, mm::puff(1)), add(3, mm::beam()), add(4, mm::signs()), add(5, mm::disc()), add(6, mm::rocket()), add(7, mm::disc(true));
    add(10, mm::air()), add(11, mm::disc()), add(12, mm::limb()), add(13, mm::fist()), add(14, mm::disc(true));
    for (int k = 0; k < 4; k++) add(20 + k, powers_model::bolt(k));
    // ---- the world behind it: a man, two hands, a street
    PropMesh man, mitt, wall, road;
    const shapes::Paint cloth{0.30f, 0.33f, 0.40f, 0.10f, 0}, skin{0.55f, 0.40f, 0.32f, 0.10f, 0}, red{0.45f, 0.05f, 0.06f, 0.20f, 0}, stone{0.34f, 0.32f, 0.30f, 0.05f, 0}, glass{0.16f, 0.20f, 0.26f, 0.40f, 0}, tar{0.12f, 0.12f, 0.13f, 0.10f, 0};
    shapes::bar(man, {{0, 0.92f, 0}, {0, 1.22f, 0}, {0, 1.46f, 0}}, 0.34f, 0.22f, 16, true, cloth, {1, 0, 0}), shapes::bar(man, {{0, 1.52f, 0}, {0, 1.76f, 0}}, 0.17f, 0.20f, 14, true, skin);
    for (const float s : {-1.0f, 1.0f}) shapes::bar(man, {{0.09f * s, 0.92f, 0}, {0.12f * s, 0.02f, 0}}, 0.14f, 0.14f, 12, true, cloth), shapes::bar(man, {{0.21f * s, 1.42f, 0}, {0.30f * s, 1.10f, 0.05f}, {0.20f * s, 1.18f, 0.28f}}, 0.09f, 0.09f, 10, true, cloth);
    shapes::bar(mitt, {{0, 0, -0.045f}, {0, 0, 0.0f}, {0, 0, 0.05f}}, 0.085f, 0.07f, 12, true, red, {0, 1, 0}), shapes::bar(mitt, {{0, -0.01f, 0.05f}, {0, -0.05f, 0.30f}}, 0.06f, 0.06f, 12, true, red);
    const auto box = [](PropMesh& m, shapes::P3 a, shapes::P3 b, const shapes::Paint& p) {
        shapes::face(m, {{a.x, a.y, b.z}, {b.x, a.y, b.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}}, p), shapes::face(m, {{b.x, a.y, b.z}, {b.x, a.y, a.z}, {b.x, b.y, a.z}, {b.x, b.y, b.z}}, p);
        shapes::face(m, {{a.x, a.y, a.z}, {a.x, a.y, b.z}, {a.x, b.y, b.z}, {a.x, b.y, a.z}}, p), shapes::face(m, {{a.x, b.y, b.z}, {b.x, b.y, b.z}, {b.x, b.y, a.z}, {a.x, b.y, a.z}}, p);
    };
    for (const float s : {-1.0f, 1.0f}) {
        for (int k = 0; k < 5; k++) {
            const float z = -6 - 9.0f * static_cast<float>(k), h = 6 + 3.0f * static_cast<float>((k * 7 + (s > 0 ? 3 : 0)) % 4), x0 = s > 0 ? 4.5f : -9.5f;
            box(wall, {x0, 0, z - 8}, {x0 + 5, h, z}, stone);
            for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) {
                const float wx = s > 0 ? x0 - 0.02f : x0 + 5.02f, wy = 1 + 1.9f * static_cast<float>(r), wz = z - 7 + 2.4f * static_cast<float>(c);
                box(wall, {wx - 0.03f, wy, wz}, {wx + 0.03f, wy + 1.2f, wz + 1.3f}, glass);
            }
        }
    }
    shapes::face(road, {{-40, 0, 3}, {40, 0, 3}, {40, 0, -120}, {-40, 0, -120}}, tar);
    const int body = view.add(std::move(man)), fist = view.add(std::move(mitt)), walls = view.add(std::move(wall)), street = view.add(std::move(road));
    PropDraw one;
    prop_place(one, Pose{{0, 0, 0}, {0, 0, 0, 1}});
    // ---- the scenes
    std::vector<Scene> all;
    std::ifstream in(argv[1]);
    for (std::string word; in >> word && word == "scene";) {
        Scene s;
        int n = 0;
        in >> s.name >> s.hand[0].x >> s.hand[0].y >> s.hand[0].z >> s.hand[1].x >> s.hand[1].y >> s.hand[1].z >> s.has >> s.man.x >> s.man.y >> s.man.z >> n;
        for (int i = 0; i < n; i++) {
            PropDraw d;
            int k = 0, light = 0;
            in >> k;
            for (float& v : d.lin) in >> v;
            for (float& v : d.off) in >> v;
            for (float& v : d.tint) in >> v;
            in >> d.alpha >> light >> d.group;
            check(id.count(k) == 1, s.name + ": a mesh nobody knows", k);
            d.mesh = id.count(k) ? id[k] : 0, d.light = light != 0;
            s.d.push_back(d);
        }
        all.push_back(std::move(s));
    }
    check(all.size() > 40, "the scenes", static_cast<double>(all.size()));
    const MaskDepth none;
    for (const Scene& s : all) {
        for (int night = 0; night < 2; night++) {
            PropLight light;
            light.light.ok = true;
            const float sun[3] = {0.45f, 0.75f, 0.48f};
            std::memcpy(light.sun, sun, sizeof sun);
            Px back[2], full[2];
            double mid[2] = {0, 0}, dots = 0, white = 0, darker = 0, lo_x = kN, hi_x = 0, lo_y = kN, hi_y = 0;
            for (int e = 0; e < 2; e++) {
                Pose eye;
                eye.position = Vec3{e == 0 ? -0.032f : 0.032f, 1.62f, 0};
                glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_eye, 0);
                glDisable(GL_SCISSOR_TEST), glColorMask(1, 1, 1, 1);
                night ? glClearColor(0.030f, 0.035f, 0.060f, 1) : glClearColor(0.60f, 0.76f, 0.95f, 1);
                glClear(GL_COLOR_BUFFER_BIT), glBindFramebuffer(GL_FRAMEBUFFER, 0);
                std::vector<PropDraw> world;
                const float dim = night ? 0.13f : 1.0f;
                const auto put_ = [&](int mesh, const Vec3& at, int group) {
                    PropDraw d = one;
                    d.mesh = mesh, d.off[0] = at.x, d.off[1] = at.y, d.off[2] = at.z, d.group = group;
                    for (float& t : d.tint) t = dim * (mesh == street && !night ? 2.6f : mesh == walls && !night ? 1.7f : 1.0f);
                    world.push_back(d);
                };
                put_(street, {}, 200), view.draw_eye(g_eye, kN, kN, eye, kFov, world.data(), 1, light, none);
                world.clear(), put_(walls, {}, 201), view.draw_eye(g_eye, kN, kN, eye, kFov, world.data(), 1, light, none);
                world.clear();
                if (s.has) put_(body, Vec3{s.man.x, 0, s.man.z}, 202);
                for (const Vec3& h : s.hand) put_(fist, h, 203);
                view.draw_eye(g_eye, kN, kN, eye, kFov, world.data(), static_cast<int>(world.size()), light, none);
                back[e] = get();
                view.draw_eye(g_eye, kN, kN, eye, kFov, s.d.data(), static_cast<int>(s.d.size()), light, none);
                full[e] = get();
                double n = 0;
                for (int y = 0; y < kN; y++) for (int x = 0; x < kN; x++) {
                    const size_t i = static_cast<size_t>(y * kN + x) * 4;
                    const int d = full[e][i] - back[e][i] + full[e][i + 1] - back[e][i + 1] + full[e][i + 2] - back[e][i + 2];
                    if (std::abs(full[e][i] - back[e][i]) + std::abs(full[e][i + 1] - back[e][i + 1]) + std::abs(full[e][i + 2] - back[e][i + 2]) < 24) continue;
                    n++, mid[e] += x, darker += d < -12;
                    white += full[e][i] > 250 && full[e][i + 1] > 250 && full[e][i + 2] > 250;
                    if (e == 0) lo_x = std::min<double>(lo_x, x), hi_x = std::max<double>(hi_x, x), lo_y = std::min<double>(lo_y, y), hi_y = std::max<double>(hi_y, y);
                }
                mid[e] /= std::max(1.0, n), dots += n;
                save(pics, s.name + (night ? "_night" : "_day") + (e == 0 ? "_L" : "_R"), full[e]);
            }
            const double wide = (hi_x - lo_x) / (kN / 2.0) * std::tan(0.80) * 57.3, share = dots / 2 / kN / kN;
            std::printf("  %-22s %-5s %3zu draws, %5.2f %% of the view, %5.1f degrees wide, white %4.1f %%, darker %4.1f %%, the eyes %.1f apart\n", s.name.c_str(), night ? "night" : "day", s.d.size(), 100 * share, wide, 100 * white / std::max(1.0, dots),
                        100 * darker / std::max(1.0, dots), mid[0] - mid[1]);
            if (s.name.find("fades") == std::string::npos) check(dots > 60 && mid[0] >= mid[1] - 0.5, s.name + ": seen, by both eyes where it is", dots);
            if (night) check(white < 0.35 * dots, s.name + ": no flat white", white / std::max(1.0, dots));
            if (s.name.find("_hand") != std::string::npos || s.name.find("_whole") != std::string::npos) check(share < 0.12, s.name + ": he sees past it", share);
        }
    }
    check(glGetError() == GL_NO_ERROR && !view.failed(), "no GL error");
    std::printf("mix_pics_gl: %d checks: %s\n", g_checks, g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad != 0;
}
