// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.3: his web as a strand from the player's own wrist to where it holds, in each eye (the owner: "the web needs to
// actually properly exit each hand"), the pose of the hand that shoots and then holds it, and the pull it gives. Pure
// functions (tests/web_test.cpp); overlay.cpp draws, tasm2vr.cpp fills.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "xr.h"

namespace tvr {

struct WebStrand {
    bool on = false;
    quest::Vec3 from, to;     // tracking, metres: the web shooter under the wrist, and the far end
    float out = 1;            // how much of it has flown out, 0..1
    float alpha = 1;
    float slack = 0;          // metres it hangs at its middle (taut while he swings on it)
    // 0.6.5 the twirl of a web on its way (web_twirl): bowed out this far (metres; 0.6.8: most two thirds of the way out,
    // bow_share), to the side `bow_angle` round it (radians: 0 to the right of it, pi/2 up), the bow turning `bow_twist`
    // round it from the hand to its end
    float bow = 0;
    float bow_angle = 0;
    float bow_twist = 0;
    // 0.6.8 a ripple along it (web_fly: running out along it as it flies; web_catch: running back from where it sticks to
    // the hand as it snaps taut): its size (metres), its waves along the whole length, where they are (radians), and the
    // stretch it is in (ripple_at 0..1 its middle, ripple_width its half width, of the length; ripple_at below 0: all of it)
    float ripple = 0;
    float ripple_waves = 1;
    float ripple_phase = 0;
    float ripple_at = -1;
    float ripple_width = 0.2f;
    // 0.6.8 the splat where it sticks (web_catch): metres across (0: none), and its own threads (web_dice)
    float splat = 0;
    std::uint32_t splat_seed = 0;
    float half = 0.0055f;     // 1.0.1 (item 104): half its width, metres (vr/grapple.h: a steel cable is thinner)
};

// 0.6.5 the game's web shot as it leaves the wrist (the owner: "the web shoots out with the game's twirl FIRST"): its swing
// line's "start" animation (state 1 of the line's update 0x2c313c) is a crescent thrown from the hand that turns as it
// flies out and straightens as it reaches its end. The port draws its own web that way (the game's line is not drawn in
// first person: one web). `flown` 0..1 of its way out, `len` metres from the hand to its tip now, `side` +1 his right hand,
// -1 his left (it bows outward). Then, `since` seconds after it holds, the bow dies into the held line (web_settle).
constexpr float kTwirlBow = 0.18f;       // the bow at the shot, of the length out
constexpr float kTwirlBowHeld = 0.09f;   // ... and as it reaches its end
constexpr float kTwirlTurns = 0.85f;     // how far round the line it turns on its way
constexpr float kTwirlSettle = 0.16f;    // seconds: from the catch to the straight, held line

// 0.6.8 every shot its own look (the owner: "more dynamic ... sometimes make it tighter, a little bit more straight. Some
// of them, depending on where you're going, could be larger ... smoother, not as repetitive ... different sets"). Four
// sets, each varied within itself shot to shot (web_look): the twirl (0.6.5's, the game's own), the straight shot (tight,
// nearly straight, a faint ripple: mostly when he goes fast and shoots ahead along his way), the wide twirl (a big,
// round throw: mostly slow, or shot steeply up) and the whip (a ripple running out along it: mostly fast, shot across his
// way). SpidyVR (GPL-3.0, web_visual.hpp flyingWebPoint) gives a flying web a fluttering ripple and a splat where it
// sticks; the films' webs fly out wavy and snap taut. The default look is 0.6.5's twirl (no ripple, no recoil, no splat).
enum : int { kWebSetTwirl = 0, kWebSetStraight = 1, kWebSetWide = 2, kWebSetWhip = 3, kWebSets = 4 };
struct WebLook {
    int set = kWebSetTwirl;
    float bow = 1;              // the twirl's bow, times kTwirlBow / kTwirlBowHeld
    float turns = kTwirlTurns;  // how far round the line it turns on its way
    float start = 0.6f;         // radians round the line where the bow starts, outward from his hand
    float twist = 1.4f;         // radians the bow turns along it from the hand to its end
    float ripple = 0;           // flying: a ripple running out along it, metres a metre out (25 m at most count)
    float waves = 1.2f;         // ... its waves along the length
    float run = 10;             // ... how fast they run out (radians a second)
    float sag = 1;              // flying: how much it hangs behind its tip, times 0.6.5's
    float snap = 1;             // the catch: the last flick of the twirl and the ripple that runs back along it, times
    float splat = 0;            // the catch: the splat where it sticks, metres across (0: none)
    std::uint32_t seed = 0;     // ... its threads
};
// A shot's dice: 0..1 (below 1), the same for the same seed and k.
inline float web_dice(std::uint32_t seed, std::uint32_t k) {
    std::uint32_t x = seed * 0x9E3779B9u + (k + 1u) * 0x85EBCA6Bu + 0x6A09E667u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x >> 8) * (1.0f / 16777216.0f);
}
// The look of a shot (`seed`: its own, e.g. the shot's number): `speed` his m/s through the world, `along` how the shot
// lies to where he goes (-1..1: 1 straight ahead along it), `rise` how steeply it goes up (-1..1), `last` the set this
// hand shot last (it comes again less often).
inline WebLook web_look(std::uint32_t seed, float speed, float along, float rise, int last) {
    speed = std::isfinite(speed) ? std::max(0.0f, speed) : 0.0f;
    along = std::isfinite(along) ? std::clamp(along, -1.0f, 1.0f) : 0.0f;
    rise = std::isfinite(rise) ? std::clamp(rise, -1.0f, 1.0f) : 0.0f;
    const float fast = std::clamp((speed - 6.0f) / 14.0f, 0.0f, 1.0f);  // 6..20 m/s
    const float ahead = std::max(0.0f, along);
    float weight[kWebSets];
    weight[kWebSetTwirl] = 0.45f;
    weight[kWebSetStraight] = 0.08f + 1.80f * fast * ahead * ahead;
    weight[kWebSetWide] = 0.12f + 0.25f * (1.0f - fast) + 0.50f * std::clamp((rise - 0.4f) / 0.6f, 0.0f, 1.0f);
    weight[kWebSetWhip] = 0.12f + 0.45f * fast * (1.0f - ahead);
    if (last >= 0 && last < kWebSets) weight[last] *= 0.35f;
    float total = 0;
    for (float x : weight) total += x;
    float pick = web_dice(seed, 0) * total;
    WebLook l;
    l.set = kWebSets - 1;
    for (int i = 0; i < kWebSets; i++) {
        if (pick < weight[i]) {
            l.set = i;
            break;
        }
        pick -= weight[i];
    }
    const auto in = [seed](std::uint32_t k, float lo, float hi) { return lo + (hi - lo) * web_dice(seed, k); };
    switch (l.set) {
        case kWebSetStraight:
            l.bow = in(1, 0.22f, 0.42f), l.turns = in(2, 0.25f, 0.50f), l.twist = in(3, 0.4f, 0.9f);
            l.ripple = in(4, 0.002f, 0.004f), l.waves = in(5, 0.8f, 1.2f), l.sag = in(6, 0.4f, 0.7f), l.snap = in(7, 0.45f, 0.65f);
            break;
        case kWebSetWide:
            l.bow = in(1, 1.35f, 1.75f), l.turns = in(2, 0.95f, 1.30f), l.twist = in(3, 1.6f, 2.4f);
            l.ripple = in(4, 0.005f, 0.010f), l.waves = in(5, 1.0f, 1.5f), l.sag = in(6, 1.0f, 1.4f), l.snap = in(7, 1.2f, 1.5f);
            break;
        case kWebSetWhip:
            l.bow = in(1, 0.45f, 0.70f), l.turns = in(2, 0.40f, 0.70f), l.twist = in(3, 0.8f, 1.4f);
            l.ripple = in(4, 0.014f, 0.022f), l.waves = in(5, 1.6f, 2.4f), l.sag = in(6, 0.8f, 1.1f), l.snap = in(7, 0.9f, 1.3f);
            break;
        default:
            l.bow = in(1, 0.85f, 1.15f), l.turns = in(2, 0.70f, 1.00f), l.twist = in(3, 1.1f, 1.7f);
            l.ripple = in(4, 0.004f, 0.008f), l.waves = in(5, 1.0f, 1.6f), l.sag = in(6, 0.8f, 1.2f), l.snap = in(7, 0.9f, 1.1f);
            break;
    }
    l.start = in(8, 0.15f, 1.05f);  // (always outward of his hand first: cos > 0)
    l.run = in(9, 8.0f, 13.0f);
    l.splat = in(10, 0.45f, 0.75f);
    l.seed = seed;
    return l;
}

// 1.0.1 (M6, option web_straight): a shot with no twirl, no wave: a line.
inline void web_straighten(WebLook& l) { l.bow = l.turns = l.twist = l.ripple = 0, l.snap *= 0.4f; }

inline void web_twirl(WebStrand& s, float flown, float len, float side, const WebLook& look = WebLook{}) {
    if (!std::isfinite(flown) || !std::isfinite(len) || len <= 0) return;
    flown = std::clamp(flown, 0.0f, 1.0f);
    const float sign = side < 0 ? -1.0f : 1.0f;
    s.bow = len * (kTwirlBow + (kTwirlBowHeld - kTwirlBow) * flown) * look.bow;
    const float turn = 6.2831853f * look.turns * flown;
    s.bow_angle = sign > 0 ? look.start + turn : 3.14159265f - look.start - turn;
    s.bow_twist = look.twist * sign;
}
inline void web_settle(WebStrand& s, float since, float len, float side, const WebLook& look = WebLook{}) {
    if (!std::isfinite(since) || since < 0 || since >= kTwirlSettle || !std::isfinite(len) || len <= 0) return;
    const float k = since / kTwirlSettle;
    web_twirl(s, 1.0f, len, side, look);
    const float flick = 1.5f * std::clamp(look.snap, 0.5f, 1.6f);
    s.bow = len * kTwirlBowHeld * look.bow * (1.0f - k) * (1.0f - k) * std::cos(k * 3.14159265f * flick);  // a last flick, and taut
}
// 0.6.8 a web on its way: the twirl, and its ripple running out along it, gone as it reaches its end (`flown` 0..1 of its
// way, `len` metres from the hand to its tip, `since` seconds since the shot, `side` as web_twirl's)
inline void web_fly(WebStrand& s, const WebLook& look, float flown, float len, float since, float side) {
    if (!std::isfinite(flown) || !std::isfinite(len) || len <= 0) return;
    flown = std::clamp(flown, 0.0f, 1.0f);
    web_twirl(s, flown, len, side, look);
    if (look.ripple > 0 && std::isfinite(since) && since >= 0) {
        s.ripple = look.ripple * std::min(len, 25.0f) * (1.0f - flown);
        s.ripple_waves = look.waves;
        s.ripple_phase = look.run * since;
        s.ripple_at = -1;
    }
}
// 0.6.8 the catch, `since` seconds after it holds, `span` metres long: the twirl's last flick (web_settle), a ripple that
// runs back from where it sticks to the hand as it snaps taut (kCatchRecoil), and, stuck to something, the splat there
// (grown in kSplatGrow; the farther off, the bigger, to be seen: up to 3 times)
constexpr float kCatchRecoil = 0.28f;
constexpr float kSplatGrow = 0.08f;
constexpr float kCatchSeconds = kCatchRecoil > kTwirlSettle ? kCatchRecoil : kTwirlSettle;  // then the plain held line
inline float web_splat_size(const WebLook& look, float span) {
    return std::isfinite(span) && span > 0 ? look.splat * std::min(3.0f, 1.0f + span / 40.0f) : 0.0f;
}
inline void web_catch(WebStrand& s, const WebLook& look, float since, float span, float side, bool stuck) {
    if (!std::isfinite(since) || since < 0 || !std::isfinite(span) || span <= 0) return;
    web_settle(s, since, span, side, look);
    if (since < kCatchRecoil && look.ripple > 0 && look.snap > 0) {  // (a look of web_look's: the default has none)
        const float k = since / kCatchRecoil;
        s.ripple = look.snap * std::min(0.012f * span, 0.35f) * (1.0f - k) * (1.0f - k);
        s.ripple_waves = 3.0f + look.waves;
        s.ripple_phase = -40.0f * since;  // (the waves run toward the hand)
        s.ripple_at = 1.0f - k;
        s.ripple_width = 0.22f;
    }
    if (stuck && look.splat > 0) {
        const float e = std::min(1.0f, since / kSplatGrow);
        s.splat = web_splat_size(look, span) * e * (2.0f - e);
        s.splat_seed = look.seed;
    }
}

// A corner of the strand's ribbon: clip space, metres ahead of the eye, across (-1..1), metres along, how solid.
struct StrandVertex {
    float clip[4];
    float ahead, across, along, alpha;
};
constexpr int kStrandSteps = 32;
constexpr int kStrandLine = (kStrandSteps + 1) * 2;  // the line: a triangle strip
// 0.6.8 the splat: up to kSplatSpokes threads out from the end and a ring of threads between them, joined to the line's
// strip by repeated corners (nothing drawn between). kStrandVertices: what build_strand may write, the line and the splat.
constexpr int kSplatSpokes = 7;
constexpr int kSplatVertices = kSplatSpokes * (2 * 2 + 2) + ((2 * kSplatSpokes + 1) * 2 + 2);
constexpr int kStrandVertices = kStrandLine + kSplatVertices;

// 0.6.8 the share of the bow a point `u` of the strand (0 the wrist, 1 its end) takes: 0.6.5's 4u(1-u) left the wrist at
// a slant that swept round the wrist as the bow turned (the owner: "the web shooting out of the ... wrist point, that
// should look smoother"); this one leaves the wrist along the line and bows out further on (most two thirds out)
inline float bow_share(float u) {
    return 6.75f * u * u * (1.0f - u);
}
// ... and of the ripple: none at either end, coming in smoothly from the wrist; in its stretch only, if it has one
inline float ripple_share(const WebStrand& w, float u) {
    float e = std::sin(3.14159265f * u) * std::min(1.0f, 5.0f * u);
    if (w.ripple_at >= 0) {
        const float d = (u - w.ripple_at) / std::max(0.02f, w.ripple_width);
        e *= std::exp(-d * d);
    }
    return e;
}
// The strand's middle line in the room (the same for both eyes: build_strand draws it in each): kStrandSteps + 1 points
// from the wrist out, closer together at the hand where the eye sees them, and the metres along it to each. False: none.
inline bool strand_points(const WebStrand& w, quest::Vec3* p, float* at) {
    using quest::Vec3;
    const Vec3 all = w.to - w.from;
    const float len = quest::length(all);
    if (!std::isfinite(len) || len < 0.05f || len > 400.0f) return false;
    // 0.6.5 the twirl's bow (0.6.8 and the ripple): across the line, to its right (level) and over it
    const bool bowed = std::isfinite(w.bow + w.bow_angle + w.bow_twist) && std::fabs(w.bow) > 1e-4f;
    const bool rippled = std::isfinite(w.ripple + w.ripple_waves + w.ripple_phase + w.ripple_at + w.ripple_width) &&
                         std::fabs(w.ripple) > 1e-4f;
    Vec3 across{1, 0, 0}, over{0, 1, 0};
    if (bowed || rippled) {
        const Vec3 way = all * (1.0f / len);
        across = Vec3{-way.z, 0, way.x};  // (way x up)
        float al = quest::length(across);
        if (al < 1e-3f) across = Vec3{1, 0, 0}, al = 1;  // (straight up or down: the room's right)
        across = across * (1.0f / al);
        over = Vec3{across.y * way.z - across.z * way.y, across.z * way.x - across.x * way.z, across.x * way.y - across.y * way.x};
    }
    for (int i = 0; i <= kStrandSteps; i++) {
        const float s = static_cast<float>(i) / kStrandSteps;
        const float u = w.out * s * s;
        at[i] = u * len;
        p[i] = w.from + all * u - Vec3{0, w.slack * 4.0f * u * (1.0f - u), 0};
        if (bowed) {
            const float a = w.bow_angle + w.bow_twist * u;
            p[i] = p[i] + (across * std::cos(a) + over * std::sin(a)) * (w.bow * bow_share(u));
        }
        if (rippled) {
            const float t = 6.2831853f * w.ripple_waves * u - w.ripple_phase;
            p[i] = p[i] + (across * std::sin(t) + over * (0.55f * std::sin(1.3f * t + 1.1f))) * (w.ripple * ripple_share(w, u));
        }
    }
    return true;
}
// 0.6.8 the splat's threads in the room, round its end `to` (pulled a little toward the hand, off the wall): `spoke`
// pairs (the middle, a spoke's end), then the ring (2 points a side, closed). The number of spokes, 0: none.
inline int splat_points(const WebStrand& w, quest::Vec3 spoke[kSplatSpokes][2], quest::Vec3 ring[2 * kSplatSpokes + 1]) {
    using quest::Vec3;
    if (!(w.splat > 0.01f) || !std::isfinite(w.splat) || w.out < 0.999f) return 0;
    const Vec3 all = w.to - w.from;
    const float len = quest::length(all);
    if (!std::isfinite(len) || len < 1.0f) return 0;
    const Vec3 way = all * (1.0f / len);
    Vec3 across{-way.z, 0, way.x};
    float al = quest::length(across);
    if (al < 1e-3f) across = Vec3{1, 0, 0}, al = 1;
    across = across * (1.0f / al);
    const Vec3 over{across.y * way.z - across.z * way.y, across.z * way.x - across.x * way.z, across.x * way.y - across.y * way.x};
    const Vec3 mid = w.to - way * std::min(0.3f, 0.05f + 0.004f * len);
    const int n = 5 + std::min(2, static_cast<int>(web_dice(w.splat_seed, 20) * 3.0f));
    const float step = 6.2831853f / static_cast<float>(n);
    Vec3 knot[kSplatSpokes];
    for (int k = 0; k < n; k++) {
        const float a = step * (static_cast<float>(k) + 0.6f * (web_dice(w.splat_seed, 21 + k) - 0.5f));
        const float reach = 0.5f * w.splat * (0.7f + 0.5f * web_dice(w.splat_seed, 30 + k));
        const Vec3 out = across * std::cos(a) + over * std::sin(a);
        spoke[k][0] = mid;
        spoke[k][1] = mid + out * reach;
        knot[k] = mid + out * (0.55f * reach);
    }
    for (int k = 0; k < n; k++) {
        const Vec3 a = knot[k] - mid, b = knot[(k + 1) % n] - mid;
        ring[2 * k] = knot[k];
        ring[2 * k + 1] = mid + (a + b) * (0.5f * 0.82f);  // (the thread between two spokes sags in)
    }
    ring[2 * n] = knot[0];
    return n;
}

// The strand seen by one eye (its pose and fov: left, right, up, down, radians) in a picture `height` pixels tall: a
// ribbon facing the eye, 1.1 cm wide at the hand and never thinner than 1.6 pixels far off. 0: nothing to draw. `v` holds
// kStrandVertices: the line (kStrandLine), then (0.6.8) the splat, if it has one and all of it is ahead of the eye.
inline int build_strand(const WebStrand& w, const quest::Pose& eye, const float fov[4], int height, StrandVertex* v) {
    using quest::Vec3;
    if (!w.on || !(w.out > 0.001f) || !(w.alpha > 0.01f) || height < 1) return 0;
    const quest::Quat inv = quest::conjugate(eye.orientation);
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    if (!(tr - tl > 0.01f) || !(tu - td > 0.01f)) return 0;
    constexpr float kNear = 0.04f;
    const float pixel = (tu - td) / static_cast<float>(height);  // a pixel's size, a metre ahead
    Vec3 p[kStrandSteps + 1];
    float at[kStrandSteps + 1];
    if (!strand_points(w, p, at)) return 0;
    for (int i = 0; i <= kStrandSteps; i++) p[i] = quest::rotate(inv, p[i] - eye.position);  // the eye looks along -z
    int n = 0;
    // the two corners of the ribbon at `c` (the eye's), going `along`
    const auto corners = [&](const Vec3& c, const Vec3& along, float metres, float alpha) {
        Vec3 side{along.y * -c.z - along.z * -c.y, along.z * -c.x - along.x * -c.z, along.x * -c.y - along.y * -c.x};
        const float sl = quest::length(side);
        side = sl > 1e-6f ? side * (1.0f / sl) : Vec3{1, 0, 0};
        const float ahead = std::max(-c.z, kNear);
        const float half = std::max(w.half, 0.8f * pixel * ahead);
        for (int s = -1; s <= 1; s += 2) {
            const Vec3 q = c + side * (half * static_cast<float>(s));
            const float z = std::max(-q.z, kNear * 0.5f);
            StrandVertex& o = v[n++];
            o.clip[0] = (2.0f * q.x - (tr + tl) * z) / (tr - tl);
            o.clip[1] = (2.0f * q.y - (tu + td) * z) / (tu - td);
            o.clip[2] = 0;
            o.clip[3] = z;
            o.ahead = ahead;
            o.across = static_cast<float>(s);
            o.along = metres;
            o.alpha = alpha;
        }
    };
    for (int i = 0; i <= kStrandSteps; i++) {
        Vec3 c = p[i];
        // a piece behind the eye: its point slid along to the near plane (or the strand wholly behind: none of it)
        if (-c.z < kNear) {
            int k = i;
            while (k <= kStrandSteps && -p[k].z < kNear) k++;
            if (k > kStrandSteps) {
                k = i;
                while (k >= 0 && -p[k].z < kNear) k--;
                if (k < 0) return 0;
            }
            const float f = (-kNear - p[k].z) / (c.z - p[k].z);
            c = p[k] + (c - p[k]) * f;
        }
        const Vec3 along = (i < kStrandSteps ? p[i + 1] : p[i]) - (i > 0 ? p[i - 1] : p[i]);
        corners(c, along, at[i], w.alpha);
    }
    // 0.6.8 the splat (each piece joined on by its first and the last corner again: triangles of no size between)
    Vec3 spoke[kSplatSpokes][2], ring[2 * kSplatSpokes + 1];
    const int spokes = splat_points(w, spoke, ring);
    if (spokes > 0) {
        for (int k = 0; k < spokes; k++) {
            for (int j = 0; j < 2; j++) spoke[k][j] = quest::rotate(inv, spoke[k][j] - eye.position);
        }
        for (int k = 0; k <= 2 * spokes; k++) ring[k] = quest::rotate(inv, ring[k] - eye.position);
        bool ahead = true;
        for (int k = 0; k < spokes; k++) ahead = ahead && -spoke[k][0].z > kNear && -spoke[k][1].z > kNear;
        for (int k = 0; k <= 2 * spokes; k++) ahead = ahead && -ring[k].z > kNear;
        if (ahead) {
            const auto join = [&]() {
                const StrandVertex last = v[n - 1];
                v[n++] = last;
                return n++;  // (the next piece's first corner goes here too)
            };
            const float alpha = w.alpha;
            for (int k = 0; k < spokes; k++) {
                const int first = join();
                const Vec3 along = spoke[k][1] - spoke[k][0];
                corners(spoke[k][0], along, 0.0f, alpha);
                corners(spoke[k][1], along, quest::length(along), alpha);
                v[first] = v[first + 1];
            }
            const int first = join();
            float metres = 0;
            for (int k = 0; k <= 2 * spokes; k++) {
                const Vec3& before = k > 0 ? ring[k - 1] : ring[2 * spokes - 1];
                const Vec3& after = k < 2 * spokes ? ring[k + 1] : ring[1];
                if (k > 0) metres += quest::length(ring[k] - ring[k - 1]);
                corners(ring[k], after - before, metres, alpha);
            }
            v[first] = v[first + 1];
        }
    }
    return n;
}

// The web-shooting hand's fingers (thumb, first, middle, ring, little; 0 straight, 1 a fist): the thwip while the web is
// on its way, then closed round it once it holds.
enum class WebHand { kNone, kShoot, kHold };
inline void web_hand_curls(WebHand k, float curl[5]) {
    static constexpr float kShootCurl[5] = {0.05f, 0.0f, 0.95f, 0.95f, 0.0f};
    static constexpr float kHoldCurl[5] = {0.80f, 0.92f, 0.95f, 0.95f, 0.92f};
    if (k == WebHand::kNone) return;
    for (int i = 0; i < 5; i++) curl[i] = k == WebHand::kShoot ? kShootCurl[i] : kHoldCurl[i];
}

// How hard the web pulls the hand that holds it, 0..1 (the owner's GameCube Spider-Man 2 VR, web-swing.lua feel_tension):
// |a + g| / g, what hangs on it in his weights (1 hanging still, most at the bottom of the arc and in fast turns), his
// speed a little; and the player's own pull on it (their hand drawn back, m/s).
struct WebTension {
    float amp = 0;
    bool taut = false;       // it has gone taut (the tug is felt once)
    int frames = 0;
    void clear() { *this = WebTension{}; }
    // a frame held; `weights` |a + g| / g, `speed` his m/s. True on the frame it goes taut.
    bool step(float weights, float speed, float hand_pull) {
        frames++;
        if (!std::isfinite(weights) || !std::isfinite(speed)) return false;
        float want = 0.12f + 0.30f * (weights - 0.8f) + std::min(0.12f, speed * 0.004f);
        want = std::clamp(want, 0.06f, 0.9f) + 0.35f * std::clamp(hand_pull / 2.0f, 0.0f, 1.0f);
        amp = amp * 0.6f + std::min(want, 1.0f) * 0.4f;
        if (taut || weights <= 1.15f || frames <= 3) return false;
        return taut = true;
    }
};
// The grain of a web under load: the pull's strength over time (a line creaking, not a motor).
inline float web_grain(double t) {
    return 0.80f + 0.14f * static_cast<float>(std::sin(t * 6.2831853 * 13.0)) +
           0.06f * static_cast<float>(std::sin(t * 6.2831853 * 5.3));
}
// The wind of a fast dive (m/s down or level), both hands.
inline float wind_feel(float fall, float level, double t) {
    const float v = std::sqrt(fall * fall + 0.25f * level * level);
    const float a = 0.22f * std::clamp((v - 14.0f) / 36.0f, 0.0f, 1.0f);
    return a * (0.75f + 0.25f * static_cast<float>(std::sin(t * 6.2831853 * 9.0)));
}
}  // namespace tvr
