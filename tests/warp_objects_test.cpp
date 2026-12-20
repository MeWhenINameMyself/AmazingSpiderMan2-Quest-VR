// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.9 cars and people in SpaceWarp's motion (vr/space_warp_math.cpp warp_match_objects, warp_obj_moved, warp_obj_vertex,
// warp_obj_motion; gl/object_draws.h's keys): which of last frame's draws is this frame's (the same thing moved on; two
// alike too near to tell apart, a leap, a new one: none), moved or still, the nearest first within the caps; and the
// motion a matched thing's vertex is given: a still one's is the world's own (the world pass's, space_warp.cpp kFs, to
// rounding), a moved one's its own place now less then. Run by tools/test_warp_objects.py.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "vr/space_warp.h"

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (!ok) {
        g_bad++;
        if (g_bad < 40) std::printf("FAIL: %s (%g)\n", what, v);
    }
}
std::mt19937 rng(7);
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

constexpr float kScale = 100.0f;  // game units in a metre

Mat4 translate(float x, float y, float z) {
    Mat4 m = Mat4::identity();
    m.at(0, 3) = x, m.at(1, 3) = y, m.at(2, 3) = z;
    return m;
}
Mat4 turn_y(float a) {
    Mat4 m = Mat4::identity();
    m.at(0, 0) = std::cos(a), m.at(0, 2) = std::sin(a);
    m.at(2, 0) = -std::sin(a), m.at(2, 2) = std::cos(a);
    return m;
}
Mat4 perspective(float l, float r, float u, float d) {  // tangents; near 0.08 m, far 3000 m (in game units)
    Mat4 p;
    std::memset(p.m, 0, sizeof p.m);
    const float n = 0.08f * kScale, f = 3000.0f * kScale;
    p.at(0, 0) = 2.0f / (r - l);
    p.at(0, 2) = (r + l) / (r - l);
    p.at(1, 1) = 2.0f / (u - d);
    p.at(1, 2) = (u + d) / (u - d);
    p.at(2, 2) = -(f + n) / (f - n);
    p.at(2, 3) = -2.0f * f * n / (f - n);
    p.at(3, 2) = -1.0f;
    return p;
}
// a frame's view: the head at `x` units, turned `yaw`; the eyes 6.4 cm apart, each its own (lopsided) frustum
WarpView view(long frame, float x, float yaw, bool flipped) {
    WarpView v;
    v.valid = true;
    v.frame = frame;
    v.kind = 1;
    v.world_to_base = turn_y(-yaw) * translate(-x, -20.0f, 0);
    for (int e = 0; e < 2; e++) {
        Mat4 p = e == 0 ? perspective(-0.95f, 0.8f, 0.85f, -0.9f) : perspective(-0.8f, 0.95f, 0.85f, -0.9f);
        if (flipped) {
            for (int c = 0; c < 4; c++) p.at(1, c) = -p.at(1, c);
        }
        v.base_to_clip[e] = p * translate(e == 0 ? 3.2f : -3.2f, 0, 0);
    }
    v.scale = kScale;
    v.near_m = 0.08f;
    v.far_m = 3000.0f;
    v.flipped = flipped;
    return v;
}
void mul(const Mat4& m, const float v[4], float out[4]) {
    for (int r = 0; r < 4; r++) out[r] = m.at(r, 0) * v[0] + m.at(r, 1) * v[1] + m.at(r, 2) * v[2] + m.at(r, 3) * v[3];
}

// a rigid draw (its kind: program 1, a mesh of `count` indices from buffer `vb`) at world place x, y, z
ObjDraw car(float x, float y, float z, int count = 600, unsigned vb = 5) {
    ObjDraw d;
    d.program = 1;
    d.mode = 4;  // GL_TRIANGLES
    d.indexed = true;
    d.index_buffer = 6;
    d.index_type = 0x1403;  // GL_UNSIGNED_SHORT
    d.count = count;
    d.pos = ObjAttrib{vb, 3, 0x1406, false, 32, 0};
    const Mat4 w = translate(x, y, z) * turn_y(0.3f);
    std::memcpy(d.world, w.m, sizeof d.world);
    d.root[0] = x, d.root[1] = y, d.root[2] = z;
    return d;
}
// a skinned draw (program 2) of `bones` bones at place x, y, z (each bone a little apart), its palette appended to `pool`
ObjDraw person(float x, float y, float z, std::vector<float>& pool, int bones = 54, int count = 3000, float lean = 0) {
    ObjDraw d;
    d.program = 2;
    d.mode = 4;
    d.indexed = true;
    d.index_buffer = 9;
    d.index_type = 0x1403;
    d.count = count;
    d.pos = ObjAttrib{8, 3, 0x1406, false, 40, 0};
    d.skinned = true;
    d.slots = ObjAttrib{8, 4, 0x1401, false, 40, 12};
    d.weights = ObjAttrib{8, 4, 0x1401, true, 40, 16};
    d.bones = bones;
    d.bone_at = static_cast<int>(pool.size() / 16);
    double r[3] = {0, 0, 0};
    for (int k = 0; k < bones; k++) {
        const Mat4 m = translate(x + 0.5f * static_cast<float>(k % 5), y + 3.0f * static_cast<float>(k % 7) + lean * k,
                                 z) * turn_y(0.1f * static_cast<float>(k));
        pool.insert(pool.end(), m.m, m.m + 16);
        r[0] += m.at(0, 3), r[1] += m.at(1, 3), r[2] += m.at(2, 3);
    }
    for (int i = 0; i < 3; i++) d.root[i] = static_cast<float>(r[i] / bones);
    return d;
}

struct Match {
    std::vector<WarpObjPick> picks;
    WarpObjCounts c;
};
Match match(const std::vector<ObjDraw>& then, const std::vector<float>& tb, const std::vector<ObjDraw>& now,
            const std::vector<float>& nb, const float eye[3] = nullptr) {
    static const float origin[3] = {0, 0, 0};
    Match m;
    m.picks.resize(kWarpObjMostDraws);
    const int n = warp_match_objects(then.data(), static_cast<int>(then.size()), tb.data(), now.data(),
                                     static_cast<int>(now.size()), nb.data(), kScale, eye != nullptr ? eye : origin,
                                     m.picks.data(), m.c);
    m.picks.resize(static_cast<size_t>(std::max(n, 0)));
    return m;
}

void keys() {
    const ObjDraw a = car(0, 0, -500), b = car(300, 0, -500);
    check(obj_same_key(a, b) && obj_key_hash(a) == obj_key_hash(b), "the same mesh elsewhere: the same key");
    ObjDraw c = a;
    c.program = 3;
    check(!obj_same_key(a, c), "another program: another key");
    c = a;
    c.count = 599;
    check(!obj_same_key(a, c) && obj_key_hash(a) != obj_key_hash(c), "another count: another key");
    c = a;
    c.index_offset = 64;
    check(!obj_same_key(a, c), "another first index: another key");
    c = a;
    c.pos.offset = 32;
    check(!obj_same_key(a, c), "another place in the buffer: another key");
    c = a;
    c.pos.buffer = 7;
    check(!obj_same_key(a, c), "another buffer: another key");
    std::vector<float> pool;
    const ObjDraw p = person(0, 0, -400, pool), q = person(50, 0, -400, pool);
    ObjDraw p2 = p;
    p2.slots.buffer = 11;
    check(obj_same_key(p, q) && !obj_same_key(p, p2), "a person's key: its slots' buffer too");
    check(!obj_same_key(a, p), "a car is no person");
}

void moved() {
    const ObjDraw a = car(0, 0, -500);
    ObjDraw b = a;
    check(!warp_obj_moved(a, nullptr, b, nullptr), "the same world: still");
    b.world[12] += 1e-6f;  // (rounding)
    check(!warp_obj_moved(a, nullptr, b, nullptr), "a millionth of a unit: still");
    b.world[12] = a.world[12] + 0.05f;  // half a millimetre
    check(warp_obj_moved(a, nullptr, b, nullptr), "half a millimetre: moved");
    b = a;
    b.world[0] = std::nanf("");
    check(warp_obj_moved(a, nullptr, b, nullptr), "a NaN: moved (not still)");
    std::vector<float> pool;
    const ObjDraw p = person(0, 0, -400, pool);
    const ObjDraw q = person(0, 0, -400, pool);  // the same palette again
    check(!warp_obj_moved(p, pool.data(), q, pool.data()), "the same palette: still");
    pool[static_cast<size_t>(q.bone_at + 40) * 16 + 13] += 0.5f;  // one bone of 54 moved 5 mm
    check(warp_obj_moved(p, pool.data(), q, pool.data()), "one bone moved: moved");
    std::vector<float> pool2;
    const ObjDraw r = person(0, 0, -400, pool2, 40);
    check(warp_obj_moved(p, pool.data(), r, pool2.data()), "another count of bones: moved");
}

void matching() {
    std::vector<float> none;
    // a car driven on 20 cm
    {
        const Match m = match({car(0, 0, -800)}, none, {car(20, 0, -800)}, none);
        check(m.c.seen == 1 && m.c.matched == 1 && m.c.moved == 1 && m.c.picked == 1 && m.picks.size() == 1,
              "a car driven on 20 cm: matched, moved, drawn", m.c.picked);
        check(m.picks.size() == 1 && m.picks[0].now == 0 && m.picks[0].then == 0, "a car driven on: last frame's own");
        check(m.picks.size() == 1 && std::fabs(m.picks[0].away - 800.0f) < 1.0f, "its distance from the eyes", m.picks[0].away);
    }
    // a parked car: matched, still (the world's motion is its own)
    {
        const Match m = match({car(0, 0, -800)}, none, {car(0, 0, -800)}, none);
        check(m.c.matched == 1 && m.c.moved == 0 && m.picks.empty(), "a parked car: matched, still, not drawn again");
    }
    // two alike 30 cm apart, both on 20 cm: which is which cannot be told: neither
    {
        const Match m = match({car(0, 0, -800), car(30, 0, -800)}, none, {car(20, 0, -800), car(50, 0, -800)}, none);
        check(m.c.ambiguous == 2 && m.picks.empty(), "two alike 30 cm apart: neither (still, as before)", m.c.ambiguous);
    }
    // two alike 3 m apart, both on 20 cm: each its own
    {
        const Match m = match({car(0, 0, -800), car(300, 0, -800)}, none, {car(320, 0, -800), car(20, 0, -800)}, none);
        bool own = m.picks.size() == 2;
        for (const WarpObjPick& p : m.picks) own = own && p.then == (p.now == 0 ? 1 : 0);
        check(own && m.c.matched == 2, "two alike 3 m apart: each matched to its own", m.c.matched);
    }
    // a leap of 2 m (a car put elsewhere, the game's pool reused): none
    {
        const Match m = match({car(0, 0, -800)}, none, {car(200, 0, -800)}, none);
        check(m.c.unmatched == 1 && m.picks.empty(), "a leap of 2 m: none (new)");
    }
    // one of a kind not drawn last frame: none
    {
        const Match m = match({car(0, 0, -800)}, none, {car(10, 0, -800, 900)}, none);
        check(m.c.unmatched == 1 && m.picks.empty(), "a new kind: none");
    }
    // a car drawn twice in the same place (two passes) both frames: both drawn again, from last frame's same place
    {
        const Match m = match({car(0, 0, -800), car(0, 0, -800)}, none, {car(20, 0, -800), car(20, 0, -800)}, none);
        check(m.c.matched == 2 && m.picks.size() == 2, "one car drawn twice: both its draws matched", m.c.matched);
    }
    // a new one of the kind near the old (25 cm): which of the two is last frame's cannot be told: neither
    {
        const Match m = match({car(0, 0, -800)}, none, {car(10, 0, -800), car(25, 0, -800)}, none);
        check(m.c.ambiguous == 2 && m.picks.empty(), "a new one near the old: neither", m.c.ambiguous);
    }
    // people: matched by their palettes' middle; a leaning one moved, a standing one still
    {
        std::vector<float> tb, nb;
        const std::vector<ObjDraw> then = {person(0, 0, -400, tb), person(400, 0, -400, tb)};
        const std::vector<ObjDraw> now = {person(0, 0, -400, nb, 54, 3000, 0.1f), person(400, 0, -400, nb)};
        const Match m = match(then, tb, now, nb);
        check(m.c.matched == 2 && m.c.moved == 1 && m.picks.size() == 1 && m.picks[0].now == 0 && m.picks[0].then == 0,
              "two people: the one who moved drawn again, the still one not", m.c.moved);
    }
    // nothing last frame: none
    {
        const Match m = match({}, none, {car(0, 0, -800)}, none);
        check(m.c.seen == 1 && m.c.unmatched == 1 && m.picks.empty(), "no last frame: none");
    }
}

void caps() {
    std::vector<float> none;
    // 200 moved cars of 200 kinds: the nearest kWarpObjMostDraws, nearest first
    {
        std::vector<ObjDraw> then, now;
        std::vector<float> away;
        for (int i = 0; i < 200; i++) {
            const float x = rnd(-3000, 3000), z = rnd(-6000, -100);
            then.push_back(car(x, 0, z, 30 + i));
            now.push_back(car(x + 10, 0, z, 30 + i));
            away.push_back(std::sqrt((x + 10) * (x + 10) + z * z));
        }
        const Match m = match(then, none, now, none);
        check(static_cast<int>(m.picks.size()) == kWarpObjMostDraws && m.c.capped == 200 - kWarpObjMostDraws,
              "200 moved: the most drawn again", static_cast<double>(m.picks.size()));
        bool order = true, nearest = true;
        std::vector<float> sorted = away;
        std::sort(sorted.begin(), sorted.end());
        for (size_t k = 0; k < m.picks.size(); k++) {
            if (k > 0) order = order && m.picks[k - 1].away <= m.picks[k].away;
            nearest = nearest && away[static_cast<size_t>(m.picks[k].now)] <= sorted[static_cast<size_t>(kWarpObjMostDraws - 1)] + 0.01f;
        }
        check(order && nearest, "the nearest first, the farthest left out");
    }
    // big meshes: at most kWarpObjMostIndices vertices an eye
    {
        std::vector<ObjDraw> then, now;
        for (int i = 0; i < 6; i++) {
            then.push_back(car(400.0f * i, 0, -800, 100000 + i));
            now.push_back(car(400.0f * i + 10, 0, -800, 100000 + i));
        }
        const Match m = match(then, none, now, none);
        long n = 0;
        for (const WarpObjPick& p : m.picks) n += now[static_cast<size_t>(p.now)].count;
        check(m.picks.size() == 3 && n <= kWarpObjMostIndices && m.c.capped == 3, "big meshes: as many as the vertices' cap",
              static_cast<double>(m.picks.size()));
    }
    // 120 people moving: at most kWarpObjMostSkinned (their palettes)
    {
        std::vector<float> tb, nb;
        std::vector<ObjDraw> then, now;
        for (int i = 0; i < 120; i++) {
            then.push_back(person(500.0f * i, 0, -800, tb, 20, 100 + i));
            now.push_back(person(500.0f * i, 0, -800, nb, 20, 100 + i, 0.2f));
        }
        const Match m = match(then, tb, now, nb);
        check(static_cast<int>(m.picks.size()) == kWarpObjMostSkinned && m.c.capped == 120 - kWarpObjMostSkinned,
              "120 people: as many as the palettes' cap", static_cast<double>(m.picks.size()));
    }
}

// The pass's vertex: a still thing's motion is the world pass's own; a moved one's its place now less then; a person's
// skinned as the game's character_vp (the weights times WeightMask)
void vertices() {
    for (const bool flipped : {false, true}) {
        const WarpView then = view(10, 0, 0, flipped), now = view(11, 4.0f, 0.03f, flipped);
        const WarpMotion m = warp_motion(then, now, WarpBody{}, WarpBody{});
        check(!m.cut && m.obj_valid, "two frames a step apart: the things' matrices given");
        double worst_still = 0, worst_back = 0, worst_moved = 0, worst_skin = 0;
        int seen = 0;
        for (int i = 0; i < 400; i++) {
            const int e = i & 1;
            ObjDraw a = car(rnd(-600, 600), rnd(-200, 200), rnd(-3000, -150));
            const float pos[3] = {rnd(-150, 150), rnd(-80, 80), rnd(-150, 150)};
            const float slots[4] = {0, 0, 0, 0}, weights[4] = {1, 0, 0, 0};
            float cn[4], ct[4], mo[3];
            warp_obj_vertex(m, e, a, nullptr, a, nullptr, pos, slots, weights, cn, ct);
            if (!warp_obj_motion(cn, ct, flipped, mo)) continue;
            const float x = cn[0] / cn[3], y = cn[1] / cn[3], z = cn[2] / cn[3];
            if (std::fabs(x) > 1 || std::fabs(y) > 1 || std::fabs(z) > 1) continue;
            seen++;
            // the world pass at that dot and depth
            const WarpSample s = warp_sample(m, e, x, y, z * 0.5f + 0.5f, flipped);
            for (int k = 0; k < 2; k++) worst_still = std::max(worst_still, double(std::fabs(s.motion[k] - mo[k])));
            // obj_then = back * obj_now (a still place)
            float b[4];
            mul(m.back[e], cn, b);
            for (int k = 0; k < 2; k++) worst_back = std::max(worst_back, double(std::fabs(b[k] / b[3] - ct[k] / ct[3])));
            // moved on 30 cm: now less then, by hand
            ObjDraw was = a;
            was.world[12] -= 30.0f;
            warp_obj_vertex(m, e, a, nullptr, was, nullptr, pos, slots, weights, cn, ct);
            float wp[4] = {pos[0], pos[1], pos[2], 1}, pw[4], pt[4], c1[4], c2[4];
            Mat4 wn, wt;
            std::memcpy(wn.m, a.world, sizeof wn.m);
            std::memcpy(wt.m, was.world, sizeof wt.m);
            mul(wn, wp, pw);
            mul(wt, wp, pt);
            mul(m.obj_now[e], pw, c1);
            mul(m.obj_then[e], pt, c2);
            if (warp_obj_motion(cn, ct, flipped, mo)) {
                const float f = flipped ? -1.0f : 1.0f;
                worst_moved = std::max(worst_moved, double(std::fabs(mo[0] - (c1[0] / c1[3] - c2[0] / c2[3]))));
                worst_moved = std::max(worst_moved, double(std::fabs(mo[1] - (c1[1] / c1[3] - c2[1] / c2[3]) * f)));
                worst_moved = std::max(worst_moved, double(std::fabs(mo[2] - (c2[2] / c2[3] - c1[2] / c1[3]))));
            }
        }
        check(seen > 100, "vertices in view", seen);
        check(worst_still < 2e-4, "a still thing: the world pass's own motion", worst_still);
        check(worst_back < 2e-4, "last frame's place of a still one: the world pass's (back)", worst_back);
        check(worst_moved < 1e-5, "a moved one: its place now less then", worst_moved);
        // a person: the weights times WeightMask, each slot's matrix, now's palette and last frame's
        std::vector<float> tb, nb;
        const ObjDraw pt = person(0, 0, -400, tb), pn = person(10, 0, -400, nb, 54, 3000, 0.05f);
        ObjDraw pm = pn;
        pm.mask[1] = 0.5f;
        for (int i = 0; i < 50; i++) {
            const float pos[3] = {rnd(-30, 30), rnd(-30, 30), rnd(-30, 30)};
            const float slots[4] = {static_cast<float>(i % 54), static_cast<float>((i * 7) % 54), 53, 0};
            const float weights[4] = {0.5f, 0.3f, 0.2f, 0};
            float cn[4], ct[4];
            warp_obj_vertex(m, 0, pm, nb.data(), pt, tb.data(), pos, slots, weights, cn, ct);
            float hn[4] = {0, 0, 0, 1}, ht[4] = {0, 0, 0, 1};
            const float p4[4] = {pos[0], pos[1], pos[2], 1};
            for (int k = 0; k < 4; k++) {
                const float w = weights[k] * pm.mask[k];
                Mat4 a, b;
                std::memcpy(a.m, &nb[static_cast<size_t>(pm.bone_at + static_cast<int>(slots[k])) * 16], sizeof a.m);
                std::memcpy(b.m, &tb[static_cast<size_t>(pt.bone_at + static_cast<int>(slots[k])) * 16], sizeof b.m);
                float qa[4], qb[4];
                mul(a, p4, qa);
                mul(b, p4, qb);
                for (int r = 0; r < 3; r++) hn[r] += w * qa[r], ht[r] += w * qb[r];
            }
            float c1[4], c2[4];
            mul(m.obj_now[0], hn, c1);
            mul(m.obj_then[0], ht, c2);
            for (int k = 0; k < 4; k++) {
                worst_skin = std::max(worst_skin, double(std::fabs(c1[k] - cn[k]) / (1.0f + std::fabs(c1[k]))));
                worst_skin = std::max(worst_skin, double(std::fabs(c2[k] - ct[k]) / (1.0f + std::fabs(c2[k]))));
            }
        }
        check(worst_skin < 1e-5, "a person skinned as the game's character_vp, both palettes", worst_skin);
    }
    // behind an eye now or then: no motion
    {
        const float cn[4] = {0.1f, 0.1f, 0.5f, 1.0f}, behind[4] = {0.1f, 0.1f, 0.5f, -0.2f};
        float mo[3];
        check(!warp_obj_motion(cn, behind, false, mo) && !warp_obj_motion(behind, cn, false, mo), "behind an eye: none");
    }
    // a cut (a recentre): no things' matrices
    {
        WarpView now = view(11, 4.0f, 0.03f, false);
        now.anchor = 5;
        const WarpMotion m = warp_motion(view(10, 0, 0, false), now, WarpBody{}, WarpBody{});
        check(m.cut && !m.obj_valid, "a cut: the things are not given");
    }
}

}  // namespace

int main() {
    keys();
    moved();
    matching();
    caps();
    vertices();
    std::printf(g_bad == 0 ? "warp_objects: ALL PASS\n" : "warp_objects: %d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
