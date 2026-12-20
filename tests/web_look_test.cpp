// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.8 the web's look (web_strand.h web_look, web_fly, web_catch, strand_points, the splat; web_swing.h WebRope): each
// shot its own, by where he goes; smooth out of the wrist; the catch's snap and splat; the same in both eyes; nothing
// allocated a frame. On the PC (tools/test_web_look.py).
#include <cstdio>
#include <cstdlib>
#include <new>

#include "vr/web_strand.h"
#include "vr/web_swing.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// every allocation of the program counted (a frame must make none)
static long g_news = 0;
void* operator new(std::size_t n) {
    g_news++;
    void* p = std::malloc(n ? n : 1);
    if (p == nullptr) throw std::bad_alloc();
    return p;
}
void* operator new[](std::size_t n) {
    g_news++;
    void* p = std::malloc(n ? n : 1);
    if (p == nullptr) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 unit(const Vec3& a) { return a * (1.0f / std::max(1e-9f, quest::length(a))); }
static float degrees(const Vec3& a, const Vec3& b) {
    const float c = dot(a, b) / std::max(1e-9f, quest::length(a) * quest::length(b));
    return std::acos(std::clamp(c, -1.0f, 1.0f)) * 57.29578f;
}
// how far the strand's middle line strays from the straight line between its ends, at most (metres)
static float off_chord(const Vec3* p, int n) {
    const Vec3 a = p[0], d = p[n - 1] - p[0];
    const float l2 = std::max(1e-9f, dot(d, d));
    float most = 0;
    for (int i = 0; i < n; i++) {
        const float t = dot(p[i] - a, d) / l2;
        most = std::max(most, quest::length(p[i] - (a + d * t)));
    }
    return most;
}
// the sharpest turn between two pieces of the line (degrees)
static float sharpest(const Vec3* p, int n) {
    float most = 0;
    for (int i = 1; i + 1 < n; i++) {
        const Vec3 a = p[i] - p[i - 1], b = p[i + 1] - p[i];
        if (quest::length(a) < 1e-5f || quest::length(b) < 1e-5f) continue;
        most = std::max(most, degrees(a, b));
    }
    return most;
}
// 0.6.5's strand (its parabola bow, 4u(1-u)), for comparison
static void points_065(const WebStrand& w, Vec3* p) {
    const Vec3 all = w.to - w.from;
    const float len = quest::length(all);
    const Vec3 way = all * (1.0f / len);
    Vec3 across{-way.z, 0, way.x};
    across = across * (1.0f / quest::length(across));
    const Vec3 over{across.y * way.z - across.z * way.y, across.z * way.x - across.x * way.z, across.x * way.y - across.y * way.x};
    for (int i = 0; i <= kStrandSteps; i++) {
        const float s = static_cast<float>(i) / kStrandSteps;
        const float u = w.out * s * s;
        p[i] = w.from + all * u - Vec3{0, w.slack * 4.0f * u * (1.0f - u), 0};
        const float a = w.bow_angle + w.bow_twist * u;
        p[i] = p[i] + (across * std::cos(a) + over * std::sin(a)) * (w.bow * 4.0f * u * (1.0f - u));
    }
}
static const char* kSetName[kWebSets] = {"twirl", "straight", "wide", "whip"};

// the sets by where he goes, varied, never repeating itself
static void looks() {
    // the default is 0.6.5's twirl
    {
        const WebLook d;
        CHECK(d.set == kWebSetTwirl && d.bow == 1 && d.turns == kTwirlTurns && d.start == 0.6f && d.twist == 1.4f &&
              d.ripple == 0 && d.splat == 0 && d.sag == 1 && d.snap == 1, "the default look is 0.6.5's");
        for (float side : {-1.0f, 1.0f}) {
            for (float f : {0.0f, 0.3f, 0.7f, 1.0f}) {
                WebStrand s;
                web_twirl(s, f, 20, side);
                const float sign = side;
                const float bow = 20 * (kTwirlBow + (kTwirlBowHeld - kTwirlBow) * f);
                const float angle = sign > 0 ? 0.6f + 6.2831853f * kTwirlTurns * f : 3.14159265f - 0.6f - 6.2831853f * kTwirlTurns * f;
                CHECK(std::fabs(s.bow - bow) < 1e-5f && std::fabs(s.bow_angle - angle) < 1e-5f && s.bow_twist == 1.4f * sign,
                      "the default twirl as 0.6.5's (side %.0f, %.1f out)", side, f);
            }
            WebStrand s;
            web_settle(s, 0.05f, 20, side);
            const float k = 0.05f / kTwirlSettle;
            CHECK(std::fabs(s.bow - 20 * kTwirlBowHeld * (1 - k) * (1 - k) * std::cos(k * 3.14159265f * 1.5f)) < 1e-5f,
                  "the default settle as 0.6.5's");
            WebStrand c;
            web_catch(c, WebLook{}, 0.05f, 20, side, true);
            CHECK(c.ripple == 0 && c.splat == 0 && std::fabs(c.bow - s.bow) < 1e-6f, "the default catch: no ripple, no splat");
        }
    }
    // the same seed, the same look; anything not a number gives a plain one
    {
        const WebLook a = web_look(77, 15, 0.5f, 0.3f, 1), b = web_look(77, 15, 0.5f, 0.3f, 1);
        CHECK(std::memcmp(&a, &b, sizeof a) == 0, "the same shot, the same look");
        const WebLook n = web_look(78, NAN, INFINITY, -NAN, 99);
        CHECK(n.set >= 0 && n.set < kWebSets && std::isfinite(n.bow + n.turns + n.start + n.twist + n.ripple + n.waves + n.run +
              n.sag + n.snap + n.splat), "not a number in: a look all the same");
    }
    // where he goes: (speed, along, rise)
    struct Case {
        const char* name;
        float speed, along, rise;
    };
    const Case cases[] = {{"standing, shot level", 0, 0, 0.3f},
                          {"fast, shot ahead along his way", 22, 0.95f, 0.35f},
                          {"fast, shot across his way", 22, 0.05f, 0.4f},
                          {"slow, shot steeply up", 2, 0.1f, 0.9f}};
    float share[4][kWebSets] = {};
    float mean_bow[4] = {};
    for (int c = 0; c < 4; c++) {
        const Case& k = cases[c];
        int count[kWebSets] = {0, 0, 0, 0};
        int same = 0, identical = 0;
        float lo_bow[kWebSets], hi_bow[kWebSets];
        for (int s = 0; s < kWebSets; s++) lo_bow[s] = 9, hi_bow[s] = -9;
        WebLook was;
        constexpr int kShots = 2000;
        for (int i = 0; i < kShots; i++) {
            const WebLook l = web_look(static_cast<std::uint32_t>(1000 * c + i) * 2u + 1u, k.speed, k.along, k.rise,
                                       i > 0 ? was.set : -1);
            count[l.set]++;
            if (i > 0) {
                same += l.set == was.set ? 1 : 0;
                identical += std::memcmp(&l, &was, sizeof l) == 0 ? 1 : 0;
            }
            lo_bow[l.set] = std::min(lo_bow[l.set], l.bow);
            hi_bow[l.set] = std::max(hi_bow[l.set], l.bow);
            mean_bow[c] += l.bow / kShots;
            CHECK(std::cos(l.start) > 0.45f && l.bow > 0.2f && l.bow < 1.8f && l.turns > 0.2f && l.turns < 1.35f &&
                  l.ripple >= 0.002f && l.ripple <= 0.022f && l.splat >= 0.45f && l.splat <= 0.75f && l.seed != 0,
                  "%s: a look in bounds", k.name);
            was = l;
        }
        for (int s = 0; s < kWebSets; s++) share[c][s] = static_cast<float>(count[s]) / kShots;
        for (int s = 0; s < kWebSets; s++) {
            CHECK(count[s] > kShots / 40, "%s: every set comes (%s %d of %d)", k.name, kSetName[s], count[s], kShots);
            CHECK(count[s] < 20 || hi_bow[s] - lo_bow[s] > 0.15f, "%s: the %s set varies in itself (bow %.2f..%.2f)", k.name,
                  kSetName[s], lo_bow[s], hi_bow[s]);
        }
        CHECK(identical == 0, "%s: two shots running alike: %d", k.name, identical);
        CHECK(same < kShots * 3 / 10, "%s: the same set twice running %d of %d", k.name, same, kShots);
        std::printf("web_look_test: %-32s twirl %4.0f%%, straight %4.0f%%, wide %4.0f%%, whip %4.0f%%; the bow x%.2f on "
                    "average; the same set twice running %.0f%%\n",
                    k.name, 100 * share[c][0], 100 * share[c][1], 100 * share[c][2], 100 * share[c][3], mean_bow[c],
                    100.0f * same / kShots);
    }
    CHECK(share[0][kWebSetTwirl] + share[0][kWebSetWide] > 0.65f && share[0][kWebSetStraight] < 0.12f,
          "standing: the twirls, seldom the straight shot");
    CHECK(share[1][kWebSetStraight] > 0.55f && mean_bow[1] < 0.6f && mean_bow[0] > 0.9f,
          "fast and ahead: mostly tight and straight (bow x%.2f; standing x%.2f)", mean_bow[1], mean_bow[0]);
    CHECK(share[2][kWebSetWhip] > 0.35f && share[2][kWebSetStraight] < 0.1f, "fast and across: mostly the whip");
    CHECK(share[3][kWebSetWide] > 0.4f, "slow and steeply up: mostly the wide twirl");
}

// the shapes: out of the wrist along the line, smooth, each set its size
static void shapes() {
    const Vec3 hand{0.3f, 1.2f, -0.3f};
    float worst_wrist = 0, worst_turn = 0, wrist_065 = 0;
    float off[kWebSets] = {0, 0, 0, 0};
    int seen[kWebSets] = {0, 0, 0, 0};
    float differ_least = 1e9f;
    Vec3 was[kStrandSteps + 1];
    bool have_was = false;
    for (int shot = 0; shot < 400; shot++) {
        const WebLook l = web_look(static_cast<std::uint32_t>(shot) * 2u, static_cast<float>(shot % 25), 0.3f, 0.4f, -1);
        for (float len : {5.0f, 30.0f, 90.0f}) {
            for (float flown : {0.05f, 0.3f, 0.6f, 0.95f}) {
                const Vec3 way = unit(Vec3{0.2f, 0.5f, -1});
                WebStrand s;
                s.on = true;
                s.from = hand;
                s.to = hand + way * (len * flown);
                s.slack = 0.015f * len * flown * l.sag;
                web_fly(s, l, flown, len * flown, flown * web_flight(len), shot % 2 ? 1.0f : -1.0f);
                Vec3 p[kStrandSteps + 1];
                float at[kStrandSteps + 1];
                CHECK(strand_points(s, p, at), "a line");
                CHECK(quest::length(p[0] - s.from) < 1e-5f && quest::length(p[kStrandSteps] - s.to) < 1e-3f * len,
                      "it leaves the wrist and ends at its tip");
                // out of the wrist: its first fiftieth along the line to the tip, the twirl and its ripple (its sag, as
                // 0.6.5's, hangs from the hand as a line does; 0.6.5's twirl: a slant that swept round the wrist)
                int k = 1;
                while (k < kStrandSteps && at[k] < 0.02f * len * flown) k++;
                WebStrand twirl = s;
                twirl.slack = 0;
                Vec3 t[kStrandSteps + 1];
                float tat[kStrandSteps + 1];
                strand_points(twirl, t, tat);
                const float wrist = degrees(t[k] - t[0], s.to - s.from);
                worst_wrist = std::max(worst_wrist, wrist);
                worst_turn = std::max(worst_turn, sharpest(p, kStrandSteps + 1));
                Vec3 q[kStrandSteps + 1];
                points_065(twirl, q);
                wrist_065 = std::max(wrist_065, degrees(q[k] - q[0], s.to - s.from));
                if (len == 30.0f && flown == 0.3f) {
                    off[l.set] += off_chord(p, kStrandSteps + 1) / (len * flown);
                    seen[l.set]++;
                    if (have_was) {
                        float d = 0;
                        for (int i = 0; i <= kStrandSteps; i++) d = std::max(d, quest::length(p[i] - was[i]));
                        differ_least = std::min(differ_least, d / (len * flown));
                    }
                    for (int i = 0; i <= kStrandSteps; i++) was[i] = p[i];
                    have_was = true;
                }
            }
        }
    }
    for (int s = 0; s < kWebSets; s++) off[s] /= std::max(1, seen[s]);
    CHECK(worst_wrist < 4.0f && wrist_065 > 25.0f, "out of the wrist along the line: %.1f deg off it at most (0.6.5: %.1f)",
          worst_wrist, wrist_065);
    CHECK(worst_turn < 25.0f, "smooth: %.1f deg the sharpest turn", worst_turn);
    CHECK(off[kWebSetStraight] < 0.5f * off[kWebSetTwirl] && off[kWebSetTwirl] < off[kWebSetWide] &&
          off[kWebSetWhip] < off[kWebSetWide], "each set its size (off the line, of its length: straight %.3f, twirl %.3f, "
          "wide %.3f, whip %.3f)", off[1], off[0], off[2], off[3]);
    CHECK(differ_least > 0.005f, "no two shots running drawn alike (%.4f of the length apart at least)", differ_least);
    std::printf("web_look_test: out of the wrist %.1f deg off the line at most (0.6.5: %.1f); the sharpest turn %.1f deg; "
                "off the line (of its length) straight %.3f, twirl %.3f, wide %.3f, whip %.3f\n",
                worst_wrist, wrist_065, worst_turn, off[1], off[0], off[2], off[3]);
}

// a ripple's place along the line: where it strays most from 0.6.5's line with no ripple (0..1)
static float ripple_place(const WebStrand& s) {
    WebStrand flat = s;
    flat.ripple = 0;
    Vec3 p[kStrandSteps + 1], q[kStrandSteps + 1];
    float at[kStrandSteps + 1], aq[kStrandSteps + 1];
    strand_points(s, p, at);
    strand_points(flat, q, aq);
    float most = 0, where = -1;
    const float len = quest::length(s.to - s.from);
    for (int i = 0; i <= kStrandSteps; i++) {
        const float d = quest::length(p[i] - q[i]);
        if (d > most) most = d, where = at[i] / len;
    }
    return most > 1e-4f ? where : -1;
}

// a whole shot on a WebRope: flight, catch, the snap back, the splat, a let-go; both eyes; nothing allocated
static void shots() {
    const Vec3 hand{0.3f, 1.2f, -0.3f};
    const double dt = 1.0 / 72.0;
    const float fov[2][4] = {{-0.94f, 0.70f, 0.80f, -0.90f}, {-0.70f, 0.94f, 0.80f, -0.90f}};
    quest::Pose eye[2];
    eye[0].position = Vec3{-0.032f, 1.6f, 0};
    eye[1].position = Vec3{0.032f, 1.6f, 0};
    int splats = 0, full = 0;
    float jump_most = 0;
    for (int shot = 0; shot < 40; shot++) {
        WebRope r;
        double now = 100 + shot;
        r.shoot(hand, Vec3{0.1f * (shot % 3 - 1), 0.5f, -1}, 1, now, shot % 2 ? 1.0f : -1.0f);
        r.look = web_look(static_cast<std::uint32_t>(shot) + 5u, static_cast<float>(shot % 20), 0.5f, 0.4f, -1);
        RayAnswer wall;
        wall.hit = true, wall.dist = 20.0f + static_cast<float>(shot % 4) * 20.0f, wall.seen = 12;
        r.answer(wall);
        WebStrand last;
        for (int i = 0; i < 200 && r.state == RopeState::kFlying; i++) {
            now += dt;
            r.step(hand, now);
            const WebStrand st = r.strand(hand, now);
            if (r.state == RopeState::kFlying) {
                CHECK(st.splat == 0, "flying: no splat");
                last = st;
            }
        }
        CHECK(r.holding() && r.surface, "shot %d holds on the wall", shot);
        const double held = r.held_at;
        // the catch: no jump (the last flying frame, carried on to its end, against the first held one)
        {
            WebStrand before = r.strand(hand, held - 1e-4);  // (as it was in flight, a moment before)
            (void)before;
            const WebStrand a = r.strand(hand, held);
            Vec3 p[kStrandSteps + 1], q[kStrandSteps + 1];
            float at[kStrandSteps + 1];
            WebStrand fly = a;
            fly.ripple = 0;
            fly.splat = 0;
            strand_points(a, p, at);
            strand_points(fly, q, at);
            float jump = 0;
            for (int i = 0; i <= kStrandSteps; i++) jump = std::max(jump, quest::length(p[i] - q[i]));
            jump_most = std::max(jump_most, jump / r.span_at_catch);
            CHECK(a.splat >= 0 && a.splat < 0.05f, "the splat starts small: %.3f", a.splat);
        }
        // the snap back: a ripple from where it sticks, running to the hand, gone by kCatchRecoil; the splat grows in
        float place_was = 2;
        bool runs_back = true;
        for (float t : {0.04f, 0.09f, 0.14f, 0.19f}) {
            const float place = ripple_place(r.strand(hand, held + t));
            runs_back = runs_back && place >= 0 && place < place_was;
            place_was = place;
        }
        CHECK(runs_back, "shot %d: the catch's ripple runs back toward the hand", shot);
        const WebStrand grown = r.strand(hand, held + kSplatGrow + 0.01);
        CHECK(std::fabs(grown.splat - web_splat_size(r.look, r.span_at_catch)) < 1e-4f && grown.splat > 0.4f,
              "the splat grown: %.2f m", grown.splat);
        r.swing();
        const WebStrand taut = r.strand(hand, held + kCatchSeconds + 0.01);
        Vec3 p[kStrandSteps + 1];
        float at[kStrandSteps + 1];
        strand_points(taut, p, at);
        CHECK(taut.ripple == 0 && taut.bow == 0 && off_chord(p, kStrandSteps + 1) < 1e-4f * r.span_at_catch,
              "then the plain taut line");
        // both eyes: every corner ahead and finite, the line's middle where that eye sees the same room points
        for (int e = 0; e < 2; e++) {
            StrandVertex v[kStrandVertices];
            for (double t : {held + 0.02, held + 0.3}) {
                const WebStrand st = r.strand(hand, t);
                const int n = build_strand(st, eye[e], fov[e], 1760, v);
                CHECK(n > kStrandLine && n <= kStrandVertices, "eye %d: the line and its splat, %d corners", e, n);
                full += n == kStrandVertices ? 1 : 0;
                splats += n > kStrandLine ? 1 : 0;
                for (int i = 0; i < n; i++) {
                    CHECK(std::isfinite(v[i].clip[0] + v[i].clip[1] + v[i].clip[3]) && v[i].clip[3] > 0, "a corner behind");
                }
                Vec3 q[kStrandSteps + 1];
                strand_points(st, q, at);
                const quest::Quat inv = quest::conjugate(eye[e].orientation);
                const float tl = std::tan(fov[e][0]), tr = std::tan(fov[e][1]), tu = std::tan(fov[e][2]), td = std::tan(fov[e][3]);
                float most = 0;
                for (int i = 0; i <= kStrandSteps; i++) {
                    const Vec3 c = quest::rotate(inv, q[i] - eye[e].position);
                    const float want[2] = {(2 * c.x / -c.z - (tr + tl)) / (tr - tl), (2 * c.y / -c.z - (tu + td)) / (tu - td)};
                    for (int k = 0; k < 2; k++) {
                        const float got = (v[2 * i].clip[k] + v[2 * i + 1].clip[k]) / (v[2 * i].clip[3] + v[2 * i + 1].clip[3]);
                        most = std::max(most, std::fabs(got - want[k]));
                    }
                }
                CHECK(most < 2e-3f, "eye %d: the line is the room's (%.4f off)", e, most);
                // the pieces joined by corners repeated: nothing drawn between them
                CHECK(v[kStrandLine].clip[0] == v[kStrandLine - 1].clip[0] && v[kStrandLine + 1].clip[0] == v[kStrandLine + 2].clip[0] &&
                      v[kStrandLine + 1].clip[1] == v[kStrandLine + 2].clip[1], "the splat joined on by repeated corners");
            }
        }
        // the splat off the wall, toward the hand, round the end
        {
            Vec3 spoke[kSplatSpokes][2], ring[2 * kSplatSpokes + 1];
            const WebStrand st = r.strand(hand, held + 0.3);
            const int k = splat_points(st, spoke, ring);
            const Vec3 way = unit(st.to - st.from);
            bool off_wall = k >= 5 && k <= kSplatSpokes;
            for (int i = 0; i < k; i++) {
                off_wall = off_wall && dot(spoke[i][1] - st.to, way) < -0.04f && quest::length(spoke[i][1] - st.to) < st.splat;
            }
            CHECK(off_wall, "shot %d: %d threads round the end, in front of the wall", shot, k);
        }
        // let go: where it sticks holds, its splat too, fading with it
        r.let_go(held + 1, &hand);
        const WebStrand gone = r.strand(hand, held + 1.2);
        CHECK(gone.splat > 0.4f && gone.alpha < 1 && quest::length(gone.to - r.end()) < 1e-4f, "let go: the splat stays, fading");
    }
    CHECK(jump_most < 0.02f, "the catch: %.4f of the length the most a point moves at once", jump_most);
    CHECK(splats > 0 && full > 0, "splats drawn %d, %d with every corner kStrandVertices has", splats, full);
    // a web held in the air (Anywhere) and a miss: no splat
    {
        WebRope a;
        double now = 500;
        a.shoot(hand, Vec3{0, 0.6f, -1}, 0, now, 1);
        a.look = web_look(9, 10, 0.5f, 0.5f, -1);
        RayAnswer sky;
        sky.seen = 12;
        a.answer(sky);
        for (int i = 0; i < 100 && a.state == RopeState::kFlying; i++) a.step(hand, now += dt);
        CHECK(a.holding() && !a.surface && a.strand(hand, now + 0.5).splat == 0, "held in the air: no splat");
        WebRope m;
        m.shoot(hand, Vec3{0, 0.6f, -1}, 1, now += 1, 1);
        m.look = a.look;
        m.answer(sky);
        for (int i = 0; i < 100 && m.state == RopeState::kFlying; i++) m.step(hand, now += dt);
        CHECK(m.missed && m.strand(hand, now + 0.2).splat == 0, "a miss: no splat");
    }
    // nothing allocated: 2000 frames of two webs in both eyes, and a new look each 50
    {
        WebRope r[2];
        double now = 1000;
        RayAnswer wall;
        wall.hit = true, wall.dist = 45, wall.seen = 12;
        StrandVertex v[kStrandVertices];
        int corners = 0;
        const long before = g_news;
        for (int f = 0; f < 2000; f++) {
            now += dt;
            for (int h = 0; h < 2; h++) {
                if (f % 50 == h * 10) {
                    r[h].shoot(hand, Vec3{h ? 0.3f : -0.3f, 0.5f, -1}, 1, now, h ? 1.0f : -1.0f);
                    r[h].look = web_look(static_cast<std::uint32_t>(f) * 2u + static_cast<std::uint32_t>(h), 12, 0.4f, 0.4f,
                                         r[h].look.set);
                    r[h].answer(wall);
                }
                r[h].step(hand, now);
                const WebStrand st = r[h].strand(hand, now);
                for (int e = 0; e < 2; e++) corners += build_strand(st, eye[e], fov[e], 1760, v);
            }
        }
        CHECK(g_news == before && corners > 0, "a frame allocates nothing: %ld allocations in 2000 frames (%d corners)",
              g_news - before, corners);
    }
    std::printf("web_look_test: the catch moves a point %.4f of the length at most; splats drawn in %d eye pictures\n",
                jump_most, splats);
}

int main() {
    looks();
    shapes();
    shots();
    std::printf("web_look_test: %s\n", g_bad == 0 ? "all cases hold" : "FAILED");
    return g_bad != 0;
}
