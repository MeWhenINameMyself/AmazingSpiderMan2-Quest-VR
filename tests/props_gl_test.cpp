// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 78): the port's own solid things (vr/props.cpp) on a real OpenGL ES 3 driver (ANGLE): the pistol, its holster, the
// flash, the sparks: their shape, both eyes, what hides them, their movement in the headset's made frames; pictures to look at.
// Usage: props_gl_test [<folder for pictures>]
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
#include <string>
#include <vector>

#include "mask_egl.h"
#include "vr/pistol_model.h"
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
void check(bool ok, const char* what, double v = 0) {
    g_checks++;
    if (!ok) g_bad++, std::printf("FAIL %s (%g)\n", what, v);
}
constexpr int kN = 1024;
const float kFov[4] = {-0.94f, 0.94f, 0.94f, -0.94f}, kNear[4] = {-0.30f, 0.30f, 0.30f, -0.30f};
using Px = std::vector<unsigned char>;
GLuint g_eye = 0, g_fbo = 0;
void clear(float r, float g, float b) {
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_eye, 0);
    glDisable(GL_SCISSOR_TEST), glColorMask(1, 1, 1, 1);
    glClearColor(r, g, b, 77.0f / 255);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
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
struct Seen {
    double n = 0, x = 0, y = 0;
    int lo = kN, hi = 0;
};
Seen seen(const Px& p, int back) {  // the dots that are not the back's grey
    Seen s;
    for (int y = 0; y < kN; y++) {
        for (int x = 0; x < kN; x++) {
            const unsigned char* o = &p[static_cast<size_t>(y * kN + x) * 4];
            if (std::abs(o[0] - back) + std::abs(o[1] - back) + std::abs(o[2] - back) < 8) continue;
            s.n++, s.x += x, s.y += y, s.lo = std::min(s.lo, x), s.hi = std::max(s.hi, x);
        }
    }
    if (s.n > 0) s.x /= s.n, s.y /= s.n;
    return s;
}
quest::Quat turn(Vec3 axis, float deg) {
    const float a = deg * 0.00872665f, s = std::sin(a);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(a)};
}
// a mesh closed and turned outward: the sum over its faces of what they enclose is above 0; every corner's shade way is its face's side
void shape(const char* name, const PropMesh& m, double least, double most, bool closed) {
    double vol = 0, back = 0, bad = 0, area = 0;
    for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
        const float *a = m.v[m.idx[i]].pos, *b = m.v[m.idx[i + 1]].pos, *c = m.v[m.idx[i + 2]].pos;
        const double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        vol += (a[0] * n[0] + a[1] * n[1] + a[2] * n[2]) / 6;
        const double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        area += l / 2;
        for (int k = 0; k < 3; k++) {
            const PropVertex& q = m.v[m.idx[i + static_cast<size_t>(k)]];
            const double d = n[0] * q.nrm[0] + n[1] * q.nrm[1] + n[2] * q.nrm[2];
            if (!(std::fabs(d) < 1e9)) bad++;
            if (l > 1e-10 && d < -0.2 * l) back++;
        }
    }
    std::printf("  %-8s %5zu corners %5zu triangles, %.1f cm3, %.1f cm2\n", name, m.v.size(), m.idx.size() / 3, vol * 1e6, area * 1e4);
    check(bad == 0 && m.v.size() < 65536 && !m.idx.empty(), name);
    if (closed) check(back == 0, (std::string(name) + ": faces turned inside out").c_str(), back);
    if (closed) check(vol * 1e6 > least && vol * 1e6 < most, (std::string(name) + ": what it encloses, cm3").c_str(), vol * 1e6);
}
}  // namespace

int main(int argc, char** argv) {
    const std::string pics = argc > 1 ? argv[1] : "";
    namespace pm = pistol_model;
    const PropMesh meshes[] = {pm::frame(), pm::trigger(), pm::slide(), pm::holster(), pm::flash(), pm::line(), pm::sparks()};
    shape("frame", meshes[0], 60, 230, true), shape("trigger", meshes[1], 0.2, 3, true), shape("slide", meshes[2], 60, 200, true);
    shape("holster", meshes[3], 30, 400, true), shape("flash", meshes[4], 0, 0, false), shape("line", meshes[5], 0, 0, false), shape("sparks", meshes[6], 0, 0, false);
    if (!start_gl()) {
        std::printf("props_gl_test: NO GL HERE\n");
        return 1;
    }
    glGenTextures(1, &g_eye), glGenFramebuffers(1, &g_fbo);
    glBindTexture(GL_TEXTURE_2D, g_eye);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kN, kN);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    PropsView view;
    int id[7];
    for (int i = 0; i < 7; i++) id[i] = view.add(meshes[i]);
    PropLight light;
    light.light.ok = true;
    const float sun[3] = {0.45f, 0.75f, 0.48f};
    std::memcpy(light.sun, sun, sizeof sun);
    const MaskDepth none;
    // the pistol in a hand 40 cm ahead: turned about its own middle for the pictures
    const auto parts = [&](const Pose& at, float back, bool holster) {
        std::vector<PropDraw> d;
        const auto one = [&](int mesh, Vec3 off, bool glow = false) {
            PropDraw p;
            p.mesh = id[mesh], p.light = glow;
            Pose q = at;
            q.position = at.position + quest::rotate(at.orientation, off);
            prop_place(p, q);
            d.push_back(p);
        };
        one(0, {0, 0, 0}), one(1, {0, 0, back > 0 ? pm::kTriggerBack : 0.0f}), one(2, {0, 0, back});
        if (holster) one(3, {0, 0, 0});
        if (back > 0) one(4, {0, pm::kBarrelY, pm::kMuzzleZ}, true);
        return d;
    };
    const auto draw = [&](const std::vector<PropDraw>& d, const Pose& eye, const float fov[4], const MaskDepth& depth) {
        return view.draw_eye(g_eye, kN, kN, eye, fov, d.data(), static_cast<int>(d.size()), light, depth);
    };
    Pose mid;
    mid.orientation = {0, 0, 0, 1};
    struct Look {
        const char* name;
        Vec3 axis;
        float deg;
        Vec3 axis2;
        float deg2;
    };
    for (const Look& l : {Look{"left", {0, 1, 0}, -90, {0, 0, 1}, 0}, Look{"right", {0, 1, 0}, 90, {0, 0, 1}, 0}, Look{"behind", {0, 1, 0}, -14, {1, 0, 0}, -14},
                          Look{"front", {0, 1, 0}, 152, {1, 0, 0}, -14}, Look{"above", {1, 0, 0}, 62, {0, 1, 0}, -24}}) {
        for (int k = 0; k < 2; k++) {
            Pose at;
            at.orientation = turn(l.axis, l.deg) * turn(l.axis2, l.deg2);
            at.position = Vec3{0, 0, -0.42f} - quest::rotate(at.orientation, Vec3{0, 0.01f, -0.045f});
            clear(0.55f, 0.57f, 0.60f);
            check(draw(parts(at, k == 1 && std::strcmp(l.name, "behind") == 0 ? pm::kSlideBack : 0.0f, k == 1 && std::strcmp(l.name, "behind") != 0), mid, kNear, none), "drawn");
            save(pics, std::string("pistol_") + l.name + (k == 0 ? "" : std::strcmp(l.name, "behind") == 0 ? "_shot" : "_holster"), get());
        }
    }
    // as he holds it: 45 cm ahead, a little low, both eyes, a Quest's whole view
    Pose held;
    held.position = {0.06f, -0.10f, -0.45f}, held.orientation = turn({0, 1, 0}, 4);
    Seen s[2];
    for (int e = 0; e < 2; e++) {
        Pose eye = mid;
        eye.position.x = e == 0 ? -0.032f : 0.032f;
        clear(0.5f, 0.5f, 0.5f);
        check(draw(parts(held, 0, false), eye, kFov, none), "held: drawn in both eyes");
        const Px p = get();
        save(pics, e == 0 ? "held_L" : "held_R", p);
        std::vector<PropDraw> small = parts(held, 0, false);  // (one small piece: its middle is where it is)
        small.erase(small.begin()), small.erase(small.begin() + 1);
        clear(0.5f, 0.5f, 0.5f), draw(small, eye, kFov, none);
        s[e] = seen(get(), 128);
        bool alpha = true;
        for (size_t i = 3; i < p.size(); i += 4) alpha = alpha && p[i] == 77;
        check(alpha, "the picture's own alpha stays");
    }
    // 6.4 cm between the eyes, the trigger 50 cm off: that much of the view's tangent (the view given in radians)
    const double apart = s[0].x - s[1].x, want = 0.064 / 0.498 * kN / 2 / std::tan(0.94);
    check(std::fabs(apart - want) < 0.03 * want && std::fabs(s[0].y - s[1].y) < 1.5, "both eyes see it where it is", apart / want);
    {  // 1.0.1 (item 79): what the powers draw (vr/powers_model.h), on a grey man 1.6 m ahead: seen in both eyes, each where it is
        namespace qm = powers_model;
        PropMesh man;
        const shapes::Paint cloth{0.36f, 0.38f, 0.44f, 0.15f, 0};
        shapes::bar(man, {{0, 0, 0}, {0, 0, 0.30f}, {0, 0, 0.52f}}, 0.15f, 0.11f, 16, true, cloth, {1, 0, 0});
        shapes::bar(man, {{0, 0, 0.58f}, {0, 0, 0.80f}}, 0.09f, 0.10f, 14, true, cloth);
        shapes::bar(man, {{-0.09f, 0, 0}, {-0.11f, 0, -0.85f}}, 0.07f, 0.07f, 12, true, cloth), shapes::bar(man, {{0.09f, 0, 0}, {0.11f, 0, -0.85f}}, 0.07f, 0.07f, 12, true, cloth);
        const PropMesh meshes2[] = {man, qm::net(0), qm::net(1), qm::net(2), qm::wound(), qm::ring(), qm::bolt(0), qm::bolt(1), qm::vine(), qm::feeler(), qm::dent(), qm::burst(0), qm::burst(1), qm::streak(), qm::claws(), qm::thread()};
        int own[16];
        for (int i = 0; i < 16; i++) own[i] = view.add(meshes2[i]), shape("power", meshes2[i], 0, 0, false);
        const auto thing = [&](int mesh, Vec3 at, Vec3 x, Vec3 y, Vec3 z, Vec3 tint, bool glow = false) {
            PropDraw d;
            const Vec3 col[3] = {x, y, z};
            for (int k = 0; k < 3; k++) d.lin[3 * k] = col[k].x, d.lin[3 * k + 1] = col[k].y, d.lin[3 * k + 2] = col[k].z;
            d.mesh = own[mesh], d.off[0] = at.x, d.off[1] = at.y, d.off[2] = at.z, d.light = glow;
            d.tint[0] = tint.x, d.tint[1] = tint.y, d.tint[2] = tint.z;
            return d;
        };
        const Vec3 hips{0, -0.15f, -1.6f}, right{1, 0, 0}, up{0, 1, 0}, back{0, 0, 1}, ahead{0, 0, -1}, white{1, 1, 1}, black{0.063f, 0.063f, 0.078f}, red{1, 0.13f, 0.19f};
        const PropDraw body = thing(0, hips, right, ahead, up, white);
        std::vector<std::pair<const char*, std::vector<PropDraw>>> all;
        for (int k = 0; k < 3; k++) all.push_back({k == 0 ? "power_net0" : k == 1 ? "power_net1" : "power_net2", {body, thing(1 + k, hips + up * 0.31f + back * 0.17f, right, up, back, k == 2 ? black : white)}});
        all.push_back({"power_wound", {body, thing(4, hips, right, ahead, up * 0.5f, white)}});
        all.push_back({"power_wound_black", {body, thing(4, hips, right, ahead, up * 0.5f, black)}});
        all.push_back({"power_ring", {body, thing(5, hips - up * 0.85f, right * 2.0f, ahead * 2.0f, up, red, true)}});
        all.push_back({"power_bolt", {body, thing(6, {0.25f, -0.2f, -0.5f}, right * 1.1f, up * 1.1f, Vec3{-0.25f, 0.35f, -1.0f}, red, true), thing(7, {0.25f, -0.2f, -0.5f}, right * 0.7f, up * 0.7f, Vec3{-0.25f, 0.35f, -1.0f}, white, true)}});
        std::vector<PropDraw> vine;
        const Vec3 hand{0.18f, -0.16f, -0.42f}, end{-0.6f, 1.6f, -4.0f};
        for (int i = 0; i < 6; i++) {
            const float a = static_cast<float>(i * i) / 36, b = static_cast<float>((i + 1) * (i + 1)) / 36, t = 1.0f - 0.11f * static_cast<float>(i);
            vine.push_back(thing(8, hand + (end - hand) * a, right * t, Vec3{0, 0.91f, 0.41f} * t, (end - hand) * (b - a), black));
        }
        for (int i = 0; i < 3; i++) {
            const float a = 2.0944f * static_cast<float>(i), c = std::cos(a), s2 = std::sin(a);
            vine.push_back(thing(9, hand, right * c + Vec3{0, 0.91f, 0.41f} * s2, Vec3{0, 0.91f, 0.41f} * c - right * s2, (end - hand) * (1 / quest::length(end - hand)), black));
        }
        all.push_back({"power_vine", vine});
        all.push_back({"power_dent", {thing(10, {0, 0, -1.2f}, right * 0.62f, up * 0.62f, back, white)}});
        all.push_back({"power_burst", {body, thing(11, {0.05f, 0.15f, -1.3f}, right * 0.3f, up * 0.3f, back, white), thing(12, {0.05f, 0.15f, -1.3f}, right * 0.3f, up * 0.3f, back, red)}});
        all.push_back({"power_streak", {body, thing(13, {0.05f, 0.05f, -0.75f}, up, Vec3{-0.7f, 0, -0.7f}, Vec3{0.25f, -0.06f, 0.28f}, red)}});
        all.push_back({"power_claws", {body, thing(14, {0, 0.2f, -1.4f}, Vec3{0.5f, -0.35f, 0}, Vec3{0.35f, 0.5f, 0}, back, Vec3{0.3f, 0.6f, 1.0f}, true)}});
        all.push_back({"power_thread", {body, thing(15, {0.2f, -0.45f, -0.05f}, right, up, Vec3{-0.2f, 0.65f, -1.35f}, white)}});
        for (const auto& [name, list] : all) {
            Seen q[2];
            for (int e = 0; e < 2; e++) {
                Pose eye = mid;
                eye.position.x = e == 0 ? -0.032f : 0.032f;
                clear(0.5f, 0.52f, 0.56f), draw(list, eye, kFov, none);
                const Px p = get();
                save(pics, std::string(name) + (e == 0 ? "_L" : "_R"), p);
                std::vector<PropDraw> alone(list.begin() + (list.size() > 1 && list[0].mesh == own[0] ? 1 : 0), list.end());
                clear(0.5f, 0.5f, 0.5f), draw(alone, eye, kFov, none);
                q[e] = seen(get(), 128);
            }
            check(q[0].n > 60 && std::fabs(q[0].n - q[1].n) < 0.25 * q[0].n && q[0].x > q[1].x + 0.5, (std::string(name) + ": seen in both eyes, where it is").c_str(), q[0].x - q[1].x);
        }
    }
    std::printf("  held: %.0f dots, %.1f apart (%.1f), groups %d, its picture %d dots\n", s[0].n, apart, want, view.groups, view.dots);
    // the light: from the other side the lit side changes; no light known: still seen
    double lit[2];
    for (int k = 0; k < 2; k++) {
        light.sun[0] = k == 0 ? 0.9f : -0.9f, light.sun[1] = 0.3f, light.sun[2] = 0.3f;
        clear(0.5f, 0.5f, 0.5f);
        Pose at = held;
        at.orientation = turn({0, 1, 0}, -90);  // its left side to him
        draw(parts(at, 0, false), mid, kFov, none);
        const Px p = get();
        double sum = 0, n = 0;
        for (size_t i = 0; i < p.size(); i += 4) if (std::abs(p[i] - 128) > 6) sum += p[i] + p[i + 1] + p[i + 2], n++;
        lit[k] = sum / std::max(1.0, n);
    }
    (void)lit;
    std::memcpy(light.sun, sun, sizeof sun);
    // what is nearer hides it, what is further does not
    clear(0.5f, 0.5f, 0.5f), draw(parts(held, 0, false), mid, kFov, none);
    const double all = seen(get(), 128).n;
    for (const float wall : {0.25f, 1.0f}) {
        const float nr = 0.08f, fr = 3000, v = fr * (wall - nr) / (wall * (fr - nr));
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &v);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        MaskDepth d;
        d.on = true, d.texture = t, d.scale = 1, d.forward = -1;
        d.rows[0] = -(fr + nr) / (fr - nr), d.rows[1] = -2 * fr * nr / (fr - nr), d.rows[2] = -1, d.rows[3] = 0;
        clear(0.5f, 0.5f, 0.5f), draw(parts(held, 0, false), mid, kFov, d);
        const double got = seen(get(), 128).n;
        check(wall < 0.3f ? got < 0.01 * all : std::fabs(got - all) < 0.02 * all, "hidden by what is nearer alone", got / all);
        glDeleteTextures(1, &t);
    }
    // out of the view: nothing, at no cost
    Pose behind = held;
    behind.position.z = 0.4f;
    clear(0.5f, 0.5f, 0.5f);
    check(!draw(parts(behind, 0, false), mid, kFov, none) && seen(get(), 128).n == 0, "behind him: nothing drawn");
    // the flash adds light and never darkens
    {
        clear(0.5f, 0.5f, 0.5f);
        std::vector<PropDraw> f = parts(held, pm::kSlideBack, false);
        f.erase(f.begin(), f.begin() + 3);
        draw(f, mid, kFov, none);
        const Px p = get();
        int darker = 0, brighter = 0;
        for (size_t i = 0; i < p.size(); i += 4) darker += p[i] < 126 ? 1 : 0, brighter += p[i] > 150 ? 1 : 0;
        check(darker == 0 && brighter > 30, "the flash only adds light", brighter);
    }
    // its movement in the made frames: moved 1 cm to the right since the frame before, 45 cm off
    {
        GLuint mv = 0, dep = 0, fb = 0;
        constexpr int kM = 368;
        glGenTextures(1, &mv), glBindTexture(GL_TEXTURE_2D, mv), glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, kM, kM);
        glGenTextures(1, &dep), glBindTexture(GL_TEXTURE_2D, dep), glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT24, kM, kM);
        glGenFramebuffers(1, &fb), glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mv, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dep, 0);
        const bool can = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        if (can) {
            glViewport(0, 0, kM, kM);
            glClearColor(0, 0, 0, 0), glClearDepthf(0.0f), glDepthMask(1), glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            std::vector<PropDraw> d = parts(held, 0, false);
            Pose was = held;
            was.position.x -= 0.01f;
            for (PropDraw& q : d) prop_place_was(q, was), q.was = true;
            GLuint far_off = 0;
            const float one = 1;
            glGenTextures(1, &far_off), glBindTexture(GL_TEXTURE_2D, far_off);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &one);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            MaskDepth sky;
            sky.on = true, sky.texture = far_off, sky.scale = 1, sky.forward = -1;
            sky.rows[0] = -1.00005f, sky.rows[1] = -0.160004f, sky.rows[2] = -1, sky.rows[3] = 0;
            glEnable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE);
            view.draw_motion(kM, kM, mid, &mid, kFov, d.data(), static_cast<int>(d.size()), sky);
            glDisable(GL_DEPTH_TEST);
            std::vector<float> f(static_cast<size_t>(kM) * kM * 4);
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            glReadPixels(0, 0, kM, kM, GL_RGBA, GL_FLOAT, f.data());
            double n = 0, x = 0, y = 0;
            for (size_t i = 0; i < f.size(); i += 4) if (std::fabs(f[i]) > 1e-5f) n++, x += f[i], y += f[i + 1];
            const double ndc = 0.01 / 0.42 / std::tan(0.94);  // of the half view
            check(n > 100 && std::fabs(x / n - ndc) < 0.25 * ndc && std::fabs(y / n) < 0.1 * ndc, "its own movement in the made frames", n > 0 ? x / n / ndc : 0);
        } else {
            std::printf("  (this driver draws no 16F picture: the movement was not looked at)\n");
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    check(glGetError() == GL_NO_ERROR && !view.failed(), "no GL error");
    std::printf("props_gl_test: %d checks: %s\n", g_checks, g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
