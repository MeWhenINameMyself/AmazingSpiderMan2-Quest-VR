// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/space_warp.h"
#include "vr/warp_jump.h"  // 1.0.1 (item 107)

#include <GLES3/gl32.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "core/log.h"

namespace tvr {
namespace {

const char* kVs = R"(#version 300 es
precision highp float;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// u_depth: the scene's depth for this eye (0 near, 1 far), in the scene's own clip space: upside down against the eye's
// picture when u_flip is -1. The headset's depth is the other way round (1 near, 0 far: the layer's nearZ > farZ says
// so) and its z motion with it, as SH3 Quest VR gives them.
// 0.6.5 (session 26): his limbs are found in this frame's base space (u_base = to_base) and move by their own movement
// against the eyes (u_da, u_db: none = carried by the eyes); a pixel within a limb's radius moves as it, eased to the
// world's motion by kWarpReach (1.5) times it; u_bound skips the limbs for what is far from him; a pixel not on his body
// whose corners touch it takes the nearest such corner's motion and depth. space_warp_math.cpp warp_sample / warp_pixel
// are these steps in C++ (tests/space_warp_test.cpp): change both together.
// 1.0.1 (item 107, option warp_edges): and a dot of the still world at a real edge (one of its corners more than a tenth nearer:
// a lamppost, a ledge, a car, a person before a far wall) takes the NEAREST corner's motion and depth. The motion image is
// nearly five times coarser than the picture and its depth every second dot (at an edge the mean of the anti-aliasing's looks):
// with one look a dot, thin things and edges moved with what lay behind them in the made pictures (torn or doubled).
const char* kFs = R"(#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D u_depth;
uniform mat4 u_back;
uniform mat4 u_base;
uniform mat4 u_clip;
uniform vec2 u_size;
uniform float u_flip;
uniform int u_count;
uniform vec4 u_a[22];
uniform vec4 u_b[22];
uniform vec4 u_da[22];
uniform vec4 u_db[22];
uniform vec4 u_bound;
uniform float u_edges;
layout(location = 0) out vec4 o_motion;
const float kReach = 1.5;
// One depth sample at this pixel's place + o (pixels): its motion (xyz) and depth (w); `body` how much it moved as his.
vec4 motion_at(vec2 o, out float body) {
    body = 0.0;
    vec2 s = (gl_FragCoord.xy + o) / u_size;
    vec2 ndc = vec2(s.x * 2.0 - 1.0, (s.y * 2.0 - 1.0) * u_flip);
    float d = texture(u_depth, ndc * 0.5 + 0.5).r;
    vec4 now = vec4(ndc, d * 2.0 - 1.0, 1.0);
    vec4 world = u_back * now;
    vec3 before = now.xyz;
    if (world.w > 1e-6) before = world.xyz / world.w;
    if (u_count > 0 && d < 1.0) {
        vec4 h = u_base * now;
        vec3 p = h.xyz / h.w;
        vec3 o3 = p - u_bound.xyz;
        if (dot(o3, o3) < u_bound.w * u_bound.w) {
            float best = kReach * kReach;
            vec3 shift = vec3(0.0);
            for (int i = 0; i < u_count; i++) {
                vec3 ab = u_b[i].xyz - u_a[i].xyz;
                vec3 ap = p - u_a[i].xyz;
                float t = clamp(dot(ap, ab) * u_b[i].w, 0.0, 1.0);
                vec3 q = ap - ab * t;
                float k = dot(q, q) / (u_a[i].w * u_a[i].w);
                if (k < best) {
                    best = k;
                    shift = mix(u_da[i].xyz, u_db[i].xyz, t);
                }
            }
            if (best < kReach * kReach) {
                body = 1.0 - smoothstep(1.0, kReach, sqrt(best));
                vec4 c = u_clip * vec4(p + shift, 1.0);
                vec3 limb = now.xyz;
                if (c.w > 1e-6) limb = c.xyz / c.w;
                before = before * (1.0 - body) + limb * body;  // (exact at 1: the world's NDC can be thousands)
            }
        }
    }
    return vec4(now.x - before.x, (now.y - before.y) * u_flip, before.z - now.z, d);
}
void main() {
    float body;
    vec4 c = motion_at(vec2(0.0), body);
    float edge = u_edges * (1.0 - c.w);
    if ((u_count > 0 || u_edges > 0.0) && body <= 0.0) {
        for (int k = 0; k < 4; k++) {
            float b;
            vec4 e = motion_at(vec2((k & 1) != 0 ? 0.5 : -0.5, (k & 2) != 0 ? 0.5 : -0.5), b);
            if (b > body || (b > 0.0 && b == body && e.w < c.w)) {
                c = e;
                body = b;
            } else if (u_edges > 0.0 && body <= 0.0 && e.w < c.w && 1.0 - e.w > edge) {
                c = e;
            }
        }
    }
    gl_FragDepth = 1.0 - c.w;
    o_motion = vec4(c.xyz, 0.0);
}
)";

// 0.6.8 his webs (space_warp.h WarpWebs): each strand's ribbon over the world's motion, where the overlay drew it: hidden
// by its rule (overlay.cpp kWebFs: the scene's depth at the same place nearer by more than 3 cm + 1%), with its own
// depth (the game's window depth of its distance, by the same rows, the headset's way round as the world's) and its own
// motion (warp_web_corners). tools/test_warp_webs.py checks the hide rule is the overlay's, word for word.
const char* kWebVs = R"(#version 300 es
layout(location = 0) in vec4 a_clip;
layout(location = 1) in vec4 a_motion;  // xyz its motion, w metres ahead
out vec4 v_motion;
void main() {
    v_motion = a_motion;
    gl_Position = a_clip;
}
)";
const char* kWebFs = R"(#version 300 es
precision highp float;
uniform highp sampler2D u_depth;
uniform vec4 u_rows;    // p22, p23, p32, p33
uniform vec4 u_view;    // forward, scale, 1 / width, 1 / height (the motion image's)
uniform vec2 u_turn;    // 1: the depth copy lies the other way round in x, y (as the overlay's)
in vec4 v_motion;
layout(location = 0) out vec4 o_motion;
void main() {
    float ahead = v_motion.w;
    vec2 uv = gl_FragCoord.xy * u_view.zw;
    uv = mix(uv, 1.0 - uv, u_turn);
    float ndc = textureLod(u_depth, uv, 0.0).r * 2.0 - 1.0;
    float den = ndc * u_rows.z - u_rows.x;
    if (abs(den) > 1e-9) {
        float far = u_view.x * (u_rows.y - ndc * u_rows.w) / den / u_view.y;
        if (far > 0.0 && ahead > far + 0.03 + 0.01 * far) discard;
    }
    float z = ahead * u_view.y * (u_view.x < 0.0 ? -1.0 : 1.0);
    float w = u_rows.z * z + u_rows.w;
    float d = abs(w) > 1e-9 ? (u_rows.x * z + u_rows.y) / w * 0.5 + 0.5 : 0.0;
    gl_FragDepth = clamp(1.0 - d, 0.0, 1.0);
    o_motion = vec4(v_motion.xyz, 0.0);
}
)";
constexpr int kWebRing = 4;  // frames of the webs' buffer written in turn (each eye, each strand its own part): never one
                             // the driver may still read
static_assert(sizeof(WarpWebCorner) == 32, "a web corner: two vec4s");

// 0.6.9 cars and people (space_warp.h warp_match_objects): each picked draw of the game's again, from its own buffers, with
// this frame's and last frame's matrices (the world for a rigid thing; for a person both palettes, model to the world, as
// the game's character_vp skins: the weights times WeightMask, each slot's matrix): where the eye sees it now (gl_Position,
// the motion image's way up) and where it was (last frame's eye, this frame's field of view, space_warp.h obj_then).
// space_warp_math.cpp warp_obj_vertex / warp_obj_motion are these steps in C++ (tests/warp_objects_test.cpp).
const char* kObjVs = R"(#version 300 es
precision highp float;
precision highp int;
layout(location = 0) in vec4 a_pos;
layout(location = 1) in vec4 a_slot;
layout(location = 2) in vec4 a_weight;
uniform mat4 u_now;        // the world to this eye's clip space now (the scene's way up)
uniform mat4 u_then;       // the world to last frame's eye's clip space of a still place
uniform mat4 u_world_now;  // a rigid thing's world now and last frame
uniform mat4 u_world_then;
uniform vec4 u_mask;
uniform int u_skinned;
uniform float u_flip;
layout(std140) uniform Palettes {
    mat4 now[54];
    mat4 then[54];
} u_pal;
out vec4 v_now;
out vec4 v_then;
void main() {
    vec4 p = vec4(a_pos.xyz, 1.0);
    vec3 pn = vec3(0.0);
    vec3 pt = vec3(0.0);
    if (u_skinned != 0) {
        vec4 w = a_weight * u_mask;
        for (int i = 0; i < 4; i++) {
            int k = clamp(int(a_slot[i]), 0, 53);
            pn += w[i] * (u_pal.now[k] * p).xyz;
            pt += w[i] * (u_pal.then[k] * p).xyz;
        }
    } else {
        pn = (u_world_now * p).xyz;
        pt = (u_world_then * p).xyz;
    }
    v_now = u_now * vec4(pn, 1.0);
    v_then = u_then * vec4(pt, 1.0);
    gl_Position = vec4(v_now.x, v_now.y * u_flip, v_now.z, v_now.w);
}
)";
// Only where the scene shows it: the scene's depth at this dot (the same sample the world's pass took) must be its own
// within 5 cm + 2%: nearer by more hides it (another thing before it), farther by more means the game's draw left this dot
// out (an alpha test, the head cut, a hole: what shows there is behind it, and moves as the world). Its own motion: NDC
// now less then (x, y in the eye's picture's way up, z the headset's way round); the depth stays the world pass's (the
// scene's own, it among it).
const char* kObjFs = R"(#version 300 es
precision highp float;
uniform highp sampler2D u_depth;
uniform vec2 u_size;    // the motion image's
uniform float u_flip;
uniform vec2 u_range;   // metres: what depth 0 and 1 stand for
in vec4 v_now;
in vec4 v_then;
layout(location = 0) out vec4 o_motion;
float metres(float d) { return u_range.x * u_range.y / (u_range.y - d * (u_range.y - u_range.x)); }
void main() {
    if (v_now.w <= 1e-6 || v_then.w <= 1e-6) discard;
    vec3 now = v_now.xyz / v_now.w;
    vec3 then = v_then.xyz / v_then.w;
    vec2 s = gl_FragCoord.xy / u_size;
    vec2 ndc = vec2(s.x * 2.0 - 1.0, (s.y * 2.0 - 1.0) * u_flip);
    float scene = texture(u_depth, ndc * 0.5 + 0.5).r;
    float d = clamp(now.z * 0.5 + 0.5, 0.0, 1.0);
    float ahead = metres(d);
    if (abs(metres(scene) - ahead) > 0.05 + 0.02 * ahead) discard;
    o_motion = vec4(now.x - then.x, (now.y - then.y) * u_flip, then.z - now.z, 0.0);
}
)";
constexpr int kObjRing = 4;          // frames of the palettes' buffer written in turn
constexpr GLuint kObjBinding = 5;    // the palettes' uniform buffer binding (the game, an ES 2 engine, uses none)
constexpr long kObjPalette = 2L * kObjBones * 64;  // a pick's two palettes (std140: mat4s, 64 bytes each)
constexpr int kObjCheckEvery = 900;  // frames with things between two looks at the GL errors after the first three

GLuint compile(GLenum type, const char* src) {
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[600] = {};
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        LOGE("smoother motion: a shader did not compile: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint link_program(const char* vs, const char* fs) {
    const GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    GLuint prog = 0;
    if (v != 0 && f != 0) {
        prog = glCreateProgram();
        glAttachShader(prog, v);
        glAttachShader(prog, f);
        glLinkProgram(prog);
        GLint ok = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) {
            glDeleteProgram(prog);
            prog = 0;
        }
    }
    if (v != 0) glDeleteShader(v);
    if (f != 0) glDeleteShader(f);
    return prog;
}

}  // namespace

bool SpaceWarp::wanted(int mode, bool play, double now, double work_seconds, double period_seconds) {
    if (mode == 0 || !play) {
        m_auto.reset();
        return false;
    }
    if (mode == 1) return true;
    // by itself: the frames' mean work over about a second against one display's time (space_warp.h WarpAuto: on above
    // 92% of it for a second; 0.6.5: off only after 20 s on and 5 s in a row under 70%, so it does not come and go)
    const int change = m_auto.step(now, work_seconds, period_seconds);
    if (change == 1) {
        TVR_LOG_LIMITED(20, kInfo, "smoother motion: on (the game's frames take %.1f ms, a display's time is %.1f)",
                        m_auto.mean * 1000.0, period_seconds * 1000.0);
    } else if (change == 2) {
        TVR_LOG_LIMITED(20, kInfo, "smoother motion: off (the game's frames have taken %.1f ms for %.0f s: every picture "
                        "can be its own)", m_auto.mean * 1000.0, WarpAuto::kAutoLowFor);
    }
    return m_auto.on;
}

void SpaceWarp::reset() {
    m_prog = m_vao = m_fbo = m_sampler = 0;
    m_failed = false;
    m_then = WarpView{};
    m_body_then = WarpBody{};
    m_web_prog = m_web_vao = m_web_vbo = 0;
    m_web_failed = false;
    m_web_ring = 0;
    m_webs_then = WarpWebs{};
    // 0.6.9 cars and people: the context's objects are gone with it; last frame's draws name the old context's buffers
    m_obj_prog = m_obj_vao = m_obj_ubo = 0;
    m_obj_failed = false;
    m_obj_checks = 0;
    m_obj_ring = 0;
    keep_objects(nullptr);
}

void SpaceWarp::none() {
    m_then = WarpView{};
    m_body_then = WarpBody{};
    m_webs_then = WarpWebs{};
    keep_objects(nullptr);  // 0.6.9
    m_given = false;
}

// 0.6.9 cars and people: this frame's draws kept for the next (their palettes with them); null: none
void SpaceWarp::keep_objects(const ObjFrame* objects) {
    m_obj_then.clear();
    m_obj_then_bones.clear();
    m_obj_then_frame = -10;
    m_obj_skipped = 0;
    if (objects == nullptr || !objects->valid || objects->count <= 0 || objects->draws == nullptr) return;
    m_obj_then.assign(objects->draws, objects->draws + objects->count);
    if (objects->bones != nullptr && objects->bone_count > 0) {
        m_obj_then_bones.assign(objects->bones, objects->bones + static_cast<size_t>(objects->bone_count) * 16u);
    }
    for (const ObjDraw& d : m_obj_then) {  // (a palette past the pool: never matched)
        if (d.skinned && static_cast<long>(d.bone_at) + d.bones > objects->bone_count) {
            m_obj_then.clear();
            m_obj_then_bones.clear();
            return;
        }
    }
    m_obj_then_frame = objects->frame;
}

// 0.6.9 cars and people: their program (both palettes from a uniform buffer), its vertex array and the palettes' buffer (a
// ring of kObjRing frames of kWarpObjMostSkinned picks); failing, they are left out of the motion for the run (0.6.8's way)
bool SpaceWarp::ensure_objects() {
    if (m_obj_prog != 0) return true;
    if (m_obj_failed) return false;
    GLint align = 256, block_most = 0;
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &align);
    glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &block_most);
    if (align < 1) align = 256;
    m_obj_slot_bytes = (kObjPalette + align - 1) / align * align;
    const char* why = nullptr;
    if (block_most < kObjPalette) why = "the driver's uniform buffers are too small";
    GLuint prog = 0;
    if (why == nullptr) {
        prog = link_program(kObjVs, kObjFs);
        if (prog == 0) why = "their shader";
    }
    GLuint block = GL_INVALID_INDEX;
    if (prog != 0) {
        block = glGetUniformBlockIndex(prog, "Palettes");
        GLint size = 0;
        if (block != GL_INVALID_INDEX) glGetActiveUniformBlockiv(prog, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
        if (block == GL_INVALID_INDEX || size != kObjPalette) why = "their palettes' layout";
    }
    if (why != nullptr) {
        if (prog != 0) glDeleteProgram(prog);
        m_obj_failed = true;
        LOGE("smoother motion: cars and people are left out of the motion (%s): moved as the world, 0.6.8's way", why);
        return false;
    }
    while (glGetError() != GL_NO_ERROR) {
    }
    GLint prog_was = 0, vao_was = 0, array_was = 0, ubo_was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog_was);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao_was);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_was);
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &ubo_was);
    m_obj_prog = prog;
    glUniformBlockBinding(prog, block, kObjBinding);
    const auto u = [&](const char* n) { return glGetUniformLocation(prog, n); };
    m_u_obj_now = u("u_now");
    m_u_obj_then = u("u_then");
    m_u_obj_wnow = u("u_world_now");
    m_u_obj_wthen = u("u_world_then");
    m_u_obj_mask = u("u_mask");
    m_u_obj_skin = u("u_skinned");
    m_u_obj_flip = u("u_flip");
    m_u_obj_size = u("u_size");
    m_u_obj_range = u("u_range");
    glUseProgram(prog);
    glUniform1i(u("u_depth"), 0);
    glGenVertexArrays(1, &m_obj_vao);
    glGenBuffers(1, &m_obj_ubo);
    glBindBuffer(GL_UNIFORM_BUFFER, m_obj_ubo);
    glBufferData(GL_UNIFORM_BUFFER, kObjRing * kWarpObjMostSkinned * static_cast<GLsizeiptr>(m_obj_slot_bytes), nullptr,
                 GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, static_cast<GLuint>(ubo_was));
    glUseProgram(static_cast<GLuint>(prog_was));
    glBindVertexArray(static_cast<GLuint>(vao_was));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_was));
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        glDeleteProgram(m_obj_prog);
        glDeleteVertexArrays(1, &m_obj_vao);
        glDeleteBuffers(1, &m_obj_ubo);
        m_obj_prog = m_obj_vao = m_obj_ubo = 0;
        m_obj_failed = true;
        LOGE("smoother motion: cars and people are left out of the motion (GL error 0x%x making their pass): moved as the "
             "world, 0.6.8's way", err);
        return false;
    }
    m_obj_checks = 0;
    return true;
}

// 0.6.9 cars and people: this frame's draws against last frame's (space_warp.h warp_match_objects), the picked people's
// two palettes into this frame's part of the palettes' buffer. Returns how many are drawn again (each eye).
int SpaceWarp::pick_objects(const WarpView& now, const WarpMotion& m, const ObjFrame& objects) {
    WarpObjCounts c;
    float eye[3] = {0, 0, 0};
    Mat4 inv;
    if (invert(now.world_to_base, inv)) {
        for (int r = 0; r < 3; r++) eye[r] = inv.at(r, 3);
    }
    // (last frame's: the GL layer's frame just before, or before frames the game drew nothing in, as m_then is)
    const bool last = objects.frame == m_obj_then_frame + 1 + m_obj_skipped && !m_obj_then.empty();
    const int n = !m.obj_valid || !last
                      ? 0
                      : warp_match_objects(m_obj_then.data(), static_cast<int>(m_obj_then.size()), m_obj_then_bones.data(),
                                           objects.draws, objects.count, objects.bones, now.scale, eye, m_obj_pick, c);
    if (!m.obj_valid || !last) c.seen = c.unmatched = objects.count;
    m_obj_stats.seen += c.seen;
    m_obj_stats.matched += c.matched;
    m_obj_stats.moved += c.moved;
    m_obj_stats.ambiguous += c.ambiguous;
    m_obj_stats.unmatched += c.unmatched;
    m_obj_stats.capped += c.capped;
    m_obj_stats.left_written += objects.written;
    m_obj_stats.left_other += objects.other_camera;
    m_obj_stats.left_many += objects.too_many;
    if (n <= 0) return 0;
    // the people's palettes: now's then last frame's, each 54 (zeros past its own), at a slot of its own
    int people = 0;
    for (int k = 0; k < n; k++) m_obj_slot[k] = objects.draws[m_obj_pick[k].now].skinned ? people++ : -1;
    if (people > 0) {
        m_obj_ring = (m_obj_ring + 1) % kObjRing;
        GLint ubo_was = 0;
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &ubo_was);
        glBindBuffer(GL_UNIFORM_BUFFER, m_obj_ubo);
        const GLintptr part = static_cast<GLintptr>(m_obj_ring) * kWarpObjMostSkinned * m_obj_slot_bytes;
        auto* to = static_cast<unsigned char*>(glMapBufferRange(GL_UNIFORM_BUFFER, part, people * m_obj_slot_bytes,
            GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT));
        bool ok = to != nullptr;
        if (ok) {
            std::memset(to, 0, static_cast<size_t>(people * m_obj_slot_bytes));
            for (int k = 0; k < n; k++) {
                if (m_obj_slot[k] < 0) continue;
                const ObjDraw& d = objects.draws[m_obj_pick[k].now];
                const ObjDraw& t = m_obj_then[static_cast<size_t>(m_obj_pick[k].then)];
                unsigned char* at = to + m_obj_slot[k] * m_obj_slot_bytes;
                std::memcpy(at, objects.bones + static_cast<size_t>(d.bone_at) * 16u, static_cast<size_t>(d.bones) * 64u);
                std::memcpy(at + kObjBones * 64, m_obj_then_bones.data() + static_cast<size_t>(t.bone_at) * 16u,
                            static_cast<size_t>(t.bones) * 64u);
            }
            ok = glUnmapBuffer(GL_UNIFORM_BUFFER) == GL_TRUE;
        }
        glBindBuffer(GL_UNIFORM_BUFFER, static_cast<GLuint>(ubo_was));
        if (!ok) {
            TVR_LOG_LIMITED(3, kWarn, "smoother motion: the people's palettes could not be handed to the driver (this frame: "
                            "cars alone)");
            int k2 = 0;  // (the people out of this frame's picks)
            for (int k = 0; k < n; k++) {
                if (m_obj_slot[k] < 0) m_obj_pick[k2++] = m_obj_pick[k];
            }
            for (int k = 0; k < k2; k++) m_obj_slot[k] = -1;
            m_obj_stats.drawn += k2;
            return k2;
        }
    }
    m_obj_stats.drawn += n;
    return n;
}

// 0.6.9 cars and people over the world's motion of eye `eye` (the world's pass's state kept: its framebuffer, depth test
// ALWAYS with writes, no blending, no culling; the scene's depth on unit 0): each picked draw from the game's own buffers
// in this pass's vertex array; after it the program, the vertex array, the array and uniform buffers as before, and the
// vertex array holds none of the game's buffers.
void SpaceWarp::draw_objects(const quest::MotionTarget& t, const WarpMotion& m, int eye, bool flipped, int n) {
    if (n <= 0 || m_obj_prog == 0 || m_obj_frame == nullptr || !m.obj_valid) return;
    if (m_obj_check_now) {  // (its own errors alone)
        while (glGetError() != GL_NO_ERROR) {
        }
    }
    glDepthMask(GL_FALSE);  // (the depth is the scene's, they among it: the world pass wrote it)
    GLint array_was = 0, vao_was = 0, ubo_was = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_was);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao_was);
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &ubo_was);
    glUseProgram(m_obj_prog);
    glUniformMatrix4fv(m_u_obj_now, 1, GL_FALSE, m.obj_now[eye].m);
    glUniformMatrix4fv(m_u_obj_then, 1, GL_FALSE, m.obj_then[eye].m);
    glUniform1f(m_u_obj_flip, flipped ? -1.0f : 1.0f);
    glUniform2f(m_u_obj_size, static_cast<float>(t.width), static_cast<float>(t.height));
    glUniform2f(m_u_obj_range, m_obj_range[0], m_obj_range[1]);
    glBindVertexArray(m_obj_vao);
    const auto attrib = [](GLuint at, const ObjAttrib& a) {
        glBindBuffer(GL_ARRAY_BUFFER, a.buffer);
        glEnableVertexAttribArray(at);
        glVertexAttribPointer(at, a.size, a.type, a.normalized ? GL_TRUE : GL_FALSE, a.stride,
                              reinterpret_cast<const void*>(static_cast<std::uintptr_t>(a.offset)));
    };
    const GLintptr part = static_cast<GLintptr>(m_obj_ring) * kWarpObjMostSkinned * m_obj_slot_bytes;
    for (int k = 0; k < n; k++) {
        const ObjDraw& d = m_obj_frame->draws[m_obj_pick[k].now];
        const ObjDraw& was = m_obj_then[static_cast<size_t>(m_obj_pick[k].then)];
        attrib(0, d.pos);
        if (d.skinned && m_obj_slot[k] >= 0) {
            attrib(1, d.slots);
            attrib(2, d.weights);
            glUniform1i(m_u_obj_skin, 1);
            glUniform4fv(m_u_obj_mask, 1, d.mask);
            glBindBufferRange(GL_UNIFORM_BUFFER, kObjBinding, m_obj_ubo, part + m_obj_slot[k] * m_obj_slot_bytes,
                              static_cast<GLsizeiptr>(kObjPalette));
        } else if (!d.skinned) {
            glDisableVertexAttribArray(1);
            glDisableVertexAttribArray(2);
            glUniform1i(m_u_obj_skin, 0);
            glUniformMatrix4fv(m_u_obj_wnow, 1, GL_FALSE, d.world);
            glUniformMatrix4fv(m_u_obj_wthen, 1, GL_FALSE, was.world);
        } else {
            continue;
        }
        if (d.indexed) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.index_buffer);
            glDrawElements(d.mode, d.count, d.index_type, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(d.index_offset)));
        } else {
            glDrawArrays(d.mode, d.first, d.count);
        }
    }
    // none of the game's buffers left in this pass's vertex array (they may be deleted; a vertex array would hold them)
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    for (GLuint at = 0; at < 3; at++) {
        glDisableVertexAttribArray(at);
        glVertexAttribPointer(at, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, kObjBinding, 0);
    glBindBuffer(GL_UNIFORM_BUFFER, static_cast<GLuint>(ubo_was));
    glBindVertexArray(static_cast<GLuint>(vao_was));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_was));
    glUseProgram(m_prog);
    glDepthMask(GL_TRUE);
    if (m_obj_check_now) {
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR && m_obj_error == GL_NO_ERROR) m_obj_error = err;
    }
}

bool SpaceWarp::ensure() {
    if (m_prog != 0) return true;
    if (m_failed) return false;
    const GLuint v = compile(GL_VERTEX_SHADER, kVs), f = compile(GL_FRAGMENT_SHADER, kFs);
    if (v != 0 && f != 0) {
        m_prog = glCreateProgram();
        glAttachShader(m_prog, v);
        glAttachShader(m_prog, f);
        glLinkProgram(m_prog);
        GLint ok = 0;
        glGetProgramiv(m_prog, GL_LINK_STATUS, &ok);
        if (!ok) {
            glDeleteProgram(m_prog);
            m_prog = 0;
        }
    }
    if (v != 0) glDeleteShader(v);
    if (f != 0) glDeleteShader(f);
    if (m_prog == 0) {
        m_failed = true;
        LOGE("smoother motion: off (its shader)");
        return false;
    }
    const auto u = [&](const char* n) { return glGetUniformLocation(m_prog, n); };
    m_u_back = u("u_back");
    m_u_base = u("u_base");
    m_u_clip = u("u_clip");
    m_u_size = u("u_size");
    m_u_flip = u("u_flip");
    m_u_count = u("u_count");
    m_u_a = u("u_a[0]");
    m_u_b = u("u_b[0]");
    m_u_da = u("u_da[0]");
    m_u_db = u("u_db[0]");
    m_u_bound = u("u_bound");
    m_u_edges = u("u_edges");  // 1.0.1 (item 107)
    glUseProgram(m_prog);
    glUniform1i(u("u_depth"), 0);
    glGenVertexArrays(1, &m_vao);
    glGenFramebuffers(1, &m_fbo);
    glGenSamplers(1, &m_sampler);
    glSamplerParameteri(m_sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(m_sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(m_sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_sampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    // 0.6.8 his webs: their own program; failing, the world's motion goes on without them
    if (m_web_prog == 0 && !m_web_failed) {
        m_web_prog = link_program(kWebVs, kWebFs);
        if (m_web_prog == 0) {
            m_web_failed = true;
            LOGE("smoother motion: his webs are left out of the motion (their shader)");
        } else {
            const auto w = [&](const char* n) { return glGetUniformLocation(m_web_prog, n); };
            m_u_web_rows = w("u_rows");
            m_u_web_view = w("u_view");
            m_u_web_turn = w("u_turn");
            glUseProgram(m_web_prog);
            glUniform1i(w("u_depth"), 0);
            glUseProgram(m_prog);
            GLint array_bound = 0, vao_bound = 0;
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_bound);
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao_bound);
            glGenVertexArrays(1, &m_web_vao);
            glGenBuffers(1, &m_web_vbo);
            glBindVertexArray(m_web_vao);
            glBindBuffer(GL_ARRAY_BUFFER, m_web_vbo);
            glBufferData(GL_ARRAY_BUFFER, kWebRing * 2 * 2 * kWarpWebCorners * static_cast<GLsizeiptr>(sizeof(WarpWebCorner)),
                         nullptr, GL_DYNAMIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(WarpWebCorner),
                                  reinterpret_cast<const void*>(offsetof(WarpWebCorner, clip)));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(WarpWebCorner),
                                  reinterpret_cast<const void*>(offsetof(WarpWebCorner, motion)));
            glBindVertexArray(static_cast<GLuint>(vao_bound));
            glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_bound));
        }
    }
    return true;
}

// 0.6.8 his webs over the world's motion of eye `eye` (m_web_corner, `webs` corners of each strand), into the motion
// image and depth bound: the world's pass's state kept (its depth test ALWAYS, writes on, no blending); after it the
// program, the vertex array and the array buffer are as that pass left them.
void SpaceWarp::draw_webs(const quest::MotionTarget& t, int eye, const int webs[2]) {
    if (m_web_prog == 0 || webs == nullptr || (webs[0] < 3 && webs[1] < 3)) return;
    GLint array_bound = 0, vao_bound = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_bound);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao_bound);
    const int part = (m_web_ring * 2 + eye) * 2;  // this frame's part of the buffer, this eye's: two strands
    const GLsizeiptr size = 2 * kWarpWebCorners * static_cast<GLsizeiptr>(sizeof(WarpWebCorner));
    glBindBuffer(GL_ARRAY_BUFFER, m_web_vbo);
    void* to = glMapBufferRange(GL_ARRAY_BUFFER, part * kWarpWebCorners * static_cast<GLintptr>(sizeof(WarpWebCorner)), size,
                                GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
    bool ok = false;
    if (to != nullptr) {
        std::memcpy(to, m_web_corner, static_cast<size_t>(size));
        ok = glUnmapBuffer(GL_ARRAY_BUFFER) == GL_TRUE;
    }
    if (ok) {
        const WarpDepthRows& r = m_web_rows;
        glUseProgram(m_web_prog);
        glUniform4f(m_u_web_rows, r.p22, r.p23, r.p32, r.p33);
        glUniform4f(m_u_web_view, r.forward, r.scale, 1.0f / static_cast<float>(t.width), 1.0f / static_cast<float>(t.height));
        glUniform2f(m_u_web_turn, r.flip_x ? 1.0f : 0.0f, r.flip_y ? 1.0f : 0.0f);
        glBindVertexArray(m_web_vao);
        for (int h = 0; h < 2; h++) {
            if (webs[h] >= 3) glDrawArrays(GL_TRIANGLE_STRIP, (part + h) * kWarpWebCorners, std::min(webs[h], kWarpWebCorners));
        }
        glUseProgram(m_prog);
    } else {
        TVR_LOG_LIMITED(3, kWarn, "smoother motion: his webs' corners could not be handed to the driver");
    }
    glBindVertexArray(static_cast<GLuint>(vao_bound));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_bound));
}

bool SpaceWarp::draw(const quest::MotionTarget& t, unsigned depth, const WarpMotion& m, int eye, bool flipped,
                     const int webs[2], int objects) {
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.motion, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, t.depth, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    const bool ok = status == GL_FRAMEBUFFER_COMPLETE;
    if (ok) {
        glViewport(0, 0, t.width, t.height);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_ALWAYS);
        glDepthMask(GL_TRUE);
        glDepthRangef(0.0f, 1.0f);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glUseProgram(m_prog);
        glBindVertexArray(m_vao);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, depth);
        glBindSampler(0, m_sampler);
        glUniformMatrix4fv(m_u_back, 1, GL_FALSE, m.back[eye].m);
        glUniformMatrix4fv(m_u_base, 1, GL_FALSE, m.to_base[eye].m);    // (0.6.5: the limbs are in this frame's base space)
        glUniformMatrix4fv(m_u_clip, 1, GL_FALSE, m.clip_then[eye].m);
        glUniform2f(m_u_size, static_cast<float>(t.width), static_cast<float>(t.height));
        glUniform1f(m_u_flip, flipped ? -1.0f : 1.0f);
        glUniform1i(m_u_count, m.limbs);
        if (m.limbs > 0) {
            glUniform4fv(m_u_a, m.limbs, &m.limb_a[0][0]);
            glUniform4fv(m_u_b, m.limbs, &m.limb_b[0][0]);
            glUniform4fv(m_u_da, m.limbs, &m.limb_da[0][0]);
            glUniform4fv(m_u_db, m.limbs, &m.limb_db[0][0]);
        }
        glUniform4fv(m_u_bound, 1, m.bound);
        glUniform1f(m_u_edges, m_edges ? kWarpEdgeNearer : 0.0f);  // 1.0.1 (item 107)
        glDrawArrays(GL_TRIANGLES, 0, 3);
        draw_objects(t, m, eye, flipped, objects);  // (0.6.9: cars and people over it, where the scene shows them; none:
                                                    // nothing else is done)
        draw_webs(t, eye, webs);  // (0.6.8: his webs over it, where the overlay drew them; none: nothing else is done)
        if (m_props != nullptr) m_props(t.width, t.height, eye);  // 1.0.1 (item 78)
        if (m_mask != nullptr) m_mask(t.width, t.height, eye);  // 1.0.1 (item 57)
        if (m_marks != nullptr) m_marks(t.width, t.height, eye);  // 1.0.1 (item 59 B): over it, as the overlay draws them
        glBindSampler(0, 0);
        glBindVertexArray(0);
        glDisable(GL_DEPTH_TEST);
    } else {
        TVR_LOG_LIMITED(1, kWarn, "smoother motion: the headset's motion images cannot be drawn into (0x%x)", status);
    }
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

void SpaceWarp::frame(quest::Headset& headset, const WarpView& now, const WarpBody& body, const unsigned depth[2],
                      bool fresh, const WarpWebs* webs, const ObjFrame* objects) {
    // 0.6.9 cars and people: whatever this frame does, its draws are the next frame's last (after this frame's pass, which
    // reads last frame's); null (the option off): none kept. A frame the game drew nothing in keeps last frame's (the
    // world's m_then stays too: the next drawn frame's motion is from the last drawn one, for them as for the world).
    struct Keep {
        SpaceWarp* s;
        const ObjFrame* o;
        bool fresh;
        ~Keep() {
            if (fresh || o == nullptr) {
                s->keep_objects(o);
            } else {
                s->m_obj_skipped++;
            }
            s->m_obj_frame = nullptr;
        }
    } keep{this, objects, fresh};
    m_obj_stats.on = objects != nullptr;
    m_mask = webs != nullptr ? webs->mask : nullptr;  // 1.0.1 (item 57)
    m_props = webs != nullptr ? webs->props : nullptr;  // 1.0.1 (item 78)
    m_marks = webs != nullptr ? webs->marks : nullptr;  // 1.0.1 (item 59 B)
    if (!headset.makes_frames()) return;
    quest::SpaceWarpFrame out;
    const auto again = [&](const char* why) {
        TVR_LOG_LIMITED(6, kInfo, "smoother motion: none this frame (%s)%s", why,
                        m_given ? ": the last again, marked to skip" : "");
        m_jump = WarpJump{};  // (1.0.1 item 107: no step before the next picture's)
        if (m_given) {
            m_cuts_why.again++;
            out.kept = true;  // the headset stays at its half rate (falling out and back in flickers)
            headset.space_warp(out);
        }
    };
    if (!fresh) return again("the game drew nothing");
    if (!now.valid || depth[0] == 0 || depth[1] == 0 || !(now.far_m > now.near_m) || !(now.near_m > 0)) {
        m_then = WarpView{};
        m_webs_then = WarpWebs{};
        return again(!now.valid ? "the frame's camera was not seen" : depth[0] == 0 || depth[1] == 0
                         ? "no depth of the scene" : "the camera's depth range");
    }
    if (!ensure()) return again("its shader failed");
    WarpMotion m = warp_motion(m_then, now, m_body_then, body);
    if (m.cut) m_cuts_why.by[warp_cut_why(m_then, now, m)]++;
    // 1.0.1 (item 107): the room jumped (a snap turn, a placing, a scene's cut near by): the motion says nothing of it
    if (const int why = m_jump.look(m, now); why >= 0) {
        m_cuts_why.by[why]++;
        m = warp_motion(WarpView{}, now, WarpBody{}, WarpBody{});
    }
    m_then = now;
    m_body_then = body;
    // 0.6.8 his webs: this frame's strands against last frame's (kept with m_then: the frame the motion is from); not on a
    // cut (the headset makes no frame from it) nor without the overlay's depth rows (no rule to hide them by)
    const WarpWebs then_webs = m_webs_then;
    m_webs_then = webs != nullptr ? *webs : WarpWebs{};
    const bool web_go = webs != nullptr && webs->valid && webs->drawn && webs->depth.valid && !m.cut && m_web_prog != 0;
    bool paired[2] = {false, false};
    if (web_go) {
        m_web_rows = webs->depth;
        m_web_ring = (m_web_ring + 1) % kWebRing;  // (a part of the buffer of its own, whatever the last frame did)
        for (int h = 0; h < 2; h++) paired[h] = then_webs.valid && warp_web_paired(then_webs.web[h], webs->web[h]);
    }
    // 0.6.9 cars and people: this frame's draws against last frame's, the picked ones drawn again in each eye (not on a cut)
    int obj_n = 0;
    m_obj_frame = objects;
    if (objects != nullptr && objects->valid && objects->draws != nullptr && !m.cut && m.obj_valid && ensure_objects()) {
        m_obj_range[0] = now.near_m;
        m_obj_range[1] = now.far_m;
        obj_n = pick_objects(now, m, *objects);
    }
    // (the first three frames with them, then one in kObjCheckEvery: any GL error of their pass turns it off for the run)
    m_obj_check_now = obj_n > 0 && (m_obj_checks < 3 || m_obj_draw_frames % kObjCheckEvery == 0);
    m_obj_error = GL_NO_ERROR;
    bool web_drawn = false;
    for (int e = 0; e < 2; e++) {
        m_clip[e] = now.base_to_clip[e];
        quest::MotionTarget t;
        if (!headset.motion_target(e, t) || t.width < 1 || t.height < 1) return again("the headset gave no image");
        int web_n[2] = {0, 0};
        for (int h = 0; h < 2 && web_go; h++) {
            web_n[h] = warp_web_corners(webs->web[h], paired[h] ? &then_webs.web[h] : nullptr, webs->eye[e],
                                        then_webs.valid ? &then_webs.eye[e] : nullptr, webs->fov[e], t.height, webs->depth,
                                        m_web_corner[h]);
            if (web_n[h] > 0) {
                web_drawn = true;
                (paired[h] ? m_web_moved : m_web_still)++;
            }
        }
        if (!draw(t, depth[e], m, e, now.flipped, web_n, obj_n)) return again("the images could not be drawn into");
    }
    if (web_drawn) m_web_frames++;
    if (obj_n > 0) {
        m_obj_stats.frames++;
        m_obj_draw_frames++;
        if (m_obj_check_now) {
            m_obj_checks++;
            m_obj_check_now = false;
            if (m_obj_error != GL_NO_ERROR) {
                glDeleteProgram(m_obj_prog);
                glDeleteVertexArrays(1, &m_obj_vao);
                glDeleteBuffers(1, &m_obj_ubo);
                m_obj_prog = m_obj_vao = m_obj_ubo = 0;
                m_obj_failed = true;
                LOGE("smoother motion: GL error 0x%x in the pass of cars and people: left out of the motion from now on "
                     "(moved as the world, 0.6.8's way)", m_obj_error);
            }
        }
        if (!m_obj_told && !m_obj_failed) {
            m_obj_told = true;
            LOGI("smoother motion: cars and people move as themselves in the made frames (warp_objects): this frame %d of "
                 "the game's %d draws of them drawn again with their own motion", obj_n, objects->count);
        }
    }
    out.drawn[0] = out.drawn[1] = true;
    out.depth_zero = now.far_m;
    out.depth_one = now.near_m;
    out.skip = m.cut;
    out.delta_valid = m.delta_valid && !m.cut;
    if (out.delta_valid) {
        out.delta = m.delta;
        const float dm = quest::length(m.delta.position);
        const float dw = std::fabs(m.delta.orientation.w);
        const float deg = 2.0f * std::acos(dw < 1.0f ? dw : 1.0f) * 57.29578f;
        m_moved++;
        m_moved_most_m = std::max(m_moved_most_m, dm);
        m_moved_most_deg = std::max(m_moved_most_deg, deg);
    }
    headset.space_warp(out);
    if (!m_given) {
        // (0.6.5: the parts handed this frame: the motion's own count is 0 on this first frame, which has no last frame)
        TVR_LOG_LIMITED(10, kInfo, "smoother motion: given to the headset (depth %.2f to %.0f m, %d parts of his body): it "
                        "makes every other picture", now.near_m, now.far_m, body.valid ? body.count : 0);
    }
    m_given = true;
    m_frames++;
    m_cuts += m.cut ? 1 : 0;
    m_lens += m.lens_cut ? 1 : 0;
    if (!m.cut && m.limbs > 0) {
        m_body_frames++;
        m_body_parts = m.limbs;
        m_body_eyes += m.limbs_with_eyes;
    }
}

}  // namespace tvr
