// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.3: web_strand.h (the strand in both eyes, the pull) and sound_feel.h (a blow told from music), on the PC.
#include <cstdio>
#include <vector>

#include "audio/sound_feel.h"
#include "vr/web_strand.h"
#include "vr/web_swing.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// where a point of the room is in an eye's clip space, the plain way
static void plain(const Vec3& p, const quest::Pose& eye, const float f[4], float out[2]) {
    const Vec3 c = quest::rotate(quest::conjugate(eye.orientation), p - eye.position);
    const float tl = std::tan(f[0]), tr = std::tan(f[1]), tu = std::tan(f[2]), td = std::tan(f[3]);
    out[0] = (2 * c.x / -c.z - (tr + tl)) / (tr - tl);
    out[1] = (2 * c.y / -c.z - (tu + td)) / (tu - td);
}

// 0.6.4 Physics swinging: the web itself (web_swing.h)
static void ropes() {
    const Vec3 hand{0.3f, 1.2f, -0.3f};
    const double dt = 1.0 / 72.0;
    const auto fly = [&](WebRope& r, double& now, const RayAnswer* a, int answer_frame) {
        RopeEvents got;
        for (int i = 0; i < 72; i++, now += dt) {
            if (a != nullptr && i == answer_frame) r.answer(*a);
            const RopeEvents ev = r.step(hand, now);
            got.caught |= ev.caught;
            got.missed |= ev.missed;
            if (got.caught || got.missed) break;
        }
        return got;
    };
    const Vec3 up_ahead = Vec3{0.1f, 0.8f, -1.0f};
    // a wall 20 m along: it catches there, no sooner than it flies there, and the strand ends on it
    RayAnswer wall;
    wall.hit = true, wall.dist = 20, wall.seen = 12;
    double now = 5;
    WebRope r;
    r.shoot(hand, up_ahead, 0, now);
    CHECK(r.live() && !r.holding(), "a shot web is out, and holds nothing yet");
    const double shot = now;
    RopeEvents ev = fly(r, now, &wall, 3);
    CHECK(ev.caught && r.holding() && r.surface, "a wall 20 m along: caught");
    CHECK(now - shot > 20.0 / kWebSpeed - 0.02 && now - shot < 20.0 / kWebSpeed + 0.04, "it flies there at its speed: %.3f s", now - shot);
    CHECK(std::fabs(quest::length(r.end() - hand) - 20) < 0.01f, "its end on the wall");
    WebStrand s = r.strand(hand, now);
    CHECK(s.on && quest::length(s.to - r.end()) < 1e-4f && quest::length(s.from - hand) < 1e-4f && s.alpha == 1, "the strand from the wrist to its end");
    // held, it never shortens: the hand nearer leaves it slack, further pays it out
    const float at_catch = r.length;
    r.step(hand + up_ahead * 0.5f, now += dt);
    CHECK(r.length >= at_catch - 1e-4f, "a held web is not taken in by the hand coming nearer");
    CHECK(r.strand(hand + up_ahead * 0.5f, now).slack > 0.3f, "... it hangs slack: %.2f", r.strand(hand + up_ahead * 0.5f, now).slack);
    // the room moves past it: its end stays where the world has it
    const Vec3 moved{-3, 0.5f, 4};
    r.place(r.origin + moved, r.dir * r.target);
    CHECK(std::fabs(quest::length(r.end() - (hand + up_ahead * (20 / quest::length(up_ahead)) + moved))) < 0.01f, "carried with the world");
    r.swing();
    r.step(hand, now += dt);
    CHECK(r.state == RopeState::kSwinging && r.strand(hand, now).slack == 0, "swinging: taut");
    r.let_go(now);
    CHECK(!r.live() && r.strand(hand, now + 0.1).on, "let go: it drops away");
    for (int i = 0; i < 40; i++) r.step(hand, now += dt);
    CHECK(r.state == RopeState::kNone && !r.strand(hand, now).on, "... and is gone");

    // nothing met: Anywhere holds in the air at its reach, steep enough to hang from; Buildings only falls away
    RayAnswer sky;
    sky.seen = 12;
    for (int attach = 0; attach < 2; attach++) {
        for (int told = 0; told < 2; told++) {  // (the depth's word, or none ever)
            WebRope a;
            now += 1;
            a.shoot(hand, Vec3{0, 0.02f, -1}, attach, now);
            const RopeEvents e = fly(a, now, told ? &sky : nullptr, 2);
            if (attach == 0) {
                CHECK(e.caught && !a.surface && std::fabs(a.target - kAirReach) < 1e-3f && a.dir.y >= kAirLeastUp - 1e-3f,
                      "anywhere: holds in the air (told %d, up %.2f)", told, a.dir.y);
            } else {
                CHECK(e.missed && !e.caught && !a.holding(), "buildings only: falls away (told %d)", told);
                a.swing();
                CHECK(a.state != RopeState::kSwinging, "a web that fell away cannot be swung on");
            }
        }
    }
    // buildings only with a building in the way: held; a hit nearer than the hand's own wall: not
    WebRope b;
    b.shoot(hand, up_ahead, 1, now += 1);
    CHECK(fly(b, now, &wall, 2).caught && b.surface, "buildings only: a building holds it");
    RayAnswer close = wall;
    close.dist = 0.6f;
    b.shoot(hand, up_ahead, 1, now += 1);
    CHECK(fly(b, now, &close, 2).missed, "the wall at his hand is no hold");

    // both hands at once, each its own web; both eyes see each from its wrist (the strand is the room's: build_strand)
    const float fov[2][4] = {{-0.94f, 0.70f, 0.80f, -0.90f}, {-0.70f, 0.94f, 0.80f, -0.90f}};
    const Vec3 hands[2] = {{-0.3f, 1.2f, -0.35f}, {0.3f, 1.25f, -0.35f}};
    WebRope two[2];
    now += 1;
    for (int h = 0; h < 2; h++) two[h].shoot(hands[h], Vec3{h == 0 ? -0.2f : 0.2f, 0.6f, -1}, 0, now);
    for (int i = 0; i < 40; i++) {
        now += dt;
        for (int h = 0; h < 2; h++) {
            if (i == 3) two[h].answer(wall);
            two[h].step(hands[h], now);
            const WebStrand st = two[h].strand(hands[h], now);
            if (i < 1) continue;
            CHECK(st.on, "hand %d frame %d: a strand", h, i);
            for (int e = 0; e < 2; e++) {
                quest::Pose eye;
                eye.position = Vec3{e == 0 ? -0.032f : 0.032f, 1.6f, 0};
                StrandVertex v[kStrandVertices];
                const int n = build_strand(st, eye, fov[e], 1760, v);
                CHECK(n == kStrandLine, "hand %d eye %d frame %d: %d corners", h, e, i, n);  // (0.6.8: the line's)
                float want[2];
                plain(hands[h], eye, fov[e], want);
                for (int k = 0; k < 2; k++) {
                    const float at = (v[0].clip[k] + v[1].clip[k]) / (v[0].clip[3] + v[1].clip[3]);
                    CHECK(std::fabs(at - want[k]) < 3e-3f, "hand %d eye %d frame %d: leaves the wrist at %.4f, should be %.4f", h, e, i, at, want[k]);
                }
            }
        }
    }
    CHECK(two[0].holding() && two[1].holding(), "both webs hold");

    // what the game's swing may hang from: above him, near enough
    const float me[3] = {1000, 2000, 3000};
    const float above[3] = {1000, 4000, 5000}, below[3] = {1000, 4000, 2500}, far_off[3] = {1000, 14000, 5000}, bad[3] = {NAN, 0, 0};
    CHECK(anchor_for_game(above, me, 2, 1, 100), "20 m ahead and 20 m up: yes");
    CHECK(!anchor_for_game(below, me, 2, 1, 100), "below him: no");
    CHECK(!anchor_for_game(far_off, me, 2, 1, 100), "120 m away: no (0.6.8: the reach 100 m; 0.6.7 had 70 m: 55)");
    CHECK(!anchor_for_game(bad, me, 2, 1, 100), "not a number: no");

    // swinging: a rope loose by a metre hangs, a jerk quivers in it and dies away, standing keeps the web
    {
        WebRope s;
        double t = 900;
        s.shoot(hand, up_ahead, 0, t);
        RayAnswer near_wall;
        near_wall.seen = 12, near_wall.hit = true, near_wall.dist = 20;
        fly(s, t, &near_wall, 2);
        s.swing();
        CHECK(s.state == RopeState::kSwinging && s.strand(hand, t).slack == 0, "taut: straight");
        s.loose = 1;
        CHECK(s.strand(hand, t).slack > 1.5f, "a metre loose: it hangs, %.2f", s.strand(hand, t).slack);
        s.loose = 0;
        s.tug_at = t, s.tug = 1;
        float most = 0;
        for (int k = 0; k < 20; k++) most = std::max(most, std::fabs(s.strand(hand, t + 0.01 * k).slack));
        CHECK(most > 0.02f && most < 0.06f && std::fabs(s.strand(hand, t + 0.7).slack) < 1e-6f, "a jerk quivers, %.3f, and is still", most);
        s.stand();
        CHECK(s.state == RopeState::kHeld && s.live(), "on his feet the web still holds");
    }
}

// 0.6.5: webs on the buildings (the world's rays first, the aim's help round them), a miss that falls away into the
// distance and fades, the game's twirl on the way out and then the taut line, a let-go that falls from the hand
static float off_line(const WebStrand& st, const Vec3& from, const Vec3& to) {
    // how far the drawn strand's middle is from the straight line between its ends (both eyes the same: one eye here)
    quest::Pose eye;
    eye.position = Vec3{0, 1.6f, 0};
    const float fov[4] = {-1.2f, 1.2f, 1.2f, -1.2f};
    StrandVertex v[kStrandVertices];
    const int n = build_strand(st, eye, fov, 1760, v);
    if (n != kStrandLine) return -1;  // (0.6.8: the line alone, no splat)
    (void)from, (void)to;
    float most = 0;
    for (int i = 2; i < n - 2; i += 2) {  // (clip space: the middle of the two corners; straight means on the line)
        const float x = (v[i].clip[0] + v[i + 1].clip[0]) / (v[i].clip[3] + v[i + 1].clip[3]);
        const float y = (v[i].clip[1] + v[i + 1].clip[1]) / (v[i].clip[3] + v[i + 1].clip[3]);
        const float x0 = (v[0].clip[0] + v[1].clip[0]) / (v[0].clip[3] + v[1].clip[3]);
        const float y0 = (v[0].clip[1] + v[1].clip[1]) / (v[0].clip[3] + v[1].clip[3]);
        const float x1 = (v[n - 2].clip[0] + v[n - 1].clip[0]) / (v[n - 2].clip[3] + v[n - 1].clip[3]);
        const float y1 = (v[n - 2].clip[1] + v[n - 1].clip[1]) / (v[n - 2].clip[3] + v[n - 1].clip[3]);
        const float dx = x1 - x0, dy = y1 - y0, l = std::hypot(dx, dy);
        if (l < 1e-6f) continue;
        most = std::max(most, std::fabs((x - x0) * dy - (y - y0) * dx) / l);
    }
    return most;
}

// 0.6.9 (inputs N; the owner: "when a web looks like its hitting a wall, it doesnt attach ... if it hits the wall, ATTACH it"):
// the attach follows the drawn web. A WebRope shot along a line with a wall on it that the game's collision lacks (a far
// building not loaded: the world's rays say nothing, first) and the picture shows: it holds on the wall where its tip meets it,
// and no frame draws its tip past the wall. The world's own hit with the picture silent holds as the tip arrives, not later.
// The aim's help waits for the line's own word a moment. Anywhere: the air hold as before (never drawn past its 30 m).
static void webs_069() {
    const double dt = 1.0 / 72.0;
    const Vec3 hand{0.3f, 1.2f, -0.3f};
    const Vec3 way = Vec3{0.2f, 0.5f, -1.0f};
    struct Case {
        const char* what;
        int attach;
        float wall;          // metres along the line (0: none)
        int world_at;        // the frame the world's rays answer (-1 never)
        Heard world;
        float world_dist;
        int world_ring;
        int depth_at;        // the frame the picture answers (-1 never)
        Heard depth;
        float depth_dist;
        float want_hold;     // metres along the line it must hold at (0: falls away; -1 the air)
    };
    const Case cases[] = {
        {"a far wall the game's collision lacks, seen in the picture a frame after the world's nothing", 1, 60, 1, Heard::kNothing, 0, -1, 3,
         Heard::kHit, 60, 60},
        {"the same wall, the picture's word long after (frame 12)", 1, 60, 1, Heard::kNothing, 0, -1, 12, Heard::kHit, 60, 60},
        {"a near wall the picture sees, the world's hit beyond it", 1, 18, 1, Heard::kHit, 45, -1, 2, Heard::kHit, 18, 18},
        {"the world's own hit, the picture never speaks (the line out of view)", 1, 25, 1, Heard::kHit, 25, -1, -1, Heard::kWaiting, 0, 25},
        {"nothing anywhere (both say so)", 1, 0, 1, Heard::kNothing, 0, -1, 2, Heard::kNothing, 0, 0},
        {"nothing, the picture never speaks: falls away at the reach", 1, 0, 1, Heard::kNothing, 0, -1, -1, Heard::kWaiting, 0, 0},
        {"Anywhere, nothing, the picture never speaks: the air at 30 m", 0, 0, 1, Heard::kNothing, 0, -1, -1, Heard::kWaiting, 0, -1},
        {"the world unable, the picture's wall", 1, 33, 1, Heard::kCannot, 0, -1, 2, Heard::kHit, 33, 33},
    };
    for (const Case& c : cases) {
        WebRope r;
        r.shoot(hand, way, c.attach, 10.0);
        ShotHeard heard;
        float drawn_most = 0;
        bool caught = false, missed = false;
        for (int f = 1; f < 120; f++) {
            const double now = 10.0 + f * dt;
            if (f == c.world_at) {
                heard.world = c.world;
                if (c.world == Heard::kHit) heard.w.hit = true, heard.w.dist = c.world_dist, heard.w.ring = c.world_ring,
                                            heard.w.way = r.dir * c.world_dist;
            }
            if (f == c.depth_at) {
                heard.depth = c.depth;
                if (c.depth == Heard::kHit) heard.d.hit = true, heard.d.dist = c.depth_dist;
            }
            RayAnswer out;
            const float nothing_by = c.attach == 1 ? kWebReach : kAirReach - 0.5f;
            if (r.state == RopeState::kFlying && !r.decided && shot_decided(heard, out, r.flown(now), nothing_by)) r.answer(out);
            const RopeEvents ev = r.step(hand, now);
            caught = caught || ev.caught;
            missed = missed || ev.missed;
            if (r.state == RopeState::kFlying || r.holding()) {
                const WebStrand st = r.strand(hand, now);
                if (st.on) drawn_most = std::max(drawn_most, quest::length(st.to - r.origin));
            }
        }
        const bool want_held = c.want_hold != 0;
        bool ok = caught == want_held && missed == (c.want_hold == 0);
        if (c.want_hold > 0) ok = ok && r.surface && std::fabs(r.target - c.want_hold) < 0.01f;
        if (c.want_hold < 0) ok = ok && !r.surface && std::fabs(r.target - kAirReach) < 0.01f;
        // never drawn past the wall it holds on (nor past the air's 30 m)
        if (c.wall > 0 && want_held) ok = ok && drawn_most <= c.wall + 0.05f;
        if (c.want_hold < 0) ok = ok && drawn_most <= kAirReach + 0.05f;
        CHECK(ok, "0.6.9 N: %s: caught %d missed %d, held at %.1f m (surface %d), drawn to %.1f m at most", c.what, caught, missed,
              r.target, r.surface, drawn_most);
        std::printf("%s 0.6.9 N: %s: %s at %.1f m, drawn to %.1f m at most\n", ok ? "ok  " : "FAIL", c.what,
                    caught ? "held" : "fell away", r.target, drawn_most);
    }
    // the aim's help (a ring's building above) waits for the line's own word a moment; the line's wall wins
    {
        ShotHeard s;
        RayAnswer out;
        s.world = Heard::kHit, s.w.hit = true, s.w.dist = 40, s.w.ring = 1;
        CHECK(!shot_decided(s, out, 4.0f, kWebReach), "0.6.9 N: the aim's help waits for the picture (tip at 4 m)");
        CHECK(shot_decided(s, out, kHelpFlown, kWebReach) && out.ring == 1, "0.6.9 N: ... taken once the tip has flown 10 m");
        s.depth = Heard::kHit, s.d.hit = true, s.d.dist = 22;
        CHECK(shot_decided(s, out, 4.0f, kWebReach) && out.dist == 22 && out.ring < 0,
              "0.6.9 N: the picture's wall on the line itself: that, not the help's building");
        s.depth = Heard::kNothing, s.d.hit = false;
        CHECK(shot_decided(s, out, 4.0f, kWebReach) && out.ring == 1, "0.6.9 N: the line clear in the picture: the help's building");
    }
}

static void webs_065() {
    const Vec3 hand{0.3f, 1.2f, -0.3f};
    const double dt = 1.0 / 72.0;
    const Vec3 up_ahead = Vec3{0.1f, 0.8f, -1.0f};
    // what decides a shot: the world's hit at once; the picture's hit waits for the world, and is taken where the world
    // met nothing; the world's nothing decides at once; the world unable: the picture alone
    {
        ShotHeard s;
        RayAnswer out;
        CHECK(!shot_decided(s, out), "nothing heard: not decided");
        s.depth = Heard::kHit, s.d.hit = true, s.d.dist = 12;
        CHECK(!shot_decided(s, out), "the picture's hit waits for the world's rays");
        s.world = Heard::kNothing;
        CHECK(shot_decided(s, out) && out.hit && out.dist == 12, "the world met nothing: the picture's hit (something drawn)");
        // 0.6.9 (inputs N): the nearer of the two on the shot's own line: the picture's wall at 12 m before the world's 30
        s.world = Heard::kHit, s.w.hit = true, s.w.dist = 30;
        CHECK(shot_decided(s, out) && out.hit && out.dist == 12, "0.6.9: the picture's wall nearer than the world's: the nearer");
        s.d.dist = 40;
        CHECK(shot_decided(s, out) && out.hit && out.dist == 30, "0.6.9: the world's hit nearer: the world's");
        ShotHeard n;
        n.world = Heard::kNothing;
        CHECK(!shot_decided(n, out), "0.6.9: the world met nothing, the picture not yet spoken: wait for the picture");
        CHECK(shot_decided(n, out, kWebReach, kWebReach) && !out.hit, "0.6.9: ... nothing once the tip flew the reach");
        ShotHeard c;
        c.world = Heard::kCannot;
        CHECK(!shot_decided(c, out), "the world unable: wait for the picture");
        c.depth = Heard::kNothing;
        CHECK(shot_decided(c, out) && !out.hit, "the world unable, the picture saw nothing: nothing");
        c.depth = Heard::kHit, c.d.hit = true, c.d.dist = 7;
        CHECK(shot_decided(c, out) && out.hit && out.dist == 7, "the world unable: the picture's hit");
    }
    // the aim's help: rings round the shot at their angles, the first straight over it; the pick
    {
        const Vec3 up{0, 0, 1};  // (the game's world: z up)
        const Vec3 d0{0.3f, 1.0f, 0.6f};
        const Vec3 dir = d0 * (1.0f / quest::length(d0));
        for (int ring = 0; ring < kAssistRings; ring++) {
            for (int k = 0; k < kAssistRays[ring]; k++) {
                const Vec3 w = assist_way(dir, up, ring, k);
                const float c = w.x * dir.x + w.y * dir.y + w.z * dir.z;
                CHECK(std::fabs(std::acos(std::clamp(c, -1.0f, 1.0f)) * 57.2958f - kAssistDegrees[ring]) < 0.05f,
                      "ring %d ray %d: %.2f deg off the shot", ring, k, std::acos(c) * 57.2958f);
                CHECK(std::fabs(quest::length(w) - 1) < 1e-4f, "unit");
            }
        }
        const Vec3 first = assist_way(dir, up, 0, 0);
        CHECK(first.z > dir.z, "the first of a ring is over the shot");
        const Vec3 straight_up = assist_way(Vec3{0, 0, 1}, up, 2, 3);  // (0.6.8: the 13 degree ring is the third)
        CHECK(std::isfinite(straight_up.x + straight_up.y + straight_up.z) && std::fabs(straight_up.z - std::cos(13 * 0.0174533f)) < 1e-3f,
              "a shot straight up still has its ring");
        AssistHit hits[6];
        hits[0] = AssistHit{0, Vec3{10, 20, 1}};     // ring 0, under him (1 m over the hand): no swing from it
        hits[1] = AssistHit{1, Vec3{10, 20, 9}};     // ring 1, high
        hits[2] = AssistHit{0, Vec3{12, 20, 5}};     // ring 0, 5 m over: the nearest ring's
        hits[3] = AssistHit{0, Vec3{12, 20, 4}};     // ring 0, lower
        CHECK(assist_pick(hits, 4, up) == 2, "the nearest ring, its highest: %d", assist_pick(hits, 4, up));
        hits[4] = AssistHit{-1, Vec3{0, 30, -6}};    // the shot's own line: down at the street, still the one aimed at
        CHECK(assist_pick(hits, 5, up) == 4, "the shot's own line first, wherever it met");
        hits[5] = AssistHit{-1, Vec3{0, 1, 0}};      // its own line at the hand's own wall: not that one
        CHECK(assist_pick(hits + 5, 1, up) == -1 && assist_pick(hits, 4, up) == 2, "the hand's own wall holds nothing");
        AssistHit far_off[1] = {AssistHit{0, Vec3{0, 140, 20}}};  // (0.6.8: the reach 100 m; 0.6.7's test had 70 m: 50)
        CHECK(assist_pick(far_off, 1, up) == -1, "past the reach: none");
    }
    // a hit off the shot's line (the aim's help): the web goes there, its own way
    {
        WebRope r;
        double now = 50;
        r.shoot(hand, Vec3{0, 0.5f, -1}, 1, now, 1);
        RayAnswer a;
        a.hit = true;
        a.way = Vec3{3, 14, -20};
        a.dist = quest::length(a.way);
        r.answer(a);
        RopeEvents ev;
        for (int i = 0; i < 72 && !ev.caught; i++) ev = r.step(hand, now += dt);
        CHECK(ev.caught && r.surface && quest::length(r.end() - (hand + a.way)) < 0.01f, "the help's hit holds it, where it is");
    }
    // the twirl: on its way the web bows out (outward: his right hand to the right), turning; it leaves the wrist exactly;
    // as it holds it straightens into the taut line within kTwirlSettle
    {
        RayAnswer wall;
        wall.hit = true, wall.dist = 30, wall.seen = 12;
        for (int side = -1; side <= 1; side += 2) {
            WebRope r;
            double now = 100;
            const Vec3 at = hand + Vec3{0.25f * side, 0, 0};
            r.shoot(at, Vec3{0, 0.45f, -1}, 1, now, static_cast<float>(side));
            r.answer(wall);
            float bowed = 0;
            float right = 0;
            int frames = 0;
            for (int i = 0; i < 72 && r.state == RopeState::kFlying; i++) {
                now += dt;
                r.step(at, now);
                if (r.state != RopeState::kFlying) break;
                const WebStrand st = r.strand(at, now);
                frames++;
                CHECK(st.on && quest::length(st.from - at) < 1e-5f, "flying: it leaves the wrist");
                CHECK(st.bow > 0.05f * quest::length(st.to - st.from), "flying: it bows out (%.2f of %.2f m)", st.bow,
                      quest::length(st.to - st.from));
                bowed = std::max(bowed, off_line(st, st.from, st.to));
                if (frames == 1) right = std::cos(st.bow_angle) * static_cast<float>(side);  // (then it turns)
            }
            CHECK(frames >= 10 && r.holding(), "it flies %d frames, then holds", frames);
            CHECK(bowed > 0.01f, "the twirl is drawn: %.3f off the straight line (clip space)", bowed);
            CHECK(right > 0.4f, "hand %d: it bows outward first (%.2f)", side, right);
            const double held = r.held_at;
            const WebStrand at_catch = r.strand(at, held);
            CHECK(at_catch.bow > 0, "at the catch the bow is still there: a smooth change");
            const WebStrand mid = r.strand(at, held + 0.5 * kTwirlSettle);
            CHECK(std::fabs(mid.bow) < at_catch.bow, "then it straightens");
            const WebStrand taut = r.strand(at, held + kTwirlSettle + 0.01);
            CHECK(taut.bow == 0 && off_line(taut, taut.from, taut.to) < 1e-3f, "and is the straight held line");
            CHECK(quest::length(taut.to - r.end()) < 1e-4f, "held at its end");
        }
    }
    // the miss: it flies its reach, then on into the distance, dropping; the wrist's end leaves him; it fades out
    {
        WebRope r;
        double now = 200;
        r.shoot(hand, Vec3{0, 0.3f, -1}, 1, now, 1);
        RayAnswer sky;
        sky.seen = 12;
        r.answer(sky);
        RopeEvents ev;
        for (int i = 0; i < 200 && !ev.missed; i++) ev = r.step(hand, now += dt);
        CHECK(ev.missed && r.state == RopeState::kFalling && r.missed, "buildings only, nothing met: it falls away");
        const double gone = now;
        CHECK(std::fabs(static_cast<float>(gone - r.shot_at) - web_flight(kWebReach)) < 0.03f, "after flying its reach");
        const WebStrand s0 = r.strand(hand, gone);
        const WebStrand s1 = r.strand(hand, gone + 0.3);
        const WebStrand s2 = r.strand(hand, gone + 0.6);
        const float out0 = -(s0.to - hand).z, out1 = -(s1.to - hand).z, out2 = -(s2.to - hand).z;
        CHECK(out1 > out0 + 3 && out2 > out1, "its tip flies on, further: %.1f %.1f %.1f m", out0, out1, out2);
        CHECK(s2.to.y < s1.to.y - 0.5f && s1.to.y < s0.to.y, "and falls");
        CHECK(quest::length(s0.from - hand) < 1e-4f && quest::length(s2.from - hand) > 10, "the end at the wrist leaves him");
        CHECK(s0.alpha > 0.99f && s1.alpha < s0.alpha && s2.alpha < s1.alpha && s2.alpha > 0.2f, "it fades: %.2f %.2f %.2f",
              s0.alpha, s1.alpha, s2.alpha);
        r.step(hand, gone + kWebMissSeconds + 0.01);
        CHECK(r.state == RopeState::kNone && !r.strand(hand, gone + kWebMissSeconds + 0.01).on, "and is gone");
        // let go on its way: the same, from where its tip was
        WebRope c;
        c.shoot(hand, Vec3{0, 0.3f, -1}, 0, now += 1, 1);
        c.step(hand, now += 0.1);
        c.let_go(now);
        const WebStrand cs = c.strand(hand, now + 0.3);
        CHECK(c.missed && -(cs.to - hand).z > 0.1f * kWebSpeed + 3, "cut on its way: it flies on and falls away");
    }
    // a held web let go: the end at his hand falls from where the hand let it go; where it sticks holds
    {
        WebRope r;
        double now = 300;
        r.shoot(hand, up_ahead, 1, now, 1);
        RayAnswer wall;
        wall.hit = true, wall.dist = 20, wall.seen = 12;
        r.answer(wall);
        for (int i = 0; i < 72 && !r.holding(); i++) r.step(hand, now += dt);
        CHECK(r.holding(), "held");
        const Vec3 end = r.end();
        r.let_go(now, &hand);
        const Vec3 away = hand + Vec3{2, 0, 0};  // (his hand goes on elsewhere)
        const WebStrand s = r.strand(away, now + 0.25);
        CHECK(quest::length(s.to - end) < 1e-4f, "where it sticks holds");
        CHECK(s.from.y < hand.y - 0.2f && std::fabs(s.from.x - hand.x) < 1e-4f, "the hand's end falls from where it let go");
        CHECK(s.alpha > 0 && s.alpha < 1, "fading");
    }
}

// 0.6.8 the web's reach (kWebReach 100 m, SpidyVR's web range; 0.6.7: 50) and the aim's help, on a street of buildings
// (boxes; the game's world: z up): the world's rays as swing_drive.cpp casts them (the shot's own line, then the rings:
// assist_way; the nearest hit of each, from a quarter metre out) and the pick (assist_pick).
struct Box {
    Vec3 lo, hi;
};
static bool ray_box(const Vec3& o, const Vec3& d, float reach, const Box& b, float& t_hit) {
    float t0 = 0, t1 = reach;
    const float oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z};
    const float lo[3] = {b.lo.x, b.lo.y, b.lo.z}, hi[3] = {b.hi.x, b.hi.y, b.hi.z};
    for (int i = 0; i < 3; i++) {
        if (std::fabs(dd[i]) < 1e-9f) {
            if (oo[i] < lo[i] || oo[i] > hi[i]) return false;
            continue;
        }
        float a = (lo[i] - oo[i]) / dd[i], c = (hi[i] - oo[i]) / dd[i];
        if (a > c) std::swap(a, c);
        t0 = std::max(t0, a), t1 = std::min(t1, c);
        if (t0 > t1) return false;
    }
    t_hit = t0;
    return true;
}
// A shot from `from` along `dir` (unit) with rays `reach` long: where it holds (`way` from `from`, the box `box`), or false.
static bool shoot_city(const std::vector<Box>& city, const Vec3& from, const Vec3& dir, float reach, Vec3& way, int& box) {
    const Vec3 up{0, 0, 1};
    AssistHit hits[kAssistMost];
    int which[kAssistMost];
    int n = 0;
    const auto cast = [&](int ring, const Vec3& w) {
        const Vec3 o = from + w * 0.25f;
        float best = 1e9f;
        int b = -1;
        for (int i = 0; i < static_cast<int>(city.size()); i++) {
            float t;
            if (ray_box(o, w, reach - 0.25f, city[i], t) && t < best) best = t, b = i;
        }
        if (b < 0 || n >= kAssistMost) return;
        hits[n] = AssistHit{ring, o + w * best - from};
        which[n++] = b;
    };
    cast(-1, dir);
    for (int ring = 0; ring < kAssistRings; ring++) {
        for (int k = 0; k < kAssistRays[ring]; k++) cast(ring, assist_way(dir, up, ring, k));
    }
    const int pick = assist_pick(hits, n, up);
    if (pick < 0) return false;
    way = hits[pick].way;
    box = which[pick];
    return true;
}
static float degrees_between(const Vec3& a, const Vec3& b) {
    const float c = (a.x * b.x + a.y * b.y + a.z * b.z) / std::max(1e-6f, quest::length(a) * quest::length(b));
    return std::acos(std::clamp(c, -1.0f, 1.0f)) * 57.29578f;
}
static void reach_068() {
    // how far and how fast: the first 40 m as 0.6.5 (each near web looks and holds as it did), a far one sooner
    CHECK(kWebReach >= 100.0f, "the reach: %.0f m", kWebReach);
    CHECK(std::fabs(web_flown(20.0f / kWebSpeed) - 20.0f) < 1e-3f && std::fabs(web_flight(20) - 20.0f / kWebSpeed) < 1e-5f,
          "a web 20 m out flies as 0.6.5's");
    CHECK(std::fabs(web_flown(web_flight(kWebFarFrom)) - kWebFarFrom) < 1e-3f, "unbroken at %.0f m", kWebFarFrom);
    float was = -1;
    bool rises = true;
    for (int i = 0; i <= 200; i++) {
        const float t = 0.005f * static_cast<float>(i);
        const float d = web_flown(t);
        rises = rises && d >= was && std::fabs(web_flight(d) - t) < 1e-4f;
        was = d;
    }
    CHECK(rises, "web_flown rises, web_flight its inverse");
    CHECK(web_flight(kWebReach) < 0.5f, "a web %.0f m out holds in %.3f s", kWebReach, web_flight(kWebReach));
    CHECK(web_flown(NAN) == 0 && web_flown(-1) == 0 && web_flight(NAN) == 0, "not finite: none");
    // a building 90 m along holds it (Buildings only), there, no sooner than it flies there
    {
        const Vec3 hand{0.3f, 1.2f, -0.3f};
        RayAnswer far_wall;
        far_wall.hit = true, far_wall.dist = 90, far_wall.seen = 12;
        WebRope r;
        double now = 400;
        r.shoot(hand, Vec3{0, 0.4f, -1}, 1, now, 1);
        r.answer(far_wall);
        RopeEvents ev;
        for (int i = 0; i < 100 && !ev.caught && !ev.missed; i++) ev = r.step(hand, now += 1.0 / 72.0);
        CHECK(ev.caught && r.surface && std::fabs(quest::length(r.end() - hand) - 90) < 0.01f, "a building 90 m off holds it");
        CHECK(std::fabs(static_cast<float>(r.held_at - r.shot_at) - web_flight(90)) < 0.02f, "... in %.3f s",
              static_cast<float>(r.held_at - r.shot_at));
        RayAnswer past = far_wall;
        past.dist = kWebReach + 5;
        r.shoot(hand, Vec3{0, 0.4f, -1}, 1, now += 1, 1);
        r.answer(past);
        ev = RopeEvents{};
        for (int i = 0; i < 100 && !ev.caught && !ev.missed; i++) ev = r.step(hand, now += 1.0 / 72.0);
        CHECK(ev.missed && !ev.caught, "past the reach: it falls away");
        // the game's swing takes such a far end as its pivot (game units, 100 a metre, z up)
        const float player[3] = {0, 0, 0};
        const float a90[3] = {0, 8500, 3000}, a120[3] = {0, 11500, 3000};
        CHECK(anchor_for_game(a90, player, 2, 1, 100) && !anchor_for_game(a120, player, 2, 1, 100),
              "the game's pivot: 90 m yes, 119 m no");
    }
    // an avenue (along +y, 30 m wide) between two rows of blocks 35 m deep, 40 m long, cross streets 20 m wide; he swings
    // 35 m up over its middle
    std::vector<Box> city;
    const float tall[2][4] = {{60, 85, 70, 95}, {75, 55, 90, 65}};
    for (int side = 0; side < 2; side++) {
        for (int k = 0; k < 4; k++) {
            const float y0 = 10 + 60.0f * k;
            city.push_back(side == 0 ? Box{Vec3{-50, y0, 0}, Vec3{-15, y0 + 40, tall[0][k]}}
                                     : Box{Vec3{15, y0, 0}, Vec3{50, y0 + 40, tall[1][k]}});
        }
    }
    const Vec3 from{0, 0, 35};
    // aimed at a facade 30..100 m off (nothing between: the avenue is open): held there, on it, exactly
    int aimed = 0, held = 0, held_50 = 0, exact = 0, exact_50 = 0, beyond_50 = 0;
    for (int side = 0; side < 2; side++) {
        for (int k = 0; k < 4; k++) {
            const Box& b = city[side * 4 + k];
            for (float y = b.lo.y + 2; y <= b.hi.y - 2; y += 6) {
                for (float z = 10; z <= b.hi.z - 3; z += 12) {
                    const Vec3 target{side == 0 ? -15.0f : 15.0f, y, z};
                    const float d = quest::length(target - from);
                    if (d < 30 || d > kWebReach - 1) continue;
                    aimed++;
                    beyond_50 += d > 50 ? 1 : 0;
                    const Vec3 dir = (target - from) * (1.0f / d);
                    Vec3 way;
                    int box = -1;
                    if (shoot_city(city, from, dir, kWebReach, way, box)) {
                        held++;
                        exact += box == side * 4 + k && quest::length(from + way - target) < 0.3f ? 1 : 0;
                    }
                    Vec3 way50;
                    int box50 = -1;
                    if (shoot_city(city, from, dir, 50, way50, box50)) {
                        held_50++;
                        exact_50 += box50 == side * 4 + k && quest::length(from + way50 - target) < 0.3f ? 1 : 0;
                    }
                }
            }
        }
    }
    CHECK(aimed > 60 && held == aimed && exact == aimed, "aimed at a facade 30..%.0f m off: %d shots, %d held, %d exactly "
          "where aimed", kWebReach, aimed, held, exact);
    CHECK(exact_50 + beyond_50 == aimed && beyond_50 > aimed / 3, "with 0.6.7's 50 m: %d of %d where aimed", exact_50, aimed);
    // aimed just over a roof's front edge (3 m over): where the shot's own line goes on to meet a building behind, there,
    // exactly; else (the sky past it) the help holds it on the aimed building nearly always, and never farther off the
    // aim than its widest ring
    int over = 0, over_held = 0, over_same = 0, over_line = 0, line_kept = 0;
    float worst = 0;
    for (int i = 0; i < 8; i++) {
        const Box& b = city[i];
        const float x = i < 4 ? -15.0f : 15.0f;
        for (float y = b.lo.y + 3; y <= b.hi.y - 3; y += 8) {
            const Vec3 target{x, y, b.hi.z + 3};
            const float d = quest::length(target - from);
            if (d > kWebReach - 5) continue;
            const Vec3 dir = (target - from) * (1.0f / d);
            int line_box = -1;
            float line_t = 1e9f;
            for (int j = 0; j < static_cast<int>(city.size()); j++) {
                float t;
                if (ray_box(from + dir * 0.25f, dir, kWebReach - 0.25f, city[j], t) && t < line_t) line_t = t, line_box = j;
            }
            Vec3 way;
            int box = -1;
            const bool got = shoot_city(city, from, dir, kWebReach, way, box);
            if (line_box >= 0) {  // (a taller building behind it, on the line)
                over_line++;
                line_kept += got && box == line_box && degrees_between(way, dir) < 0.01f ? 1 : 0;
                continue;
            }
            over++;
            if (!got) continue;
            over_held++;
            over_same += box == i ? 1 : 0;
            worst = std::max(worst, degrees_between(way, dir));
        }
    }
    CHECK(over > 8 && over_held == over && over_same * 10 >= over * 9 && worst <= kAssistDegrees[kAssistRings - 1] + 0.1f,
          "aimed over a roof: %d shots, %d held, %d on the aimed building, %.1f deg off the aim at most", over, over_held,
          over_same, worst);
    CHECK(line_kept == over_line, "aimed over a roof at a building behind it: %d of %d held on that one, on the line",
          line_kept, over_line);
    // open ground: one building 130 m ahead (past the reach), one off to the side; the sky holds nothing, nor the far one;
    // the side one only when aimed within the help's widest ring of it
    {
        std::vector<Box> open;
        open.push_back(Box{Vec3{-20, 130, 0}, Vec3{20, 160, 80}});   // ahead, 130 m
        open.push_back(Box{Vec3{40, 20, 0}, Vec3{70, 50, 60}});      // to the right, about 45 m
        const Vec3 at{0, 0, 30};
        Vec3 way;
        int box = -1;
        const Vec3 far_aim = Vec3{0, 130, 40} - at;
        CHECK(!shoot_city(open, at, far_aim * (1.0f / quest::length(far_aim)), kWebReach, way, box),
              "a building 130 m off: past the reach, none");
        const Vec3 sky = Vec3{-0.5f, 0.5f, 0.7f};
        CHECK(!shoot_city(open, at, sky * (1.0f / quest::length(sky)), kWebReach, way, box), "the sky: none");
        // aimed past the side building's edge (its corner farthest round to the right): by 5 degrees held, by 30 not
        const Vec3 corner = Vec3{70, 20, 50} - at;
        const Vec3 c = corner * (1.0f / quest::length(corner));
        for (float off : {5.0f, 30.0f}) {
            const float a = -off * 0.0174533f;  // turned left about up (away from it)
            const Vec3 dir{c.x * std::cos(a) - c.y * std::sin(a), c.x * std::sin(a) + c.y * std::cos(a), c.z};
            const bool got = shoot_city(open, at, dir, kWebReach, way, box);
            CHECK(off < 10 ? got && box == 1 : !got, "aimed %.0f deg past a building's edge: %s", off, got ? "held" : "none");
        }
    }
    std::printf("web_test 0.6.8: reach %.0f m (a %.0f m web holds in %.3f s); a facade 30..%.0f m off: %d of %d held "
                "(0.6.7's 50 m: %d held, %d where aimed: those past 50 m went to another building or none); over a roof: %d of %d held, %d on the aimed building, %.1f deg off at most (and %d on "
                "a building behind it, on the line)\n",
                kWebReach, kWebReach, web_flight(kWebReach), kWebReach, held, aimed, held_50, exact_50, over_held, over, over_same, worst,
                line_kept);
}

// 0.6.9 (fix15; logs_15: webs that hit buildings "weren't sticking"): a web held (not swung on yet) is let go as left far
// behind only once its rope is 15 m longer than at its catch (65 m at least). 0.6.8 kept 0.6.4's 65 m with a 100 m reach:
// every web that caught past 65 m was let go on the frame it caught. Here the rope as the frames have it: shot at a wall,
// caught, then the hand (him) carried on away from where it sticks.
static void left_behind_069() {
    int checked = 0;
    for (float wall : {20.0f, 50.0f, 66.0f, 80.0f, 99.0f}) {
        const Vec3 hand{0.3f, 1.2f, -0.3f};
        RayAnswer at;
        at.hit = true, at.dist = wall, at.seen = 12;
        WebRope r;
        double now = 700;
        r.shoot(hand, Vec3{0, 0.5f, -1}, 1, now, 1);
        r.answer(at);
        bool caught = false, cut_at_catch = false;
        for (int f = 0; f < 200 && !caught; f++) {
            now += 1.0 / 72;
            const RopeEvents ev = r.step(hand, now);
            if (ev.caught) {
                caught = true;
                cut_at_catch = web_left_behind(r.length, r.span_at_catch);
            }
        }
        CHECK(caught && r.state == RopeState::kHeld, "a wall %.0f m off: caught", wall);
        CHECK(!cut_at_catch, "a web caught %.0f m off is NOT let go as it catches (0.6.8 let every one past 65 m go)", wall);
        // he goes on away from it, the web held (its rope paid out): still held 10 m on, let go past 15 m (65 m at least)
        const Vec3 away = r.dir * -1.0f;
        float first_cut = -1;
        for (int k = 1; k <= 80 && first_cut < 0; k++) {
            r.step(hand + away * static_cast<float>(k), now += 1.0 / 72);
            if (web_left_behind(r.length, r.span_at_catch)) first_cut = static_cast<float>(k);
        }
        const float want = std::max(kLeftBehindLeast - r.span_at_catch, kLeftBehindPast);
        CHECK(first_cut > 0 && std::fabs(first_cut - want) <= 1.01f, "a web caught %.0f m off: let go %.0f m further on "
              "(should be %.1f)", wall, first_cut, want);
        checked++;
    }
    CHECK(web_left_behind(NAN, 10) && !web_left_behind(30, NAN) && web_left_behind(70, NAN), "not finite: safe");
    CHECK(!web_left_behind(64.9f, 10) && web_left_behind(65.1f, 10), "a near web: 0.6.4's 65 m, as ever");
    std::printf("web_test 0.6.9: webs held past 65 m stay held as they catch (%d walls 20..99 m), let go 15 m past the "
                "catch (65 m at least)\n", checked);
}

int main() {
    const float fov[2][4] = {{-0.94f, 0.70f, 0.80f, -0.90f}, {-0.70f, 0.94f, 0.80f, -0.90f}};
    quest::Pose eye[2];
    eye[0].position = Vec3{-0.032f, 1.6f, 0};
    eye[1].position = Vec3{0.032f, 1.6f, 0};
    WebStrand w;
    w.on = true;
    w.from = Vec3{0.25f, 1.2f, -0.35f};
    w.to = Vec3{6, 14, -30};
    StrandVertex v[2][kStrandVertices];
    for (int e = 0; e < 2; e++) {
        const int n = build_strand(w, eye[e], fov[e], 1760, v[e]);
        CHECK(n == kStrandLine, "eye %d: %d corners", e, n);  // (0.6.8: the line's; kStrandVertices has room for a splat)
        // both ends exactly where that eye sees the wrist and the anchor (the middle of the ribbon's two corners)
        const Vec3 ends[2] = {w.from, w.to};
        for (int k = 0; k < 2; k++) {
            const StrandVertex& a = v[e][k == 0 ? 0 : n - 2];
            const StrandVertex& b = v[e][k == 0 ? 1 : n - 1];
            float want[2];
            plain(ends[k], eye[e], fov[e], want);
            for (int i = 0; i < 2; i++) {
                const float at = (a.clip[i] + b.clip[i]) / (a.clip[3] + b.clip[3]);
                CHECK(std::fabs(at - want[i]) < 2e-3f, "eye %d end %d axis %d: %.4f, should be %.4f", e, k, i, at, want[i]);
            }
        }
        // never thinner than a pixel and a half, even 30 m off
        for (int i = 0; i < n; i += 2) {
            const float dx = v[e][i].clip[0] / v[e][i].clip[3] - v[e][i + 1].clip[0] / v[e][i + 1].clip[3];
            const float dy = v[e][i].clip[1] / v[e][i].clip[3] - v[e][i + 1].clip[1] / v[e][i + 1].clip[3];
            CHECK(std::hypot(dx * 840, dy * 880) > 1.2f, "eye %d: %.2f pixels wide at %d", e, std::hypot(dx * 840, dy * 880), i);
            CHECK(v[e][i].clip[3] > 0, "behind the eye");
        }
    }
    // the near end sits further apart in the two eyes than the far end: it has depth
    float nl[2], nr[2], fl[2], fr[2];
    plain(w.from, eye[0], fov[0], nl); plain(w.from, eye[1], fov[1], nr);
    plain(w.to, eye[0], fov[0], fl); plain(w.to, eye[1], fov[1], fr);
    const int last = kStrandLine - 1;
    const float near_gap = v[0][0].clip[0] / v[0][0].clip[3] - v[1][0].clip[0] / v[1][0].clip[3];
    const float far_gap = v[0][last].clip[0] / v[0][last].clip[3] - v[1][last].clip[0] / v[1][last].clip[3];
    CHECK(near_gap - far_gap > 0.05f, "no depth: %.3f near, %.3f far", near_gap, far_gap);
    // the hand behind the eye, the web going forward past it: no corner behind, nothing not finite
    w.from = Vec3{0.2f, 1.3f, 0.3f};
    int n = build_strand(w, eye[0], fov[0], 1760, v[0]);
    CHECK(n > 0, "a hand behind the eye: nothing drawn");
    for (int i = 0; i < n; i++) {
        for (float c : v[0][i].clip) CHECK(std::isfinite(c), "not finite");
        CHECK(v[0][i].clip[3] > 0, "a corner behind the eye");
    }
    w.to = Vec3{0, 2, 20};
    CHECK(build_strand(w, eye[0], fov[0], 1760, v[0]) == 0, "a web wholly behind is drawn");
    w.from = Vec3{0.25f, 1.2f, -0.35f}, w.to = Vec3{6, 14, -30}, w.out = 0.2f;
    n = build_strand(w, eye[0], fov[0], 1760, v[0]);
    CHECK(std::fabs(v[0][n - 1].along - 0.2f * quest::length(w.to - w.from)) < 0.05f, "a web a fifth out is %.2f m long", v[0][n - 1].along);

    // the pull: hanging still is light, the bottom of the arc strong, one tug as it goes taut
    WebTension t;
    int tugs = 0;
    for (int i = 0; i < 20; i++) tugs += t.step(1.0f, 2, 0) ? 1 : 0;
    const float still = t.amp;
    for (int i = 0; i < 20; i++) tugs += t.step(2.6f, 25, 0) ? 1 : 0;
    const float bottom = t.amp;
    CHECK(tugs == 1, "%d tugs", tugs);
    CHECK(still > 0.1f && still < 0.3f && bottom > 0.6f, "still %.2f, bottom %.2f", still, bottom);
    for (int i = 0; i < 20; i++) t.step(1.0f, 2, 2.0f);
    CHECK(t.amp > still + 0.25f, "hauling on it is not felt: %.2f against %.2f", t.amp, still);
    t.step(NAN, 1, 0);
    CHECK(std::isfinite(t.amp), "not finite");
    CHECK(wind_feel(0, 5, 0.1) < 0.01f && wind_feel(50, 10, 0.1) > 0.1f, "the wind");
    float c[5] = {9, 9, 9, 9, 9};
    web_hand_curls(WebHand::kShoot, c);
    CHECK(c[0] < 0.2f && c[1] < 0.1f && c[4] < 0.1f && c[2] > 0.8f && c[3] > 0.8f, "the thwip's fingers");
    web_hand_curls(WebHand::kHold, c);
    for (float x : c) CHECK(x >= 0.8f, "the hand does not grab the web");

    // the sound: music with its beat and voices are quiet after a moment; an explosion over them is felt
    const int rate = 44100;
    auto play = [&](bool boom) {
        SoundFeel f;
        f.format(rate, 2);
        float worst = 0, hit = 0;
        std::vector<std::int16_t> b(1024 * 2);
        std::uint32_t seed = 1;
        double lp = 0;
        for (int block = 0; block * 1024 < rate * 8; block++) {
            for (int i = 0; i < 1024; i++) {
                const double at = (block * 1024.0 + i) / rate;
                const double beat = std::fmod(at, 0.5);
                double x = 0.10 * std::sin(6.2832 * 220 * at) + 0.07 * std::sin(6.2832 * 523 * at);
                x += 0.07 * std::exp(-beat * 18) * std::sin(6.2832 * 70 * at);
                if (boom && at > 6.0) {
                    seed = seed * 1664525u + 1013904223u;
                    const double noise = static_cast<double>(seed >> 8) / 8388608.0 - 1.0;
                    lp += (noise - lp) * 0.02;
                    x += std::exp(-(at - 6.0) * 4) * (4.0 * lp + 0.5 * std::sin(6.2832 * 50 * at));
                }
                const auto s = static_cast<std::int16_t>(std::clamp(x, -1.0, 1.0) * 32000);
                b[i * 2] = b[i * 2 + 1] = s;
            }
            const float r = f.feed(b.data(), 1024);
            const double at = block * 1024.0 / rate;
            if (at > 2.0 && at < 5.9) worst = std::max(worst, r);
            if (at >= 5.9) hit = std::max(hit, r);
        }
        return std::pair<float, float>(worst, hit);
    };
    const auto [music, after] = play(false);
    const auto [music2, boom] = play(true);
    CHECK(music < 0.20f && after < 0.20f, "music alone is felt: %.2f, %.2f", music, after);
    CHECK(boom > 0.6f, "an explosion is not felt: %.2f", boom);
    ropes();
    webs_065();
    webs_069();
    reach_068();
    left_behind_069();
    std::printf("web_test: pull still %.2f, bottom %.2f; music %.2f, explosion %.2f: %s\n", still, bottom, music, boom,
                g_bad == 0 ? "all cases hold" : "FAILED");
    return g_bad != 0;
}
