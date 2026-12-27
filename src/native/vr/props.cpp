// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/props.h"

#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "core/log.h"

namespace tvr {
namespace {
using quest::Pose;
using quest::Vec3;

const char* kVs = R"(#version 300 es
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_nrm;
layout(location = 2) in vec3 a_rgb;
layout(location = 3) in vec2 a_mat;
uniform mat4 u_vp;
uniform mat3 u_lin;
uniform vec3 u_off;
out vec3 v_at;
out vec3 v_nrm;
out vec3 v_rgb;
out vec2 v_mat;
void main() {
    v_at = u_lin * a_pos + u_off;
    v_nrm = u_lin * a_nrm;
    v_rgb = a_rgb;
    v_mat = a_mat;
    gl_Position = u_vp * vec4(v_at, 1.0);
}
)";
// The light: the game's own for his body (its sun, its sky from above, aside and below), a shine by the material, and the sky
// at a grazing look, as polished metal has it.
const char* kFs = R"(#version 300 es
precision highp float;
uniform highp sampler2D u_depth;
uniform int u_hide;
uniform vec4 u_rows;
uniform vec4 u_view;   // forward, scale
uniform vec2 u_turn;
uniform vec4 u_place;  // this picture's dots in the eye's: scale xy, from xy
uniform vec3 u_eye;
uniform vec4 u_fwd;
uniform vec3 u_sun;
uniform vec3 u_up;
uniform vec3 u_dif;
uniform vec3 u_back;
uniform vec3 u_top;
uniform vec3 u_side;
uniform vec3 u_bottom;
uniform vec3 u_spec;
uniform vec4 u_tint;   // a: how solid
uniform float u_light; // 1: a light, added
in vec3 v_at;
in vec3 v_nrm;
in vec3 v_rgb;
in vec2 v_mat;
out vec4 o;
void main() {
    float a = u_tint.a;
    if (u_hide != 0) {
        vec2 uv = gl_FragCoord.xy * u_place.xy + u_place.zw;
        uv = mix(uv, 1.0 - uv, u_turn);
        float ndc = textureLod(u_depth, uv, 0.0).r * 2.0 - 1.0;
        float den = ndc * u_rows.z - u_rows.x;
        if (abs(den) > 1e-9) {
            float far = u_view.x * (u_rows.y - ndc * u_rows.w) / den / u_view.y;
            float ahead = dot(v_at, u_fwd.xyz) - u_fwd.w;
            float slack = 0.002 + 0.004 * far;
            if (far > 0.0) a *= 1.0 - smoothstep(far + slack, far + slack * 2.0, ahead);
        }
    }
    if (a < 0.004) discard;
    vec3 base = v_rgb * u_tint.rgb;
    vec3 see = normalize(u_eye - v_at);
    if (u_light > 0.5) {
        // 1.0.1 (item 89b): a shine under 0 is a soft light (nobody else has one: as they were): it goes out toward its edge, where its
        // skin turns away from the eye, and takes a part of what is behind it, so that a flame before a bright sky keeps its colour
        float soft = max(0.0, -v_mat.x);
        // (item 101: ... and where its glow ends, a thin end that fades and does not break into dots; nobody else's is under 0.3)
        if (soft > 0.0) a *= pow(clamp(abs(dot(normalize(v_nrm), see)), 0.0, 1.0), 3.0 * soft) * smoothstep(0.0, 0.3, v_mat.y);
        o = vec4(base * v_mat.y * a, soft > 0.0 ? 0.55 * a : 0.0);
        return;
    }
    vec3 n = normalize(v_nrm);
    if (dot(n, see) < 0.0) n = -n;
    float up = dot(n, u_up), sun = dot(n, u_sun);
    vec3 sky = up > 0.0 ? mix(u_side, u_top, up) : mix(u_side, u_bottom, -up);
    vec3 lit = sky + u_dif * max(sun, 0.0) + u_back * max(-sun, 0.0);
    vec3 mid = normalize(see + u_sun);
    float shine = v_mat.x;
    float dot_ = pow(max(dot(n, mid), 0.0), mix(10.0, 110.0, shine)) * shine * (sun > 0.0 ? 1.0 : 0.0);
    vec3 r = reflect(-see, n);
    float ru = dot(r, u_up);
    vec3 round_ = ru > 0.0 ? mix(u_side, u_top, ru) : mix(u_side, u_bottom, -ru);
    float edge = pow(1.0 - max(dot(n, see), 0.0), 4.0);
    vec3 c = base * lit + u_spec * dot_ + round_ * shine * (0.10 + 0.55 * edge) + base * v_mat.y;
    o = vec4(c * a, a);
}
)";
const char* kQuadVs = R"(#version 300 es
uniform vec4 u_at;    // middle xy, half size xy (the eye's NDC)
uniform vec2 u_used;  // the part of the picture that was drawn
out vec2 v_uv;
void main() {
    vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    v_uv = c * u_used;
    gl_Position = vec4(u_at.xy + (c * 2.0 - 1.0) * u_at.zw, 0.0, 1.0);
}
)";
const char* kQuadFs = R"(#version 300 es
precision mediump float;
uniform sampler2D u_pic;
in vec2 v_uv;
out vec4 o;
void main() { o = texture(u_pic, v_uv); }
)";
// Smoother motion (combat_marks.h build_motion's rule): its NDC now less a frame ago; the headset's depth, the other way round.
const char* kMoveVs = R"(#version 300 es
layout(location = 0) in vec3 a_pos;
uniform mat4 u_vp;
uniform mat4 u_vp_was;
uniform mat3 u_lin;
uniform vec3 u_off;
uniform mat3 u_lin_was;
uniform vec3 u_off_was;
out vec4 v_now;
out vec4 v_was;
void main() {
    v_now = u_vp * vec4(u_lin * a_pos + u_off, 1.0);
    v_was = u_vp_was * vec4(u_lin_was * a_pos + u_off_was, 1.0);
    gl_Position = v_now;
}
)";
const char* kMoveFs = R"(#version 300 es
precision highp float;
uniform highp sampler2D u_depth;
uniform vec4 u_rows;
uniform vec4 u_view;   // forward, scale, 1 / width, 1 / height
uniform vec2 u_turn;
uniform int u_hide;
uniform float u_moves; // 0: no last frame's eye
in vec4 v_now;
in vec4 v_was;
layout(location = 0) out vec4 o;
float window(float ahead) {
    float z = ahead * u_view.y * (u_view.x < 0.0 ? -1.0 : 1.0);
    float w = u_rows.z * z + u_rows.w;
    return abs(w) > 1e-9 ? (u_rows.x * z + u_rows.y) / w * 0.5 + 0.5 : 0.0;
}
void main() {
    float ahead = v_now.w;
    if (u_hide != 0) {
        vec2 uv = gl_FragCoord.xy * u_view.zw;
        uv = mix(uv, 1.0 - uv, u_turn);
        float ndc = textureLod(u_depth, uv, 0.0).r * 2.0 - 1.0;
        float den = ndc * u_rows.z - u_rows.x;
        if (abs(den) > 1e-9) {
            float far = u_view.x * (u_rows.y - ndc * u_rows.w) / den / u_view.y;
            if (far > 0.0 && ahead > far + (0.002 + 0.004 * far) * 1.5) discard;
        }
    }
    float d = window(ahead);
    vec3 m = vec3(0.0);
    if (u_moves > 0.5 && v_was.w > 0.01) {
        m.xy = v_now.xy / v_now.w - v_was.xy / v_was.w;
        m.z = 2.0 * (window(v_was.w) - d);
    }
    gl_FragDepth = clamp(1.0 - d, 0.0, 1.0);
    o = vec4(m, 0.0);
}
)";

unsigned compile(GLenum kind, const char* text) {
    const unsigned s = glCreateShader(kind);
    glShaderSource(s, 1, &text, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok != 0) return s;
    char log[512] = {};
    glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
    LOGE("vr: 1.0.1 props: a shader does not compile: %s", log);
    glDeleteShader(s);
    return 0;
}
unsigned link(const char* vs, const char* fs) {
    const unsigned v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (v == 0 || f == 0) return 0;
    const unsigned p = glCreateProgram();
    glAttachShader(p, v), glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v), glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok != 0) return p;
    glDeleteProgram(p);
    LOGE("vr: 1.0.1 props: a program does not link");
    return 0;
}
int at(unsigned p, const char* n) { return glGetUniformLocation(p, n); }
void put(float lin[9], float off[3], const Pose& p, float size) {
    const Vec3 c[3] = {quest::rotate(p.orientation, {size, 0, 0}), quest::rotate(p.orientation, {0, size, 0}), quest::rotate(p.orientation, {0, 0, size})};
    for (int i = 0; i < 3; i++) lin[i * 3] = c[i].x, lin[i * 3 + 1] = c[i].y, lin[i * 3 + 2] = c[i].z;
    off[0] = p.position.x, off[1] = p.position.y, off[2] = p.position.z;
}
bool finite(const PropDraw& d) {
    for (const float x : d.lin) {
        if (!std::isfinite(x)) return false;
    }
    return std::isfinite(d.off[0]) && std::isfinite(d.off[1]) && std::isfinite(d.off[2]);
}
void depth_rows(unsigned p, const MaskDepth& d, float z, float w) {
    const bool hide = d.on && d.texture != 0;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hide ? d.texture : 0);
    glUniform1i(at(p, "u_depth"), 0);
    glUniform1i(at(p, "u_hide"), hide ? 1 : 0);
    glUniform4f(at(p, "u_rows"), d.rows[0], d.rows[1], d.rows[2], d.rows[3]);
    glUniform4f(at(p, "u_view"), d.forward, d.scale, z, w);
    glUniform2f(at(p, "u_turn"), d.flip_x ? 1.0f : 0.0f, d.flip_y ? 1.0f : 0.0f);
}
}  // namespace

void prop_place(PropDraw& d, const Pose& p, float size) { put(d.lin, d.off, p, size); }
void prop_place_was(PropDraw& d, const Pose& p, float size) { put(d.lin_was, d.off_was, p, size), d.was = true; }

bool prop_part(const float lo[3], const float hi[3], const PropDraw& d, const Pose& eye, const float fov[4], float part[4]) {
    const quest::Quat inv = quest::conjugate(eye.orientation);
    float a[4] = {1e9f, -1e9f, -1e9f, 1e9f};
    bool behind = false, before = false;
    for (int c = 0; c < 8; c++) {
        const float p[3] = {(c & 1) != 0 ? hi[0] : lo[0], (c & 2) != 0 ? hi[1] : lo[1], (c & 4) != 0 ? hi[2] : lo[2]};
        float r[3];
        for (int i = 0; i < 3; i++) r[i] = d.lin[i] * p[0] + d.lin[3 + i] * p[1] + d.lin[6 + i] * p[2] + d.off[i];
        const Vec3 e = quest::rotate(inv, Vec3{r[0], r[1], r[2]} - eye.position);
        if (!(-e.z > 0.02f)) {
            behind = true;
            continue;
        }
        before = true;
        a[0] = std::min(a[0], e.x / -e.z), a[1] = std::max(a[1], e.x / -e.z);
        a[2] = std::max(a[2], e.y / -e.z), a[3] = std::min(a[3], e.y / -e.z);
    }
    if (!before) return false;
    const float t[4] = {std::tan(fov[0]), std::tan(fov[1]), std::tan(fov[2]), std::tan(fov[3])};
    if (behind) std::copy(t, t + 4, a);  // (it reaches past the eye: the whole view)
    part[0] = std::max(t[0], a[0]), part[1] = std::min(t[1], a[1]), part[2] = std::min(t[2], a[2]), part[3] = std::max(t[3], a[3]);
    return part[1] - part[0] > 1e-4f && part[2] - part[3] > 1e-4f;
}

int PropsView::add(PropMesh m) {
    if (m.v.empty() || m.idx.empty() || m.v.size() > 65535) return -1;
    Kept k;
    std::fill(k.lo, k.lo + 3, 1e9f), std::fill(k.hi, k.hi + 3, -1e9f);
    for (const PropVertex& v : m.v) {
        for (int i = 0; i < 3; i++) k.lo[i] = std::min(k.lo[i], v.pos[i]), k.hi[i] = std::max(k.hi[i], v.pos[i]);
    }
    k.m = std::move(m);
    m_kept.push_back(std::move(k));
    return static_cast<int>(m_kept.size()) - 1;
}

void PropsView::reset() {
    m_ready = m_failed = false;
    m_prog = m_comp = m_move = m_quad = m_ms = m_ms_col = m_ms_dep = m_rs = m_rs_tex = m_fbo = 0;
    for (Kept& k : m_kept) k.vao = k.vbo = k.ibo = 0;
}

bool PropsView::upload(Kept& k) {
    if (k.vao != 0) return true;
    glGenVertexArrays(1, &k.vao), glGenBuffers(1, &k.vbo), glGenBuffers(1, &k.ibo);
    glBindVertexArray(k.vao);
    glBindBuffer(GL_ARRAY_BUFFER, k.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(k.m.v.size() * sizeof(PropVertex)), k.m.v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, k.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(k.m.idx.size() * 2), k.m.idx.data(), GL_STATIC_DRAW);
    const int size[4] = {3, 3, 3, 2};
    const size_t from[4] = {offsetof(PropVertex, pos), offsetof(PropVertex, nrm), offsetof(PropVertex, rgb), offsetof(PropVertex, shine)};
    for (unsigned i = 0; i < 4; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, sizeof(PropVertex), reinterpret_cast<const void*>(from[i]));
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0), glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return k.vao != 0;
}

bool PropsView::ensure() {
    if (m_ready || m_failed) return m_ready;
    m_prog = link(kVs, kFs), m_comp = link(kQuadVs, kQuadFs), m_move = link(kMoveVs, kMoveFs);
    glGenVertexArrays(1, &m_quad);
    glGenFramebuffers(1, &m_ms), glGenFramebuffers(1, &m_rs), glGenFramebuffers(1, &m_fbo);
    glGenRenderbuffers(1, &m_ms_col), glGenRenderbuffers(1, &m_ms_dep);
    glBindRenderbuffer(GL_RENDERBUFFER, m_ms_col);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, kSide, kSide);
    glBindRenderbuffer(GL_RENDERBUFFER, m_ms_dep);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, kSide, kSide);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ms);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_ms_col);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_ms_dep);
    const bool whole = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glGenTextures(1, &m_rs_tex);
    glBindTexture(GL_TEXTURE_2D, m_rs_tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kSide, kSide);
    for (const GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, e, GL_LINEAR);
    for (const GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_rs);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_rs_tex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_ready = m_prog != 0 && m_comp != 0 && whole;
    m_failed = !m_ready;
    if (m_failed) LOGW("vr: 1.0.1 props: the port's own things cannot be drawn on this driver (program %u %u, picture %d)", m_prog, m_comp, whole ? 1 : 0);
    else LOGI("vr: 1.0.1 props: ready (%zu models, smoother motion %s)", m_kept.size(), m_move != 0 ? "too" : "without them");
    return m_ready;
}

bool PropsView::draw_eye(unsigned texture, int w, int h, const Pose& eye, const float fov[4], const PropDraw* d, int n, const PropLight& l,
                         const MaskDepth& depth) {
    groups = dots = overs = 0;
    if (texture == 0 || w <= 0 || h <= 0 || d == nullptr || n <= 0) return false;
    n = std::min(n, kMost);
    float part[kMost][4];
    bool seen[kMost] = {}, any = false;
    for (int i = 0; i < n; i++) {
        if (d[i].mesh < 0 || d[i].mesh >= static_cast<int>(m_kept.size()) || !(d[i].alpha > 0.004f) || !finite(d[i])) continue;
        const Kept& k = m_kept[static_cast<size_t>(d[i].mesh)];
        any = (seen[i] = prop_part(k.lo, k.hi, d[i], eye, fov, part[i])) || any;
    }
    if (!any || !ensure()) return false;
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    const Mat4 view = mask_view_of(eye);
    const Vec3 f = quest::rotate(eye.orientation, {0, 0, -1});
    const glx::MaskLight& g = l.light;
    glDisable(GL_SCISSOR_TEST), glDisable(GL_STENCIL_TEST), glDisable(GL_CULL_FACE);
    glDepthRangef(0, 1), glClearDepthf(1), glClearColor(0, 0, 0, 0), glDepthFunc(GL_LEQUAL), glBlendEquation(GL_FUNC_ADD);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    bool done[kMost] = {};
    for (int first = 0; first < n; first++) {
        if (!seen[first] || done[first] || (d[first].light && d[first].over)) continue;
        float a[4] = {part[first][0], part[first][1], part[first][2], part[first][3]};
        for (int i = first; i < n; i++) {
            if (!seen[i] || d[i].group != d[first].group || (d[i].light && d[i].over)) continue;
            a[0] = std::min(a[0], part[i][0]), a[1] = std::max(a[1], part[i][1]);
            a[2] = std::max(a[2], part[i][2]), a[3] = std::min(a[3], part[i][3]);
        }
        // whole dots of the eye's picture, two more round it: drawn one to one where it is small enough
        const int x0 = std::max(0, static_cast<int>(std::floor((a[0] - tl) / (tr - tl) * static_cast<float>(w))) - 2);
        const int x1 = std::min(w, static_cast<int>(std::ceil((a[1] - tl) / (tr - tl) * static_cast<float>(w))) + 2);
        const int y0 = std::max(0, static_cast<int>(std::floor((a[3] - td) / (tu - td) * static_cast<float>(h))) - 2);
        const int y1 = std::min(h, static_cast<int>(std::ceil((a[2] - td) / (tu - td) * static_cast<float>(h))) + 2);
        const int pw = std::min(kSide, x1 - x0), ph = std::min(kSide, y1 - y0);
        if (pw <= 0 || ph <= 0) continue;
        const float ox = static_cast<float>(x0) / static_cast<float>(w), oy = static_cast<float>(y0) / static_cast<float>(h);
        const float sx = static_cast<float>(x1 - x0) / static_cast<float>(w), sy = static_cast<float>(y1 - y0) / static_cast<float>(h);
        const float box[4] = {std::atan(tl + ox * (tr - tl)), std::atan(tl + (ox + sx) * (tr - tl)), std::atan(td + (oy + sy) * (tu - td)),
                              std::atan(td + oy * (tu - td))};
        glBindFramebuffer(GL_FRAMEBUFFER, m_ms);
        glViewport(0, 0, pw, ph);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST), glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(m_prog);
        const Mat4 vp = mask_projection(box, 0.02f, 300.0f) * view;
        glUniformMatrix4fv(at(m_prog, "u_vp"), 1, GL_FALSE, vp.m);
        glUniform3f(at(m_prog, "u_eye"), eye.position.x, eye.position.y, eye.position.z);
        glUniform4f(at(m_prog, "u_fwd"), f.x, f.y, f.z, f.x * eye.position.x + f.y * eye.position.y + f.z * eye.position.z);
        glUniform4f(at(m_prog, "u_place"), sx / static_cast<float>(pw), sy / static_cast<float>(ph), ox, oy);
        depth_rows(m_prog, depth, 0, 0);
        glUniform3fv(at(m_prog, "u_sun"), 1, l.sun), glUniform3fv(at(m_prog, "u_up"), 1, l.up);
        const float shade = std::clamp(g.occlusion, 0.0f, 1.0f);
        glUniform3f(at(m_prog, "u_dif"), g.diffuse[0] * shade, g.diffuse[1] * shade, g.diffuse[2] * shade);
        glUniform3f(at(m_prog, "u_spec"), g.shine_colour[0] * shade, g.shine_colour[1] * shade, g.shine_colour[2] * shade);
        glUniform3fv(at(m_prog, "u_back"), 1, g.back), glUniform3fv(at(m_prog, "u_top"), 1, g.top);
        glUniform3fv(at(m_prog, "u_side"), 1, g.side), glUniform3fv(at(m_prog, "u_bottom"), 1, g.bottom);
        for (int pass = 0; pass < 2; pass++) {  // the solid ones, then the lights
            for (int i = first; i < n; i++) {
                if (!seen[i] || d[i].group != d[first].group || d[i].light != (pass == 1) || (d[i].light && d[i].over)) continue;
                Kept& k = m_kept[static_cast<size_t>(d[i].mesh)];
                if (!upload(k)) continue;
                glUniformMatrix3fv(at(m_prog, "u_lin"), 1, GL_FALSE, d[i].lin);
                glUniform3fv(at(m_prog, "u_off"), 1, d[i].off);
                glUniform4f(at(m_prog, "u_tint"), d[i].tint[0], d[i].tint[1], d[i].tint[2], std::min(1.0f, d[i].alpha));
                glUniform1f(at(m_prog, "u_light"), pass == 1 ? 1.0f : 0.0f);
                glDepthMask(pass == 1 ? GL_FALSE : GL_TRUE);
                glBindVertexArray(k.vao);
                glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(k.m.idx.size()), GL_UNSIGNED_SHORT, nullptr);
                done[i] = true;
            }
        }
        glDepthMask(GL_TRUE);
        glBindVertexArray(0);
        glDisable(GL_DEPTH_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_ms), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_rs);
        glBlitFramebuffer(0, 0, pw, ph, 0, 0, pw, ph, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        const GLenum gone[2] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
        glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, gone);
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glViewport(0, 0, w, h);
        glUseProgram(m_comp);
        glUniform4f(at(m_comp, "u_at"), ox * 2 + sx - 1, oy * 2 + sy - 1, sx, sy);
        glUniform2f(at(m_comp, "u_used"), static_cast<float>(pw) / kSide, static_cast<float>(ph) / kSide);
        glUniform1i(at(m_comp, "u_pic"), 0);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_rs_tex);
        glBindVertexArray(m_quad);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        groups++, dots += pw * ph;
    }
    // (item 101) the soft lights that need no smoothing: all of them in one go onto the eye's picture, within the part of it they are in
    float a[4] = {1e9f, -1e9f, -1e9f, 1e9f};
    for (int i = 0; i < n; i++) {
        if (!seen[i] || !d[i].light || !d[i].over) continue;
        overs++;
        a[0] = std::min(a[0], part[i][0]), a[1] = std::max(a[1], part[i][1]), a[2] = std::max(a[2], part[i][2]), a[3] = std::min(a[3], part[i][3]);
    }
    if (overs > 0) {
        const int x0 = std::clamp(static_cast<int>(std::floor((a[0] - tl) / (tr - tl) * static_cast<float>(w))) - 2, 0, w), x1 = std::clamp(static_cast<int>(std::ceil((a[1] - tl) / (tr - tl) * static_cast<float>(w))) + 2, 0, w);
        const int y0 = std::clamp(static_cast<int>(std::floor((a[3] - td) / (tu - td) * static_cast<float>(h))) - 2, 0, h), y1 = std::clamp(static_cast<int>(std::ceil((a[2] - td) / (tu - td) * static_cast<float>(h))) + 2, 0, h);
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glViewport(0, 0, w, h), glScissor(x0, y0, x1 - x0, y1 - y0), glEnable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST), glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glUseProgram(m_prog);
        const Mat4 vp = mask_projection(fov, 0.02f, 300.0f) * view;
        glUniformMatrix4fv(at(m_prog, "u_vp"), 1, GL_FALSE, vp.m);
        glUniform3f(at(m_prog, "u_eye"), eye.position.x, eye.position.y, eye.position.z);
        glUniform4f(at(m_prog, "u_fwd"), f.x, f.y, f.z, f.x * eye.position.x + f.y * eye.position.y + f.z * eye.position.z);
        glUniform4f(at(m_prog, "u_place"), 1 / static_cast<float>(w), 1 / static_cast<float>(h), 0, 0);
        depth_rows(m_prog, depth, 0, 0);
        glUniform1f(at(m_prog, "u_light"), 1.0f);
        for (int i = 0; i < n; i++) {
            if (!seen[i] || !d[i].light || !d[i].over) continue;
            Kept& k = m_kept[static_cast<size_t>(d[i].mesh)];
            if (!upload(k)) continue;
            glUniformMatrix3fv(at(m_prog, "u_lin"), 1, GL_FALSE, d[i].lin);
            glUniform3fv(at(m_prog, "u_off"), 1, d[i].off);
            glUniform4f(at(m_prog, "u_tint"), d[i].tint[0], d[i].tint[1], d[i].tint[2], std::min(1.0f, d[i].alpha));
            glBindVertexArray(k.vao);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(k.m.idx.size()), GL_UNSIGNED_SHORT, nullptr);
        }
        glBindVertexArray(0);
        glDisable(GL_SCISSOR_TEST);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return groups + overs > 0;
}

void PropsView::draw_motion(int w, int h, const Pose& eye, const Pose* then, const float fov[4], const PropDraw* d, int n, const MaskDepth& depth) {
    if (!m_ready || m_move == 0 || d == nullptr || n <= 0 || w <= 0 || h <= 0 || !depth.on || depth.texture == 0) return;
    GLint array_was = 0, vao_was = 0, prog_was = 0, func_was = 0, tex_was = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_was), glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao_was);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog_was), glGetIntegerv(GL_DEPTH_FUNC, &func_was);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex_was);
    glUseProgram(m_move);
    glDepthFunc(GL_GEQUAL);  // (the headset's depth: nearer is more; its own near side over its far one)
    depth_rows(m_move, depth, 1.0f / static_cast<float>(w), 1.0f / static_cast<float>(h));
    const Mat4 pr = mask_projection(fov, 0.02f, 300.0f), vp = pr * mask_view_of(eye), was = pr * mask_view_of(then != nullptr ? *then : eye);
    glUniformMatrix4fv(at(m_move, "u_vp"), 1, GL_FALSE, vp.m), glUniformMatrix4fv(at(m_move, "u_vp_was"), 1, GL_FALSE, was.m);
    glUniform1f(at(m_move, "u_moves"), then != nullptr ? 1.0f : 0.0f);
    for (int i = 0; i < std::min(n, kMost); i++) {
        float part[4];
        if (d[i].light || d[i].alpha < 0.5f || d[i].mesh < 0 || d[i].mesh >= static_cast<int>(m_kept.size()) || !finite(d[i])) continue;
        Kept& k = m_kept[static_cast<size_t>(d[i].mesh)];
        if (k.vao == 0 || !prop_part(k.lo, k.hi, d[i], eye, fov, part)) continue;
        glUniformMatrix3fv(at(m_move, "u_lin"), 1, GL_FALSE, d[i].lin), glUniform3fv(at(m_move, "u_off"), 1, d[i].off);
        glUniformMatrix3fv(at(m_move, "u_lin_was"), 1, GL_FALSE, d[i].was ? d[i].lin_was : d[i].lin);
        glUniform3fv(at(m_move, "u_off_was"), 1, d[i].was ? d[i].off_was : d[i].off);
        glBindVertexArray(k.vao);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(k.m.idx.size()), GL_UNSIGNED_SHORT, nullptr);
    }
    glDepthFunc(static_cast<GLenum>(func_was));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_was));
    glBindVertexArray(static_cast<GLuint>(vao_was));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_was));
    glUseProgram(static_cast<GLuint>(prog_was));
}

}  // namespace tvr
