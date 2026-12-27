// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57): the mask's shaders (mask_view.cpp).
#pragma once

namespace tvr {

inline const char* const kMaskVs = R"(#version 300 es
precision highp float;
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_nrm;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec2 a_lens;
layout(location = 4) in vec2 a_what;  // kind, solid
uniform mat4 u_vp;
uniform vec3 u_shift;
uniform vec4 u_fwd;                   // the look's way, its place along it: metres ahead
out vec3 v_pos;
out vec3 v_nrm;
out vec2 v_uv;
out vec2 v_lens;
out vec2 v_what;
out float v_ahead;
void main() {
    vec3 p = a_pos + u_shift;
    v_pos = p;
    v_nrm = a_nrm;
    v_uv = a_uv;
    v_lens = a_lens;
    v_what = a_what;
    v_ahead = dot(p, u_fwd.xyz) - u_fwd.w;
    gl_Position = u_vp * vec4(p, 1.0);
}
)";

// One text for the cloth, the lens and the frame, worn or held. The light is character_fp.glsl's own sum (VB_MC_SHADER).
inline const char* const kMaskFs = R"(#version 300 es
precision highp float;
uniform sampler2D u_colour;
uniform sampler2D u_alpha;
uniform sampler2D u_bump;
uniform sampler2D u_shine_map;
uniform sampler2D u_sky;
uniform sampler2D u_scene;
uniform highp sampler2D u_depth;
uniform ivec4 u_has;        // split alpha, bump, shine map, sky
uniform int u_crumbs;       // his picture lies in crumbs: no dot beside the four round it is his cloth's
uniform int u_pass;         // 0 what is solid, 1 the glass, 2 an opening kept free
uniform int u_mesh;         // the realistic lenses
uniform int u_held;
uniform int u_hide;
uniform vec3 u_eye;
uniform vec3 u_sun;
uniform vec3 u_up;
uniform mat3 u_room;
uniform vec3 u_diffuse;
uniform vec3 u_back;
uniform vec3 u_top;
uniform vec3 u_side;
uniform vec3 u_bottom;
uniform vec4 u_spec;        // SpecularColor * SpecularIntensity, Shininess
uniform float u_shade;      // SunOcclusion
uniform vec3 u_open[8];     // each opening: middle, right, up (half sizes), outward
uniform vec3 u_tint;
uniform vec4 u_edge;
uniform vec4 u_knit;        // the knit lens: a hole's step across and up, its half size in steps, the cords' depth (cm)
uniform vec4 u_rows;
uniform vec4 u_view;        // forward, scale
uniform vec4 u_place;       // (held: its own picture's place in the eye's: scale, offset)
uniform vec2 u_turn;
uniform float u_seen;
in vec3 v_pos;
in vec3 v_nrm;
in vec2 v_uv;
in vec2 v_lens;
in vec2 v_what;
in float v_ahead;
out vec4 o;

vec3 cube(vec3 n) {
    float up = dot(n, u_up);
    float z = up * 0.5 + 0.5;
    return (1.0 - up * up) * u_side + mix(u_bottom, u_top, z * z);
}
vec3 lit(vec3 n) {
    float d = dot(n, u_sun);
    return (cube(n) + u_diffuse * max(d, 0.0) + u_back * max(-d, 0.0)) * u_shade;
}
// what comes in through the openings onto a place inside: the sky's part of the hole, and the sun's patch
vec3 let_in(vec3 p, vec3 n, out vec3 way) {
    vec3 sum = vec3(0.0);
    way = vec3(0.0, 0.0, -1.0);
    float most = 0.0;
    vec3 seen = textureLod(u_scene, vec2(0.5), 4.0).rgb;
    for (int e = 0; e < 2; e++) {
        vec3 c = u_open[e * 4], r = u_open[e * 4 + 1], u = u_open[e * 4 + 2], f = u_open[e * 4 + 3];
        vec3 w = c - p;
        float d2 = max(dot(w, w), 1e-6);
        vec3 d = w * inversesqrt(d2);
        float area = 3.1416 * length(r) * length(u);
        float form = area * max(dot(n, d) * 0.8 + 0.2, 0.0) * (max(dot(d, f), 0.0) * 0.75 + 0.25) / (3.1416 * d2 + area);
        sum += (cube(f) * u_shade * 0.6 + seen * 1.1) * form;
        if (form > most) { most = form; way = d; }
        float k = dot(u_sun, f);
        if (k > 0.02) {
            vec3 q = p + u_sun * (dot(w, f) / k) - c;
            float a = dot(q, r) / dot(r, r), b = dot(q, u) / dot(u, u);
            float patch_ = (1.0 - smoothstep(0.75, 1.15, sqrt(a * a + b * b))) * step(0.0, dot(w, f));
            sum += u_diffuse * u_shade * patch_ * max(dot(n, u_sun), 0.0);
        }
    }
    return sum;
}
// the normal map in the picture's own slopes (no tangents in the mesh)
vec3 bumped(vec3 n) {
    if (u_has.y == 0) return n;
    vec3 dp1 = dFdx(v_pos), dp2 = dFdy(v_pos);
    vec2 d1 = dFdx(v_uv), d2 = dFdy(v_uv);
    vec3 a = cross(dp2, n), b = cross(n, dp1);
    vec3 t = a * d1.x + b * d2.x, v = a * d1.y + b * d2.y;
    float s = max(dot(t, t), dot(v, v));
    if (s < 1e-20) return n;
    s = inversesqrt(s);
    vec3 m = texture(u_bump, v_uv).rgb * 2.0 - 1.0;
    return normalize(n + (t * m.x - v * m.y) * s * 0.8);
}
// The suit's picture a few centimetres from his eye: a texel is many dots there. A cubic filter (four reads) instead of the linear
// one's steps and stars, its lines drawn tighter by what a softer read says is beside them. Further off: as it is.
vec3 near_colour(vec2 uv, vec2 gx, vec2 gy, vec3 plain) {
    vec2 size = vec2(textureSize(u_colour, 0));
    float dots = 1.0 / max(max(length(gx * size), length(gy * size)), 1e-4);  // of a texel
    float much = smoothstep(1.2, 2.5, dots);
    if (much <= 0.0) return plain;
    vec2 p = uv * size - 0.5, f = fract(p), i = p - f;
    if (u_crumbs != 0) return mix(plain, textureLod(u_colour, (i + 0.5 + f * f * (3.0 - 2.0 * f)) / size, 0.0).rgb, much);
    vec2 g = 1.0 - f;
    vec2 w0 = g * g * g / 6.0, w3 = f * f * f / 6.0;
    vec2 w1 = 2.0 / 3.0 - 0.5 * f * f * (2.0 - f), w2 = 1.0 - w0 - w1 - w3;
    vec2 s0 = w0 + w1, s1 = w2 + w3;
    vec4 at_ = vec4(i - 0.5 + w1 / s0, i + 1.5 + w3 / s1) / size.xyxy;
    vec3 c = (textureLod(u_colour, at_.xy, 0.0).rgb * s0.x + textureLod(u_colour, at_.zy, 0.0).rgb * s1.x) * s0.y +
             (textureLod(u_colour, at_.xw, 0.0).rgb * s0.x + textureLod(u_colour, at_.zw, 0.0).rgb * s1.x) * s1.y;
    c = clamp(c + (c - textureLod(u_colour, uv, 2.0).rgb) * 0.45, 0.0, 1.0);
    return mix(plain, c, much);
}
// The cloth's own weave, half a millimetre a thread: over and under, each thread round. 1 is its mean; gone where a thread is some dots.
float weave(vec2 cm, vec2 gx, vec2 gy) {
    const float kThread = 0.055;
    float fine = smoothstep(3.0, 7.0, kThread / max(max(length(gx), length(gy)), 1e-6));
    if (fine <= 0.0 || (cm.x == 0.0 && cm.y == 0.0)) return 1.0;
    vec2 q = cm / kThread, c = floor(q), f = fract(q) - 0.5;
    bool over = mod(c.x + c.y, 2.0) < 0.5;
    vec2 a = over ? f : f.yx;             // across the thread on top, along it
    float h = cos(a.x * 3.1416) * (0.62 + 0.38 * cos(a.y * 3.1416));
    return 1.0 + (h - 0.535) * 0.62 * fine;
}
// KNIT_BEGIN (measured by tests/mask_gl_test.cpp)
// The realistic lens: a knit of thin round cords round rows of soft diamond holes, each row half a step along. hole(q): how
// far q is from the nearest hole's middle, 1 at that hole's edge; and the way out of it.
float hole(vec2 q, out vec2 away, out float next) {
    vec2 step_ = u_knit.xy, size = u_knit.xy * u_knit.z;
    vec2 a = mod(q, step_) - 0.5 * step_, b = mod(q + 0.5 * step_, step_) - 0.5 * step_;
    vec2 ka = sqrt(abs(a) / size), kb = sqrt(abs(b) / size);
    float da = pow(ka.x * ka.x * ka.x + ka.y * ka.y * ka.y, 0.6667), db = pow(kb.x * kb.x * kb.x + kb.y * kb.y * kb.y, 0.6667);
    away = da < db ? sign(a) * ka / size : sign(b) * kb / size;
    next = max(da, db);
    return min(da, db);
}
// x how much of this dot is cord, y how much of that is the cord's far side seen through a hole, zw its round top's lean.
// Drawn from the dot's own footprint: an edge is a dot wide, and where a hole is only some dots the knit fades to its mean.
vec4 knit(vec2 q, vec2 slant) {
    vec2 fx = dFdx(q), fy = dFdy(q);
    float foot = max(length(fx), length(fy));
    float mean = 1.0 - 5.476 * u_knit.z * u_knit.z;
    float fine = smoothstep(4.0, 9.0, min(u_knit.x, u_knit.y) / max(foot, 1e-6));
    if (fine <= 0.0) return vec4(mean, 0.25, 0.0, 0.0);
    vec2 out1, out2;
    float next, next2;
    float d1 = hole(q, out1, next), d2 = hole(q + slant, out2, next2);
    float edge = length(out1) + 1e-4, soft = max(foot * 0.75, 0.003);
    float front = smoothstep(-soft, soft, (d1 - 1.0) / min(edge, 40.0));
    float behind = smoothstep(-soft, soft, (d2 - 1.0) / min(length(out2) + 1e-4, 40.0));
    float all = max(front, behind);
    float top = clamp((d1 - 1.0) / max(0.5 * (d1 + next) - 1.0, 0.05), 0.0, 1.0);
    vec2 lean = -out1 / edge * (1.0 - top) * front;
    return vec4(mix(mean, all, fine), mix(0.25, all * (1.0 - front) / max(all, 1e-3), fine), lean * fine);
}
// KNIT_END
bool behind_scene() {
    if (u_hide == 0) return false;
    vec2 uv = gl_FragCoord.xy * u_place.xy + u_place.zw;
    uv = mix(uv, 1.0 - uv, u_turn);
    float ndc = textureLod(u_depth, uv, 0.0).r * 2.0 - 1.0;
    float den = ndc * u_rows.z - u_rows.x;
    if (abs(den) <= 1e-9) return false;
    float far = u_view.x * (u_rows.y - ndc * u_rows.w) / den / u_view.y;
    return far > 0.0 && v_ahead > far + 0.012 + 0.01 * far;
}
void main() {
    if (u_pass == 2) {  // (an opening kept free: its depth alone)
        o = vec4(0.0);
        return;
    }
    vec4 t = texture(u_colour, v_uv);
    vec2 gx = dFdx(v_uv), gy = dFdy(v_uv), cx = dFdx(v_lens), cy = dFdy(v_lens);
    float al = u_has.x != 0 ? texture(u_alpha, v_uv).r : t.a;
    int kind = int(v_what.x + 0.5);
    vec3 n = normalize(v_nrm);
    vec3 bn = kind == 0 ? bumped(n) : n;
    vec3 look = normalize(v_pos - u_eye);
    int e = v_what.y > 1.5 ? 4 : 0;  // (a lens: which)
    vec3 r = u_open[e + 1], u = u_open[e + 2];
    // (the knit's own slopes are read before anything is left out)
    vec4 net = vec4(0.0);
    vec2 off = vec2(dot(v_pos - u_open[e], r) / dot(r, r), dot(v_pos - u_open[e], u) / dot(u, u));
    vec3 ru = normalize(r), uu = normalize(u);
    if (u_mesh != 0 && u_pass == 1) {
        float run = max(abs(dot(look, n)), 0.25);
        net = knit(v_lens * (1.0 - 0.07 * dot(off, off)), vec2(dot(look, ru), dot(look, uu)) / run * u_knit.w);
    }
    if (behind_scene()) discard;
    bool glass = kind == 1 && al < 0.9;
    if (kind == 1 && glass != (u_pass == 1)) discard;
    if (kind != 1 && u_pass == 1) discard;
    vec3 way;
    bool within = u_held != 0 ? dot(n, look) > 0.0 : kind != 2;  // his mask seen from inside
    if (u_pass == 1) {
        vec3 face = within ? -n : n;
        if (u_mesh != 0) {
            vec3 cord = normalize(face + (ru * net.z + uu * net.w) * 0.9);
            vec3 c;
            if (within) {
                // the back of the knit: in the mask's own shade, the day behind it round the cords' edges
                vec3 inner = let_in(v_pos, cord, way);
                c = u_tint * (inner * 0.85 + lit(n) * 0.26 + lit(normalize(n + (ru * net.z + uu * net.w) * 0.9)) * 0.26);
                c = mix(c, u_tint * lit(n) * 0.55, net.y);
            } else {
                // white cords in the full light before a dark inside: it reads as the lens's own colour, near and at arm's length
                vec3 full = lit(cord) * 0.45 + lit(n) * 0.65;
                c = u_tint * mix(full, full * 0.80, net.y) + lit(n) * 0.10;
                c *= 1.0 - 0.25 * max(-net.w * dot(uu, u_up), 0.0);  // (a small shadow under each hole's upper edge)
                c += u_spec.rgb * 0.25 * u_shade * pow(max(dot(cord, normalize(u_sun - look)), 0.0), 20.0);
            }
            float a = clamp(net.x, 0.0, 1.0);
            if (!within) a = 1.0 - (1.0 - a) * 0.22;  // (from outside the knit's own scatter lies over the dark in the mask)
            a *= u_seen;
            o = vec4(min(c, 1.0) * a, a);
            return;
        }
        vec3 light = lit(n);
        float out_ = length(off);
        float graze = pow(1.0 - abs(dot(look, n)), 3.0);
        vec3 back = reflect(look, face);
        // what the glass throws back stands in the world: the game's own reflection picture by the way it points there
        vec3 w = u_room * back;
        vec3 sky = u_has.w != 0 ? textureLod(u_sky, vec2(w.x, -w.y) * 0.49 + 0.5, 3.0).rgb
                                : vec3(0.35 + 0.65 * smoothstep(0.1, 0.9, w.y)) * (0.8 + 0.2 * sin(w.x * 9.0 + w.z * 5.0));
        float hot = smoothstep(0.55, 0.95, dot(sky, vec3(0.3, 0.6, 0.1)));
        float glint = pow(max(dot(back, u_sun), 0.0), 60.0);
        vec3 day = light + textureLod(u_scene, vec2(0.5), 4.0).rgb * 0.5;
        if (u_held != 0) {
            // from outside: the lens as it looks, solid, its shine over it
            vec3 c = t.rgb * light * (within ? 0.35 : 1.0) + sky * light * (0.10 + 0.55 * graze) * (within ? 0.3 : 1.0) +
                     u_diffuse * u_shade * glint * (within ? 0.0 : 0.9);
            o = vec4(min(c, 1.0), 1.0) * u_seen;
            return;
        }
        float a = 0.035 + 0.15 * smoothstep(0.45, 1.05, out_) + 0.22 * graze;
        float toward = max(dot(look, u_sun), 0.0);
        vec3 milk = mix(u_tint, vec3(1.0), 0.35) * (day * 0.55 + u_diffuse * u_shade * 0.5 * pow(toward, 6.0));
        a += 0.10 * u_shade * pow(toward, 8.0);
        vec3 c = milk * a + day * (hot * 0.10 + 0.05 * dot(sky, vec3(0.33))) * (0.35 + 0.65 * smoothstep(0.2, 1.0, out_) + graze) +
                 u_diffuse * u_shade * glint * 0.5;
        o = vec4(min(c, 1.0) * u_seen, min(a, 0.5) * u_seen);
        return;
    }
    vec3 c;
    if (kind == 0) t.rgb = near_colour(v_uv, gx, gy, t.rgb) * weave(v_lens, cx, cy);
    vec3 shine = u_has.z != 0 && kind == 0 ? texture(u_shine_map, v_uv).rgb : vec3(kind == 2 ? 0.7 : 0.25);
    if (kind == 2) {
        // the frame round an opening: the suit's own colour there, or its outline's, with the light on its near side
        vec3 base = mix(textureLod(u_colour, v_uv, 2.0).rgb, u_edge.rgb, u_edge.a);
        vec3 inner = let_in(v_pos, n, way);
        c = base * (inner * 1.1 + lit(-n) * 0.10 + lit(n) * 0.18);
        vec3 h = normalize(way - look);
        c += (inner * 0.35 + u_spec.rgb * u_shade * 0.15) * pow(max(dot(n, h), 0.0), 28.0);
    } else if (within) {
        // the inside: the day through the cloth, what the openings let in, a soft sheen of that
        vec3 inner = let_in(v_pos, -bn, way);
        vec3 cloth = t.rgb + 0.03;  // (a black suit's is dark, not a hole)
        c = cloth * (lit(bn) * 0.30 + inner * 0.95);
        vec3 h = normalize(way - look);
        c += inner * shine * 0.10 * pow(max(dot(-bn, h), 0.0), 16.0);
    } else {
        // the outside, as his body is lit
        c = t.rgb * lit(bn);
        float d = dot(bn, u_sun);
        float nh = d > 0.0 ? clamp(dot(bn, normalize(u_sun - look)) * 0.5 + 0.5, 0.0, 1.0) : 0.0;
        c += u_spec.rgb * pow(nh, max(u_spec.a, 1.0)) * shine * u_shade;
    }
    float a = u_seen * (kind == 2 ? v_what.y : 1.0);
    o = vec4(min(c, 1.0) * a, a);
}
)";

inline const char* const kMaskQuadVs = R"(#version 300 es
uniform vec4 u_at;  // the part of the picture filled: middle, half (clip)
out vec2 v_uv;
void main() {
    vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    v_uv = p;
    gl_Position = vec4(u_at.xy + (p * 2.0 - 1.0) * u_at.zw, 0.0, 1.0);
}
)";
inline const char* const kMaskCopyFs = R"(#version 300 es
precision mediump float;
uniform sampler2D u_pic;
uniform vec2 u_mix;   // the level read, the weight
in vec2 v_uv;
out vec4 o;
void main() {
    vec4 c = textureLod(u_pic, v_uv, u_mix.x);
    o = u_mix.y < -1.0 ? c * (-1.0 - u_mix.y) : u_mix.y < 0.0 ? c : vec4(c.rgb, u_mix.y);  // (faded, whole, or by a weight)
}
)";
// his mask before the eyes, for the smoother motion: still against the head, near
inline const char* const kMaskMoveFs = R"(#version 300 es
precision highp float;
uniform float u_near;
uniform sampler2D u_alpha;
uniform int u_split;  // a lens piece: its glass is the texture's r (1), its a (0); -1: all of it
in vec2 v_what;
in vec2 v_uv;
out vec4 o;
void main() {
    if (u_split >= 0 && v_what.x > 0.5 && v_what.x < 1.5) {  // (the glass moves with the scene, the piece's own frame does not)
        vec4 t = texture(u_alpha, v_uv);
        if ((u_split == 1 ? t.r : t.a) < 0.9) discard;
    }
    if (v_what.x > 1.5 && v_what.y < 0.5) discard;
    gl_FragDepth = u_near;
    o = vec4(0.0);
}
)";

}  // namespace tvr
