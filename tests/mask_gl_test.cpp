// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57): the mask drawn (vr/mask_view.cpp whole) on a real GLES 3 driver (ANGLE), with every suit's own model and
// texture from the game's files: worn, a real 3D shell (the same place of the mesh lands where each eye must see it, not at one
// place for both), lit by the game's light and turning with it, each lens in its suit's own outline, the realistic lenses' knit
// (its open part, no flicker when small, nothing outside the lens touched, nothing for the bag); in the hand, from outside and
// inside, hidden by what is before it, faded. Run by tools/test_mask.py: mask_gl_test <game files> [<folder for pictures>].
#include <cstdint>  // (EGL asks for intptr_t)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

#include <chrono>

#include "mask_egl.h"
#include "mask_game.h"
#include "mask_roster.h"
#include "vr/mask_view.cpp"
#include "vr/mask_fov.h"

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
bool check(bool ok, const char* suit, const char* what, double v = 0) {
    if (!ok && ++g_bad < 60) std::printf("FAIL %s: %s (%g)\n", suit, what, v);
    return ok;
}
constexpr int kN = 1024;
constexpr int kHalf = kN / 2;  // (where only some dots or a mean are looked at: a quarter of the driver's work)
const float kFov[2][4] = {{-0.94f, 0.72f, 0.77f, -0.94f}, {-0.72f, 0.94f, 0.77f, -0.94f}};  // (a Quest 2's, about)
using Px = std::vector<unsigned char>;

GLuint texture(int w, int h, const unsigned char* px, bool mip) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (mip) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return t;
}
GLuint g_eye = 0, g_fbo = 0;
void put(const Px& px) {
    glBindTexture(GL_TEXTURE_2D, g_eye);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kN, kN, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}
Px flat(int v) {
    Px p(static_cast<size_t>(kN) * kN * 4, static_cast<unsigned char>(v));
    for (size_t i = 3; i < p.size(); i += 4) p[i] = 77;  // (the picture's own alpha: must stay)
    return p;
}
Px city() {  // a sky, a sun-lit street of blocks
    Px p = flat(0);
    for (int y = 0; y < kN; y++) {
        for (int x = 0; x < kN; x++) {
            unsigned char* o = &p[static_cast<size_t>(y * kN + x) * 4];
            const float v = static_cast<float>(y) / kN;
            float c[3] = {0.45f + 0.25f * v, 0.62f + 0.18f * v, 0.92f};
            const int b = x / 97;
            const float top = 0.42f + 0.33f * std::fabs(std::sin(static_cast<float>(b) * 2.4f));
            if (v < top) {
                const float s = 0.35f + 0.25f * std::fabs(std::sin(static_cast<float>(b) * 1.7f));
                const bool win = (x / 9) % 2 == 0 && (y / 13) % 2 == 0;
                c[0] = s * (win ? 0.6f : 1.05f), c[1] = s * (win ? 0.65f : 0.95f), c[2] = s * (win ? 0.8f : 0.85f);
            }
            if (v < 0.30f) c[0] = c[1] = c[2] = 0.28f + 0.1f * v;
            for (int i = 0; i < 3; i++) o[i] = static_cast<unsigned char>(std::min(1.0f, c[i]) * 255);
        }
    }
    return p;
}
GLuint fbo_of_eye() {
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_eye, 0);
    return g_fbo;
}
Px get(int n = kN) {
    Px p(static_cast<size_t>(n) * n * 4);
    fbo_of_eye();
    glReadPixels(0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return p;
}
void save(const std::string& dir, const std::string& name, const Px& p, int w = kN, int h = kN) {
    if (dir.empty()) return;
    std::ofstream f(dir + "/" + name + ".ppm", std::ios::binary);
    f << "P6 " << w << " " << h << " 255\n";
    std::vector<char> line(static_cast<size_t>(w) * 3);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) for (int i = 0; i < 3; i++) line[static_cast<size_t>(x * 3 + i)] = static_cast<char>(p[static_cast<size_t>((y * w + x) * 4 + i)]);
        f.write(line.data(), static_cast<std::streamsize>(line.size()));
    }
}
double mean(const Px& p) {
    double s = 0;
    for (size_t k = 0; k < p.size(); k += 4) for (size_t i = 0; i < 3; i++) s += p[k + i];
    return s / (3.0 * static_cast<double>(p.size() / 4));
}
quest::Pose eye_at(int e) {
    quest::Pose p;
    p.position = {e == 0 ? -0.032f : 0.032f, 0, 0};
    p.orientation = {0, 0, 0, 1};
    return p;
}
// how much of the picture behind shows through, dot by dot: drawn over black and over white
std::vector<float> through(const std::function<void()>& draw, int n = kN) {
    put(flat(0));
    draw();
    const Px a = get(n);
    put(flat(255));
    draw();
    const Px b = get(n);
    std::vector<float> t(static_cast<size_t>(n) * n);
    for (size_t i = 0; i < t.size(); i++) t[i] = static_cast<float>(b[i * 4 + 1] - a[i * 4 + 1]) / 255.0f;
    return t;
}
float sample(const std::vector<float>& t, float x, float y) {
    const int i = std::clamp(static_cast<int>(x), 0, kN - 1), j = std::clamp(static_cast<int>(y), 0, kN - 1);
    return t[static_cast<size_t>(j) * kN + i];
}
}  // namespace

#include "mask_open_test.h"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const bool open_only = argc > 2 && std::strcmp(argv[2], "open") == 0;  // 1.0.1 (perf87): tests/mask_open_test.h alone
    const std::string dir = argv[1], out = argc > 2 && !open_only ? argv[2] : "";
    const int part = argc > 4 ? std::atoi(argv[3]) : 0, parts = argc > 4 ? std::max(1, std::atoi(argv[4])) : 1;  // (every parts-th suit from part)
    const int size = out.empty() ? kHalf : kN;  // (pictures asked for: whole)
    int suit = 0, done = 0;
    if (!start_gl()) {
        std::printf("mask_gl_test: no GL\n");
        return 1;
    }
    std::printf("mask_gl_test: %s\n", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    glGenFramebuffers(1, &g_fbo);
    g_eye = texture(kN, kN, flat(0).data(), false);
    const Px street = city();
    {
        const Mat4 l = mask_projection(kFov[0], 0.004f, 1), r = mask_projection(kFov[1], 0.004f, 1);
        std::printf("  straight ahead at %.0f %.0f and %.0f %.0f of %d dots\n", kN * 0.5f * (1 - l.at(0, 2)), kN * 0.5f * (1 - l.at(1, 2)), kN * 0.5f * (1 - r.at(0, 2)),
                    kN * 0.5f * (1 - r.at(1, 2)), kN);
    }
    MaskView view;
    // 1.0.1 (item 84): the suits, then every character of the roster with a mask of his own: MASK_ROSTER, folders of models with ';'
    // between, MASK_ROWS the table; MASK_ONLY one name
    struct Wearer {
        mask_game::Suit suit;
        std::string dir, called;
        mask_roster::Row row;
    };
    std::vector<Wearer> wearers;
    for (const auto& s : mask_game::kSuits) wearers.push_back({s, "", s.name, {}});
    if (const char *sets = std::getenv("MASK_ROSTER"), *txt = std::getenv("MASK_ROWS"); sets != nullptr && txt != nullptr) {
        std::string at = sets;
        for (int n = 0; !at.empty(); n++) {
            const size_t end = at.find(';');
            for (const mask_roster::Row& r : mask_roster::rows(txt)) wearers.push_back({{"", 1, ""}, at.substr(0, end), r.key + (n > 0 ? "_" + std::to_string(n + 1) : ""), r});
            at = end == std::string::npos ? "" : at.substr(end + 1);
        }
        check(wearers.size() > 10, "the roster", "has masked characters");
    }
    const char* const only = std::getenv("MASK_ONLY");
    for (Wearer& wearer : wearers) {
        wearer.suit.name = wearer.called.c_str();
        const mask_game::Suit& s = wearer.suit;
        const bool character = !wearer.dir.empty();
        if (only != nullptr ? wearer.called != only : suit++ % parts != part) continue;
        done++;
        MaskMesh cl, le;
        mask_game::Picture pic;
        MaskShape shape;
        MaskLook k;
        std::vector<unsigned> names;
        GLuint shine = 0;
        if (character) {
            std::string why;
            const auto f = mask_roster::files(wearer.dir, wearer.row.id, why);
            if (!check(f != nullptr, s.name, "its files are read")) continue;
            const MaskHead head = glx::roster::mask_head(f);
            const auto t0 = std::chrono::steady_clock::now();
            shape = mask_of_head(head);
            if (!check(shape.ok, s.name, shape.why)) continue;
            std::printf("  %-10s cut from his head in %.0f ms: his lenses %s; the left %.1f x %.1f cm\n", s.name,
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1000, mask_how(shape.how), shape.eye[0].width, shape.eye[0].height);
            for (const auto& p : f->pictures) {
                glx::roster::Texels t;
                check(glx::roster::texels(p.bytes, p.picture, glx::roster::kHeadDots, t), s.name, "his picture is read");
                names.push_back(texture(t.w, t.h, t.px.data(), true));
            }
            mask_head_tint(head, shape, k.tint);
            const unsigned char plain[4] = {64, 64, 64, 255};
            shine = texture(1, 1, plain, false);
        } else {
            if (!check(mask_game::model(dir, s, cl, le) && mask_game::texture(dir, s, pic), s.name, "its files are read")) continue;
            shape = mask_shape(cl, le);
            k.tex.colour = texture(pic.w, pic.h, pic.px.data(), true);
        }
        std::vector<unsigned char> al;
        int an = 0;
        if (character) an = 1, al.assign(4, 0);  // (his lens is glass, all of it)
        else check(view.read_alpha(k.tex.colour, 0, al, an), s.name, "its texture is read back");
        const auto texel = [&](float u, float v) {
            const int x = static_cast<int>((u - std::floor(u)) * static_cast<float>(an)) % an, y = static_cast<int>((v - std::floor(v)) * static_cast<float>(an)) % an;
            return &al[static_cast<size_t>(y * an + x) * 4];
        };
        if (!character) mask_glass(shape, [&](float u, float v) { return static_cast<float>(texel(u, v)[3]) / 255.0f; });
        const MaskShell shell = mask_shell(shape);
        mask_layers(shape, shell);
        MaskCloth cloth;
        cloth.build(shape, s.lens == 0 ? 1.0f : 0.0f);
        if (character) {
            std::printf("  %-10s worn x%.2f, nose %.1f, nearest %.1f cm, clear %.2f, seen %.2f out %.2f in %.2f down %.2f up; %zu places of cloth%s\n", s.name, shell.scale, shell.nose,
                        shell.near_cm, shell.clear, shell.across, shell.inward, shell.down, shell.up, cloth.places(), cloth.net() ? " (a net)" : "");
        }
        if (!check(view.set_shape(shape, shell, cloth, names, shine), s.name, "its model is taken")) continue;
        if (!character) mask_lens_tint(shape, [&](float u, float v) { return texel(u, v); }, k.tint);
        for (int i = 0; i < 3; i++) k.light.diffuse[i] *= 1.2f;
        const float sun[3] = {0.35f, 0.75f, -0.56f};
        std::copy(sun, sun + 3, k.sun);
        put(street);
        view.see(fbo_of_eye(), 0, kN, kN, 10.0f);
        if (open_only) {
            open_test(view, shape, shell, k, s.name);
            continue;
        }
        const auto worn = [&](int e, int n = kN) {
            check(view.draw_worn(g_eye, n, n, eye_at(e), kFov[e], k, 0, 1.0f), s.name, "the worn mask is drawn");
        };
        // 1. a real shell: every place of an opening's edge lands where THAT eye must see it, and the two eyes' differ
        std::vector<float> seen[2];
        for (int e = 0; e < 2; e++) seen[e] = through([&] { worn(e); });
        int good = 0, all = 0;
        double apart = 0;
        for (int e = 0; e < 2; e++) {
            const Mat4 vp = mask_projection(kFov[e], 0.004f, 1.0f) * mask_view_of(eye_at(e));
            const MaskEye& eye = shape.eye[e];
            const size_t n = eye.rim.size() / 3;
            std::vector<float> q(n * 2);
            for (int pass = 0; pass < 2; pass++) {
                for (size_t i = 0; i < n; i++) {
                    float p[3], c[4];
                    shell.place(&eye.rim[i * 3], p);
                    if (pass == 1) {  // the other eye's place for it
                        const Mat4 o = mask_projection(kFov[1 - e], 0.004f, 1.0f) * mask_view_of(eye_at(1 - e));
                        const float w = o.at(3, 0) * p[0] + o.at(3, 1) * p[1] + o.at(3, 2) * p[2] + o.at(3, 3);
                        const float x = (o.at(0, 0) * p[0] + o.at(0, 1) * p[1] + o.at(0, 2) * p[2] + o.at(0, 3)) / w;
                        if (w > 0.008f) apart = std::max(apart, std::fabs(static_cast<double>(x - q[i * 2] / (kN / 2) + 1)));
                        continue;
                    }
                    for (int r = 0; r < 4; r++) c[r] = vp.at(r, 0) * p[0] + vp.at(r, 1) * p[1] + vp.at(r, 2) * p[2] + vp.at(r, 3);
                    q[i * 2] = (c[0] / c[3] + 1) * kN / 2, q[i * 2 + 1] = (c[1] / c[3] + 1) * kN / 2;
                    if (!(c[3] > 0.001f)) q[i * 2] = 1e6f;
                }
            }
            const float cx = kN * (0.5f + 0.5f * mask_projection(kFov[e], 0.004f, 1).at(0, 2) * -1), cy = kN * (0.5f + 0.5f * mask_projection(kFov[e], 0.004f, 1).at(1, 2) * -1);
            for (size_t i = 0; i < n; i++) {
                const float x = q[i * 2], y = q[i * 2 + 1], dx = cx - x, dy = cy - y, l = std::hypot(dx, dy);
                if (x < 40 || y < 40 || x > kN - 40 || y > kN - 40 || l < 60) continue;
                all++;
                if (sample(seen[e], x + dx / l * 30, y + dy / l * 30) > 0.5f && sample(seen[e], x - dx / l * 14, y - dy / l * 14) < 0.2f) good++;
            }
            check(sample(seen[e], cx, cy) > 0.8f, s.name, "straight ahead is clear", sample(seen[e], cx, cy));
        }
        check(all > 30 && good > all * 3 / 4  /* (in a barb's tip there is no room for the look 30 dots in) */, s.name, "the opening's edge is where each eye must see it", all > 0 ? 100.0 * good / all : -1);
        check(apart > 0.3, s.name, "the two eyes see it at places of their own", apart);
        // no cloth in an opening, for eyes 58 to 72 mm apart: wherever that eye looks through its own lens (or the bag's hole)
        // and not at its frame, what is behind shows
        for (const float mm : {58.0f, 64.0f, 72.0f}) {
            const MaskShell sh = mask_shell(shape, mm * 0.0005f);
            check(view.set_shape(shape, sh, cloth, names, shine), s.name, "its model is taken");
            std::vector<MaskVertex> mv;
            std::vector<std::uint32_t> mi;
            int cnt[3], fill[2][2];
            float op[2][4][3];
            mask_worn_mesh(shape, sh, mv, mi, cnt, op);
            const int rim0 = cnt[0] + cnt[1], rim1 = rim0 + cnt[2];
            mask_fill_mesh(shape, sh, mv, mi, cnt, fill);
            for (int e = 0; e < 2; e++) {
                quest::Pose at = eye_at(e);
                at.position.x = (e == 0 ? -0.0005f : 0.0005f) * mm;
                const std::vector<float> t = through([&] { check(view.draw_worn(g_eye, kHalf, kHalf, at, kFov[e], k, 0, 1), s.name, "the worn mask is drawn"); }, kHalf);
                const Mat4 pr = mask_projection(kFov[e], 0.004f, 1.0f);
                const auto hit = [&](int first, int count, const float d[3], float* tu, float* tv) {
                    for (int i = first; i < first + count; i += 3) {
                        float q[3][3], n[3], w[3];
                        for (int c = 0; c < 3; c++) for (int j = 0; j < 3; j++) q[c][j] = mv[mi[static_cast<size_t>(i + c)]].pos[j] - (j == 0 ? at.position.x : 0);
                        for (int c = 0; c < 3; c++) {
                            mask_detail::cross(q[c], q[(c + 1) % 3], n);
                            w[c] = mask_detail::dot(n, d);
                        }
                        if (!((w[0] >= 0 && w[1] >= 0 && w[2] >= 0) || (w[0] <= 0 && w[1] <= 0 && w[2] <= 0))) continue;
                        const float sum = w[0] + w[1] + w[2];
                        if (std::fabs(sum) < 1e-12f) continue;
                        // (w[c] belongs to the corner across from that edge)
                        const float a = w[1] / sum, b = w[2] / sum, c = w[0] / sum, z = -(a * q[0][2] + b * q[1][2] + c * q[2][2]);
                        if (z <= 0.001f) continue;
                        const MaskVertex *v0 = &mv[mi[static_cast<size_t>(i)]], *v1 = &mv[mi[static_cast<size_t>(i + 1)]], *v2 = &mv[mi[static_cast<size_t>(i + 2)]];
                        if (tu != nullptr) *tu = a * v0->uv[0] + b * v1->uv[0] + c * v2->uv[0], *tv = a * v0->uv[1] + b * v1->uv[1] + c * v2->uv[1];
                        return true;
                    }
                    return false;
                };
                int looked = 0, shut = 0, away = 0, holes = 0;
                for (int y = 3; y < kHalf; y += 6) {
                    for (int x = 3; x < kHalf; x += 6) {
                        const float d[3] = {((static_cast<float>(x) + 0.5f) * 2 / kHalf - 1 + pr.at(0, 2)) / pr.at(0, 0), ((static_cast<float>(y) + 0.5f) * 2 / kHalf - 1 + pr.at(1, 2)) / pr.at(1, 1), -1};
                        float u = 0, v = 0;
                        if (!hit(fill[e][0], fill[e][1], d, nullptr, nullptr) && !hit(fill[1 - e][0], fill[1 - e][1], d, nullptr, nullptr)) {  // cloth: no way out beside it
                            away++;
                            holes += t[static_cast<size_t>(y) * kHalf + static_cast<size_t>(x)] > 0.3f;
                            continue;
                        }
                        if (!hit(fill[e][0], fill[e][1], d, &u, &v) || hit(rim0, rim1 - rim0, d, nullptr, nullptr)) continue;
                        if (s.lens != 0 && texel(u, v)[3] > 200) continue;  // (a frame painted on the lens)
                        looked++;
                        shut += t[static_cast<size_t>(y) * kHalf + static_cast<size_t>(x)] < 0.4f;
                    }
                }
                check(looked > 900 && shut <= looked / 400, s.name, "no cloth in the opening", shut + looked * 1e-5);
                check(away > 300 && holes <= away / 200, s.name, "no hole in the mask beside them", holes + away * 1e-5);
            }
        }
        check(view.set_shape(shape, shell, cloth, names, shine), s.name, "its model is taken");
        // 2. its light: dark in the dark, its bright side by the sun
        put(flat(0));
        view.see(fbo_of_eye(), 0, kN, kN, 10.0f);
        put(flat(0));
        worn(0, kHalf);
        const double day = mean(get(kHalf));
        const glx::MaskLight was = k.light;
        for (float* c : {k.light.diffuse, k.light.back, k.light.top, k.light.side, k.light.bottom, k.light.shine_colour}) for (int i = 0; i < 3; i++) c[i] *= 0.12f;
        put(flat(0));
        worn(0, kHalf);
        const double night = mean(get(kHalf));
        check(day > 4 && night < day * 0.3, s.name, "dark at night", night / std::max(day, 1e-3));
        k.light = was;
        double side[2][2];
        for (int d = 0; d < 2; d++) {
            const float w[3] = {d == 0 ? -0.8f : 0.8f, 0.3f, -0.52f};
            std::copy(w, w + 3, k.sun);
            put(flat(0));
            worn(0, size);
            const Px a = get(size);
            put(flat(0));
            worn(1, size);
            const Px b = get(size);
            side[d][0] = mean(a), side[d][1] = mean(b);
            if (d == 0) save(out, std::string(s.name) + "_sunleft", a);
        }
        const double turned = (side[0][0] / side[0][1]) / (side[1][0] / side[1][1]);
        check(turned > 1.02 || turned < 0.98, s.name, "the sun's side is another", turned);
        std::copy(sun, sun + 3, k.sun);
        put(street);
        view.see(fbo_of_eye(), 0, kN, kN, 10.0f);
        // pictures; and what a drawn eye costs here (a processor's driver: only one against another tells something)
        double ms[2];
        for (int m = 0; m < 2; m++) {
            k.mesh = m == 1;
            const auto t0 = std::chrono::steady_clock::now();
            for (int e = 0; e < 2; e++) {
                put(street);
                worn(e, size);
                const Px p = get(size);
                check(p[3] == 77 && p[static_cast<size_t>(size * size / 2 + size / 2) * 4 + 3] == 77, s.name, "the picture's own alpha is kept");
                save(out, std::string(s.name) + (m == 0 ? "_worn" : "_mesh") + (e == 0 ? "L" : "R"), p);
            }
            ms[m] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1000 / 2;
        }
        std::printf("  %-10s %.1f ms an eye open with film, %.1f with the knit (%d dots)\n", s.name, ms[0], ms[1], size);
        // 3. the realistic lens: its open part; only the glass is another
        k.mesh = true;
        const std::vector<float> net = through([&] { worn(0); });
        double open = 0, n_in = 0, diff_out = 0;
        for (size_t i = 0; i < net.size(); i++) {
            if (seen[0][i] > 0.45f) open += net[i], n_in++;
            else if (seen[0][i] < 0.02f) diff_out = std::max(diff_out, static_cast<double>(net[i]));
        }
        open /= std::max(1.0, n_in);
        if (s.lens == 0) check(open > 0.93, s.name, "the bag has no lens: nothing in its holes", open);
        else check(open > 0.50 && open < 0.72, s.name, "one sees well through the knit", open);
        check(diff_out < 0.05, s.name, "the knit is in the lens alone", diff_out);
        k.mesh = false;
        const std::vector<float> film = through([&] { worn(0); });
        check(film == seen[0], s.name, "off again: the film as it was");
        // 4. in the hand
        float lin[9] = {}, off[3] = {0, 0, 0};
        for (const float yaw : {0.45f, 3.5f}) {
            const float cs = std::cos(yaw), sn = std::sin(yaw);
            // bind (x his left, -y front, z up) -> room, its middle 45 cm ahead
            const float c0[3] = {cs, 0, sn}, c1[3] = {sn, 0, -cs}, c2[3] = {0, 1, 0};
            for (int i = 0; i < 3; i++) lin[i] = c0[i], lin[3 + i] = c1[i], lin[6 + i] = c2[i];
            float t[3] = {};
            const float at0[3] = {0, 0, 0};
            cloth.put_on_head(lin, at0);
            cloth.middle(t);
            for (int i = 0; i < 3; i++) t[i] = -t[i];
            t[2] -= 0.45f;
            cloth.put_on_head(lin, t);
            const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
            const MaskDepth none;
            const auto held = [&](const MaskDepth& d, float fade, float shift = 0) {
                quest::Pose p = eye_at(0);
                p.position.x += shift;
                check(view.draw_held(g_eye, kN, kN, p, kFov[0], k, cloth, id, off, d, fade), s.name, "the held mask is drawn");
            };
            {   // its corners are made and sent once a picture, the other eye has the same: dot for dot as made anew
                quest::Pose p = eye_at(1);
                const auto by = [&](const MaskCloth& c) {
                    put(street);
                    check(view.draw_held(g_eye, kN, kN, p, kFov[1], k, c, id, off, none, 1), s.name, "the held mask is drawn for the other eye");
                    return get();
                };
                put(street), held(none, 1);
                const int sent = view.held_sent;
                const Px kept = by(cloth);
                check(view.held_sent == sent, s.name, "the other eye: its corners are not sent again", view.held_sent - sent);
                MaskCloth moved = cloth;  // (another cloth, the same places: made anew)
                check(kept == by(moved) && view.held_sent == sent + 1, s.name, "... and it sees what it would see of corners made anew");
                moved.carry([](float* q) { q[0] += 0.03f; });
                check(kept != by(moved) && view.held_sent == sent + 2, s.name, "its cloth went on: they are made and sent again");
            }
            Px of_film;
            for (int m = 0; m < 2; m++) {
                k.mesh = m == 1;
                put(street);
                held(none, 1);
                const Px p = get();
                if (m == 0) of_film = p;
                else if (yaw < 1 && s.lens != 0) {  // from outside the knit is the lens's colour: where the two differ is the lens
                    double c[2][3] = {}, n = 0;
                    for (size_t i = 0; i < p.size(); i += 4) {
                        if (std::abs(p[i] - of_film[i]) + std::abs(p[i + 1] - of_film[i + 1]) + std::abs(p[i + 2] - of_film[i + 2]) < 3) continue;
                        for (size_t j = 0; j < 3; j++) c[0][j] += of_film[i + j], c[1][j] += p[i + j];
                        n++;
                    }
                    double worst = 0;
                    for (int j = 0; j < 3; j++) worst = std::max(worst, std::fabs(c[0][j] - c[1][j]) / std::max(1.0, n));
                    std::printf("  %-10s held lens: film %.0f %.0f %.0f, knit %.0f %.0f %.0f\n", s.name, c[0][0] / n, c[0][1] / n, c[0][2] / n, c[1][0] / n, c[1][1] / n, c[1][2] / n);
                    check(n > 400 && worst < 26, s.name, "the held knit looks the lens's colour", worst);
                }
                save(out, std::string(s.name) + (yaw < 1 ? "_front" : "_back") + (m == 1 ? "_mesh" : ""), p);
                size_t other = 0;
                for (size_t i = 0; i < p.size(); i += 4) other += std::abs(p[i] - street[i]) + std::abs(p[i + 1] - street[i + 1]) > 12;
                check(other > 9000 && other < 300000, s.name, "it is seen in the hand", static_cast<double>(other));
                if (s.lens == 0) {  // 1.0.1 (item 59 B): brown paper all over, no piece of another suit's red or black cloth
                    double paper = 0, seen_ = 0;
                    for (size_t i = 0; i < p.size(); i += 4) {
                        if (std::abs(p[i] - street[i]) + std::abs(p[i + 1] - street[i + 1]) <= 12) continue;
                        seen_++;
                        const float r = p[i], g = p[i + 1], b = p[i + 2];
                        paper += r > g && g > b && r < 1.5f * g && r > 1.15f * b ? 1 : 0;
                    }
                    std::printf("  %-10s %.0f %% of the bag is paper\n", s.name, 100 * paper / std::max(1.0, seen_));
                    check(paper > 0.85 * seen_, s.name, "the bag is brown paper", paper / std::max(1.0, seen_));
                }
            }
            // a hundredth of a millimetre's move must not make it flicker: the knit, small, is even
            put(flat(0));
            held(none, 1);
            const Px a = get();
            put(flat(0));
            held(none, 1, 0.0003f);
            const Px b = get();
            double jump = 0, cnt = 0;
            for (size_t i = 0; i < a.size(); i += 4) if (a[i] + a[i + 1] + a[i + 2] > 0) jump += std::abs(a[i + 1] - b[i + 1]), cnt++;
            check(jump / std::max(1.0, cnt) < 9, s.name, "no flicker of the small knit", jump / std::max(1.0, cnt));
            k.mesh = false;
            const std::vector<float> half = through([&] { held(none, 0.5f); });
            const std::vector<float> full = through([&] { held(none, 1.0f); });
            double h1 = 0, f1 = 0;
            for (size_t i = 0; i < half.size(); i++) h1 += 1 - half[i], f1 += 1 - full[i];
            check(h1 / f1 > 0.45 && h1 / f1 < 0.55, s.name, "faded by half", h1 / f1);
            // a wall 20 cm ahead hides it, one a metre off does not
            for (const float wall : {0.2f, 1.0f}) {
                const float nr = 0.08f, fr = 3000, v = fr * (wall - nr) / (wall * (fr - nr));
                GLuint t2 = 0;
                glGenTextures(1, &t2);
                glBindTexture(GL_TEXTURE_2D, t2);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &v);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                MaskDepth d;
                d.on = true, d.texture = t2, d.scale = 1, d.forward = -1;
                d.rows[0] = -(fr + nr) / (fr - nr), d.rows[1] = -2 * fr * nr / (fr - nr), d.rows[2] = -1, d.rows[3] = 0;
                const std::vector<float> h = through([&] { held(d, 1); });
                double got = 0;
                for (const float x : h) got += 1 - x;
                check(wall < 0.3f ? got < f1 * 0.01 : std::fabs(got - f1) < f1 * 0.01, s.name, "hidden by what is before it alone", got / f1);
                glDeleteTextures(1, &t2);
            }
        }
        // off the face: gone from the view when it is up
        put(flat(0));
        const int before = view.worn_draws;
        view.draw_worn(g_eye, kN, kN, eye_at(0), kFov[0], k, 1.0f, 1.0f);
        view.draw_worn(g_eye, kN, kN, eye_at(0), kFov[0], k, 0.0f, 0.0f);
        check(view.worn_draws == before, s.name, "nothing drawn when it is off his face");
        check(glGetError() == GL_NO_ERROR, s.name, "no GL error");
        std::printf("  %-10s apart %.2f edge %d/%d day %.1f night %.1f sun %.2f knit open %.2f tint %.2f %.2f %.2f\n", s.name, apart, good, all, day, night,
                    (side[0][0] / side[0][1]) / (side[1][0] / side[1][1]), open, k.tint[0], k.tint[1], k.tint[2]);
        glDeleteTextures(1, &k.tex.colour), glDeleteTextures(1, &shine);
        if (!names.empty()) glDeleteTextures(static_cast<GLsizei>(names.size()), names.data());
    }
    check(done > 0, "this part", "has a suit");
    std::printf("mask_gl_test: %d suits: %s\n", done, g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
