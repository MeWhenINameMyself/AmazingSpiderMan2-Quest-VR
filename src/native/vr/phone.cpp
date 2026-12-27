// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/phone.h"
#include "vr/phone_map.h"  // 1.0.1 (item 23)

#ifndef TVR_PHONE_NO_GL  // (tests/phone_test.cpp builds the mesh and the hold on the PC without GL)
#include <EGL/egl.h>
#include <GLES3/gl32.h>

#include <cstddef>
#include <cstring>

#include "core/log.h"
#include "core/mat.h"
#endif

#include <algorithm>
#include <cmath>

namespace tvr {
namespace {

using quest::Pose;
using quest::Quat;
using quest::Vec3;

constexpr float kPi = 3.14159265358979f;

Vec3 cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 unit(Vec3 a) {
    const float l = quest::length(a);
    return l > 1e-9f ? a * (1.0f / l) : Vec3{0, 0, 1};
}

struct Rgb {
    float r, g, b;
};

// Colours (an original look, as the GameCube port's: a graphite metal frame, black glass, a dark glass back with a red
// web emblem).
constexpr Rgb kMetal{0.50f, 0.52f, 0.58f};
constexpr Rgb kButton{0.36f, 0.38f, 0.43f};
constexpr Rgb kFrontGlass{0.025f, 0.027f, 0.035f};
constexpr Rgb kBackTop{0.20f, 0.22f, 0.27f};
constexpr Rgb kBackBottom{0.08f, 0.09f, 0.12f};
constexpr Rgb kModule{0.11f, 0.12f, 0.15f};
constexpr Rgb kModuleSide{0.30f, 0.32f, 0.38f};
constexpr Rgb kLensRing{0.55f, 0.58f, 0.66f};
constexpr Rgb kLensGlass{0.02f, 0.03f, 0.07f};
constexpr Rgb kLensShine{0.30f, 0.40f, 0.70f};
constexpr Rgb kFlash{0.98f, 0.92f, 0.78f};
constexpr Rgb kEmblem{0.80f, 0.12f, 0.18f};
constexpr Rgb kFrontCamRing{0.10f, 0.11f, 0.14f};
constexpr Rgb kFrontCamHole{0.0f, 0.0f, 0.01f};

constexpr float kPaint = 0, kScreen = 1, kGlass = 2, kMetalKind = 3;

struct Mesh {
    std::vector<PhoneVertex>& out;
    int tris = 0;

    PhoneVertex v(Vec3 p, Vec3 n, Rgb c, float kind, float u = 0, float vv = 0) const {
        PhoneVertex o{};
        o.pos[0] = p.x, o.pos[1] = p.y, o.pos[2] = p.z;
        o.nrm[0] = n.x, o.nrm[1] = n.y, o.nrm[2] = n.z;
        o.col[0] = c.r, o.col[1] = c.g, o.col[2] = c.b, o.col[3] = 1.0f;
        o.uv[0] = u, o.uv[1] = vv;
        o.kind = kind;
        return o;
    }
    // A triangle, turned so that it is counter-clockwise seen from where its vertices' normals point.
    void tri(PhoneVertex a, PhoneVertex b, PhoneVertex c) {
        const Vec3 pa{a.pos[0], a.pos[1], a.pos[2]}, pb{b.pos[0], b.pos[1], b.pos[2]}, pc{c.pos[0], c.pos[1], c.pos[2]};
        const Vec3 g = cross3(pb - pa, pc - pa);
        const Vec3 n{a.nrm[0] + b.nrm[0] + c.nrm[0], a.nrm[1] + b.nrm[1] + c.nrm[1], a.nrm[2] + b.nrm[2] + c.nrm[2]};
        if (quest::length(g) < 1e-12f) return;  // (no area)
        out.push_back(a);
        if (dot3(g, n) >= 0) {
            out.push_back(b);
            out.push_back(c);
        } else {
            out.push_back(c);
            out.push_back(b);
        }
        tris++;
    }
    void quad(PhoneVertex a, PhoneVertex b, PhoneVertex c, PhoneVertex d) {
        tri(a, b, c);
        tri(a, c, d);
    }
};

// A rounded rectangle's outline (half sizes a, b, corner r; nc steps a corner), counter-clockwise seen from +z, with
// each point's outward direction.
struct Outline {
    std::vector<float> x, y, nx, ny;
};
Outline rounded(float cx, float cy, float a, float b, float r, int nc) {
    r = std::clamp(r, 0.0f, std::min(a, b));
    Outline o;
    const float ccx[4] = {a - r, -a + r, -a + r, a - r};
    const float ccy[4] = {b - r, b - r, -b + r, -b + r};
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i <= nc; i++) {
            const float t = (static_cast<float>(k) + static_cast<float>(i) / static_cast<float>(nc)) * 0.5f * kPi;
            const float c = std::cos(t), s = std::sin(t);
            o.x.push_back(cx + ccx[k] + c * r);
            o.y.push_back(cy + ccy[k] + s * r);
            o.nx.push_back(c);
            o.ny.push_back(s);
        }
    }
    return o;
}

// A flat face over an outline (convex), inset by `in`, at height z, facing `nz` (+1 / -1); its colour from top to bottom.
void face(Mesh& m, const Outline& o, float in, float z, float nz, Rgb top, Rgb bottom, float ymin, float ymax,
          float kind) {
    const Vec3 n{0, 0, nz};
    const auto col = [&](float y) {
        const float t = ymax > ymin ? std::clamp((ymax - y) / (ymax - ymin), 0.0f, 1.0f) : 0.0f;
        return Rgb{top.r + (bottom.r - top.r) * t, top.g + (bottom.g - top.g) * t, top.b + (bottom.b - top.b) * t};
    };
    float cx = 0, cy = 0;
    const int count = static_cast<int>(o.x.size());
    for (int i = 0; i < count; i++) cx += o.x[i], cy += o.y[i];
    cx /= static_cast<float>(count), cy /= static_cast<float>(count);
    const PhoneVertex c = m.v({cx, cy, z}, n, col(cy), kind);
    for (int i = 0; i < count; i++) {
        const int j = (i + 1) % count;
        const float xi = o.x[i] - o.nx[i] * in, yi = o.y[i] - o.ny[i] * in;
        const float xj = o.x[j] - o.nx[j] * in, yj = o.y[j] - o.ny[j] * in;
        m.tri(c, m.v({xi, yi, z}, n, col(yi), kind), m.v({xj, yj, z}, n, col(yj), kind));
    }
}

// The band round an outline from z0 to z1 (the sides of a raised piece), facing out.
void band(Mesh& m, const Outline& o, float z0, float z1, Rgb c, float kind) {
    const int count = static_cast<int>(o.x.size());
    for (int i = 0; i < count; i++) {
        const int j = (i + 1) % count;
        const Vec3 ni{o.nx[i], o.ny[i], 0}, nj{o.nx[j], o.ny[j], 0};
        m.quad(m.v({o.x[i], o.y[i], z0}, ni, c, kind), m.v({o.x[j], o.y[j], z0}, nj, c, kind),
               m.v({o.x[j], o.y[j], z1}, nj, c, kind), m.v({o.x[i], o.y[i], z1}, ni, c, kind));
    }
}

// A disc (or a ring from r0 out to r1) at height z facing nz.
void disc(Mesh& m, float cx, float cy, float z, float nz, float r0, float r1, int seg, Rgb c, float kind) {
    const Vec3 n{0, 0, nz};
    for (int i = 0; i < seg; i++) {
        const float a0 = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(seg);
        const float a1 = 2.0f * kPi * static_cast<float>(i + 1) / static_cast<float>(seg);
        const Vec3 o0{cx + std::cos(a0) * r1, cy + std::sin(a0) * r1, z}, o1{cx + std::cos(a1) * r1, cy + std::sin(a1) * r1, z};
        if (r0 <= 0) {
            m.tri(m.v({cx, cy, z}, n, c, kind), m.v(o0, n, c, kind), m.v(o1, n, c, kind));
        } else {
            const Vec3 i0{cx + std::cos(a0) * r0, cy + std::sin(a0) * r0, z}, i1{cx + std::cos(a1) * r0, cy + std::sin(a1) * r0, z};
            m.quad(m.v(i0, n, c, kind), m.v(o0, n, c, kind), m.v(o1, n, c, kind), m.v(i1, n, c, kind));
        }
    }
}

}  // namespace

PhoneSpec phone_spec(float length, float aspect) {
    PhoneSpec s;
    constexpr float kScreen = static_cast<float>(kPhoneScreenW) / static_cast<float>(kPhoneScreenH);
    aspect = std::isfinite(aspect) ? std::clamp(aspect, 0.40f, 0.75f) : kScreen;
    s.length = std::isfinite(length) ? std::clamp(length, 0.10f, 0.40f) : 0.16f;
    s.width = s.length * 0.48f;
    s.thickness = std::clamp(s.length * 0.05f, 0.007f, 0.012f);
    s.corner = s.width * 0.145f;
    s.chamfer = s.thickness * 0.28f;
    s.bezel = s.width * 0.018f;
    // the glass inside the chamfer and the bezel; the picture as wide as it, clear of the glass's round corners
    const float glass_w = s.width - 2.0f * (s.chamfer + s.bezel);
    const float glass_h = s.length - 2.0f * (s.chamfer + s.bezel);
    s.screen_w = glass_w;
    s.screen_h = s.screen_w / aspect;
    const float room = glass_h - 2.0f * s.width * 0.042f;  // (the front camera and the speaker over it)
    if (s.screen_h > room) {
        s.screen_h = room;
        s.screen_w = s.screen_h * aspect;
    }
    return s;
}

int build_phone_mesh(const PhoneSpec& s, std::vector<PhoneVertex>& out) {
    out.clear();
    Mesh m{out};
    const float a = s.width * 0.5f, b = s.length * 0.5f, t = s.thickness * 0.5f, e = s.chamfer;
    const Outline body = rounded(0, 0, a, b, s.corner, 8);
    const float W = s.width;

    // 1. the back (seen from behind) and what is on it
    face(m, body, e, -t, -1, kBackTop, kBackBottom, -b, b, kGlass);
    {
        // the web emblem, in the middle of the back
        const float R = W * 0.19f, w = W * 0.013f, z = -t - 0.00008f, cy = -b * 0.04f;
        disc(m, 0, cy, z, -1, R - w, R, 40, kEmblem, kPaint);
        disc(m, 0, cy, z, -1, R * 0.63f - w * 0.8f, R * 0.63f, 8, kEmblem, kPaint);
        disc(m, 0, cy, z, -1, R * 0.33f - w * 0.8f, R * 0.33f, 8, kEmblem, kPaint);
        for (int i = 0; i < 8; i++) {
            const float an = static_cast<float>(i) * kPi / 4.0f + kPi / 8.0f;
            const float c = std::cos(an), sn = std::sin(an), hw = w * 0.4f;
            const Vec3 n{0, 0, -1};
            const Vec3 p0{c * R * 0.05f - sn * hw, cy + sn * R * 0.05f + c * hw, z};
            const Vec3 p1{c * R * 0.05f + sn * hw, cy + sn * R * 0.05f - c * hw, z};
            const Vec3 p2{c * R + sn * hw, cy + sn * R - c * hw, z}, p3{c * R - sn * hw, cy + sn * R + c * hw, z};
            m.quad(m.v(p0, n, kEmblem, kPaint), m.v(p1, n, kEmblem, kPaint), m.v(p2, n, kEmblem, kPaint),
                   m.v(p3, n, kEmblem, kPaint));
        }
    }
    {
        // the camera module: raised 1.2 mm, at the top left seen from behind (+x), two lenses one over the other, the
        // flash and a microphone beside them
        const float mw = W * 0.46f, mh = W * 0.50f, margin = W * 0.065f;
        const float cx = a - margin - mw * 0.5f, cy = b - margin - mh * 0.5f;
        const float top = -t - 0.0012f;
        const Outline mod = rounded(cx, cy, mw * 0.5f, mh * 0.5f, mw * 0.28f, 6);
        band(m, mod, -t, top, kModuleSide, kMetalKind);
        face(m, mod, 0, top, -1, kModule, kModule, cy - mh, cy + mh, kGlass);
        const float lr = W * 0.098f, lx = cx + mw * 0.5f - lr - W * 0.035f;
        for (int k = -1; k <= 1; k += 2) {
            const float ly = cy + static_cast<float>(k) * mh * 0.235f;
            disc(m, lx, ly, top - 0.0002f, -1, lr * 0.76f, lr, 28, kLensRing, kMetalKind);
            disc(m, lx, ly, top - 0.0003f, -1, 0, lr * 0.76f, 28, kLensGlass, kGlass);
            disc(m, lx + lr * 0.22f, ly + lr * 0.25f, top - 0.0004f, -1, 0, lr * 0.16f, 12, kLensShine, kPaint);
        }
        const float sx = cx - mw * 0.5f + W * 0.075f;
        disc(m, sx, cy + mh * 0.235f, top - 0.0001f, -1, 0, W * 0.034f, 18, kFlash, kPaint);
        disc(m, sx, cy - mh * 0.235f, top - 0.0001f, -1, 0, W * 0.010f, 10, kFrontCamHole, kPaint);
    }

    // 2. the metal frame round the side, rounded into both faces, then the buttons on it: the power button on the right,
    // the two of the volume on the left (seen from the glass), 0.5 mm out of the frame
    {
        const int count = static_cast<int>(body.x.size());
        const float in[4] = {e, 0, 0, e};
        const float zz[4] = {-t, -t + e, t - e, t};
        const float tilt[4] = {-0.8f, 0, 0, 0.8f};
        for (int r = 0; r < 3; r++) {
            for (int i = 0; i < count; i++) {
                const int j = (i + 1) % count;
                const auto at = [&](int k, int ring) {
                    const float side = tilt[ring] == 0 ? 1.0f : 0.6f;
                    const Vec3 n = unit({body.nx[k] * side, body.ny[k] * side, tilt[ring]});
                    return m.v({body.x[k] - body.nx[k] * in[ring], body.y[k] - body.ny[k] * in[ring], zz[ring]}, n, kMetal,
                               kMetalKind);
                };
                m.quad(at(i, r), at(j, r), at(j, r + 1), at(i, r + 1));
            }
        }
        const auto button = [&](float side, float y0, float y1) {
            const float x0 = side * a, x1 = side * (a + 0.0005f), hz = (t - e) * 0.62f;
            const Vec3 nx{side, 0, 0};
            m.quad(m.v({x1, y0, -hz}, nx, kButton, kMetalKind), m.v({x1, y1, -hz}, nx, kButton, kMetalKind),
                   m.v({x1, y1, hz}, nx, kButton, kMetalKind), m.v({x1, y0, hz}, nx, kButton, kMetalKind));
            for (int k = -1; k <= 1; k += 2) {
                const float s1 = static_cast<float>(k);
                const Vec3 ny{0, s1, 0}, nz{0, 0, s1};
                const float y = k < 0 ? y0 : y1, z = s1 * hz;
                m.quad(m.v({x0, y, -hz}, ny, kButton, kMetalKind), m.v({x1, y, -hz}, ny, kButton, kMetalKind),
                       m.v({x1, y, hz}, ny, kButton, kMetalKind), m.v({x0, y, hz}, ny, kButton, kMetalKind));
                m.quad(m.v({x0, y0, z}, nz, kButton, kMetalKind), m.v({x1, y0, z}, nz, kButton, kMetalKind),
                       m.v({x1, y1, z}, nz, kButton, kMetalKind), m.v({x0, y1, z}, nz, kButton, kMetalKind));
            }
        };
        button(1, b * 0.30f, b * 0.52f);
        button(-1, b * 0.40f, b * 0.55f);
        button(-1, b * 0.20f, b * 0.35f);
    }

    // 3. the front glass, then the picture on it, and over the picture the front camera and the speaker's slit
    face(m, body, e, t, 1, kFrontGlass, kFrontGlass, -b, b, kGlass);
    {
        const float sw = s.screen_w * 0.5f, sh = s.screen_h * 0.5f, z = t + 0.00015f;
        const Vec3 n{0, 0, 1};
        const Rgb white{1, 1, 1};
        m.quad(m.v({-sw, sh, z}, n, white, kScreen, 0, 0), m.v({sw, sh, z}, n, white, kScreen, 1, 0),
               m.v({sw, -sh, z}, n, white, kScreen, 1, 1), m.v({-sw, -sh, z}, n, white, kScreen, 0, 1));
        const float bar = (b - e) - sh, bar_mid = sh + bar * 0.46f, cr = std::min(bar * 0.30f, W * 0.022f);
        disc(m, 0, bar_mid, t + 0.0001f, 1, cr * 0.6f, cr, 20, kFrontCamRing, kGlass);
        disc(m, 0, bar_mid, t + 0.0001f, 1, 0, cr * 0.6f, 20, kFrontCamHole, kGlass);
        const float gx0 = cr + W * 0.030f, gx1 = gx0 + W * 0.16f, gh = cr * 0.35f;
        const Outline slit = rounded((gx0 + gx1) * 0.5f, bar_mid, (gx1 - gx0) * 0.5f, gh, gh, 4);
        face(m, slit, 0, t + 0.0001f, 1, kFrontCamRing, kFrontCamRing, bar_mid - gh, bar_mid + gh, kPaint);
    }
    return m.tris;
}

namespace {

// The phone's axes in the RIGHT hand's grip: its up from the thumb's side (-Z), its glass out of the palm (-X), then
// rolled about its length toward the wrist (+Y), turned in the glass's plane toward the fingers (-Y), pitched back.
struct HoldAxes {
    Vec3 x, y, z;
};
HoldAxes hold_axes() {
    constexpr float kRoll = 38.0f, kTurn = 32.0f, kPitch = 24.0f, kDeg = kPi / 180.0f;
    const Vec3 up{0, 0, -1};
    const Vec3 n{-std::cos(kRoll * kDeg), std::sin(kRoll * kDeg), 0};
    const Vec3 right = cross3(up, n);
    const Vec3 up1 = up * std::cos(kTurn * kDeg) - right * std::sin(kTurn * kDeg);
    const Vec3 y = unit(up1 * std::cos(kPitch * kDeg) - n * std::sin(kPitch * kDeg));
    const Vec3 z = unit(n * std::cos(kPitch * kDeg) + up1 * std::sin(kPitch * kDeg));
    return {cross3(y, z), y, z};
}

Quat quat_of(Vec3 x, Vec3 y, Vec3 z) {  // the turn whose columns are these (right-handed, unit)
    const float t = x.x + y.y + z.z;
    Quat q;
    if (t > 0) {
        const float s = std::sqrt(t + 1.0f) * 2.0f;
        q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
        q = {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
        q = {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
        q = {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
    }
    return q;
}

}  // namespace

Pose phone_hold_pose(const Pose& grip, bool left, const PhoneSpec& s) {
    const HoldAxes h = hold_axes();
    // where the hand takes it: the middle of his palm (right grip: 1.7 cm in, 1.6 cm toward the wrist's side of the
    // knuckles) at the near edge, 3.7 mm outside of it and as much behind its back's plane as clears his palm, a fifth of
    // the length under the middle: so any size sits in the palm by its near edge and grows toward the fingers
    const Vec3 palm{0.017f, -0.016f, 0.0f};
    const Vec3 c = palm - h.x * (s.width * 0.5f + 0.0037f) + h.y * (s.length * 0.215f) + h.z * (s.thickness * 0.5f + 0.0038f);
    const float m = left ? -1.0f : 1.0f;  // the left hand is the right one mirrored across the grip's YZ plane
    const Vec3 y{h.y.x * m, h.y.y, h.y.z}, z{h.z.x * m, h.z.y, h.z.z};
    const Quat local = quat_of(cross3(y, z), y, z);
    return Pose{grip.position + quest::rotate(grip.orientation, Vec3{c.x * m, c.y, c.z}), grip.orientation * local};
}

void phone_hold_curls(const PhoneSpec& s, float curl[5]) {
    // worked out with his own fingers (finger_points) closing on each phone in phone_hold_pose until they rest on it,
    // nothing through its body (tests/phone_test.cpp checks them): {the long side, thumb, first, middle, ring, little}
    static constexpr float kTable[][6] = {
        {0.10f, 0.06f, 0.41f, 0.70f, 0.74f, 0.79f},  {0.12f, -0.04f, 0.32f, 0.56f, 0.65f, 0.72f},
        {0.14f, -0.10f, 0.27f, 0.46f, 0.56f, 0.62f}, {0.15f, -0.10f, 0.25f, 0.42f, 0.52f, 0.57f},
        {0.16f, -0.10f, 0.23f, 0.38f, 0.47f, 0.53f}, {0.17f, -0.10f, 0.23f, 0.35f, 0.43f, 0.48f},
        {0.18f, -0.10f, 0.23f, 0.33f, 0.40f, 0.44f}, {0.20f, -0.10f, 0.23f, 0.29f, 0.35f, 0.38f},
        {0.22f, -0.10f, 0.23f, 0.29f, 0.33f, 0.35f}, {0.40f, -0.10f, 0.23f, 0.29f, 0.33f, 0.35f},
    };
    constexpr int kRows = static_cast<int>(sizeof kTable / sizeof kTable[0]);
    int i = 0;
    while (i < kRows - 2 && s.length > kTable[i + 1][0]) i++;
    const float t = std::clamp((s.length - kTable[i][0]) / (kTable[i + 1][0] - kTable[i][0]), 0.0f, 1.0f);
    for (int f = 0; f < 5; f++) curl[f] = kTable[i][f + 1] + (kTable[i + 1][f + 1] - kTable[i][f + 1]) * t;
}

Pose phone_glass_pose(const Pose& phone, const PhoneSpec& s) {
    return Pose{phone.position + quest::rotate(phone.orientation, Vec3{0, 0, s.thickness * 0.5f + 0.00015f}),
                phone.orientation};
}

Pose phone_game_pose(const Pose& phone, const PhoneSpec& s, float width, float aspect) {
    const float height = width / std::max(0.1f, aspect);
    const float lean = kPhoneGameLean * kPi / 180.0f;  // about the picture's own lower edge, its top toward the eyes
    const Quat turn{std::sin(lean * 0.5f), 0, 0, std::cos(lean * 0.5f)};
    const Vec3 edge{0, s.length * 0.5f + kPhoneGameGap, s.thickness * 0.5f};
    const Vec3 middle = edge + quest::rotate(turn, Vec3{0, height * 0.5f, 0});
    return Pose{phone.position + quest::rotate(phone.orientation, middle), phone.orientation * turn};
}

bool phone_looked_at(const Pose& phone, const Pose& head, float deg, float reach, float cone) {
    const Vec3 to_eye = head.position - phone.position;
    const float d = quest::length(to_eye);
    if (!std::isfinite(d) || d < 0.05f || d > reach) return false;
    const Vec3 dir = to_eye * (1.0f / d);
    const Vec3 n = quest::rotate(phone.orientation, {0, 0, 1});
    if (dot3(n, dir) < std::cos(deg * kPi / 180.0f)) return false;
    const Vec3 look = quest::rotate(head.orientation, {0, 0, -1});
    return dot3(look, dir * -1.0f) >= std::cos(cone * kPi / 180.0f);
}

PhoneTouch phone_touch(const Pose& glass, const PhoneSpec& s, Vec3 tip, bool was_down) {
    PhoneTouch t;
    if (!std::isfinite(tip.x) || !std::isfinite(tip.y) || !std::isfinite(tip.z) || s.screen_w <= 0 || s.screen_h <= 0) {
        return t;
    }
    const Vec3 l = quest::rotate(quest::conjugate(glass.orientation), tip - glass.position);
    if (!std::isfinite(l.x) || !std::isfinite(l.y) || !std::isfinite(l.z)) return t;
    const float u = l.x / s.screen_w + 0.5f, v = 0.5f - l.y / s.screen_h;
    t.depth = l.z;
    t.u = std::clamp(u, 0.0f, 1.0f);
    t.v = std::clamp(v, 0.0f, 1.0f);
    // (held down, it may slide a little off the picture and sink deeper: still the same touch)
    const float side = was_down ? 0.15f : 0.05f, through = was_down ? kPhoneTouchDeep : kPhoneTouchThrough;
    const bool on_picture = u > -side && u < 1.0f + side && v > -side && v < 1.0f + side;
    t.over = on_picture && l.z < kPhoneTouchNear && l.z > -through;
    t.down = t.over && l.z < (was_down ? kPhoneTouchOff : kPhoneTouchOn);
    return t;
}

PhoneTouch phone_touch(const Pose& glass, const PhoneSpec& s, Vec3 tip, bool was_down, const Vec3* prev, float curl) {
    PhoneTouch t = phone_touch(glass, s, tip, was_down);
    if (was_down) return t;  // (held: as ever)
    // a finger curled (the trigger squeezed), a fist or the palm: no touch begins (the pointer's trigger is the press then)
    if (!(curl <= kPhoneFingerCurl)) {
        t.down = false;
        return t;
    }
    if (t.down || prev == nullptr || !std::isfinite(prev->x + prev->y + prev->z) || s.screen_w <= 0 || s.screen_h <= 0) return t;
    // swept: in front of the glass last frame, past it now (more than kPhoneTouchThrough in one frame: a quick poke)
    const Quat inv = quest::conjugate(glass.orientation);
    const Vec3 a = quest::rotate(inv, *prev - glass.position), b = quest::rotate(inv, tip - glass.position);
    if (!(a.z >= kPhoneTouchOn) || !(b.z < 0.0f) || !(a.z - b.z > 1e-5f)) return t;
    const float k = a.z / (a.z - b.z);
    const float x = a.x + (b.x - a.x) * k, y = a.y + (b.y - a.y) * k;
    const float u = x / s.screen_w + 0.5f, v = 0.5f - y / s.screen_h;
    if (!(u > -0.05f && u < 1.05f && v > -0.05f && v < 1.05f)) return t;
    t.over = t.down = true;
    t.u = std::clamp(u, 0.0f, 1.0f);
    t.v = std::clamp(v, 0.0f, 1.0f);
    t.depth = b.z;
    return t;
}

float PhoneFingerStop::step(const Pose& glass, const PhoneSpec& s, Vec3 tip) {
    const Vec3 l = quest::rotate(quest::conjugate(glass.orientation), tip - glass.position);
    if (!std::isfinite(l.x + l.y + l.z) || s.screen_w <= 0 || s.screen_h <= 0) {
        front = false;
        return 0.0f;
    }
    const bool face = std::fabs(l.x) < s.screen_w * 0.5f + 0.01f && std::fabs(l.y) < s.screen_h * 0.5f + 0.01f;
    if (!face) {
        front = false;
        return 0.0f;
    }
    if (l.z >= 0.0f) {
        front = true;
        return 0.0f;
    }
    if (!front || l.z < -kPhoneTouchDeep) {
        front = false;
        return 0.0f;
    }
    return -l.z;
}

Pose phone_back_lens(const Pose& phone, const PhoneSpec& s) {
    // (the lenses top left seen from behind: the phone's own -x, +y; looking out of its back as the phone's own view does)
    const Vec3 at{-s.width * 0.5f + 0.016f, s.length * 0.5f - 0.016f, -s.thickness * 0.5f};
    return Pose{phone.position + quest::rotate(phone.orientation, at), phone.orientation};
}

Pose phone_front_lens(const Pose& phone, const PhoneSpec& s) {
    // the front camera in the glass's top bar, turned half round its up: it looks out of the glass, at him
    const Vec3 at{0.0f, s.length * 0.5f - 0.0095f, s.thickness * 0.5f};
    const Quat half{0.0f, 1.0f, 0.0f, 0.0f};
    return Pose{phone.position + quest::rotate(phone.orientation, at), phone.orientation * half};
}

PhoneCrop phone_camera_crop(const Pose& eye, const float fov[4], int x0, int x1, int height, Vec3 look, float zoom) {
    PhoneCrop c;
    const int cols = x1 - x0;
    if (cols < 16 || height < 16) return c;
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    if (!std::isfinite(tl + tr + tu + td) || !(tr > tl) || !(tu > td)) return c;
    const float z = std::isfinite(zoom) ? std::clamp(zoom, 1.0f, 8.0f) : 1.0f;
    c.h = std::clamp(static_cast<int>(std::lround(static_cast<float>(height) * 0.6f / z)), 16, height);
    c.w = c.h * 9 / 16;
    if (c.w > cols) {
        c.w = cols;
        c.h = std::min(height, cols * 16 / 9);
    }
    // where the lens looks, in the picture (the middle when it looks away from it)
    float px = static_cast<float>(x0) + static_cast<float>(cols) * 0.5f, py = static_cast<float>(height) * 0.5f;
    const Vec3 l = quest::rotate(quest::conjugate(eye.orientation), look);
    if (std::isfinite(l.x + l.y + l.z) && l.z < -0.2f * quest::length(l)) {
        const float tx = l.x / -l.z, ty = l.y / -l.z;
        px = static_cast<float>(x0) + (tx - tl) / (tr - tl) * static_cast<float>(cols);
        py = (ty - td) / (tu - td) * static_cast<float>(height);
    }
    const auto clampi = [](float v, int lo, int hi) {
        if (!std::isfinite(v)) return lo;
        return std::clamp(static_cast<int>(std::lround(v)), lo, std::max(lo, hi));
    };
    c.x = clampi(px - static_cast<float>(c.w) * 0.5f, x0, x1 - c.w);
    c.y = clampi(py - static_cast<float>(c.h) * 0.5f, 0, height - c.h);
    c.valid = true;
    return c;
}

void phone_direction_rows(const Mat4& clip, const Mat4& view, double out[9]) {
    for (int r = 0; r < 3; r++) {
        const int row = r == 2 ? 3 : r;
        for (int c = 0; c < 3; c++) {
            double s = 0;
            for (int j = 0; j < 3; j++) s += static_cast<double>(clip.at(row, j)) * static_cast<double>(view.at(j, c));
            out[r * 3 + c] = s;
        }
    }
}

bool phone_backdrop_turn(const double lens[9], const double back[9], float out[9], float middle[2], bool& in_front) {
    const double* a = lens;
    const double c0 = a[4] * a[8] - a[5] * a[7], c1 = a[5] * a[6] - a[3] * a[8], c2 = a[3] * a[7] - a[4] * a[6];
    const double det = a[0] * c0 + a[1] * c1 + a[2] * c2;
    if (!std::isfinite(det) || !(std::fabs(det) > 1e-30)) return false;
    const double k = 1.0 / det;
    const double inv[9] = {c0 * k, (a[2] * a[7] - a[1] * a[8]) * k, (a[1] * a[5] - a[2] * a[4]) * k,
                           c1 * k, (a[0] * a[8] - a[2] * a[6]) * k, (a[2] * a[3] - a[0] * a[5]) * k,
                           c2 * k, (a[1] * a[6] - a[0] * a[7]) * k, (a[0] * a[4] - a[1] * a[3]) * k};
    double h[9];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            double s = 0;
            for (int j = 0; j < 3; j++) s += back[r * 3 + j] * inv[j * 3 + c];
            h[r * 3 + c] = s;
        }
    }
    // (scaled so its largest entry is 1: the same turn, floats to spare)
    double most = 0;
    for (const double x : h) {
        if (!std::isfinite(x)) return false;
        most = std::max(most, std::fabs(x));
    }
    if (!(most > 0)) return false;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) out[c * 3 + r] = static_cast<float>(h[r * 3 + c] / most);
    }
    in_front = h[8] > 1e-9 * most;
    middle[0] = in_front ? static_cast<float>(h[2] / h[8]) : 0.0f;
    middle[1] = in_front ? static_cast<float>(h[5] / h[8]) : 0.0f;
    return true;
}

PhoneCrop phone_middle_crop(int width, int height) {
    PhoneCrop c;
    if (width < 16 || height < 16) return c;
    c.h = height;
    c.w = height * 9 / 16;
    if (c.w > width) {
        c.w = width;
        c.h = std::min(height, width * 16 / 9);
    }
    c.x = (width - c.w) / 2;
    c.y = (height - c.h) / 2;
    c.valid = true;
    return c;
}

int StickNav::step(float x, float y, double now) {
    if (!std::isfinite(x) || !std::isfinite(y)) x = y = 0;
    const float on = held > 0 ? 0.4f : 0.6f;
    int dir = 0;
    if (std::fabs(y) >= std::fabs(x)) {
        if (y > on) dir = kPhoneNavUp;
        else if (y < -on) dir = kPhoneNavDown;
    } else {
        if (x > on) dir = kPhoneNavRight;
        else if (x < -on) dir = kPhoneNavLeft;
    }
    if (held < 0) {
        if (std::fabs(x) < 0.3f && std::fabs(y) < 0.3f) held = 0;  // (a stick held as it began: nothing till the centre)
        return 0;
    }
    if (dir != held) {
        held = dir;
        if (dir != 0) {
            next = now + 0.45;
            return dir;
        }
        return 0;
    }
    if (dir != 0 && now >= next) {
        next = now + 0.12;
        return dir;
    }
    return 0;
}

#ifndef TVR_PHONE_NO_GL
namespace {

const char* kPhoneVs = R"(#version 300 es
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_nrm;
layout(location = 2) in vec4 a_col;
layout(location = 3) in vec2 a_uv;
layout(location = 4) in float a_kind;
uniform mat4 u_model;
uniform mat4 u_vp;
uniform vec3 u_eye;
uniform vec3 u_fwd;
out vec3 v_n;
out vec4 v_col;
out vec2 v_uv;
out float v_kind;
out vec3 v_to_eye;
out float v_ahead;
void main() {
    vec4 w = u_model * vec4(a_pos, 1.0);
    v_n = mat3(u_model) * a_nrm;
    v_col = a_col;
    v_uv = a_uv;
    v_kind = a_kind;
    v_to_eye = u_eye - w.xyz;
    v_ahead = dot(w.xyz - u_eye, u_fwd);
    gl_Position = u_vp * w;
}
)";

const char* kPhoneFs = R"(#version 300 es
precision highp float;
uniform highp sampler2D u_depth;
uniform sampler2D u_screen;  // the phone's screen (Java's picture, premultiplied, its top row first)
uniform sampler2D u_cam;     // the camera's picture (upright as GL keeps it: its first row the bottom)
uniform int u_mode;     // 0 dark, 1 the phone's screen
uniform int u_cam_on;
uniform vec4 u_cam_at;   // its place on the screen: left, top, width, height (0..1 from the top left); width < 0: mirrored
uniform float u_glow;
uniform int u_hide;     // 1: behind what the game drew nearer, left out; 2 (0.6.10, only to count): nothing but that part
uniform vec4 u_rows;    // p22, p23, p32, p33
uniform vec4 u_view;    // forward, scale, 1 / width, 1 / height
uniform vec2 u_turn;
uniform vec3 u_light;
// 1.0.1 (item 23, phone_map.h; the numbers are its own and PhoneMap.java's) the Map app: the city map in its box, under the
// screen's picture, every frame; his place and way, the game's target, a crime's place, the zoom slider
uniform sampler2D u_map;
uniform int u_map_on;       // 0 none, 1 the map, 2 its box without the map yet (the sea's blue)
uniform vec4 u_map_view;    // the box's centre in map px, picture px a map px, the slider (0..1)
uniform vec4 u_map_me;      // his place, his way (map px; the way 0, 0: none)
uniform vec4 u_map_mark;    // the game's target, a crime's place (map px)
uniform vec3 u_map_flags;   // him known, the target known, the crime's age in seconds (< 0: none)
in vec3 v_n;
in vec4 v_col;
in vec2 v_uv;
in float v_kind;
in vec3 v_to_eye;
in float v_ahead;
out vec4 o;
const vec2 kPic = vec2(720.0, 1520.0);
const vec4 kBox = vec4(24.0, 214.0, 696.0, 1290.0);
const float kRound = 36.0;
const vec2 kMap = vec2(1234.0, 2000.0);
const vec3 kSlide = vec3(640.0, 296.0, 1208.0);
float box_d(vec2 p, vec4 b, float r) {  // signed distance to a round-cornered box (< 0 inside)
    vec2 q = abs(p - (b.xy + b.zw) * 0.5) - ((b.zw - b.xy) * 0.5 - r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float cover(float d, float aa) { return clamp(0.5 - d / aa, 0.0, 1.0); }  // a signed distance's coverage
vec3 map_under(vec2 p, vec2 dx, vec2 dy) {
    float aa = max(max(length(dx), length(dy)), 0.6);  // picture px an eye's pixel
    float inside = cover(box_d(p, kBox, kRound), aa);
    if (inside <= 0.0) return vec3(0.0);
    vec2 mid = (kBox.xy + kBox.zw) * 0.5;
    float z = max(u_map_view.z, 1e-3);
    vec2 m = u_map_view.xy + (p - mid) / z;
    vec3 col = vec3(0.05, 0.07, 0.11);  // beyond the city
    if (u_map_on == 1) {
        vec2 t = m / kMap;
        vec3 city = textureGrad(u_map, t, dx / z / kMap, dy / z / kMap).rgb;
        vec2 e = min(t, 1.0 - t) * kMap * z;
        col = mix(col, city, clamp(min(e.x, e.y) / aa + 0.5, 0.0, 1.0));
    }
    vec2 lo = kBox.xy + 34.0, hi = kBox.zw - 34.0;  // (a place beyond the box: at its rim, the way to it)
    // the game's target: an amber ring round a dot
    if (u_map_flags.y > 0.5) {
        float d = length(p - clamp(mid + (u_map_mark.xy - u_map_view.xy) * z, lo, hi));
        col = mix(col, vec3(0.08), 0.6 * cover(d - 22.0, aa));
        col = mix(col, vec3(0.96, 0.75, 0.30), cover(abs(d - 15.0) - 3.5, aa) + cover(d - 6.0, aa));
    }
    // a crime: a red ring and dot; while new, a ring going out from it
    if (u_map_flags.z >= 0.0) {
        float d = length(p - clamp(mid + (u_map_mark.zw - u_map_view.xy) * z, lo, hi));
        if (u_map_flags.z < 90.0) {
            float k = fract(u_map_flags.z * 0.7);
            col = mix(col, vec3(0.92, 0.18, 0.22), (1.0 - k) * 0.8 * cover(abs(d - 22.0 - 34.0 * k) - 2.5, aa));
        }
        col = mix(col, vec3(0.08), 0.6 * cover(d - 27.0, aa));
        col = mix(col, vec3(0.92, 0.18, 0.22), cover(abs(d - 19.0) - 4.0, aa) + cover(d - 8.0, aa));
    }
    // him: his way a soft wedge, a blue dot with a white rim
    if (u_map_flags.x > 0.5) {
        vec2 q = clamp(mid + (u_map_me.xy - u_map_view.xy) * z, lo, hi);
        vec2 r = p - q;
        float d = length(r);
        if (dot(u_map_me.zw, u_map_me.zw) > 0.25 && d > 1.0) {
            float c = dot(r / d, normalize(u_map_me.zw));
            col = mix(col, vec3(0.29, 0.56, 1.0), 0.45 * smoothstep(0.80, 0.86, c) * (1.0 - smoothstep(30.0, 64.0, d)));
        }
        col = mix(col, vec3(0.06), 0.5 * cover(d - 21.0, aa));
        col = mix(col, vec3(0.96), cover(d - 17.0, aa));
        col = mix(col, vec3(0.29, 0.56, 1.0), cover(d - 11.5, aa));
    }
    // the zoom slider: its track (lit below the knob), the knob
    {
        float y = mix(kSlide.z, kSlide.y, clamp(u_map_view.w, 0.0, 1.0));
        float track = box_d(p, vec4(kSlide.x - 9.0, kSlide.y, kSlide.x + 9.0, kSlide.z), 9.0);
        col = mix(col, vec3(0.05, 0.06, 0.09), 0.75 * cover(track - 2.0, aa));
        col = mix(col, vec3(0.29, 0.56, 1.0), cover(track + 3.0, aa) * step(y, p.y));
        float d = length(p - vec2(kSlide.x, y));
        col = mix(col, vec3(0.0), 0.35 * cover(d - 31.0, aa * 3.0));
        col = mix(col, vec3(0.96), cover(d - 26.0, aa));
        col = mix(col, vec3(0.29, 0.56, 1.0), cover(d - 9.0, aa));
    }
    return col * inside;
}
void main() {
    vec2 map_dx = dFdx(v_uv) * kPic, map_dy = dFdy(v_uv) * kPic;  // (here: no branch round the derivatives)
    if (u_hide != 0) {  // behind what the game drew nearer (his fingers round it): as the web strands
        bool behind = false;
        vec2 uv = gl_FragCoord.xy * u_view.zw;
        uv = mix(uv, 1.0 - uv, u_turn);
        float ndc = textureLod(u_depth, uv, 0.0).r * 2.0 - 1.0;
        float den = ndc * u_rows.z - u_rows.x;
        if (abs(den) > 1e-9) {
            float far = u_view.x * (u_rows.y - ndc * u_rows.w) / den / u_view.y;
            behind = far > 0.0 && v_ahead > far + 0.006 + 0.004 * far;
        }
        if (behind != (u_hide == 2)) discard;
    }
    vec3 v = normalize(v_to_eye);
    vec3 n = normalize(v_n);
    vec3 h = normalize(u_light + v);
    if (v_kind > 0.5 && v_kind < 1.5) {
        vec3 c = vec3(0.012, 0.012, 0.016);
        if (u_mode == 1) {
            // the phone's screen over the camera's picture (where the screen is clear), lit by itself
            vec4 ui = texture(u_screen, v_uv, -0.6);  // (a sharper level: its text is small at arm's length)
            vec2 at = (v_uv - u_cam_at.xy) / vec2(abs(u_cam_at.z), u_cam_at.w);
            bool seen = u_cam_on != 0 && at.y >= 0.0 && at.y <= 1.0;
            vec3 under = seen ? texture(u_cam, vec2(u_cam_at.z < 0.0 ? 1.0 - at.x : at.x, 1.0 - at.y)).rgb : vec3(0.0);
            if (u_map_on != 0) under = map_under(v_uv * kPic, map_dx, map_dy);  // 1.0.1 (item 23)

            c = (under * (1.0 - ui.a) + ui.rgb) * u_glow;
        }
        float sheen = pow(max(dot(n, h), 0.0), 90.0) * 0.10;
        o = vec4(c + vec3(sheen), 1.0);
        return;
    }
    float diff = max(dot(n, u_light), 0.0);
    float head = max(dot(n, v), 0.0);
    float glass = step(1.5, v_kind) * step(v_kind, 2.5);
    float metal = step(2.5, v_kind);
    float spec = pow(max(dot(n, h), 0.0), glass > 0.5 ? 70.0 : 22.0) * (glass * 0.55 + metal * 0.45 + 0.05);
    vec3 c = v_col.rgb * (0.30 + 0.45 * diff + 0.35 * head) + vec3(spec);
    o = vec4(c, 1.0);
}
)";

// The world's picture turned from the view it was seen from into this eye's (the headset's own way: a turn, no parallax).
const char* kWorldVs = R"(#version 300 es
out vec2 v_uv;
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    v_uv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)";

const char* kWorldFs = R"(#version 300 es
precision highp float;
uniform sampler2D u_snap;
uniform vec4 u_fov;     // this eye's tangents: left, right, up, down
uniform vec4 u_sfov;    // the picture's
uniform mat3 u_turn;    // this eye's directions into the picture's view
in vec2 v_uv;
out vec4 o;
void main() {
    vec3 d = vec3(mix(u_fov.x, u_fov.y, v_uv.x), mix(u_fov.w, u_fov.z, v_uv.y), -1.0);
    vec3 s = u_turn * d;
    if (s.z > -1e-4) {
        o = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec2 t = s.xy / -s.z;
    vec2 uv = vec2((t.x - u_sfov.x) / (u_sfov.y - u_sfov.x), (t.y - u_sfov.w) / (u_sfov.z - u_sfov.w));
    vec2 edge = smoothstep(vec2(-0.02), vec2(0.0), uv) * smoothstep(vec2(1.02), vec2(1.0), uv);
    o = vec4(texture(u_snap, clamp(uv, 0.0, 1.0)).rgb * edge.x * edge.y, 1.0);
}
)";

// 0.6.9 (selfie_live) the selfie's picture: four of his dots (texelFetch: his own picture twice the size each way, upright
// by u_flip) over the world behind him (u_back turned into the lens by u_h; past its edges blurred into its mean colour).
const char* kComposeFs = R"(#version 300 es
precision highp float;
uniform highp sampler2D u_him;
uniform highp sampler2D u_him_depth;
uniform sampler2D u_back;
uniform mat3 u_h;       // the lens's clip x, y, 1 -> the backdrop's clip x, y, w
uniform vec2 u_flip;    // -1: the game's clip convention is mirrored that way against the upright picture
uniform vec2 u_out;     // the picture's size
uniform float u_clear;  // his picture's depth where nothing of his was drawn
uniform float u_back_on;
uniform float u_top;    // the backdrop's last mip (its mean colour)
out vec4 o;
void main() {
    vec2 at = floor(gl_FragCoord.xy);
    vec2 src = vec2(u_flip.x < 0.0 ? u_out.x - 1.0 - at.x : at.x, u_flip.y < 0.0 ? u_out.y - 1.0 - at.y : at.y);
    vec2 ndc = ((at + 0.5) / u_out * 2.0 - 1.0) * u_flip;
    vec3 q = u_h * vec3(ndc, 1.0);
    vec2 s = (q.xy / max(abs(q.z), 1e-5)) * u_flip * 0.5 + 0.5;
    vec2 over = max(max(-s, s - 1.0), 0.0);
    float out_by = q.z > 1e-5 ? max(over.x, over.y) : 1.0;
    vec3 mean = textureLod(u_back, vec2(0.5), u_top).rgb;
    vec3 edge = textureLod(u_back, clamp(s, 0.0, 1.0), min(1.0 + out_by * 24.0, u_top)).rgb;
    vec3 seen = textureLod(u_back, clamp(s, 0.0, 1.0), 0.0).rgb;
    vec3 back = out_by > 0.0 ? mix(edge, mean, clamp(out_by * 3.0, 0.0, 1.0)) : seen;
    back = u_back_on > 0.5 ? back : vec3(0.36, 0.42, 0.50);
    ivec2 b = ivec2(src) * 2;
    vec3 sum = vec3(0.0);
    for (int k = 0; k < 4; k++) {
        ivec2 t = b + ivec2(k & 1, k >> 1);
        float d = texelFetch(u_him_depth, t, 0).r;
        vec3 c = texelFetch(u_him, t, 0).rgb;
        sum += abs(d - u_clear) > 1e-6 ? c : back;
    }
    o = vec4(sum * 0.25, 1.0);
}
)";

GLuint compile_one(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {};
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        LOGE("phone: a shader did not compile: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint link_two(const char* vs_src, const char* fs_src) {
    const GLuint vs = compile_one(GL_VERTEX_SHADER, vs_src), fs = compile_one(GL_FRAGMENT_SHADER, fs_src);
    if (vs == 0 || fs == 0) {
        if (vs != 0) glDeleteShader(vs);
        if (fs != 0) glDeleteShader(fs);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

GLint loc(GLuint p, const char* n) { return glGetUniformLocation(p, n); }

// The 3x3 of a turn (column-major), and the 4x4 of a pose.
void turn_matrix(const Quat& q, float m[9]) {
    const Vec3 x = quest::rotate(q, {1, 0, 0}), y = quest::rotate(q, {0, 1, 0}), z = quest::rotate(q, {0, 0, 1});
    const float c[9] = {x.x, x.y, x.z, y.x, y.y, y.z, z.x, z.y, z.z};
    std::memcpy(m, c, sizeof c);
}

Mat4 model_of(const Pose& p) {
    float r[9];
    turn_matrix(p.orientation, r);
    Mat4 m = Mat4::identity();
    for (int col = 0; col < 3; col++) {
        for (int row = 0; row < 3; row++) m.at(row, col) = r[col * 3 + row];
    }
    m.at(0, 3) = p.position.x, m.at(1, 3) = p.position.y, m.at(2, 3) = p.position.z;
    return m;
}

// The eye's view and its asymmetric frustum (OpenXR's fov angles), near 2 cm.
Mat4 view_proj(const Pose& eye, const float fov[4]) {
    const Quat inv = quest::conjugate(eye.orientation);
    float r[9];
    turn_matrix(inv, r);
    Mat4 v = Mat4::identity();
    for (int col = 0; col < 3; col++) {
        for (int row = 0; row < 3; row++) v.at(row, col) = r[col * 3 + row];
    }
    const Vec3 t = quest::rotate(inv, eye.position * -1.0f);
    v.at(0, 3) = t.x, v.at(1, 3) = t.y, v.at(2, 3) = t.z;
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    const float n = 0.02f, f = 50.0f;
    Mat4 p{};
    p.at(0, 0) = 2.0f / (tr - tl);
    p.at(0, 2) = (tr + tl) / (tr - tl);
    p.at(1, 1) = 2.0f / (tu - td);
    p.at(1, 2) = (tu + td) / (tu - td);
    p.at(2, 2) = -(f + n) / (f - n);
    p.at(2, 3) = -2.0f * f * n / (f - n);
    p.at(3, 2) = -1.0f;
    return p * v;
}

bool fov_ok(const float fov[4]) {
    for (int i = 0; i < 4; i++) {
        if (!std::isfinite(fov[i]) || std::fabs(fov[i]) > 1.5f) return false;
    }
    return fov[1] > fov[0] && fov[2] > fov[3];
}

}  // namespace

bool PhoneRenderer::ensure() {
    if (m_ready) return true;
    if (m_failed) return false;
    m_prog = link_two(kPhoneVs, kPhoneFs);
    m_world_prog = link_two(kWorldVs, kWorldFs);
    if (m_prog == 0 || m_world_prog == 0) {
        LOGE("phone: its shaders did not link: the phone is the old flat picture in the hand");
        if (m_prog != 0) glDeleteProgram(m_prog);
        if (m_world_prog != 0) glDeleteProgram(m_world_prog);
        m_prog = m_world_prog = 0;
        m_failed = true;
        return false;
    }
    GLuint vao = 0, vbo = 0, fbo = 0, world_vao = 0;
    glGenVertexArrays(1, &vao);
    glGenVertexArrays(1, &world_vao);
    glGenBuffers(1, &vbo);
    glGenFramebuffers(1, &fbo);
    m_vao = vao, m_vbo = vbo, m_fbo = fbo, m_world_vao = world_vao;
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    const GLsizei stride = sizeof(PhoneVertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(PhoneVertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(PhoneVertex, nrm)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(PhoneVertex, col)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(PhoneVertex, uv)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(PhoneVertex, kind)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_ready = true;
    LOGI("phone: ready (its own shaders: the body, and the world turned behind its menu)");
    return true;
}

bool PhoneRenderer::draw_world(unsigned snap, const Pose& snap_eye, const float snap_fov[4], unsigned texture, int w,
                               int h, const Pose& eye, const float fov[4]) {
    if (snap == 0 || texture == 0 || w <= 0 || h <= 0 || !fov_ok(fov) || !fov_ok(snap_fov) || !ensure()) return false;
    float turn[9];
    turn_matrix(quest::conjugate(snap_eye.orientation) * eye.orientation, turn);
    for (float x : turn) {
        if (!std::isfinite(x)) return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(m_world_prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, snap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glUniform1i(loc(m_world_prog, "u_snap"), 0);
    glUniform4f(loc(m_world_prog, "u_fov"), std::tan(fov[0]), std::tan(fov[1]), std::tan(fov[2]), std::tan(fov[3]));
    glUniform4f(loc(m_world_prog, "u_sfov"), std::tan(snap_fov[0]), std::tan(snap_fov[1]), std::tan(snap_fov[2]),
                std::tan(snap_fov[3]));
    glUniformMatrix3fv(loc(m_world_prog, "u_turn"), 1, GL_FALSE, turn);
    glBindVertexArray(m_world_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_worlds++;
    return true;
}

bool PhoneRenderer::draw_eye(const Draw& d, unsigned texture, int w, int h, const Pose& eye, const float fov[4]) {
    if (texture == 0 || w <= 0 || h <= 0 || !fov_ok(fov) || !ensure()) return false;
    if (std::fabs(m_built_length - d.spec.length) > 1e-5f || std::fabs(m_built_screen - d.spec.screen_w) > 1e-6f) {
        std::vector<PhoneVertex> mesh;
        build_phone_mesh(d.spec, mesh);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.size() * sizeof(PhoneVertex)), mesh.data(),
                     GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        m_count = static_cast<int>(mesh.size());
        m_built_length = d.spec.length;
        m_built_screen = d.spec.screen_w;
    }
    if (m_count == 0) return false;
    const Mat4 model = model_of(d.pose), vp = view_proj(eye, fov);
    for (float x : model.m) {
        if (!std::isfinite(x)) return false;
    }
    const Vec3 fwd = quest::rotate(eye.orientation, {0, 0, -1});
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    // a convex body: its far faces culled, the rest drawn in the mesh's order (the back's parts, the side, the glass, the
    // picture): no depth buffer of its own
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glUseProgram(m_prog);
    glUniformMatrix4fv(loc(m_prog, "u_model"), 1, GL_FALSE, model.m);
    glUniformMatrix4fv(loc(m_prog, "u_vp"), 1, GL_FALSE, vp.m);
    glUniform3f(loc(m_prog, "u_eye"), eye.position.x, eye.position.y, eye.position.z);
    glUniform3f(loc(m_prog, "u_fwd"), fwd.x, fwd.y, fwd.z);
    const Vec3 light = unit({0.25f, 1.0f, 0.35f});
    glUniform3f(loc(m_prog, "u_light"), light.x, light.y, light.z);
    const bool picture = d.screen == 1 && m_screen_tex != 0;
    const bool camera = picture && d.camera && m_cam_valid && m_cam_tex != 0;
    glUniform1i(loc(m_prog, "u_mode"), picture ? 1 : 0);
    glUniform1i(loc(m_prog, "u_cam_on"), camera ? 1 : 0);
    glUniform4f(loc(m_prog, "u_cam_at"), 0.0f, static_cast<float>(kPhoneCamTop) / kPhoneScreenH, d.mirror ? -1.0f : 1.0f,
                static_cast<float>(kPhoneCamHeight) / kPhoneScreenH);
    glUniform1f(loc(m_prog, "u_glow"), std::clamp(d.glow, 0.0f, 1.5f));
    // 1.0.1 (item 23) the Map app: the city map under the picture (its box the sea's blue until the map is here)
    const bool map = picture && d.map;
    glUniform1i(loc(m_prog, "u_map_on"), !map ? 0 : m_map_tex != 0 ? 1 : 2);
    glUniform4f(loc(m_prog, "u_map_view"), d.map_view[0], d.map_view[1], d.map_view[2], d.map_view[3]);
    glUniform4f(loc(m_prog, "u_map_me"), d.map_me_at[0], d.map_me_at[1], d.map_me_at[2], d.map_me_at[3]);
    glUniform4f(loc(m_prog, "u_map_mark"), d.map_target_at[0], d.map_target_at[1], d.map_crime[0], d.map_crime[1]);
    glUniform3f(loc(m_prog, "u_map_flags"), d.map_me ? 1.0f : 0.0f, d.map_target ? 1.0f : 0.0f, d.map_crime[2]);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, map ? m_map_tex : 0);
    glUniform1i(loc(m_prog, "u_map"), 3);
    const bool hide = d.hide && d.depth != 0;
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, camera ? m_cam_tex : 0);
    glUniform1i(loc(m_prog, "u_cam"), 2);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, picture ? m_screen_tex : 0);
    glUniform1i(loc(m_prog, "u_screen"), 1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hide ? d.depth : 0);
    glUniform1i(loc(m_prog, "u_depth"), 0);
    glUniform1i(loc(m_prog, "u_hide"), hide ? 1 : 0);
    glUniform4f(loc(m_prog, "u_rows"), d.rows[0], d.rows[1], d.rows[2], d.rows[3]);
    glUniform4f(loc(m_prog, "u_view"), d.forward, d.scale, 1.0f / static_cast<float>(w), 1.0f / static_cast<float>(h));
    glUniform2f(loc(m_prog, "u_turn"), d.flip_x ? 1.0f : 0.0f, d.flip_y ? 1.0f : 0.0f);
    glBindVertexArray(m_vao);
    // 0.6.10 (the owner: "the phone is drawn over my hand"): now and then asked, for the log: did any of it show, and was
    // any of it behind his hand? (The same draw once more, no colour written, only where it is hidden; the answers are
    // taken frames later: nothing waits.)
    const int e = d.eye == 1 ? 1 : 0;
    hidden_answers(e);
    const bool ask = d.ask && hide && !m_asked[e];
    if (ask && m_ask[e][0] == 0) glGenQueries(2, m_ask[e]);
    if (ask) glBeginQuery(GL_ANY_SAMPLES_PASSED, m_ask[e][0]);
    glDrawArrays(GL_TRIANGLES, 0, m_count);
    if (ask) {
        glEndQuery(GL_ANY_SAMPLES_PASSED);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glUniform1i(loc(m_prog, "u_hide"), 2);
        glBeginQuery(GL_ANY_SAMPLES_PASSED, m_ask[e][1]);
        glDrawArrays(GL_TRIANGLES, 0, m_count);
        glEndQuery(GL_ANY_SAMPLES_PASSED);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        m_asked[e] = true;
    }
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_eyes++;
    return true;
}

// 0.6.10: the last look's answers of eye `e`, once the GPU has them.
void PhoneRenderer::hidden_answers(int e) {
    if (!m_asked[e]) return;
    GLuint done = 0, shown = 0, behind = 0;
    glGetQueryObjectuiv(m_ask[e][1], GL_QUERY_RESULT_AVAILABLE, &done);
    if (done == 0) return;
    glGetQueryObjectuiv(m_ask[e][0], GL_QUERY_RESULT, &shown);
    glGetQueryObjectuiv(m_ask[e][1], GL_QUERY_RESULT, &behind);
    m_asked[e] = false;
    m_hidden.looks[e]++;
    m_hidden.part_hidden[e] += behind != 0 ? 1 : 0;
    m_hidden.all_hidden[e] += behind != 0 && shown == 0 ? 1 : 0;
}

// 1.0.1 (item 23) the city map: RGB, its mips (the whole city on a glass a few hundred eye pixels across), sampled at the
// glass's slant (anisotropic where the headset has it): clear, never shimmering. Once; again after a new context.
bool PhoneRenderer::set_map(const unsigned char* rgb, int w, int h) {
    if (rgb == nullptr || w <= 0 || h <= 0 || !ensure()) return false;
    GLint align = 4, unpack = 0, row = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glActiveTexture(GL_TEXTURE0);
    if (m_map_tex == 0) {
        GLuint t = 0;
        glGenTextures(1, &t);
        m_map_tex = t;
    }
    glBindTexture(GL_TEXTURE_2D, m_map_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const char* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (ext != nullptr && std::strstr(ext, "GL_EXT_texture_filter_anisotropic") != nullptr) {
        constexpr GLenum kMaxAniso = 0x84FE, kAniso = 0x84FF;  // (GL_EXT_texture_filter_anisotropic)
        GLfloat most = 1.0f;
        glGetFloatv(kMaxAniso, &most);
        glTexParameterf(GL_TEXTURE_2D, kAniso, std::min(8.0f, std::max(1.0f, most)));
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, row);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(unpack));
    return true;
}


bool PhoneRenderer::set_screen(const unsigned char* rgba, int w, int h) {
    if (rgba == nullptr || w <= 0 || h <= 0 || !ensure()) return false;
    GLint align = 4, unpack = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glActiveTexture(GL_TEXTURE0);
    if (m_screen_tex == 0 || w != m_screen_w || h != m_screen_h) {
        if (m_screen_tex == 0) {
            GLuint t = 0;
            glGenTextures(1, &t);
            m_screen_tex = t;
        }
        glBindTexture(GL_TEXTURE_2D, m_screen_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_screen_w = w;
        m_screen_h = h;
    } else {
        glBindTexture(GL_TEXTURE_2D, m_screen_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    }
    glGenerateMipmap(GL_TEXTURE_2D);  // (the glass is a few hundred of the eye's pixels across: the small levels read it)
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(unpack));
    m_screens++;
    return true;
}

bool PhoneRenderer::set_camera(unsigned fbo, const PhoneCrop& crop, bool flip_x, bool flip_y) {
    if (fbo == 0 || !crop.valid || crop.w <= 0 || crop.h <= 0 || !ensure()) return false;
    constexpr int kW = kPhoneCamTexW, kH = kPhoneCamTexH;
    if (m_cam_tex == 0) {
        GLuint t = 0, f = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kW, kH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenFramebuffers(1, &f);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        m_cam_tex = t;
        m_cam_fbo = f;
    }
    // (phone_camera_crop / phone_middle_crop chose it; a mirrored source is turned back by the blit's own ends)
    const int sx0 = flip_x ? crop.x + crop.w : crop.x, sx1 = flip_x ? crop.x : crop.x + crop.w;
    const int sy0 = flip_y ? crop.y + crop.h : crop.y, sy1 = flip_y ? crop.y : crop.y + crop.h;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_cam_fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(sx0, sy0, sx1, sy1, 0, 0, kW, kH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_cam_valid = true;
    m_cameras++;
    return true;
}

bool PhoneRenderer::set_backdrop(unsigned fbo, int w, int h) {
    if (fbo == 0 || w <= 0 || h <= 0 || !ensure()) return false;
    while (glGetError() != GL_NO_ERROR) {
    }
    constexpr int kS = kPhoneBackSize;
    if (m_back_tex == 0) {
        int levels = 1;
        while ((kS >> levels) > 0) levels++;
        GLuint t = 0, f = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, kS, kS);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenFramebuffers(1, &f);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        m_back_tex = t;
        m_back_fbo = f;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_back_fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(0, 0, w, h, 0, 0, kS, kS, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, m_back_tex);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_back_valid = glGetError() == GL_NO_ERROR;
    return m_back_valid;
}

bool PhoneRenderer::compose_selfie(unsigned him, unsigned him_depth, int him_w, int him_h, float clear_depth,
                                   const float back[9], bool flip_x, bool flip_y) {
    if (him == 0 || him_depth == 0 || him_w != kPhoneSelfieLiveW || him_h != kPhoneSelfieLiveH || back == nullptr ||
        m_compose_failed || !ensure()) {
        return false;
    }
    for (int i = 0; i < 9; i++) {
        if (!std::isfinite(back[i])) return false;
    }
    while (glGetError() != GL_NO_ERROR) {
    }
    if (m_compose_prog == 0) {
        m_compose_prog = link_two(kWorldVs, kComposeFs);
        if (m_compose_prog == 0) {
            LOGE("phone: 0.6.9 the live selfie's shader did not link: the selfie lens as in 0.6.8");
            m_compose_failed = true;
            return false;
        }
    }
    if (m_cam_tex == 0) {  // (the Camera's picture: made as set_camera makes it)
        GLuint t = 0, f = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kPhoneCamTexW, kPhoneCamTexH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenFramebuffers(1, &f);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        m_cam_tex = t;
        m_cam_fbo = f;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_cam_fbo);
    glViewport(0, 0, kPhoneCamTexW, kPhoneCamTexH);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(m_compose_prog);
    const GLuint tex[3] = {him, him_depth, m_back_valid ? m_back_tex : him};
    const char* names[3] = {"u_him", "u_him_depth", "u_back"};
    for (int i = 0; i < 3; i++) {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        glBindTexture(GL_TEXTURE_2D, tex[i]);
        glUniform1i(loc(m_compose_prog, names[i]), i);
    }
    int levels = 1;
    while ((kPhoneBackSize >> levels) > 0) levels++;
    glUniformMatrix3fv(loc(m_compose_prog, "u_h"), 1, GL_FALSE, back);
    glUniform2f(loc(m_compose_prog, "u_flip"), flip_x ? -1.0f : 1.0f, flip_y ? -1.0f : 1.0f);
    glUniform2f(loc(m_compose_prog, "u_out"), static_cast<float>(kPhoneCamTexW), static_cast<float>(kPhoneCamTexH));
    glUniform1f(loc(m_compose_prog, "u_clear"), clear_depth);
    glUniform1f(loc(m_compose_prog, "u_back_on"), m_back_valid ? 1.0f : 0.0f);
    glUniform1f(loc(m_compose_prog, "u_top"), m_back_valid ? static_cast<float>(levels - 1) : 0.0f);
    glBindVertexArray(m_world_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    for (int i = 2; i >= 0; i--) {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (glGetError() != GL_NO_ERROR) return false;
    m_cam_valid = true;
    m_composes++;
    return true;
}

bool PhoneRenderer::read_photo(unsigned fbo, const PhoneCrop& crop, bool flip_x, bool flip_y,
                               std::vector<unsigned char>& out) {
    if (fbo == 0 || !crop.valid || crop.w <= 0 || crop.h <= 0 || !ensure()) return false;
    constexpr int kW = kPhonePhotoW, kH = kPhonePhotoH;
    if (m_photo_tex == 0) {
        GLuint t = 0, f = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kW, kH);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenFramebuffers(1, &f);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        m_photo_tex = t;
        m_photo_fbo = f;
    }
    const int sx0 = flip_x ? crop.x + crop.w : crop.x, sx1 = flip_x ? crop.x : crop.x + crop.w;
    const int sy0 = flip_y ? crop.y + crop.h : crop.y, sy1 = flip_y ? crop.y : crop.y + crop.h;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_photo_fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(sx0, sy0, sx1, sy1, 0, 0, kW, kH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    // read back: GL's first row is the bottom one, Java's the top
    GLint pack = 0, align = 4;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_PACK_ALIGNMENT, &align);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_photo_fbo);
    const size_t row = static_cast<size_t>(kW) * 4;
    std::vector<unsigned char> up(row * kH);
    glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
    const bool ok = glGetError() == GL_NO_ERROR;
    glPixelStorei(GL_PACK_ALIGNMENT, align);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) return false;
    out.resize(row * kH);
    for (int y = 0; y < kH; y++) {
        std::memcpy(out.data() + static_cast<size_t>(y) * row, up.data() + static_cast<size_t>(kH - 1 - y) * row, row);
    }
    for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;  // (the picture's alpha means nothing)
    m_photos++;
    return true;
}

void PhoneRenderer::reset() {
    // (the context that held them is gone: nothing to delete)
    m_ready = m_failed = false;
    m_prog = m_vao = m_vbo = m_fbo = 0;
    m_world_prog = m_world_vao = 0;
    m_screen_tex = m_cam_tex = m_cam_fbo = m_photo_tex = m_photo_fbo = 0;
    m_map_tex = 0;  // 1.0.1 (item 23: set_map again)
    m_compose_prog = m_back_tex = m_back_fbo = 0;  // 0.6.9 (selfie_live)

    m_back_valid = m_compose_failed = false;
    m_screen_w = m_screen_h = 0;
    m_cam_valid = false;
    m_count = 0;
    m_built_length = m_built_screen = -1;
    for (int e = 0; e < 2; e++) m_ask[e][0] = m_ask[e][1] = 0, m_asked[e] = false;  // 0.6.10
}
#endif

}  // namespace tvr
