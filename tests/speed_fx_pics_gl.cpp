// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 101): the Flash's speed effects as they are drawn: the draws tests/speed_fx_glue_test.cpp wrote down (vr/speed_fx_play.inl as it
// is), by vr/props.cpp on a real OpenGL ES 3 driver, both eyes, in a street by day and by night; pictures to look at, and what a picture can be
// asked: seen by both eyes, light alone, the middle of his view free, hidden behind his own arm. tools/test_speed_fx_pics.py
// Usage: speed_fx_pics_gl <the draws> [<folder for pictures>]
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
#include "vr/speed_fx_model.h"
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
using shapes::P3;
using shapes::Paint;

namespace {
int g_bad = 0, g_checks = 0;
void check(bool ok, const std::string& what, double v = 0) {
    g_checks++;
    if (!ok) g_bad++, std::printf("FAIL %s (%g)\n", what.c_str(), v);
}
constexpr int kN = 1280;
const float kEyeFov[2][4] = {{-0.95f, 0.75f, 0.77f, -0.92f}, {-0.75f, 0.95f, 0.77f, -0.92f}};  // (a Quest 3's)
const float* kFov = kEyeFov[0];
using Px = std::vector<unsigned char>;
GLuint g_eye = 0, g_dep = 0, g_fbo = 0;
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
Vec3 V(const P3& p) { return {p.x, p.y, p.z}; }
P3 P(const Vec3& v) { return {v.x, v.y, v.z}; }
struct Scene {
    std::string name;
    int first = 1;
    Pose head;
    Vec3 elbow[2], wrist[2], ankle[2], feet, back, street, way, up;
    std::vector<PropDraw> d;
};
// ---- the stand-in's own pictures of the world, with a depth: a plain lit program
unsigned g_prog = 0;
struct Solid { unsigned vao = 0, vbo = 0, ibo = 0; int n = 0; };
Solid solid(const PropMesh& m) {
    Solid s;
    glGenVertexArrays(1, &s.vao), glGenBuffers(1, &s.vbo), glGenBuffers(1, &s.ibo);
    glBindVertexArray(s.vao);
    glBindBuffer(GL_ARRAY_BUFFER, s.vbo), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.v.size() * sizeof(PropVertex)), m.v.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo), glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.idx.size() * 2), m.idx.data(), GL_STREAM_DRAW);
    for (unsigned i = 0; i < 3; i++) glEnableVertexAttribArray(i), glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(PropVertex), reinterpret_cast<const void*>(static_cast<size_t>(i) * 12));
    glBindVertexArray(0);
    return s.n = static_cast<int>(m.idx.size()), s;
}
void draw_solid(const Solid& s, const Pose& eye, const Vec3& sun, float bright, float amb) {
    glUseProgram(g_prog);
    const Mat4 vp = mask_projection(kFov, 0.02f, 300.0f) * mask_view_of(eye);
    glUniformMatrix4fv(glGetUniformLocation(g_prog, "u_vp"), 1, GL_FALSE, vp.m);
    glUniform4f(glGetUniformLocation(g_prog, "u_sun"), sun.x, sun.y, sun.z, bright);
    glUniform1f(glGetUniformLocation(g_prog, "u_amb"), amb);
    glBindVertexArray(s.vao), glDrawElements(GL_TRIANGLES, s.n, GL_UNSIGNED_SHORT, nullptr), glBindVertexArray(0);
}
void box(PropMesh& m, const Vec3& o, const Vec3& x, const Vec3& y, const Vec3& z, float x0, float x1, float y0, float y1, float z0, float z1, const Paint& p) {
    const auto at = [&](float a, float b, float c) { return P(o + x * a + y * b + z * c); };
    shapes::face(m, {at(x0, y0, z1), at(x1, y0, z1), at(x1, y1, z1), at(x0, y1, z1)}, p), shapes::face(m, {at(x1, y0, z1), at(x1, y0, z0), at(x1, y1, z0), at(x1, y1, z1)}, p);
    shapes::face(m, {at(x0, y0, z0), at(x0, y0, z1), at(x0, y1, z1), at(x0, y1, z0)}, p), shapes::face(m, {at(x0, y1, z1), at(x1, y1, z1), at(x1, y1, z0), at(x0, y1, z0)}, p);
    shapes::face(m, {at(x1, y0, z0), at(x0, y0, z0), at(x0, y1, z0), at(x1, y1, z0)}, p);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string pics = argc > 2 ? argv[2] : "";
    if (!start_gl()) return std::printf("speed_fx_pics_gl: NO GL HERE\n"), 1;
    glGenTextures(1, &g_eye), glGenTextures(1, &g_dep), glGenFramebuffers(1, &g_fbo);
    glBindTexture(GL_TEXTURE_2D, g_eye), glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kN, kN);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, g_dep), glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, kN, kN);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    const unsigned vs = compile(GL_VERTEX_SHADER, "#version 300 es\nlayout(location=0) in vec3 p;layout(location=1) in vec3 n;layout(location=2) in vec3 c;uniform mat4 u_vp;out vec3 vn;out vec3 vc;void main(){vn=n;vc=c;gl_Position=u_vp*vec4(p,1.0);}");
    const unsigned fs = compile(GL_FRAGMENT_SHADER, "#version 300 es\nprecision highp float;in vec3 vn;in vec3 vc;uniform vec4 u_sun;uniform float u_amb;out vec4 o;void main(){vec3 n=normalize(vn);float d=max(dot(n,u_sun.xyz),0.0);o=vec4(vc*(u_amb*(0.75+0.25*n.y)+d*u_sun.w),1.0);}");
    g_prog = glCreateProgram(), glAttachShader(g_prog, vs), glAttachShader(g_prog, fs), glLinkProgram(g_prog);
    PropsView view;
    std::map<int, int> id;
    namespace fm = speed_fx_model;
    size_t tris[4] = {};
    for (int k = 0; k < 4; k++) {
        PropMesh a = fm::arm_bolt(k), b = fm::stroke(k), c = fm::crackle(k);
        tris[0] = std::max(tris[0], a.idx.size() / 3), tris[1] = std::max(tris[1], b.idx.size() / 3), tris[2] = std::max(tris[2], c.idx.size() / 3);
        id[k] = view.add(std::move(a)), id[10 + k] = view.add(std::move(b)), id[20 + k] = view.add(std::move(c));
    }
    tris[3] = fm::trail().idx.size() / 3;
    id[30] = view.add(fm::line()), id[31] = view.add(fm::trail());
    std::printf("triangles: round an arm %zu, a stroke %zu, under a foot %zu, a trail %zu, a line %zu\n", tris[0], tris[1], tris[2], tris[3], fm::line().idx.size() / 3);
    std::vector<Scene> all;
    std::ifstream in(argv[1]);
    for (std::string word; in >> word && word == "scene";) {
        Scene s;
        int n = 0;
        const auto v = [&](Vec3& q) { in >> q.x >> q.y >> q.z; };
        in >> s.name >> s.first, v(s.head.position), in >> s.head.orientation.x >> s.head.orientation.y >> s.head.orientation.z >> s.head.orientation.w;
        for (int h = 0; h < 2; h++) v(s.elbow[h]), v(s.wrist[h]), v(s.ankle[h]);
        v(s.feet), v(s.back), v(s.street), v(s.way), v(s.up), in >> n;
        for (int i = 0; i < n; i++) {
            PropDraw d;
            int k = 0, light = 0, over = 0;
            in >> k;
            for (float& x : d.lin) in >> x;
            for (float& x : d.off) in >> x;
            for (float& x : d.tint) in >> x;
            in >> d.alpha >> light >> over >> d.group;
            check(id.count(k) == 1, s.name + ": a mesh nobody knows", k);
            d.mesh = id.count(k) ? id[k] : 0, d.light = light != 0, d.over = over != 0;
            s.d.push_back(d);
        }
        all.push_back(std::move(s));
    }
    check(all.size() >= 20, "the scenes", static_cast<double>(all.size()));
    MaskDepth depth;
    depth.on = true, depth.texture = g_dep, depth.forward = -1, depth.scale = 1;
    {  // (its rows are the same for both eyes: near and far)
        const Mat4 p = mask_projection(kFov, 0.02f, 300.0f);
        depth.rows[0] = p.at(2, 2), depth.rows[1] = p.at(2, 3), depth.rows[2] = p.at(3, 2), depth.rows[3] = p.at(3, 3);
    }
    for (const Scene& s : all) {
        // his body as the room has it, and the street under him
        PropMesh him, town;
        const Paint red{0.52f, 0.045f, 0.05f, 0, 0}, gold{0.80f, 0.55f, 0.10f, 0, 0};
        const Vec3 up = (s.up - s.street) * (1 / std::max(1e-3f, quest::length(s.up - s.street))), way = (s.way - s.street) * (1 / std::max(1e-3f, quest::length(s.way - s.street)));
        const Vec3 aside{way.y * up.z - way.z * up.y, way.z * up.x - way.x * up.z, way.x * up.y - way.y * up.x};
        for (int h = 0; h < 2; h++) {
            const Vec3 out = (s.wrist[h] - s.elbow[h]) * (1 / quest::length(s.wrist[h] - s.elbow[h]));
            shapes::bar(him, {P(s.elbow[h]), P(s.elbow[h] + (s.wrist[h] - s.elbow[h]) * 0.35f), P(s.wrist[h])}, 0.043f, 0.039f, 16, true, red);
            shapes::bar(him, {P(s.wrist[h] - out * 0.015f), P(s.wrist[h] + out * 0.015f)}, 0.045f, 0.041f, 16, true, gold);
            shapes::bar(him, {P(s.wrist[h]), P(s.wrist[h] + out * 0.06f), P(s.wrist[h] + out * 0.11f), P(s.wrist[h] + out * 0.15f)}, 0.042f, 0.022f, 12, true, red, P(up));
            const Vec3 lean = way * (s.first ? -0.20f : 0.0f), sh = s.back + lean + up * (s.first ? 0.05f : 0.14f) + aside * (h == 0 ? -0.19f : 0.19f), hip = s.feet + up * 0.92f + aside * (h == 0 ? -0.09f : 0.09f), knee = (hip + s.ankle[h]) * 0.5f + way * 0.12f;
            shapes::bar(him, {P(sh), P(s.elbow[h])}, 0.055f, 0.055f, 14, true, red);
            shapes::bar(him, {P(hip), P(knee)}, 0.080f, 0.080f, 14, true, red), shapes::bar(him, {P(knee), P(s.ankle[h])}, 0.052f, 0.052f, 14, true, red), shapes::bar(him, {P(s.ankle[h] - way * 0.05f - up * 0.04f), P(s.ankle[h] + way * 0.18f - up * 0.05f)}, 0.045f, 0.035f, 10, true, gold);
        }
        const Vec3 back = way * (s.first ? -0.20f : 0.0f);  // (in his own eyes his chest is behind them, as the game's body is)
        shapes::bar(him, {P(s.feet + back * 0.3f + up * 0.90f), P(s.feet + back * 0.7f + up * 1.12f), P(s.feet + back + up * (s.first ? 1.34f : 1.45f))}, 0.165f, 0.115f, 18, true, red, P(aside));
        if (!s.first) shapes::bar(him, {P(s.feet + up * 1.52f), P(s.feet + up * 1.78f)}, 0.085f, 0.105f, 14, true, red);
        // the street: it stands, he went along it
        const float gone = (s.feet.x - s.street.x) * way.x + (s.feet.y - s.street.y) * way.y + (s.feet.z - s.street.z) * way.z;
        const Vec3 o = s.street;
        const Paint tar{0.17f, 0.17f, 0.18f, 0, 0}, mark{0.75f, 0.74f, 0.70f, 0, 0}, walk{0.38f, 0.37f, 0.35f, 0, 0}, stone[3] = {{0.46f, 0.33f, 0.27f, 0, 0}, {0.50f, 0.46f, 0.40f, 0, 0}, {0.33f, 0.36f, 0.42f, 0, 0}}, glass{0.14f, 0.18f, 0.24f, 0, 0};
        shapes::face(town, {P(o + aside * -6 + way * (gone - 30)), P(o + aside * 6 + way * (gone - 30)), P(o + aside * 6 + way * (gone + 160)), P(o + aside * -6 + way * (gone + 160))}, tar);
        for (int k = 0; k < 24; k++) {
            const float z = 6.0f * (std::floor(gone / 6.0f) + static_cast<float>(k) - 3);
            shapes::face(town, {P(o + up * 0.01f + aside * -0.08f + way * z), P(o + up * 0.01f + aside * 0.08f + way * z), P(o + up * 0.01f + aside * 0.08f + way * (z + 3)), P(o + up * 0.01f + aside * -0.08f + way * (z + 3))}, mark);
        }
        for (const float d : {-1.0f, 1.0f}) {
            box(town, o, aside, up, way, d > 0 ? 6.0f : -10.0f, d > 0 ? 10.0f : -6.0f, 0, 0.15f, gone - 30, gone + 160, walk);
            for (int k = -2; k < 9; k++) {
                const int b = static_cast<int>(std::floor(gone / 16.0f)) + k;
                const float z = 16.0f * static_cast<float>(b), h = 9.0f + 3.5f * static_cast<float>(((b * 7 + (d > 0 ? 3 : 0)) % 5 + 5) % 5), x = d > 0 ? 10.0f : -22.0f;
                box(town, o, aside, up, way, x, x + 12, 0, h, z, z + 15.4f, stone[((b + (d > 0 ? 1 : 0)) % 3 + 3) % 3]);
                for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) {
                    const float wx = d > 0 ? 10.0f : -10.0f, wy = 1.2f + 2.9f * static_cast<float>(r), wz = z + 1.2f + 3.6f * static_cast<float>(c);
                    if (wy + 1.8f < h) box(town, o, aside, up, way, wx - 0.05f, wx + 0.05f, wy, wy + 1.8f, wz, wz + 2.0f, glass);
                }
            }
        }
        const Solid a = solid(him), b = solid(town);
        const bool lit = s.name.find("stands") != std::string::npos;
        for (int night = 0; night < 2; night++) {
            PropLight light;
            light.light.ok = true;
            double dots = 0, mid[2] = {0, 0}, darker = 0, middle = 0, white = 0;
            for (int e = 0; e < 2; e++) {
                Pose eye = s.head;
                kFov = kEyeFov[e];
                eye.position = eye.position + quest::rotate(s.head.orientation, Vec3{e == 0 ? -0.032f : 0.032f, 0, 0});
                glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_eye, 0), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_dep, 0);
                glViewport(0, 0, kN, kN), glDisable(GL_SCISSOR_TEST), glDisable(GL_BLEND), glEnable(GL_DEPTH_TEST), glDepthMask(GL_TRUE), glDepthFunc(GL_LEQUAL), glColorMask(1, 1, 1, 1);
                night ? glClearColor(0.020f, 0.026f, 0.055f, 1) : glClearColor(0.56f, 0.72f, 0.92f, 1);
                glClearDepthf(1), glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                const Vec3 sun{0.45f, 0.75f, 0.48f};
                draw_solid(b, eye, sun, night ? 0.10f : 0.95f, night ? 0.30f : 0.70f), draw_solid(a, eye, sun, night ? 0.12f : 0.95f, night ? 0.34f : 0.65f);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0), glBindFramebuffer(GL_FRAMEBUFFER, 0);
                const Px back = get();
                std::vector<PropDraw> d = s.d;
                for (PropDraw& x : d) if (night) x.alpha *= 0.78f;  // (as the frame does by the light: speed_fx_play.inl)
                view.draw_eye(g_eye, kN, kN, eye, kFov, d.data(), static_cast<int>(d.size()), light, depth);
                check(view.groups == 0, s.name + ": no picture of their own", view.groups);
                const Px full = get();
                double n = 0;
                for (int y = 0; y < kN; y++) for (int x = 0; x < kN; x++) {
                    const size_t i = static_cast<size_t>(y * kN + x) * 4;
                    const int by = std::abs(full[i] - back[i]) + std::abs(full[i + 1] - back[i + 1]) + std::abs(full[i + 2] - back[i + 2]);
                    if (by < 24) continue;
                    n++, mid[e] += x, darker += full[i] < back[i] - 8, white += full[i] > 250 && full[i + 1] > 250 && full[i + 2] > 250 && back[i] < 230;
                    const double l = std::tan(kFov[0]), rr = std::tan(kFov[1]), u = std::tan(kFov[2]), b_ = std::tan(kFov[3]), dx = l + (x + 0.5) / kN * (rr - l), dy = b_ + (y + 0.5) / kN * (u - b_);
                    middle += std::atan(std::hypot(dx, dy)) * 57.3 < 24;
                }
                mid[e] /= std::max(1.0, n), dots += n;
                save(pics, s.name + (night ? "_night" : "_day") + (e == 0 ? "_L" : "_R"), full);
            }
            const double share = dots / 2 / kN / kN;
            std::printf("  %-18s %-5s %3zu draws, %5.2f %% of the view, %5.2f %% in its middle, flat white %4.1f %%, darker %4.1f %%, the eyes %.1f apart\n", s.name.c_str(), night ? "night" : "day", s.d.size(), 100 * share, 100 * middle / 2 / kN / kN, 100 * white / std::max(1.0, dots), 100 * darker / std::max(1.0, dots), mid[0] - mid[1]);
            check(dots > 60, s.name + ": seen", dots);
            check(share < (s.name.find("full") == 0 ? 0.09 : 0.05), s.name + ": he sees past it", share);
            check(night == 0 || white < 0.35 * dots, s.name + ": no flat white", white / std::max(1.0, dots));
            if (s.name.find("ahead") != std::string::npos) check(middle < 0.0008 * kN * kN, s.name + ": the middle of his view is clear", middle);
            (void)lit;
        }
        glDeleteVertexArrays(1, &a.vao), glDeleteBuffers(1, &a.vbo), glDeleteBuffers(1, &a.ibo), glDeleteVertexArrays(1, &b.vao), glDeleteBuffers(1, &b.vbo), glDeleteBuffers(1, &b.ibo);
    }
    check(glGetError() == GL_NO_ERROR && !view.failed(), "no GL error");
    std::printf("speed_fx_pics_gl: %d checks: %s\n", g_checks, g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad != 0;
}
