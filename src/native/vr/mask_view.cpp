// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57): his mask drawn as the 3D model it is (mask_view.h).
#include "vr/mask_view.h"

#include <GLES3/gl32.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "core/log.h"
#include "gl/roster.h"
#include "vr/mask_shaders.h"

namespace tvr {
namespace {

GLuint link_mask(const char* vs, const char* fs, const char* what) {
    GLuint s[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const char* text[2] = {vs, fs};
    GLuint p = glCreateProgram();
    bool good = true;
    char log[900] = "";
    for (int i = 0; i < 2; i++) {
        glShaderSource(s[i], 1, &text[i], nullptr);
        glCompileShader(s[i]);
        GLint ok = 0;
        glGetShaderiv(s[i], GL_COMPILE_STATUS, &ok);
        if (ok == 0) {
            glGetShaderInfoLog(s[i], sizeof log, nullptr, log);
            LOGE("vr: 1.0.1 mask: %s's %s shader: %s", what, i == 0 ? "vertex" : "fragment", log);
            good = false;
        }
        glAttachShader(p, s[i]);
    }
    if (good) {
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (ok == 0) {
            glGetProgramInfoLog(p, sizeof log, nullptr, log);
            LOGE("vr: 1.0.1 mask: %s's program: %s", what, log);
            good = false;
        }
    }
    for (const GLuint i : s) glDeleteShader(i);
    if (!good) {
        glDeleteProgram(p);
        return 0;
    }
    return p;
}
GLint at(GLuint p, const char* n) { return glGetUniformLocation(p, n); }

void attributes() {
    const auto a = [](GLuint i, GLint n, size_t off) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, n, GL_FLOAT, GL_FALSE, sizeof(MaskVertex), reinterpret_cast<void*>(off));
    };
    a(0, 3, offsetof(MaskVertex, pos)), a(1, 3, offsetof(MaskVertex, nrm)), a(2, 2, offsetof(MaskVertex, uv));
    a(3, 2, offsetof(MaskVertex, lens)), a(4, 2, offsetof(MaskVertex, kind));
}
struct Range {
    int first, count;
};
void draw_range(const Range& r) {
    if (r.count > 0) glDrawElements(GL_TRIANGLES, r.count, GL_UNSIGNED_INT, reinterpret_cast<void*>(static_cast<size_t>(r.first) * 4));
}

}  // namespace

Mat4 mask_projection(const float fov[4], float n, float f) {
    const float l = std::tan(fov[0]), r = std::tan(fov[1]), u = std::tan(fov[2]), d = std::tan(fov[3]);
    Mat4 m{};
    m.at(0, 0) = 2 / (r - l), m.at(0, 2) = (r + l) / (r - l);
    m.at(1, 1) = 2 / (u - d), m.at(1, 2) = (u + d) / (u - d);
    m.at(2, 2) = -(f + n) / (f - n), m.at(2, 3) = -2 * f * n / (f - n);
    m.at(3, 2) = -1;
    return m;
}
Mat4 mask_view_of(const quest::Pose& eye) {
    Mat4 m = Mat4::identity();
    const quest::Quat q = quest::conjugate(eye.orientation);
    for (int c = 0; c < 3; c++) {
        const quest::Vec3 v = quest::rotate(q, {c == 0 ? 1.0f : 0.0f, c == 1 ? 1.0f : 0.0f, c == 2 ? 1.0f : 0.0f});
        m.at(0, c) = v.x, m.at(1, c) = v.y, m.at(2, c) = v.z;
    }
    const quest::Vec3 t = quest::rotate(q, eye.position);
    m.at(0, 3) = -t.x, m.at(1, 3) = -t.y, m.at(2, 3) = -t.z;
    return m;
}

namespace {
// bind directions in the head's frame (x right, y up, z back)
void head_dir(const float n[3], float o[3]) {
    o[0] = -n[0], o[1] = n[2], o[2] = n[1];
    mask_detail::unit(o);
}
void lens_place(const MaskShape& s, const float p[3], float o[2]) {
    const MaskEye& e = s.eye[p[0] > 0 ? 0 : 1];
    const float d[3] = {p[0] - e.c[0], p[1] - e.c[1], p[2] - e.c[2]};
    o[0] = mask_detail::dot(d, e.r), o[1] = mask_detail::dot(d, e.u);
}
// The cloth, then the lenses, one vertex each as the model has them.
void model_mesh(const MaskShape& s, const MaskShell* h, std::vector<MaskVertex>& v, std::vector<std::uint32_t>& idx, int count[3]) {
    for (int part = 0; part < 2; part++) {
        const MaskMesh& m = part == 0 ? s.cloth : s.lens;
        const auto base = static_cast<std::uint32_t>(v.size());
        // the cloth's weave has one size on every suit: the centimetres of a whole texture, by the areas (the bag is paper: none)
        double on_model = 0, on_tex = 0;
        for (size_t k = 0; part == 0 && s.lens.tris() > 0 && k + 2 < m.idx.size(); k += 3) {
            const float *a = &m.pos[m.idx[k] * 3], *b = &m.pos[m.idx[k + 1] * 3], *c = &m.pos[m.idx[k + 2] * 3];
            const float *ta = &m.uv[m.idx[k] * 2], *tb = &m.uv[m.idx[k + 1] * 2], *tc = &m.uv[m.idx[k + 2] * 2];
            const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
            float n[3];
            mask_detail::cross(d, f, n);
            on_model += std::sqrt(static_cast<double>(mask_detail::dot(n, n)));
            on_tex += std::fabs(static_cast<double>((tb[0] - ta[0]) * (tc[1] - ta[1]) - (tb[1] - ta[1]) * (tc[0] - ta[0])));
        }
        const float weave = on_tex > 1e-9 ? static_cast<float>(std::sqrt(on_model / on_tex)) : 0.0f;
        const bool round = !s.group.empty();  // (a character's pictures are laid out in no one size: his weave runs round the head)
        for (size_t k = 0; k < m.verts(); k++) {
            MaskVertex q{};
            if (h != nullptr) h->place(&m.pos[k * 3], q.pos);
            else std::copy(&m.pos[k * 3], &m.pos[k * 3] + 3, q.pos);
            head_dir(&m.nrm[k * 3], q.nrm);
            q.uv[0] = m.uv[k * 2], q.uv[1] = m.uv[k * 2 + 1];
            q.kind = static_cast<float>(part);
            q.solid = part == 0 ? 1.0f : m.pos[k * 3] > 0 ? 1.0f : 2.0f;  // (a lens: which)
            if (part == 1) lens_place(s, &m.pos[k * 3], q.lens);
            else if (round) q.lens[0] = std::atan2(m.pos[k * 3], 1.0f - m.pos[k * 3 + 1]) * 8.5f + 40.0f, q.lens[1] = m.pos[k * 3 + 2];
            else q.lens[0] = q.uv[0] * weave, q.lens[1] = q.uv[1] * weave;
            v.push_back(q);
        }
        // (the lenses: his left one's triangles, then his right one's)
        for (int side = 0; side < (part == 0 ? 1 : 2); side++) {
            for (size_t k = 0; k + 2 < m.idx.size(); k += 3) {
                if (part == 1 && (m.pos[m.idx[k] * 3] > 0) != (side == 0)) continue;
                for (size_t i = 0; i < 3; i++) idx.push_back(base + m.idx[k + i]);
            }
        }
        count[part] = static_cast<int>(m.idx.size());
    }
}
}  // namespace

// Directions round an opening, each the mean of those within half a centimetre or so: a character's lens may have an edge of facets
// that look every way, and his frame would stand in teeth. `k`: metres a centimetre of the model.
static void even_ring(const std::vector<float>& p, float k, std::vector<float>& way) {
    const size_t n = p.size() / 3;
    float round = 0;
    for (size_t i = 0; i < n; i++) round += std::hypot(p[(i + 1) % n * 3] - p[i * 3], p[(i + 1) % n * 3 + 1] - p[i * 3 + 1], p[(i + 1) % n * 3 + 2] - p[i * 3 + 2]);
    const float step = round / static_cast<float>(std::max<size_t>(n, 1)) / std::max(k, 1e-6f);
    const int passes = std::clamp(static_cast<int>(2.0f * (0.45f / std::max(step, 0.01f)) * (0.45f / std::max(step, 0.01f))), 2, 400);
    std::vector<float> next(way.size());
    for (int pass = 0; pass < passes; pass++) {
        for (size_t i = 0; i < n; i++) {
            for (size_t j = 0; j < 3; j++) next[i * 3 + j] = way[(i + n - 1) % n * 3 + j] * 0.25f + way[i * 3 + j] * 0.5f + way[(i + 1) % n * 3 + j] * 0.25f;
            if (!mask_detail::unit(&next[i * 3])) std::copy(&way[i * 3], &way[i * 3] + 3, &next[i * 3]);
        }
        way.swap(next);
    }
}
void mask_worn_mesh(const MaskShape& s, const MaskShell& h, std::vector<MaskVertex>& v, std::vector<std::uint32_t>& idx, int count[3],
                    float open[2][4][3]) {
    using namespace mask_detail;
    v.clear(), idx.clear();
    model_mesh(s, &h, v, idx, count);
    const size_t before = idx.size();
    for (int e = 0; e < 2; e++) {
        const MaskEye& eye = s.eye[e];
        const size_t n = eye.rim.size() / 3;
        float mid[3] = {}, k = 0;
        std::vector<float> p(n * 3);
        for (size_t i = 0; i < n; i++) {
            k = h.place(&eye.rim[i * 3], &p[i * 3]);
            for (size_t j = 0; j < 3; j++) mid[j] += p[i * 3 + j] / static_cast<float>(n);
        }
        // the opening as an ellipse in the head's frame, for the light through it
        float r[3], u[3], f[3], lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        head_dir(eye.r, r), head_dir(eye.u, u), head_dir(eye.f, f);
        for (size_t i = 0; i < n; i++) {
            const float d[3] = {p[i * 3] - mid[0], p[i * 3 + 1] - mid[1], p[i * 3 + 2] - mid[2]};
            const float a = dot(d, r), b = dot(d, u);
            lo[0] = std::min(lo[0], a), hi[0] = std::max(hi[0], a), lo[1] = std::min(lo[1], b), hi[1] = std::max(hi[1], b);
        }
        for (int j = 0; j < 3; j++) {
            open[e][0][j] = mid[j] + r[j] * (lo[0] + hi[0]) / 2 + u[j] * (lo[1] + hi[1]) / 2;
            open[e][1][j] = r[j] * (hi[0] - lo[0]) / 2, open[e][2][j] = u[j] * (hi[1] - lo[1]) / 2, open[e][3][j] = f[j];
        }
        // the frame: a strip round it with a thickness, from the opening's edge in toward the eye, over and out onto the cloth
        struct Step { float out, in, solid; };
        static constexpr Step kSteps[6] = {{-0.035f, 0.0f, 0.0f}, {0.0f, 0.02f, 1.0f}, {0.03f, 0.22f, 1.0f}, {0.12f, 0.30f, 1.0f}, {0.26f, 0.26f, 1.0f}, {0.42f, -0.02f, 1.0f}};
        const auto base = static_cast<std::uint32_t>(v.size());
        const bool own = n > 0 && eye.rim_colour.size() == n * 3;  // (a character's: its colours stand in a picture of their own, once round)
        std::vector<float> way(n * 3), side(n * 3);
        for (size_t i = 0; i < n; i++) {
            const float *a = &p[(i + n - 1) % n * 3], *b = &p[(i + 1) % n * 3], *q = &p[i * 3];
            // the surface's own way there: the nearest vertex of the lens (or of the bag)
            const MaskMesh& m = eye.lens ? s.lens : s.cloth;
            float best = 1e9f, nr[3] = {};
            for (size_t j = 0; j < m.verts(); j++) {
                const float* x = &m.pos[j * 3];
                const float d2 = (x[0] - eye.rim[i * 3]) * (x[0] - eye.rim[i * 3]) + (x[1] - eye.rim[i * 3 + 1]) * (x[1] - eye.rim[i * 3 + 1]) +
                                 (x[2] - eye.rim[i * 3 + 2]) * (x[2] - eye.rim[i * 3 + 2]);
                if (d2 < best && dot(&m.nrm[j * 3], eye.f) > 0) best = d2, head_dir(&m.nrm[j * 3], nr);
            }
            if (!(dot(nr, nr) > 0.5f)) std::copy(f, f + 3, nr);
            float t[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, o[3];
            cross(t, nr, o);
            if (!unit(o)) std::copy(u, u + 3, o);
            const float away[3] = {q[0] - mid[0], q[1] - mid[1], q[2] - mid[2]};
            if (dot(o, away) < 0) for (float& x : o) x = -x;
            std::copy(nr, nr + 3, &way[i * 3]), std::copy(o, o + 3, &side[i * 3]);
        }
        if (own) even_ring(p, k, way), even_ring(p, k, side);
        for (size_t place = 0; place < n + (own ? 1 : 0); place++) {
            const size_t i = place % n;
            const float *q = &p[i * 3], *nr = &way[i * 3], *o = &side[i * 3];
            // its colour: the cloth's just outside the edge
            float near = 1e9f, uv[2] = {};
            for (size_t j = 0; j < s.cloth.verts(); j++) {
                float d2 = 0;
                for (size_t c = 0; c < 3; c++) d2 += (s.cloth.pos[j * 3 + c] - eye.rim[i * 3 + c]) * (s.cloth.pos[j * 3 + c] - eye.rim[i * 3 + c]);
                if (d2 < near) near = d2, uv[0] = s.cloth.uv[j * 2], uv[1] = s.cloth.uv[j * 2 + 1];
            }
            if (own) uv[0] = (static_cast<float>(place) + 0.5f) / static_cast<float>(n), uv[1] = e == 0 ? 0.25f : 0.75f;
            for (int c = 0; c < 6; c++) {
                MaskVertex w{};
                const Step& st = kSteps[c];
                for (int j = 0; j < 3; j++) w.pos[j] = q[j] + (o[j] * st.out - nr[j] * st.in) * k;
                const Step& s0 = kSteps[std::max(0, c - 1)];
                const Step& s1 = kSteps[std::min(5, c + 1)];
                const float du = s1.out - s0.out, dv = s1.in - s0.in;  // across the strip: its normal is to the side of that, toward the eye
                for (int j = 0; j < 3; j++) w.nrm[j] = -o[j] * dv - nr[j] * du;
                unit(w.nrm);
                w.uv[0] = uv[0], w.uv[1] = uv[1];
                w.kind = 2, w.solid = st.solid;
                v.push_back(w);
            }
        }
        for (std::uint32_t i = 0; i < n; i++) {
            const std::uint32_t j = own ? i + 1 : (i + 1) % static_cast<std::uint32_t>(n);
            for (std::uint32_t c = 0; c < 5; c++) {
                const std::uint32_t a = base + i * 6 + c, b = base + j * 6 + c;
                idx.insert(idx.end(), {a, b, a + 1, a + 1, b, b + 1});
            }
        }
    }
    count[2] = static_cast<int>(idx.size() - before);
}
// What fills each opening, to keep the cloth out of it: its lens, or for the bag's open hole a fan over its edge (added to idx).
void mask_fill_mesh(const MaskShape& s, const MaskShell& h, std::vector<MaskVertex>& v, std::vector<std::uint32_t>& idx, const int count[3], int fill[2][2]) {
    int left = 0;
    for (size_t k = 0; k < s.lens.idx.size(); k += 3) left += s.lens.pos[s.lens.idx[k] * 3] > 0 ? 3 : 0;
    fill[0][0] = count[0], fill[0][1] = left, fill[1][0] = count[0] + left, fill[1][1] = count[1] - left;
    if (count[1] > 0) return;
    for (int e = 0; e < 2; e++) {
        const std::vector<float>& rim = s.eye[e].rim;
        const auto n = static_cast<std::uint32_t>(rim.size() / 3), base = static_cast<std::uint32_t>(v.size());
        MaskVertex mid{};
        for (std::uint32_t i = 0; i < n; i++) {
            MaskVertex q{};
            h.place(&rim[i * 3], q.pos);
            for (int j = 0; j < 3; j++) mid.pos[j] += q.pos[j] / static_cast<float>(n);
            v.push_back(q);
        }
        v.push_back(mid);
        fill[e][0] = static_cast<int>(idx.size()), fill[e][1] = static_cast<int>(n * 3);
        for (std::uint32_t i = 0; i < n; i++) idx.insert(idx.end(), {base + i, base + (i + 1) % n, base + n});
    }
}

void MaskView::reset() {
    *this = MaskView{};
}

bool MaskView::ensure() {
    if (m_ready) return true;
    if (m_failed) return false;
    m_prog = link_mask(kMaskVs, kMaskFs, "the mask");
    m_comp = link_mask(kMaskQuadVs, kMaskCopyFs, "the held mask's picture");
    m_move = link_mask(kMaskVs, kMaskMoveFs, "the mask's motion");
    if (m_prog == 0 || m_comp == 0) {
        m_failed = true;
        LOGE("vr: 1.0.1 mask: off for this run (its program was not built): the view stays clear");
        return false;
    }
    glGenVertexArrays(1, &m_quad);
    glGenVertexArrays(1, &m_vao), glGenVertexArrays(1, &m_hvao);
    glGenBuffers(1, &m_vbo), glGenBuffers(1, &m_ibo), glGenBuffers(1, &m_hvbo), glGenBuffers(1, &m_hibo);
    glGenFramebuffers(1, &m_fbo);
    glGenTextures(1, &m_white);
    glBindTexture(GL_TEXTURE_2D, m_white);
    const unsigned char w[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenTextures(1, &m_none);
    glBindTexture(GL_TEXTURE_2D, m_none);
    const unsigned char nothing[4] = {0, 0, 0, 0};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nothing);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    {  // the bag's paper (m_paper): the shop picture's brown, uneven as crumpled paper is
        constexpr int kP = 128;
        std::vector<unsigned char> px(static_cast<size_t>(kP * kP * 4), 255);
        const auto grain = [](int x, int y, int step) {  // smooth noise, 0..1, the same at both ends of the picture
            const int n = kP / step, i = x / step, j = y / step;
            const auto at_ = [&](int a, int b) {
                std::uint32_t h = static_cast<std::uint32_t>((a % n) * 374761393 + (b % n) * 668265263 + step * 974711);
                h = (h ^ (h >> 13)) * 1274126177u;
                return static_cast<float>((h ^ (h >> 16)) & 255u) / 255.0f;
            };
            float u = static_cast<float>(x % step) / static_cast<float>(step), v = static_cast<float>(y % step) / static_cast<float>(step);
            u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
            return (at_(i, j) * (1 - u) + at_(i + 1, j) * u) * (1 - v) + (at_(i, j + 1) * (1 - u) + at_(i + 1, j + 1) * u) * v;
        };
        for (int y = 0; y < kP; y++) {
            for (int x = 0; x < kP; x++) {
                const float s = 0.86f + 0.10f * grain(x, y, 16) + 0.07f * grain(x, y, 4) + 0.04f * grain(x, y, 2);
                const float c[3] = {208, 180, 130};
                for (int i = 0; i < 3; i++) px[static_cast<size_t>((y * kP + x) * 4 + i)] = static_cast<unsigned char>(std::min(255.0f, c[i] * s));
            }
        }
        glGenTextures(1, &m_paper);
        glBindTexture(GL_TEXTURE_2D, m_paper);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kP, kP, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    glGenTextures(2, m_small), glGenFramebuffers(2, m_small_fbo);
    for (int i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, m_small[i]);
        glTexStorage2D(GL_TEXTURE_2D, i == 0 ? 6 : 5, GL_RGBA8, i == 0 ? 32 : 16, i == 0 ? 32 : 16);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, m_small_fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_small[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_ready = true;
    return true;
}

bool MaskView::read_alpha(unsigned rgba, unsigned split, std::vector<unsigned char>& px, int& n) {
    if (rgba == 0 || !ensure()) return false;
    n = 512;
    GLuint fbo = 0, tex = 0;
    glGenFramebuffers(1, &fbo), glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, n, n);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glViewport(0, 0, n, n);
    glDisable(GL_SCISSOR_TEST), glDisable(GL_STENCIL_TEST), glDisable(GL_CULL_FACE), glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(m_comp);
    glUniform4f(at(m_comp, "u_at"), 0, 0, 1, 1);
    glUniform1i(at(m_comp, "u_pic"), 0);
    glUniform2f(at(m_comp, "u_mix"), 0, -1);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(m_quad);
    px.assign(static_cast<size_t>(n * n * 4), 0);
    std::vector<unsigned char> al;
    for (int i = 0; i < (split != 0 ? 2 : 1); i++) {
        glBindTexture(GL_TEXTURE_2D, i == 0 ? rgba : split);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        std::vector<unsigned char>& to = i == 0 ? px : al;
        to.resize(px.size());
        glReadPixels(0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, to.data());
    }
    for (size_t i = 0; i < al.size(); i += 4) px[i + 3] = al[i];
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo), glDeleteTextures(1, &tex);
    return true;
}

void MaskView::unlend() {
    for (const unsigned t : m_lending) glDeleteTextures(1, &t);
    m_lending.clear();
}
bool MaskView::lend(const glx::roster::Files& f) {
    if (m_lending.size() >= f.pictures.size()) return true;
    const glx::roster::Files::Picture& p = f.pictures[m_lending.size()];
    GLuint t = 0;
    glGenTextures(1, &t);
    m_lending.push_back(t);
    glBindTexture(GL_TEXTURE_2D, t);
    for (size_t i = 0; i < p.picture.sizes.size(); i++) {
        const glx::roster::Picture::Size& z = p.picture.sizes[i];
        if (p.picture.etc2) glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), GL_COMPRESSED_RGB8_ETC2, z.w, z.h, 0, static_cast<GLsizei>(z.bytes), p.bytes.data() + z.at);
        else glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), GL_RGBA, z.w, z.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.bytes.data() + z.at);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return m_lending.size() >= f.pictures.size();
}

bool MaskView::set_shape(const MaskShape& s, const MaskShell& h, const MaskCloth& c, const std::vector<unsigned>& pictures, unsigned shine) {
    if (!ensure() || !s.ok || !h.ok) return false;
    const auto name = [&](int p) { return p >= 0 && static_cast<size_t>(p) < pictures.size() ? pictures[static_cast<size_t>(p)] : 0u; };
    std::vector<MaskGroup> group = s.group;
    for (MaskGroup& g : group) {
        g.picture = static_cast<int>(name(g.picture));
        if (g.picture == 0) return false;  // (never a white mask)
    }
    if (!group.empty() && (name(s.lens_picture) == 0 || s.eye[0].rim_colour.empty() || s.eye[0].rim_colour.size() != s.eye[1].rim_colour.size())) return false;
    m_group = std::move(group);
    m_lens_picture = name(s.lens_picture), m_shine = shine;
    if (pictures != m_lent) {  // (what the last mask had been lent goes; what this one was is kept)
        for (const unsigned t : m_lent) glDeleteTextures(1, &t);
        m_lent.clear();
        if (!m_lending.empty() && pictures == m_lending) m_lent.swap(m_lending);
    }
    unlend();
    if (!m_group.empty()) {
        std::vector<unsigned char> px;
        for (const MaskEye& e : s.eye) {
            for (size_t k = 0; k < e.rim_colour.size(); k += 3) {
                for (size_t i = 0; i < 3; i++) px.push_back(static_cast<unsigned char>(std::clamp(e.rim_colour[k + i], 0.0f, 1.0f) * 255));
                px.push_back(255);
            }
        }
        if (m_rim_picture == 0) glGenTextures(1, &m_rim_picture);
        glBindTexture(GL_TEXTURE_2D, m_rim_picture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(px.size() / 8), 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (const GLenum f : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, f, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    m_bag = s.lens.tris() == 0;
    if (m_bag) LOGI("vr: 1.0.1 mask: Bag-Man: his bag in brown paper (painted here: a mask from inside has no picture in the game)");
    std::vector<std::uint32_t> idx;
    int count[3];
    mask_worn_mesh(s, h, m_worn, idx, count, m_open);
    m_n_cloth = count[0], m_n_lens = count[1], m_n_rim = count[2];
    mask_fill_mesh(s, h, m_worn, idx, count, m_fill);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_worn.size() * sizeof(MaskVertex)), m_worn.data(), GL_STATIC_DRAW);
    attributes();
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
    m_held.clear(), idx.clear();
    m_held_of = nullptr, m_held_sent = false;
    model_mesh(s, nullptr, m_held, idx, count);
    m_h_cloth = count[0], m_h_lens = count[1];
    m_held_place = c.of_cloth();
    m_held_place.insert(m_held_place.end(), c.of_lens().begin(), c.of_lens().end());
    glBindVertexArray(m_hvao);
    glBindBuffer(GL_ARRAY_BUFFER, m_hvbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_held.size() * sizeof(MaskVertex)), nullptr, GL_STREAM_DRAW);
    attributes();
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_hibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0), glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return m_held_place.size() == m_held.size();
}

void MaskView::see(unsigned fbo, int x0, int x1, int h, float dt) {
    if (fbo == 0 || x1 <= x0 || h <= 0 || !ensure()) return;
    glDisable(GL_SCISSOR_TEST), glDisable(GL_STENCIL_TEST), glDisable(GL_CULL_FACE), glDisable(GL_DEPTH_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_small_fbo[0]);
    glBlitFramebuffer(x0, 0, x1, h, 0, 0, 32, 32, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_small[0]);
    glGenerateMipmap(GL_TEXTURE_2D);
    // into the slow one: the light in the mask changes as eyes would see it change, no flicker
    glBindFramebuffer(GL_FRAMEBUFFER, m_small_fbo[1]);
    glViewport(0, 0, 16, 16);
    if (m_scene_ok) {
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
    } else {
        glDisable(GL_BLEND);
    }
    glUseProgram(m_comp);
    glUniform4f(at(m_comp, "u_at"), 0, 0, 1, 1);
    glUniform1i(at(m_comp, "u_pic"), 0);
    glUniform2f(at(m_comp, "u_mix"), 1.0f, m_scene_ok ? std::clamp(1.0f - std::exp(-dt * 7.0f), 0.01f, 1.0f) : -1.0f);
    glBindVertexArray(m_quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, m_small[1]);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_scene_ok = true;
}

bool MaskView::target(int w, int h) {
    if (m_depth != 0 && m_dw == w && m_dh == h) return true;
    if (m_depth == 0) glGenRenderbuffers(1, &m_depth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    m_dw = w, m_dh = h;
    return true;
}

bool MaskView::pictures_there() const {
    for (const MaskGroup& g : m_group) if (glIsTexture(static_cast<GLuint>(g.picture)) == GL_FALSE) return false;
    return m_group.empty() || glIsTexture(m_lens_picture) != GL_FALSE;
}

// The cloth: a suit's in one, a character's picture by picture.
void MaskView::draw_cloth(int first, int count, bool worn) const {
    if (m_group.empty()) {
        draw_range({first, count});
        return;
    }
    glActiveTexture(GL_TEXTURE0);
    for (const MaskGroup& g : m_group) {
        if (worn ? g.over : g.within) continue;
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(g.picture));
        glUniform1i(at(m_prog, "u_crumbs"), g.crumbs ? 1 : 0);
        draw_range({first + g.first, g.count});
    }
    glUniform1i(at(m_prog, "u_crumbs"), 0);
}

// What the cloth is drawn with: the suit's own pictures as the game binds them; the bag its paper alone.
glx::MaskTex MaskView::look_tex(const MaskLook& k) const {
    glx::MaskTex t = k.tex;
    if (!m_group.empty()) t.colour = m_rim_picture, t.alpha = t.bump = 0, t.shine = m_shine;
    if (m_bag && m_paper != 0) t.colour = m_paper, t.alpha = t.bump = t.shine = 0;
    return t;
}

void MaskView::bind_look(unsigned p, const MaskLook& k, bool held) {
    const glx::MaskTex own = look_tex(k);
    glUseProgram(p);
    const auto tex = [&](int unit, unsigned name, const char* n) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
        glBindTexture(GL_TEXTURE_2D, name != 0 ? name : m_white);
        glUniform1i(at(p, n), unit);
    };
    tex(0, own.colour, "u_colour"), tex(1, own.alpha, "u_alpha"), tex(2, own.bump, "u_bump"), tex(3, own.shine, "u_shine_map");
    tex(4, k.tex.sky, "u_sky"), tex(5, m_scene_ok ? m_small[1] : 0, "u_scene");
    const glx::MaskLight& l = k.light;
    glUniform4i(at(p, "u_has"), own.alpha != 0, own.bump != 0, own.shine != 0, k.tex.sky != 0);
    glUniform1i(at(p, "u_mesh"), k.mesh ? 1 : 0);
    glUniform1i(at(p, "u_held"), held ? 1 : 0);
    glUniform3fv(at(p, "u_sun"), 1, k.sun);
    glUniform3fv(at(p, "u_up"), 1, k.up);
    glUniformMatrix3fv(at(p, "u_room"), 1, GL_FALSE, k.room);
    glUniform3fv(at(p, "u_diffuse"), 1, l.diffuse);
    glUniform3fv(at(p, "u_back"), 1, l.back);
    glUniform3fv(at(p, "u_top"), 1, l.top);
    glUniform3fv(at(p, "u_side"), 1, l.side);
    glUniform3fv(at(p, "u_bottom"), 1, l.bottom);
    glUniform4f(at(p, "u_spec"), l.shine_colour[0] * l.shine, l.shine_colour[1] * l.shine, l.shine_colour[2] * l.shine, l.shininess);
    glUniform1f(at(p, "u_shade"), std::clamp(l.occlusion, 0.0f, 1.0f));
    glUniform3fv(at(p, "u_tint"), 1, k.tint);
    glUniform4f(at(p, "u_edge"), k.edge[0], k.edge[1], k.edge[2], k.edge_on);
    glUniform4f(at(p, "u_knit"), kStepX, kStepY, std::sqrt(kOpen / 5.476f), kDeep);
    glUniform3f(at(p, "u_shift"), 0, 0, 0);
    glUniform4f(at(p, "u_fwd"), 0, 0, 0, 0);
    glUniform1i(at(p, "u_hide"), 0);
}

// The lens piece's own texture (its glass is its alpha, split or not), or the suit's again.
void MaskView::lens_tex(const MaskLook& k, bool lens) {
    const glx::MaskTex suit = look_tex(k);
    const bool own = lens && k.tex.lens_colour != 0, his = lens && !m_group.empty();  // (a character's lens is glass, all of it)
    const unsigned c = his ? m_lens_picture : own ? k.tex.lens_colour : suit.colour, a = his ? m_none : own ? k.tex.lens_alpha : suit.alpha;
    if (lens) m_lens_alpha = a != 0 ? a : c, m_lens_split = a != 0;  // 1.0.1 (perf87): for its motion (draw_worn_motion)
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, c != 0 ? c : m_white);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, a != 0 ? a : m_white);
    glUniform4i(at(m_prog, "u_has"), a != 0, suit.bump != 0, suit.shine != 0, k.tex.sky != 0);
}

bool MaskView::draw_worn(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], const MaskLook& k, float lift, float seen) {
    if (texture == 0 || w <= 0 || h <= 0 || m_n_cloth == 0 || seen <= 0.002f || lift >= 0.999f || !ensure()) return false;
    target(w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST), glDisable(GL_STENCIL_TEST), glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDepthRangef(0, 1);
    glClearDepthf(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);  // (the picture's own alpha kept)
    bind_look(m_prog, k, false);
    // a near plane of 4 mm: the mask is 1 to 12 cm from the eyes
    const Mat4 vp = mask_projection(fov, 0.004f, 1.0f) * mask_view_of(eye);
    glUniformMatrix4fv(at(m_prog, "u_vp"), 1, GL_FALSE, vp.m);
    // off the face it goes up with the hand, and a little out
    const float up = lift * lift * (3 - 2 * lift);
    glUniform3f(at(m_prog, "u_shift"), 0, 0.30f * up, -0.05f * up);
    glUniform3f(at(m_prog, "u_eye"), eye.position.x, eye.position.y, eye.position.z);
    glUniform3fv(at(m_prog, "u_open"), 8, &m_open[0][0][0]);
    glUniform1f(at(m_prog, "u_seen"), std::clamp(seen, 0.0f, 1.0f));
    glBindVertexArray(m_vao);
    // No cloth in an opening: drawn in at the nose, the strip there would fold a sliver of itself over the lens's corner. So this
    // eye's own opening is kept free at the very front while the cloth is drawn, the other one from its lens back.
    const int own = eye.position.x > 0 ? 1 : 0;
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glUniform1i(at(m_prog, "u_pass"), 2);
    draw_range({m_fill[1 - own][0], m_fill[1 - own][1]});
    glDepthRangef(0, 0);
    draw_range({m_fill[own][0], m_fill[own][1]});
    glDepthRangef(0, 1);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUniform1i(at(m_prog, "u_pass"), 0);
    draw_cloth(0, m_n_cloth, true);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glUniform1i(at(m_prog, "u_pass"), 2);
    glDepthFunc(GL_ALWAYS);
    draw_range({m_fill[own][0], m_fill[own][1]});  // (the lens at its own place again, for its frame)
    glDepthFunc(GL_LEQUAL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUniform1i(at(m_prog, "u_pass"), 0);
    lens_tex(k, true);
    draw_range({m_n_cloth, m_n_lens});
    glDepthMask(GL_FALSE);
    glUniform1i(at(m_prog, "u_pass"), 1);
    draw_range({m_n_cloth, m_n_lens});
    glDepthMask(GL_TRUE);
    lens_tex(k, false);
    if (!m_group.empty()) {
        // item 84: a character's cloth lies up to half a cm further in than his lens's edge here and there, and would stand out of the
        // frame of the very eye he looks through: that frame's place is made free first (the other eye's: as deep as it is)
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glUniform1i(at(m_prog, "u_pass"), 2);
        glDepthFunc(GL_ALWAYS);
        glDepthRangef(1, 1);
        draw_range({m_n_cloth + m_n_lens + own * (m_n_rim / 2), m_n_rim / 2});
        glDepthRangef(0, 1);
        glDepthFunc(GL_LEQUAL);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    glUniform1i(at(m_prog, "u_pass"), 0);
    draw_range({m_n_cloth + m_n_lens, m_n_rim});  // (a character's: lens_tex has bound its own colours again)
    glBindVertexArray(0);
    const GLenum gone = GL_DEPTH_ATTACHMENT;
    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &gone);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
    for (int i = 5; i >= 0; i--) glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + i)), glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    worn_draws++;
    return true;
}

void MaskView::draw_worn_motion(int w, int h, const quest::Pose& eye, const float fov[4], float lift, float depth_near) {
    if (m_move == 0 || m_n_cloth == 0 || lift >= 0.999f) return;
    (void)w, (void)h;  // (into the image bound, its viewport and its depth test, always passing, as they are)
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glUseProgram(m_move);
    const Mat4 vp = mask_projection(fov, 0.004f, 1.0f) * mask_view_of(eye);
    const float up = lift * lift * (3 - 2 * lift);
    glUniformMatrix4fv(at(m_move, "u_vp"), 1, GL_FALSE, vp.m);
    glUniform3f(at(m_move, "u_shift"), 0, 0.30f * up, -0.05f * up);
    glUniform4f(at(m_move, "u_fwd"), 0, 0, 0, 0);
    glUniform1f(at(m_move, "u_near"), depth_near);
    glBindVertexArray(m_vao);
    // 1.0.1 (item 59, perf87): no cloth in this eye's own opening here either (as draw_worn: its strip at the nose folds over the
    // lens's corner): the opening is kept free by the stencil, the depth being the scene's own
    const int own = eye.position.x > 0 ? 1 : 0;
    glUniform1i(at(m_move, "u_split"), -1);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xff);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilFunc(GL_ALWAYS, 1, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    draw_range({m_fill[own][0], m_fill[own][1]});
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilFunc(GL_NOTEQUAL, 1, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    draw_range({0, m_n_cloth});
    const int rim = m_n_cloth + m_n_lens, half = m_n_rim / 2;
    if (!m_group.empty()) draw_range({rim + (1 - own) * half, half});  // (item 84: his other eye's frame, kept out of this one's opening as in the picture)
    glDisable(GL_STENCIL_TEST);
    // ... and a lens piece's own frame, solid in its texture (wide in some suits), stays with the head as it is drawn
    if (m_n_lens > 0 && m_lens_alpha != 0) {
        glUniform1i(at(m_move, "u_split"), m_lens_split ? 1 : 0);
        glUniform1i(at(m_move, "u_alpha"), 1);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_lens_alpha);
        draw_range({m_n_cloth, m_n_lens});
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (m_group.empty()) draw_range({rim, m_n_rim});
    else draw_range({rim + own * half, half});
    glBindVertexArray(static_cast<GLuint>(vao));
}

bool MaskView::held_target() {
    if (m_rs_tex != 0) return true;
    constexpr int kN = 768;
    glGenFramebuffers(1, &m_ms_fbo), glGenFramebuffers(1, &m_rs_fbo);
    glGenRenderbuffers(1, &m_ms_col), glGenRenderbuffers(1, &m_ms_dep);
    glBindRenderbuffer(GL_RENDERBUFFER, m_ms_col);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, kN, kN);
    glBindRenderbuffer(GL_RENDERBUFFER, m_ms_dep);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, kN, kN);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ms_fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_ms_col);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_ms_dep);
    const bool a = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glGenTextures(1, &m_rs_tex);
    glBindTexture(GL_TEXTURE_2D, m_rs_tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kN, kN);
    for (const GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, e, GL_LINEAR);
    for (const GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_rs_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_rs_tex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!a) LOGW("vr: 1.0.1 mask: the held mask's own picture cannot be made: it is not drawn");
    return a;
}

bool MaskView::draw_held(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], const MaskLook& k, const MaskCloth& c,
                         const float lin[9], const float off[3], const MaskDepth& d, float fade) {
    if (texture == 0 || w <= 0 || h <= 0 || !c.ready() || fade <= 0.002f || m_held.empty() || m_held_place.size() != m_held.size() || !ensure() ||
        !held_target()) {
        return false;
    }
    constexpr int kN = 768;
    const Mat4 view = mask_view_of(eye);
    // (item 84: a character's has up to 11,700 corners: made and sent once a picture, the other eye has the same)
    if (m_held_of != &c || m_held_moved != c.moved() || !std::equal(lin, lin + 9, m_held_lin) || !std::equal(off, off + 3, m_held_off)) {
        for (size_t v = 0; v < m_held.size(); v++) {
            const float *p = &c.at()[m_held_place[v] * 3], *n = &c.normals()[m_held_place[v] * 3];
            MaskVertex& q = m_held[v];
            for (int i = 0; i < 3; i++) {
                q.pos[i] = lin[i] * p[0] + lin[3 + i] * p[1] + lin[6 + i] * p[2] + off[i];
                q.nrm[i] = lin[i] * n[0] + lin[3 + i] * n[1] + lin[6 + i] * n[2];
            }
        }
        m_held_of = &c, m_held_moved = c.moved(), m_held_sent = false;
        std::copy(lin, lin + 9, m_held_lin), std::copy(off, off + 3, m_held_off);
    }
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    for (const MaskVertex& q : m_held) {
        float e[3];
        for (int i = 0; i < 3; i++) e[i] = view.at(i, 0) * q.pos[0] + view.at(i, 1) * q.pos[1] + view.at(i, 2) * q.pos[2] + view.at(i, 3);
        const float z = std::max(0.02f, -e[2]);
        for (int i = 0; i < 2; i++) lo[i] = std::min(lo[i], e[i] / z), hi[i] = std::max(hi[i], e[i] / z);
    }
    // its own picture: just the part of the view it is in
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    float a[4] = {std::max(tl, lo[0] - 0.01f), std::min(tr, hi[0] + 0.01f), std::min(tu, hi[1] + 0.01f), std::max(td, lo[1] - 0.01f)};
    if (!(a[1] - a[0] > 1e-3f) || !(a[2] - a[3] > 1e-3f)) return true;  // (out of view)
    const float part[4] = {std::atan(a[0]), std::atan(a[1]), std::atan(a[2]), std::atan(a[3])};
    if (!m_held_sent) {
        glBindBuffer(GL_ARRAY_BUFFER, m_hvbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_held.size() * sizeof(MaskVertex)), m_held.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        m_held_sent = true, held_sent++;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_ms_fbo);
    glViewport(0, 0, kN, kN);
    glDisable(GL_SCISSOR_TEST), glDisable(GL_STENCIL_TEST), glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL), glDepthMask(GL_TRUE), glDepthRangef(0, 1), glClearDepthf(1);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    bind_look(m_prog, k, true);
    const Mat4 vp = mask_projection(part, 0.02f, 40.0f) * view;
    glUniformMatrix4fv(at(m_prog, "u_vp"), 1, GL_FALSE, vp.m);
    glUniform3f(at(m_prog, "u_eye"), eye.position.x, eye.position.y, eye.position.z);
    const quest::Vec3 f = quest::rotate(eye.orientation, {0, 0, -1});
    glUniform4f(at(m_prog, "u_fwd"), f.x, f.y, f.z, f.x * eye.position.x + f.y * eye.position.y + f.z * eye.position.z);
    glUniform1f(at(m_prog, "u_seen"), 1.0f);
    // its openings where they are now: the light into it (his lenses are its last vertices; the bag: a fold's worth of light)
    float open[2][4][3] = {};
    for (int e = 0; e < 2; e++) {
        float mid[3] = {}, nr[3] = {}, reach = 0;
        int n = 0;
        const size_t first = c.of_cloth().size();
        for (size_t v = first; v < m_held.size(); v++) {
            if ((m_held[v].solid > 1.5f) != (e == 1)) continue;
            for (int i = 0; i < 3; i++) mid[i] += m_held[v].pos[i], nr[i] += m_held[v].nrm[i];
            n++;
        }
        for (float& x : mid) x /= static_cast<float>(std::max(1, n));
        if (!mask_detail::unit(nr)) nr[2] = 1;
        float r[3], u[3];
        const float up[3] = {std::fabs(nr[1]) > 0.9f ? 1.0f : 0.0f, std::fabs(nr[1]) > 0.9f ? 0.0f : 1.0f, 0};
        mask_detail::cross(up, nr, r);
        mask_detail::unit(r);
        mask_detail::cross(nr, r, u);
        for (size_t v = first; v < m_held.size(); v++) {
            if ((m_held[v].solid > 1.5f) == (e == 1)) {
                reach = std::max(reach, std::hypot(m_held[v].pos[0] - mid[0], m_held[v].pos[1] - mid[1], m_held[v].pos[2] - mid[2]));
            }
        }
        reach = n > 0 ? std::max(0.01f, reach * 0.7f) : 0.0005f;
        for (int i = 0; i < 3; i++) open[e][0][i] = mid[i], open[e][1][i] = r[i] * reach, open[e][2][i] = u[i] * reach, open[e][3][i] = nr[i];
    }
    glUniform3fv(at(m_prog, "u_open"), 8, &open[0][0][0]);
    const bool hide = d.on && d.texture != 0;
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, hide ? d.texture : 0);
    glUniform1i(at(m_prog, "u_depth"), 6);
    glUniform1i(at(m_prog, "u_hide"), hide ? 1 : 0);
    glUniform4f(at(m_prog, "u_rows"), d.rows[0], d.rows[1], d.rows[2], d.rows[3]);
    glUniform4f(at(m_prog, "u_view"), d.forward, d.scale, 0, 0);
    glUniform2f(at(m_prog, "u_turn"), d.flip_x ? 1.0f : 0.0f, d.flip_y ? 1.0f : 0.0f);
    const float sx = (a[1] - a[0]) / (tr - tl), sy = (a[2] - a[3]) / (tu - td), ox = (a[0] - tl) / (tr - tl), oy = (a[3] - td) / (tu - td);
    glUniform4f(at(m_prog, "u_place"), sx / kN, sy / kN, ox, oy);
    glBindVertexArray(m_hvao);
    glUniform1i(at(m_prog, "u_pass"), 0);
    draw_cloth(0, m_h_cloth, false);
    lens_tex(k, true);
    draw_range({m_h_cloth, m_h_lens});
    glUniform1i(at(m_prog, "u_pass"), 1);
    if (k.mesh) glDepthMask(GL_FALSE);  // (seen through)
    draw_range({m_h_cloth, m_h_lens});
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_ms_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_rs_fbo);
    glBlitFramebuffer(0, 0, kN, kN, 0, 0, kN, kN, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    const GLenum gone[2] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, gone);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, w, h);
    glUseProgram(m_comp);
    glUniform4f(at(m_comp, "u_at"), ox * 2 + sx - 1, oy * 2 + sy - 1, sx, sy);
    glUniform1i(at(m_comp, "u_pic"), 0);
    glUniform2f(at(m_comp, "u_mix"), 0, -1);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    if (fade < 0.999f) glUniform2f(at(m_comp, "u_mix"), 0, -1 - fade);
    for (int i = 6; i >= 0; i--) glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + i)), glBindTexture(GL_TEXTURE_2D, 0);
    glBindTexture(GL_TEXTURE_2D, m_rs_tex);
    glBindVertexArray(m_quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    held_draws++;
    return true;
}

}  // namespace tvr
