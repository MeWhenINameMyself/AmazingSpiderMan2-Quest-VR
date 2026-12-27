// SPDX-License-Identifier: GPL-3.0-or-later
// climb_physics.h on the PC (0.6.5 climbing by hand and wall runs): python -I tools/test_climb.py
// The rules: the latch (a fresh press on a fitted surface facing it, a press 50 ms early if the hand was calm, refused in
// a fight, with a web, by the phone, where the world has nothing), climbing (he moves as far as the hand, on a wall only
// along it), the let-go (plain or a throw), the ledge and the clamber, the 0.35 s after a throw or a jump, the wall run (a
// swing at a wall at many angles and speeds), and the view's easing of his jumps.
#include <cstdio>
#include <string>
#include <vector>

#include "vr/climb_physics.h"

using namespace tvr;
using quest::Vec3;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static float dotv(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static constexpr float kPi = 3.14159265f;

// A climber: his feet at `at`, the game moving him at what the climb asks (or held back by a wall at x = wall_x when
// it would go past it: the world's collision).
struct Climber {
    ClimbState s;
    ClimbIn in;
    Vec3 at{0, 0, 0};
    float wall_x = 1e9f;  // the wall's face (his body stays this side: x <= wall_x - 0.3)
    void step(float dt) {
        climb_step(s, at, in, dt);
        at = at + s.move * dt;
        if (at.x > wall_x - 0.3f) at.x = wall_x - 0.3f;
    }
    // latch hand h where it is now (the hand `hand` from his point), on a surface of normal n
    void latch(int h, const Vec3& hand, const Vec3& n, int id) {
        in.hold[h].on = true;
        in.hold[h].id = id;
        in.hold[h].hand = hand;
        in.hold[h].anchor = at + hand;
        in.hold[h].n = n;
    }
};

// One hand's latch, frame by frame (72 Hz unless told).
struct Hand {
    LatchState s;
    LatchIn in;
    double now = 1.0;
    Hand() {
        in.may = true;
        in.now = now;
    }
    LatchEvent frame(float grip, bool on, float speed = 0.2f, double dt = 1.0 / 72) {
        now += dt;
        in.now = now;
        in.grip = grip;
        in.on = on;
        in.speed = speed;
        return latch_step(s, in);
    }
};

// 0.6.8 (move47) One hand the way tasm2vr.cpp climb_hands sees it each frame (72 a second; his head still at the origin,
// z up): its speed against the head (smoothed as there, and this frame's own) and its throw meter, right on the surface
// (climb_contact and the touch's word: within 1 cm) or near a wall (climb_near_wall, climb_near, climb_latchable),
// near_grip_step, its latch
// (latch_step) and its push (PushHand: open, free, at the wall within 0.3 s). The wall's face at x = 1 (facing -x), the
// palm facing it; `floor()` makes it a floor under the hand (z = 0) with the palm down.
struct HandSim {
    LatchState latch;
    NearGrip ng;
    ThrowMeter meter;
    PushHand push;
    Vec3 p{0.2f, 0, 1.4f};
    Vec3 at{1, 0, 1.4f}, sn{-1, 0, 0}, palm_out{1, 0, 0};
    Vec3 sup[3] = {{1, 0, 1.4f}, {1, 0.1f, 1.5f}, {1, -0.1f, 1.3f}};
    float speed = 0;
    bool known = false;
    double now = 100, wall_at = -10;
    bool fight = false, web = false, phone = false, standing = false;
    int taken = 0, offers = 0;
    bool offering = false;
    Vec3 offered{0, 0, 0};
    void floor() {
        at = {0.3f, 0, 0}, sn = {0, 0, 1}, palm_out = {0, 0, -1};
        sup[0] = {0.3f, 0, 0}, sup[1] = {0.4f, 0.1f, 0}, sup[2] = {0.2f, -0.1f, 0};
        p = {0.3f, 0, 0.6f};
    }
    void frame(const Vec3& to, float grip, float trig = 0) {
        const float dt = 1.0f / 72;
        const Vec3 kUp{0, 0, 1};
        now += dt;
        float raw = 0;
        if (known) {
            const float v = quest::length(to - p) / dt;
            speed += (std::min(v, 10.0f) - speed) * std::min(1.0f, dt / 0.03f);
            raw = std::min(v, 10.0f);
        }
        known = true;
        p = to;
        meter.step(p, now, dt);
        const float c = climb_contact(p, palm_out, at, sn, sup, 3);
        const bool right_on = c >= 0 && c <= 0.01f && climb_latchable(sn, kUp, standing);
        if (c >= 0 && climb_near_wall(sn, kUp)) wall_at = now;
        float near_d = -1;
        if (!right_on && climb_near_wall(sn, kUp)) {
            const float d = climb_near(p, palm_out, at, sn, sup, 3);
            if (d >= 0) {
                wall_at = now;
                if (climb_latchable(sn, kUp, standing)) near_d = d;
            }
        }
        const float peak = std::max(raw, quest::length(meter.take(now)));
        const bool on = near_grip_step(ng, latch, right_on, near_d, speed, peak, grip, now);
        LatchIn li;
        li.may = !phone;
        li.fight = fight;
        li.web = web;
        li.on = on;
        li.grip = grip;
        li.speed = speed;
        li.now = now;
        taken += latch_step(latch, li) == LatchEvent::kTaken ? 1 : 0;
        const bool open = !fight && !web && !phone && !latch.latched && !latch.closed && grip < kLatchOff && trig < 0.35f;
        Vec3 arm{0, 0, 0};
        const bool o = push.step(open, now - wall_at <= 0.3, meter.v, now, arm);
        if (o && !offering) offers++, offered = arm;
        offering = o;
    }
    void move(const Vec3& to, float mps, float grip, float trig = 0) {  // straight there at mps
        const Vec3 from = p;
        const int frames = std::max(1, static_cast<int>(std::ceil(quest::length(to - from) / mps * 72)));
        for (int i = 1; i <= frames; i++) frame(from + (to - from) * (static_cast<float>(i) / frames), grip, trig);
    }
    void still(double s, float grip, float trig = 0) {
        for (int i = 0; i < static_cast<int>(s * 72 + 0.5); i++) frame(p, grip, trig);
    }
};

int main() {
    const Vec3 up{0, 0, 1};
    const Vec3 wall_n{-1, 0, 0};  // a wall whose face is at +x, facing -x (toward him)

    // =========================================================================================== the hand on a surface
    {
        const Vec3 at{1, 0, 1.5f};
        const Vec3 sup[3] = {{1, 0, 1.5f}, {1, 0.1f, 1.6f}, {1, -0.1f, 1.4f}};
        const Vec3 palm_out{1, 0, 0};  // the palm facing +x: onto the wall
        CHECK(climb_contact({0.97f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) >= 0, "3 cm off, facing it: on it");
        CHECK(climb_contact({0.995f, 0.02f, 1.52f}, palm_out, at, wall_n, sup, 3) >= 0, "resting on it (the touch's 4 mm)");
        CHECK(climb_contact({0.93f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "7 cm off: not on it (a fist)");
        CHECK(climb_contact({0.97f, 0, 1.5f}, Vec3{-1, 0, 0}, at, wall_n, sup, 3) < 0, "the back of the hand: not a hold");
        CHECK(climb_contact({0.97f, 0, 1.5f}, Vec3{0, 0, -1}, at, wall_n, sup, 3) >= 0, "the hand on its side: a hold");
        CHECK(climb_contact({0.97f, 0.6f, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "60 cm from where it was seen: no");
        CHECK(climb_contact({0.97f, 0, 1.5f}, palm_out, at, wall_n, nullptr, 0) >= 0, "no points given: the plane alone");
        CHECK(climb_contact({1.03f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) >= 0, "a little into it (a frame late): on it");
        CHECK(climb_contact({1.15f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "15 cm behind it, the touch not at it");
        CHECK(climb_contact({1.15f, 0, 1.5f}, palm_out, at, wall_n, sup, 3, 0.12f) >= 0,
              "15 cm behind it, the touch keeping the hand he sees on it: on it");
        CHECK(climb_contact({1.30f, 0, 1.5f}, palm_out, at, wall_n, sup, 3, 0.3f) < 0, "30 cm behind it: not on it");
        CHECK(climb_contact({0.97f, 0, 1.5f}, palm_out, at, Vec3{NAN, 0, 0}, sup, 3) < 0, "a bad plane: nothing");
        // 0.6.8 (move46) near it: the grip takes a surface within kClimbNear (30 cm) too, the hand calm; farther, a fist
        CHECK(climb_near({0.75f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) > 0.24f, "25 cm off, facing it: near it");
        CHECK(climb_near({0.72f, 0.05f, 1.5f}, palm_out, at, wall_n, sup, 3) >= 0, "28 cm off: near it");
        CHECK(climb_near({0.97f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) >= 0, "3 cm off: near it too");
        CHECK(climb_near({0.65f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "35 cm off: not near it (a fist)");
        CHECK(climb_near({0.40f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "60 cm off: not near it (a fist)");
        CHECK(climb_near({0.75f, 0, 1.5f}, Vec3{-1, 0, 0}, at, wall_n, sup, 3) < 0, "near, the back of the hand to it: no");
        CHECK(climb_near({0.75f, 0, 1.5f}, Vec3{0, 0, -1}, at, wall_n, sup, 3) >= 0, "near, the hand on its side: yes");
        CHECK(climb_near({0.75f, 0.5f, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "near, 50 cm from where it was seen: no");
        CHECK(climb_near({1.15f, 0, 1.5f}, palm_out, at, wall_n, sup, 3) < 0, "15 cm inside it: not near (the touch's own)");
        CHECK(climb_near({0.75f, 0, 1.5f}, palm_out, at, Vec3{NAN, 0, 0}, sup, 3) < 0, "near a bad plane: nothing");
        CHECK(climb_grip_reaches(true, -1, 9.0f), "right on it: the grip takes it, however fast (as 0.6.7)");
        CHECK(climb_grip_reaches(false, 0.25f, 0.8f), "25 cm off, the hand calm: the grip takes it");
        CHECK(!climb_grip_reaches(false, 0.25f, 3.0f), "25 cm off, the hand thrown at it: a fist");
        CHECK(!climb_grip_reaches(false, -1, 0.2f), "nowhere near a surface: a fist");
        CHECK(!climb_grip_reaches(false, 0.25f, NAN), "a hand whose speed is not known: a fist");
        // the floor he stands on is never a hold; a wall, a ledge's top in the air, a ceiling are
        CHECK(!climb_latchable(up, up, true), "the floor under his feet: a fist");
        CHECK(climb_latchable(up, up, false), "a top, off the ground: a hold");
        CHECK(climb_latchable(wall_n, up, true), "a wall from the ground: a hold");
        CHECK(climb_latchable(Vec3{0, 0, -1}, up, false), "a ceiling: a hold");
    }

    // =========================================================================================== the latch
    // a fresh press right on the surface: taken, at once
    {
        Hand h;
        CHECK(h.frame(0, true) == LatchEvent::kReady, "the hand comes right onto the wall: the tick");
        CHECK(h.frame(0, true) == LatchEvent::kNone, "no second tick while it stays");
        CHECK(h.frame(0.8f, true) == LatchEvent::kTaken && h.s.latched, "a fresh press there: it holds");
        CHECK(h.frame(0.45f, false) == LatchEvent::kNone && h.s.latched, "the grip eased a little (0.45): it holds on");
        CHECK(h.frame(0.2f, false) == LatchEvent::kLetGo && !h.s.latched, "the grip opened: let go");
        for (int i = 0; i < 5; i++) h.frame(0.1f, false);  // (the hand away from the wall: past kLatchKeep)
        CHECK(h.frame(0.8f, false) == LatchEvent::kNone && !h.s.latched, "a press off the wall: a fist, no hold");
    }
    // a grip closed in the air, then brought to the wall: it stays a fist (no fresh press there)
    {
        Hand h;
        h.frame(0.9f, false);
        for (int i = 0; i < 30; i++) h.frame(0.9f, i > 10);
        CHECK(!h.s.latched, "a fist brought to the wall stays a fist");
        h.frame(0.1f, true);
        CHECK(h.frame(0.9f, true) == LatchEvent::kTaken, "opened and pressed again on it: it holds");
    }
    // the touch's word comes some frames late: a press up to 50 ms before it counts, if the hand was calm
    {
        Hand a, b, c;
        a.frame(0.9f, false, 0.4f, 0.0);
        CHECK(a.frame(0.9f, true, 0.4f, 0.03) == LatchEvent::kTaken, "pressed 30 ms before the touch said so, calm: holds");
        b.frame(0.9f, false, 2.5f, 0.0);
        CHECK(b.frame(0.9f, true, 2.5f, 0.03) == LatchEvent::kNone && !b.s.latched,
              "the same press with the hand thrown at the wall (2.5 m/s): a fist");
        c.frame(0.9f, false, 0.4f, 0.0);
        CHECK(c.frame(0.9f, true, 0.4f, 0.07) == LatchEvent::kNone && !c.s.latched, "70 ms before: too early, a fist");
        Hand d;
        d.frame(0.9f, false, 0.4f, 0.0);
        CHECK(d.frame(0.9f, true, 0.4f, kLatchLate - 0.002) == LatchEvent::kTaken, "just inside the 50 ms: holds");
    }
    // one answer of the touch missed (50 ms) does not lose the surface; longer does
    {
        Hand a, b;
        a.frame(0, true);
        CHECK(a.frame(0.9f, false, 0.2f, 0.03) == LatchEvent::kTaken, "pressed 30 ms after the touch's last word: holds");
        b.frame(0, true);
        CHECK(b.frame(0.9f, false, 0.2f, 0.08) == LatchEvent::kNone && !b.s.latched, "80 ms after it: no hold");
    }
    // the tick comes again only after 0.35 s off the wall
    {
        Hand h;
        CHECK(h.frame(0, true) == LatchEvent::kReady, "the tick");
        for (int i = 0; i < 10; i++) h.frame(0, false);  // off for 0.14 s
        bool again = false;
        for (int i = 0; i < 5; i++) again = again || h.frame(0, true) == LatchEvent::kReady;
        CHECK(!again, "back on it 0.14 s later: no new tick");
        for (int i = 0; i < 40; i++) h.frame(0, false);  // off for 0.55 s
        CHECK(h.frame(0, true) == LatchEvent::kReady, "back on it 0.55 s later: the tick again");
    }
    // refused: a fight (the fist always wins), a web (its own, or the other's there to take), the phone, no option
    {
        Hand f;
        f.in.fight = true;
        CHECK(f.frame(0, true) == LatchEvent::kNone, "a fight: no tick");
        CHECK(f.frame(0.9f, true) == LatchEvent::kNone && !f.s.latched, "a fight: the press is a fist");
        f.in.fight = false;
        for (int i = 0; i < 5; i++) f.frame(0.9f, true);
        CHECK(!f.s.latched, "the fight over, the grip still closed: still a fist (no fresh press)");
        Hand w;
        w.in.web = true;  // its own web, or the other hand's there to take (tasm2vr.cpp: rope.live() || take on || near)
        CHECK(w.frame(0.9f, true) == LatchEvent::kNone && !w.s.latched, "a web in this hand or to take: the web wins");
        Hand p;
        p.in.may = !climb_phone_bars(true, true, false, false);
        CHECK(p.frame(0.9f, true) == LatchEvent::kNone && !p.s.latched, "the phone in this hand: no hold");
        Hand q;
        q.in.may = !climb_phone_bars(false, true, true, false);
        CHECK(q.frame(0.9f, true) == LatchEvent::kNone && !q.s.latched, "a new grip at the hip (the phone's): no hold");
        Hand r;
        r.in.may = !climb_phone_bars(false, false, true, false);
        CHECK(r.frame(0.9f, true) == LatchEvent::kTaken, "at the hip with the phone's menus off: a hold like any");
        Hand o;
        o.in.may = false;  // climbing off, third person, no Physics, a menu: tasm2vr.cpp g_climb_on
        CHECK(o.frame(0, true) == LatchEvent::kNone && o.frame(0.9f, true) == LatchEvent::kNone && !o.s.latched,
              "climbing off (or not his own view): nothing, the grip a fist");
        // nothing in the world where it would hold (a person, a car, an effect): the hold is refused
        CHECK(!hold_in_world(0), "the world's ray met nothing: no hold");
        CHECK(hold_in_world(1), "the world's ray met the wall: the hold stands");
        CHECK(hold_in_world(-1), "no ray cast: the touch's word stands");
        CHECK(kHoldRayOut > 0.2f && kHoldRayIn > 0.2f, "the ray crosses the surface both ways");
    }
    // 1.0.1 (move87) what is a fight for the climb: the game's own always; the 8 s after a blow or a warning on his feet only
    for (const bool on_feet : {false, true}) {
        Hand a;
        a.frame(0, true);
        CHECK(a.frame(0.9f, true) == LatchEvent::kTaken, "a hand takes the wall");
        a.in.fight = climb_fight(false, true, on_feet);  // (a spider-sense warning)
        const LatchEvent e = a.frame(0.9f, true);
        CHECK(on_feet ? e == LatchEvent::kLost : (e == LatchEvent::kNone && a.s.latched),
              "a warning %s: the hold %s", on_feet ? "on his feet" : "while he hangs on the wall", a.s.latched ? "stays" : "is gone");
        CHECK(climb_fight(true, false, on_feet) && climb_fight(true, true, on_feet) && !climb_fight(false, false, on_feet),
              "the game's own fight always counts, no fight never");
    }
    // a hand that holds: let go by a fight, by the phone in it; NOT by being pulled down past the hip
    {
        Hand a;
        a.frame(0.9f, true);
        CHECK(a.s.latched, "held");
        for (int i = 0; i < 20; i++) {
            a.in.may = !climb_phone_bars(false, true, i > 5, a.s.latched);
            a.frame(0.9f, false);
        }
        CHECK(a.s.latched, "pulled down past the hip (the phone's place): the hold is kept");
        a.in.fight = true;
        CHECK(a.frame(0.9f, false) == LatchEvent::kLost && !a.s.latched, "a fight begins: let go (the fist)");
        Hand b;
        b.frame(0.9f, true);
        b.in.may = !climb_phone_bars(true, true, false, true);
        CHECK(b.frame(0.9f, false) == LatchEvent::kLost && !b.s.latched, "the phone in that hand: let go");
        Hand c;
        c.frame(0.9f, true);
        c.in.web = true;
        CHECK(c.frame(0.9f, false) == LatchEvent::kNone && c.s.latched, "the other's web comes near: the hold stays");
    }
    // the drawn hand turns on the wall as his own turns, within limits
    {
        const float t = hold_turn(Vec3{0, 0, 1}, Vec3{0, 1, 0}, wall_n);
        CHECK(std::fabs(std::fabs(t) - 0.9f) < 1e-3f, "a quarter turn: 0.9 rad at most (%.3f)", t);
        CHECK(std::fabs(hold_turn(Vec3{0, 0, 1}, Vec3{0, 0.2f, 1}, wall_n)) < 0.25f, "a little: a little");
        CHECK(hold_turn(Vec3{1, 0, 0}, Vec3{0, 1, 0}, wall_n) == 0.0f, "fingers into the wall: no turn known");
    }

    // =========================================================================================== climbing
    // one hand: drawn down 40 cm, he rises 40 cm, at every frame rate, the hand staying where it holds
    for (float dt : {1.0f / 120, 1.0f / 90, 1.0f / 72, 1.0f / 36}) {
        Climber c;
        c.at = {0, 0, 1};
        c.latch(0, Vec3{0.4f, 0, 1.9f}, wall_n, 1);
        const Vec3 anchor = c.in.hold[0].anchor;
        float worst = 0;
        for (float u = 0; u < 0.7f; u += dt) {
            c.in.hold[0].hand = Vec3{0.4f, 0, 1.9f - 0.8f * std::min(u, 0.5f)};
            c.step(dt);
            if (u > 0.55f) worst = std::max(worst, quest::length(c.at + c.in.hold[0].hand - anchor));
        }
        CHECK(std::fabs(c.at.z - 1.4f) < 0.01f, "dt %.4f: the hand 40 cm down, he 40 cm up: %.3f", dt, c.at.z - 1.0f);
        CHECK(worst < 0.01f, "dt %.4f: the hand ends where it holds (%.3f m off at most)", dt, worst);
        CHECK(c.s.holds == 1, "one hand holds");
    }
    // held still: he hangs still (no gravity on his hands)
    {
        Climber c;
        c.at = {0, 0, 5};
        c.latch(1, Vec3{0.3f, 0.2f, 2.0f}, wall_n, 1);
        for (int i = 0; i < 300; i++) c.step(1.0f / 72);
        CHECK(quest::length(c.at - Vec3{0, 0, 5}) < 1e-3f, "a hand that holds still holds him still: moved %.4f",
              quest::length(c.at - Vec3{0, 0, 5}));
    }
    // on a wall only along it: the hand drawn to his chest or pushed at the wall moves him neither off nor into it
    {
        Climber c;
        c.at = {0, 0, 1};
        c.latch(0, Vec3{0.55f, 0, 1.5f}, wall_n, 1);
        for (float u = 0; u < 0.5f; u += 1.0f / 72) {
            c.in.hold[0].hand = Vec3{0.55f - 0.5f * std::min(1.0f, u / 0.4f), 0, 1.5f};  // 50 cm toward him
            c.step(1.0f / 72);
        }
        CHECK(!c.s.slip[0] && c.s.holds == 1, "drawn 50 cm toward him: still holds (stretch %.2f)", c.s.stretch[0]);
        CHECK(std::fabs(c.at.x) < 1e-4f && std::fabs(c.at.z - 1) < 1e-4f, "and he is not moved (%.3f %.3f)", c.at.x,
              c.at.z);
        // drawn down and toward him at once: only the down moves him (up the wall)
        Climber d;
        d.at = {0, 0, 1};
        d.latch(0, Vec3{0.5f, 0, 1.6f}, wall_n, 1);
        for (float u = 0; u < 0.6f; u += 1.0f / 72) {
            const float k = std::min(1.0f, u / 0.4f);
            d.in.hold[0].hand = Vec3{0.5f - 0.3f * k, 0.1f * k, 1.6f - 0.4f * k};
            d.step(1.0f / 72);
        }
        CHECK(std::fabs(d.at.z - 1.4f) < 0.01f && std::fabs(d.at.y + 0.1f) < 0.01f && std::fabs(d.at.x) < 1e-4f,
              "down 40 cm, aside 10, toward him 30: up 40, aside 10, not off the wall (%.3f %.3f %.3f)", d.at.x, d.at.y,
              d.at.z - 1.0f);
        // a hold on a top (a ledge): drawn toward him, it draws him onto it, all of it
        Climber e;
        e.at = {0, 0, 1};
        e.latch(0, Vec3{0.5f, 0, 1.2f}, up, 1);
        for (float u = 0; u < 0.6f; u += 1.0f / 72) {
            e.in.hold[0].hand = Vec3{0.5f - 0.3f * std::min(1.0f, u / 0.4f), 0, 1.2f};
            e.step(1.0f / 72);
        }
        CHECK(std::fabs(e.at.x - 0.3f) < 0.01f, "a top's hold drawn 30 cm toward him: he goes 30 cm onto it (%.3f)",
              e.at.x);
    }
    // two hands, hand over hand: each pulls in turn, the other reaches up and takes hold again higher
    {
        Climber c;
        c.at = {0, 0, 0};
        c.latch(0, Vec3{0.4f, -0.2f, 2.0f}, wall_n, 1);
        c.latch(1, Vec3{0.4f, 0.2f, 1.6f}, wall_n, 2);
        int id = 3;
        const float dt = 1.0f / 72;
        for (int round = 0; round < 6; round++) {
            const int pull = round % 2 == 0 ? 0 : 1, other = 1 - pull;
            c.in.hold[other].on = false;
            const Vec3 from = c.in.hold[pull].hand;
            for (float u = 0; u <= 0.5f; u += dt) {
                c.in.hold[pull].hand = from - up * std::min(1.0f, u / 0.4f) * 0.4f;
                c.step(dt);
            }
            c.latch(other, Vec3{0.4f, other == 0 ? -0.2f : 0.2f, 2.0f}, wall_n, id++);
            c.step(dt);
        }
        CHECK(c.at.z > 2.35f && c.at.z < 2.45f, "six pulls of 40 cm: he climbed %.2f m (of 2.4)", c.at.z);
    }
    // both hands holding, one drawn down: the middle of the two; stretched too far, it slips
    {
        Climber c;
        c.at = {0, 0, 0};
        c.latch(0, Vec3{0.4f, -0.2f, 1.8f}, wall_n, 1);
        c.latch(1, Vec3{0.4f, 0.2f, 1.8f}, wall_n, 2);
        const float dt = 1.0f / 72;
        for (float u = 0; u < 0.5f; u += dt) {
            c.in.hold[0].hand = Vec3{0.4f, -0.2f, 1.8f - std::min(1.0f, u / 0.25f) * 0.3f};
            c.step(dt);
        }
        CHECK(std::fabs(c.at.z - 0.15f) < 0.01f, "one of two hands down 30 cm: he rises half, %.3f", c.at.z);
        CHECK(!c.s.slip[0] && !c.s.slip[1], "15 cm stretched: both still hold");
        c.in.hold[0].hand = Vec3{0.4f, -0.2f, 0.3f};
        c.step(dt);
        CHECK(c.s.slip[1] || c.s.slip[0], "a hand stretched %.2f / %.2f m: it lets go", c.s.stretch[0], c.s.stretch[1]);
    }
    // the speed is capped: a tracking jump pulls nobody across town
    {
        Climber c;
        c.latch(0, Vec3{0.4f, 0, 1.8f}, wall_n, 1);
        c.in.hold[0].hand = Vec3{0.4f, 0, 1.45f};
        climb_step(c.s, c.at, c.in, 1.0f / 72);
        CHECK(quest::length(c.s.move) <= kClimbFastest + 1e-3f, "the most %.1f m/s, got %.1f", kClimbFastest,
              quest::length(c.s.move));
        ClimbState s;
        ClimbIn in;
        in.hold[0] = {true, 1, Vec3{NAN, 0, 0}, wall_n, Vec3{}};
        climb_step(s, Vec3{0, 0, 0}, in, 1.0f / 72);
        CHECK(s.holds == 0 && quest::length(s.move) == 0.0f, "a hold not finite: nothing");
    }

    // =========================================================================================== let go: plain or a throw
    {
        // the arm's meter: the hand shoved down at 3 m/s against his body: he would go up at 3 m/s
        ThrowMeter m;
        double now = 0;
        Vec3 hand{0.3f, 0, 0.2f};
        for (int i = 0; i < 12; i++) {
            now += 1.0 / 72;
            hand = hand + Vec3{0, 0, -3.0f} * (1.0f / 72);
            m.step(hand, now, 1.0f / 72);
        }
        const Vec3 arm = m.take(now);
        CHECK(std::fabs(arm.z - 3.0f) < 0.3f && std::fabs(arm.x) < 0.05f, "the arm's speed at the let-go: %.2f up", arm.z);
        for (int i = 0; i < 4; i++) {  // stopped dead just before the let-go: the throw of the moment before counts
            now += 1.0 / 72;
            m.step(hand, now, 1.0f / 72);
        }
        CHECK(m.take(now).z > 2.0f, "stopped 50 ms before letting go: still the shove's (%.2f)", m.take(now).z);
        for (int i = 0; i < 20; i++) {
            now += 1.0 / 72;
            m.step(hand, now, 1.0f / 72);
        }
        CHECK(quest::length(m.take(now)) < 0.3f, "held still a while, then let go: no speed (%.2f)",
              quest::length(m.take(now)));

        // plain under 1.3 m/s
        CHECK(quest::length(climb_throw(Vec3{0, 0, 1.25f}, wall_n, up, 1.0f)) == 0.0f, "1.25 m/s: a plain let-go");
        CHECK(quest::length(climb_throw(Vec3{0, 0, 1.25f}, wall_n, up, 2.0f)) == 0.0f, "... whatever the option");
        // a throw from 1.3 m/s: x2.1 x the option, up gets 1.5 more, off the wall at least 1.6
        const Vec3 t = climb_throw(Vec3{0, 0, 3.0f}, wall_n, up, 1.0f);
        CHECK(std::fabs(t.z - (3.0f * kThrowGain + kThrowUp)) < 1e-3f, "3 m/s up: %.2f up (x2.1, +1.5)", t.z);
        CHECK(std::fabs(dotv(t, wall_n) - kThrowOff) < 1e-3f, "and off the wall at %.2f", dotv(t, wall_n));
        const Vec3 t2 = climb_throw(Vec3{0, 0, 3.0f}, wall_n, up, 1.5f);
        CHECK(std::fabs(t2.z - (3.0f * kThrowGain * 1.5f + kThrowUp)) < 1e-3f, "option x1.5: %.2f up", t2.z);
        const Vec3 tl = climb_throw(Vec3{0, 0, 3.0f}, wall_n, up, 0.1f);
        CHECK(std::fabs(tl.z - (3.0f * kThrowGain * 0.5f + kThrowUp)) < 1e-3f, "the option clamped to 0.5: %.2f", tl.z);
        // along the wall (sideways): no extra up, off it all the same
        const Vec3 ts = climb_throw(Vec3{0, 2.0f, 0}, wall_n, up, 1.0f);
        CHECK(std::fabs(ts.y - 2.0f * kThrowGain) < 1e-3f && std::fabs(ts.z) < 1e-3f && dotv(ts, wall_n) >= kThrowOff - 1e-3f,
              "sideways 2 m/s: %.2f along, %.2f up, %.2f off", ts.y, ts.z, dotv(ts, wall_n));
        // pushed off the wall: out, a little up
        const Vec3 to = climb_throw(Vec3{-2.0f, 0, 0}, wall_n, up, 1.0f);
        CHECK(dotv(to, wall_n) > 4.0f && to.z > 1.0f, "pushed off: %.2f off, %.2f up", dotv(to, wall_n), to.z);
        // never into the wall
        const Vec3 ti = climb_throw(Vec3{3.0f, 0, 1.0f}, wall_n, up, 1.0f);
        CHECK(dotv(ti, wall_n) >= kThrowOff - 1e-3f, "an arm into the wall: off it all the same (%.2f)", dotv(ti, wall_n));
        // capped at 15 m/s (along the wall; then off it), more with a strong option (x sqrt)
        for (float s : {8.0f, 12.0f, 30.0f}) {
            const Vec3 c1 = climb_throw(Vec3{0, 0, s}, wall_n, up, 1.0f);
            const Vec3 a1 = c1 - wall_n * dotv(c1, wall_n);
            CHECK(quest::length(a1) <= kThrowMost + 1e-3f && dotv(c1, wall_n) >= kThrowOff - 1e-3f,
                  "%.0f m/s: %.2f m/s along the wall (15 at most), %.2f off", s, quest::length(a1), dotv(c1, wall_n));
        }
        const Vec3 c2 = climb_throw(Vec3{0, 0, 30}, wall_n, up, 2.0f);
        CHECK(std::fabs(quest::length(c2 - wall_n * dotv(c2, wall_n)) - kThrowMost * std::sqrt(2.0f)) < 0.01f,
              "option x2: %.2f at most", quest::length(c2 - wall_n * dotv(c2, wall_n)));
        // off a top (a ledge's): no push off it
        const Vec3 tt = climb_throw(Vec3{0, 2.0f, 0}, up, up, 1.0f);
        CHECK(std::fabs(tt.z) < 1e-3f, "off a top sideways: nothing off it (%.2f)", tt.z);
        CHECK(quest::length(climb_throw(Vec3{NAN, 0, 0}, wall_n, up, 1.0f)) == 0.0f, "a speed not finite: no throw");
    }

    // =========================================================================================== the ledge, the clamber
    {
        ClimbIn in;
        in.up = up;
        in.hold[0] = {true, 1, Vec3{0.5f, 0, 2.0f}, up, Vec3{}};  // a top at 2 m, 0.5 m ahead
        Vec3 hold, way;
        CHECK(!ledge_near(Vec3{0, 0, 1.9f}, in, hold, way), "the hold at his eyes: not yet");
        CHECK(!ledge_near(Vec3{0, 0, 3.6f}, in, hold, way), "the hold 1.6 m under his eyes: too far");
        CHECK(ledge_near(Vec3{0, 0, 2.6f}, in, hold, way) && way.x > 0.99f, "the hold at his chest: a ledge, onto it +x");
        ClimbIn wall;
        wall.up = up;
        wall.hold[1] = {true, 2, Vec3{0.5f, 0, 2.0f}, wall_n, Vec3{}};
        CHECK(ledge_near(Vec3{0, 0, 2.5f}, wall, hold, way) && way.x > 0.99f, "a wall's hold at his chest: into it +x");
        ClimbIn ceiling;
        ceiling.up = up;
        ceiling.hold[0] = {true, 3, Vec3{0.2f, 0, 2.0f}, Vec3{0, 0, -1}, Vec3{}};
        CHECK(!ledge_near(Vec3{0, 0, 2.5f}, ceiling, hold, way), "a ceiling: no ledge");
        // the clamber: up past the edge, then onto the top, within 1.6 s
        for (const float start : {1.0f, 1.6f}) {
            Clamber cl;
            cl.begin(Vec3{0.5f, 0, 2.0f}, Vec3{1, 0, 0});
            Vec3 at{0.2f, 0, start};
            bool through = false;
            float t = 0;
            for (int i = 0; i < 400 && cl.on; i++) {
                const Vec3 v = cl.step(at, up, 1.0f / 72);
                at = at + v * (1.0f / 72);
                t += 1.0f / 72;
                through = through || (at.x > 0.5f && at.z < 2.0f);  // in front of the edge, under the top
            }
            CHECK(cl.done && !cl.on, "from %.1f m: the clamber ends (%.2f s)", start, t);
            CHECK(at.z >= 2.0f + kClamberClear - 0.03f, "from %.1f m: his feet over the edge: %.2f", start, at.z);
            CHECK(at.x > 0.95f && at.x < 1.15f, "from %.1f m: onto the top: x %.2f (of 1.1)", start, at.x);
            CHECK(!through, "from %.1f m: never through the edge", start);
            CHECK(t <= kClamberLongest + 0.02f, "from %.1f m: within %.1f s", start, kClamberLongest);
        }
        Clamber stuck;  // held where he is (something in the way): given up after 1.6 s
        stuck.begin(Vec3{0.5f, 0, 2.0f}, Vec3{1, 0, 0});
        int n = 0;
        while (stuck.on && n < 1000) stuck.step(Vec3{0, 0, 0}, up, 1.0f / 72), n++;
        CHECK(stuck.done && n <= 118, "held back: given up after %.2f s", n / 72.0f);
    }

    // =========================================================================================== off the wall: 0.35 s
    {
        const double threw = 10.0;  // a throw, a jump or a web pulled off the wall at 10 s (climb.cpp: until = now + 0.35)
        const double until = threw + kNoWall;
        CHECK(std::fabs(kNoWall - 0.35) < 1e-9, "0.35 s");
        CHECK(onto_wall(threw + 0.10, until, false, true) == OntoWall::kNo, "0.1 s after: not back onto it");
        CHECK(onto_wall(threw + 0.34, until, false, false) == OntoWall::kNo, "0.34 s after, the game's own ask: no");
        CHECK(onto_wall(threw + 0.36, until, false, true) == OntoWall::kAsk, "0.36 s after, a hand at it: asked");
        CHECK(onto_wall(threw + 0.36, until, false, false) == OntoWall::kGame, "0.36 s after: the game's own question");
        CHECK(onto_wall(threw + 2.0, until, true, true) == OntoWall::kNo, "on his way off it, or a clamber: no");
    }

    // =========================================================================================== the wall run
    // a swing at a wall: at each angle from its face and each speed, what it gives
    printf("wall runs (a level swing into a wall of kind 2; the speed it gives, or why none):\n");
    printf("  speed m/s:     1      3      6     10     15     20     30\n");
    const float angles[] = {0, 10, 20, 30, 45, 60, 75, 85};
    const float speeds[] = {1, 3, 6, 10, 15, 20, 30};
    int runs = 0;
    for (float deg : angles) {
        printf("  %2.0f deg:  ", deg);
        for (float speed : speeds) {
            const float a = deg * kPi / 180.0f;
            const Vec3 v{speed * std::sin(a), speed * std::cos(a), 0};  // into it (+x) and along it (+y)
            const float into = speed * std::sin(a), level = speed * std::cos(a);
            const float head_on = into / speed;
            const float lift = std::min(into * (kRunLift + (kRunLiftHead - kRunLift) * head_on), kRunLiftMost);
            const float total = std::sqrt(level * level + lift * lift);
            const char* why = into < kRunInto ? "shallow" : std::max(level, into) < kRunLevel ? "slow" :
                              total < kRunLeast ? "slow" : nullptr;
            Vec3 out;
            const bool run = wall_run_start(v, wall_n, up, 2, 0, out);
            CHECK(run == (why == nullptr), "%.0f deg %.0f m/s: %s, expected %s", deg, speed, run ? "a run" : "none",
                  why == nullptr ? "a run" : why);
            if (!run) {
                printf(" %6s", why != nullptr ? why : "?");
                continue;
            }
            runs++;
            printf(" %6.1f", quest::length(out));
            CHECK(std::fabs(out.y - level) < 1e-3f, "%.0f/%.0f: along the wall kept whole (%.3f of %.3f)", deg, speed,
                  out.y, level);
            CHECK(std::fabs(out.x) < 1e-3f, "%.0f/%.0f: nothing into the wall (%.3f)", deg, speed, out.x);
            CHECK(out.z >= 0.0f && out.z <= kRunLiftMost + 1e-3f, "%.0f/%.0f: up it %.2f, 7 m/s at most", deg, speed, out.z);
            if (out.z < kRunLiftMost - 1e-3f) {
                const float share = out.z / into;
                CHECK(share >= kRunLift - 1e-3f && share <= kRunLiftHead + 1e-3f,
                      "%.0f/%.0f: %.0f %% of the speed into it turned up it (35..60)", deg, speed, share * 100);
            }
            CHECK(std::fabs(out.z - lift) < 1e-3f, "%.0f/%.0f: up it %.3f (expected %.3f)", deg, speed, out.z, lift);
            // the run as it goes on (no stick): along and up the wall only, smoothly, ending below 1.2 m/s
            WallRun r;
            r.begin_at(out, wall_n);
            float last = quest::length(r.v), worst = 0, last_on = last;
            bool into_wall = false;
            int steps = 0;
            while (r.step(Vec3{0, 0, 0}, up, 1.0f / 72) && steps < 5000) {
                const float now = quest::length(r.v);
                worst = std::max(worst, std::fabs(now - last));
                into_wall = into_wall || std::fabs(dotv(r.v, wall_n)) > 1e-3f;
                last = last_on = now;
                steps++;
            }
            CHECK(!r.on && quest::length(r.v) < kRunEnd, "%.0f/%.0f: ends below 1.2 m/s (%.2f)", deg, speed,
                  quest::length(r.v));
            CHECK(last_on >= kRunEnd - 0.2f, "%.0f/%.0f: not before (%.2f the step before)", deg, speed, last_on);
            CHECK(worst < 0.25f, "%.0f/%.0f: smoothly (%.3f m/s a step at most)", deg, speed, worst);
            CHECK(!into_wall, "%.0f/%.0f: never into the wall nor off it", deg, speed);
            CHECK(steps / 72.0f > 0.25f, "%.0f/%.0f: it lasts (%.2f s)", deg, speed, steps / 72.0f);
        }
        printf("\n");
    }
    CHECK(runs >= 30, "most of the swings give a run (%d)", runs);
    // the refusals: not a wall he can be on (kind), not upright enough (|n.up| < 0.3, the game's own), on his way off
    {
        const Vec3 v{8, 10, 0};
        Vec3 out;
        CHECK(wall_run_start(v, wall_n, up, 2, 0, out), "kind 2: a run");
        for (unsigned kind : {0u, 1u, 3u, 4u}) CHECK(!wall_run_start(v, wall_n, up, kind, 0, out), "kind %u: none", kind);
        const auto tilted = [](float u) { return Vec3{-std::sqrt(1 - u * u), 0, u}; };
        CHECK(wall_run_start(v, tilted(0.29f), up, 2, 0, out), "|n.up| 0.29: a wall, a run");
        CHECK(!wall_run_start(v, tilted(0.30f), up, 2, 0, out), "|n.up| 0.30: none (the game's < 0.3)");
        CHECK(!wall_run_start(v, tilted(-0.35f), up, 2, 0, out), "an overhang |n.up| 0.35: none");
        CHECK(!wall_run_start(Vec3{0, 10, -3}, up, up, 2, 0, out), "a floor: none");
        CHECK(!wall_run_start(Vec3{-6, 10, 0}, wall_n, up, 2, 0, out), "on his way off the wall: none");
        CHECK(!wall_run_start(Vec3{NAN, 10, 0}, wall_n, up, 2, 0, out), "a speed not finite: none");
        CHECK(!wall_run_start(Vec3{0, 10, 0}, wall_n, up, 2, 0, out), "along it, touching it by nothing: none");
        CHECK(wall_run_start(Vec3{0, 10, 0}, wall_n, up, 2, 1.0f, out) && std::fabs(out.y - 10) < 1e-3f,
              "along it with the stick into it: a run at the speed along it (%.2f)", out.y);
        CHECK(!wall_run_start(Vec3{0.3f, 10, 0}, wall_n, up, 2, 0.2f, out), "the stick barely into it: none");
        // falling past it: only falling, no run; a fall into it with speed along it: a run, the fall kept off
        CHECK(!wall_run_start(Vec3{0.9f, 0.5f, -12}, wall_n, up, 2, 0, out), "falling past the wall: no run");
        CHECK(wall_run_start(Vec3{4, 8, -6}, wall_n, up, 2, 0, out) && std::fabs(out.y - 8) < 1e-3f,
              "a dive into it, 8 along: a run along it (%.2f along, %.2f up)", out.y, out.z);
        CHECK(wall_run_start(Vec3{4, 40, 0}, wall_n, up, 2, 0, out) && quest::length(out) <= kRunMost + 1e-3f,
              "40 m/s: %.1f at most 32", quest::length(out));
    }
    // the end: below 1.2 m/s he clings (the game's own from there)
    {
        WallRun r;
        r.begin_at(Vec3{0, 2.0f, 0}, wall_n);
        float before = quest::length(r.v);
        int n = 0;
        while (r.step(Vec3{0, 0, 0}, up, 1.0f / 72) && n < 1000) before = quest::length(r.v), n++;
        CHECK(!r.on && before >= kRunEnd && quest::length(r.v) < kRunEnd, "2 m/s along: ends at %.2f (from %.2f)",
              quest::length(r.v), before);
        CHECK(!r.step(Vec3{0, 1, 0}, up, 1.0f / 72), "over is over");
    }
    // the stick steers it: along the wall, and up it (pushed into the wall); against it brakes; a corner keeps the speed
    {
        WallRun a, b, c;
        a.begin_at(Vec3{0, 10, 0.5f}, wall_n);
        b = a;
        c = a;
        for (int i = 0; i < 36; i++) {
            a.step(Vec3{0, 0, 0}, up, 1.0f / 72);
            b.step(Vec3{0, -1, 0}, up, 1.0f / 72);
            c.step(Vec3{1, 0, 0}, up, 1.0f / 72);
        }
        CHECK(b.v.y < a.v.y - 2.0f, "the stick against the run slows it (%.1f vs %.1f)", b.v.y, a.v.y);
        CHECK(c.v.z > a.v.z + 1.0f, "the stick into the wall runs him up it (%.2f vs %.2f)", c.v.z, a.v.z);
        WallRun d;
        d.begin_at(Vec3{0, 12, 0}, wall_n);
        const float before = quest::length(d.v);
        d.follow(Vec3{0, -1, 0} * 0.7071f + Vec3{-1, 0, 0} * 0.7071f);
        CHECK(std::fabs(quest::length(d.v) - before) < 1e-3f, "round a corner: the speed kept (%.2f of %.2f)",
              quest::length(d.v), before);
        CHECK(std::fabs(dotv(d.v, d.n)) < 1e-3f, "and along the new wall");
        // footsteps every 1.15 m
        WallRun e;
        e.begin_at(Vec3{0, 6, 0}, wall_n);
        int steps = 0;
        for (int i = 0; i < 72; i++) e.step(Vec3{0, 0, 0}, up, 1.0f / 72), steps += e.footstep() ? 1 : 0;
        CHECK(steps >= 3 && steps <= 6, "a second at about 5 m/s: %d footsteps", steps);
    }
    // off the run with A: off the wall and up, the speed along it kept; over the top at the end of a run up it
    {
        const Vec3 j = wall_jump(Vec3{0, 9, -0.5f}, wall_n, up);
        CHECK(std::fabs(dotv(j, wall_n) - kRunOff) < 1e-3f && j.z >= kRunOffUp - 1e-3f && j.y > 8.0f,
              "A off a run: %.1f off, %.1f up, %.1f along", dotv(j, wall_n), j.z, j.y);
        const Vec3 o = wall_run_over(Vec3{0, 1, 6}, wall_n, up);
        CHECK(o.x > 3.9f && o.z >= 2.0f, "over the top: onto the roof %.1f, up %.1f", o.x, o.z);
        CHECK(wall_hit_feel(1.0f) >= 0.2f && wall_hit_feel(30.0f) == 1.0f && wall_hit_feel(NAN) == 0.5f, "the hit felt");
        const Vec3 f = turn_on_wall(Vec3{0, 1, 0}, up, wall_n, 0.1f);
        CHECK(f.z > 0.09f && f.z < 0.11f && f.y > 0.99f, "his facing turns up the wall 0.1 rad a step (%.3f)", f.z);
    }

    // =========================================================================================== the view (ViewEase)
    {
        const float sc = 100;  // game units a metre
        const float dt = 1.0f / 72;
        // off: nothing, whatever he does
        {
            ViewEase e;
            Vec3 body{0, 0, 0};
            float most = 0;
            for (long f = 0; f < 40; f++) {
                if (f == 10) body = body + Vec3{50, 0, 0};
                const Vec3 head = body + Vec3{0, 0, 170};
                most = std::max(most, quest::length(e.step(f, false, head, body, sc, dt)));
            }
            CHECK(most == 0.0f, "off: the view as ever (%.3f)", most);
        }
        // a steady move (a run, a climb at 2 m/s): nothing taken out
        {
            ViewEase e;
            Vec3 body{0, 0, 0};
            float most = 0;
            for (long f = 0; f < 60; f++) {
                body = body + Vec3{0, 0, 2.0f * sc * dt};
                most = std::max(most, quest::length(e.step(f, true, body + Vec3{0, 0, 170}, body, sc, dt)));
            }
            CHECK(most == 0.0f, "a steady climb: nothing eased (%.3f)", most);
        }
        // the game puts him onto the wall: half a metre in one step: taken out, given back over 0.2 s
        {
            ViewEase e;
            Vec3 body{0, 0, 0};
            Vec3 first{0, 0, 0}, later{0, 0, 0};
            for (long f = 0; f < 40; f++) {
                if (f == 10) body = body + Vec3{50, 0, 0};
                const Vec3 ease = e.step(f, true, body + Vec3{0, 0, 170}, body, sc, dt);
                const Vec3 again = e.step(f, true, body + Vec3{0, 0, 170}, body, sc, dt);  // (asked twice a frame)
                CHECK(quest::length(ease - again) < 1e-4f, "asked twice in frame %ld: the same", f);
                if (f == 10) first = ease;
                if (f == 24) later = ease;
            }
            CHECK(std::fabs(first.x + 50) < 1e-3f, "the jump's step: the eyes stay (%.1f of -50)", first.x);
            CHECK(std::fabs(later.x) < 0.15f * 50 && std::fabs(later.x) > 0, "0.2 s later mostly given back (%.1f)",
                  later.x);
        }
        // his head joint jumps 30 cm against his body (an animation's cut): eased the same
        {
            ViewEase e;
            const Vec3 body{0, 0, 0};
            Vec3 at10{0, 0, 0};
            for (long f = 0; f < 20; f++) {
                const Vec3 head = f < 10 ? Vec3{0, 0, 170} : Vec3{0, 30, 160};
                const Vec3 ease = e.step(f, true, head, body, sc, dt);
                if (f == 10) at10 = ease;
            }
            CHECK(std::fabs(at10.y + 30) < 1e-3f && std::fabs(at10.z - 10) < 1e-3f, "the joint's jump taken out (%.1f %.1f)",
                  at10.y, at10.z);
        }
        // a launch (a new speed that goes on): only its first step is eased, the flight is his own
        {
            ViewEase e;
            Vec3 body{0, 0, 0};
            float later = 0;
            for (long f = 0; f < 40; f++) {
                if (f >= 10) body = body + Vec3{0, 0, 12.0f * sc * dt};  // 12 m/s from frame 10 on
                const Vec3 ease = e.step(f, true, body + Vec3{0, 0, 170}, body, sc, dt);
                if (f == 30) later = quest::length(ease);
            }
            CHECK(later < 0.02f * sc, "a launch: not held back as it flies (%.2f units after 0.3 s)", later);
        }
        // more than 1.2 m in one step (a respawn, a cut): taken as it is
        {
            ViewEase e;
            Vec3 body{0, 0, 0};
            float most = 0;
            for (long f = 0; f < 20; f++) {
                if (f == 10) body = body + Vec3{150, 0, 0};
                most = std::max(most, quest::length(e.step(f, true, body + Vec3{0, 0, 170}, body, sc, dt)));
            }
            CHECK(most == 0.0f, "1.5 m at once: a cut, not eased (%.2f)", most);
        }
        // turned off while easing: what is left runs out, nothing new is taken
        {
            ViewEase e;
            Vec3 body{0, 0, 0};
            float at59 = 1;
            for (long f = 0; f < 60; f++) {
                if (f == 10 || f == 14) body = body + Vec3{50, 0, 0};
                const Vec3 ease = e.step(f, f <= 12, body + Vec3{0, 0, 170}, body, sc, dt);
                if (f == 14) CHECK(std::fabs(ease.x) < 50, "off: the second jump not taken (%.1f)", ease.x);
                if (f == 59) at59 = quest::length(ease);
            }
            CHECK(at59 == 0.0f, "off: it runs out to nothing (%.3f)", at59);
        }
    }

    // =========================================================================================== 0.6.8 a push off the wall
    {
        const Vec3 out{-1, 0, 0};
        const auto pushes = [&](Vec3 a0, Vec3 a1, bool o0, bool o1, bool may) {
            PushOff p;
            const bool open[2] = {o0, o1};
            const Vec3 arm[2] = {a0, a1};
            return quest::length(p.step(open, arm, out, may, 10.0));
        };
        const Vec3 none{0, 0, 0};
        CHECK(pushes({-1.8f, 0, 0}, none, true, false, true) > 1.7f, "one open hand thrust at the wall at 1.8 m/s: a push");
        CHECK(pushes({-1.3f, 0, 0}, none, true, false, true) == 0, "... at 1.3 m/s: none");
        CHECK(pushes({-1.2f, 0, 0}, {-1.2f, 0.1f, 0}, true, true, true) > 1.5f, "both at 1.2 m/s each: a push, harder");
        CHECK(pushes({-1.2f, 0, 0}, {0, 0, 1.2f}, true, true, true) == 0, "one at 1.2, the other up the wall: none");
        CHECK(pushes({-1.0f, 0, 2.5f}, none, true, false, true) == 0, "a hand reaching up the wall fast: none");
        CHECK(pushes({1.8f, 0, 0}, none, true, false, true) == 0, "a hand drawn back from the wall: none");
        CHECK(pushes({-1.8f, 0, 0}, none, false, false, true) == 0, "a fist, a hold, a web or a hand far from the wall: none");
        CHECK(pushes({-1.8f, 0, 0}, none, true, false, false) == 0, "not on a wall (or a hold has him): none");
        CHECK(pushes({-1.8f, 0, 1.0f}, none, true, false, true) > 0, "out and a little up: a push");
        PushOff p;
        const bool open[2] = {true, false};
        Vec3 arm[2] = {{-2.0f, 0, 0}, none};
        int n = 0;
        for (int f = 0; f < 72; f++) n += quest::length(p.step(open, arm, out, true, 10.0 + f / 72.0)) > 0;
        CHECK(n == 1, "one long thrust: one push (%d)", n);
        arm[0] = {-0.2f, 0, 0};
        p.step(open, arm, out, true, 11.2);
        arm[0] = {-2.0f, 0, 0};
        CHECK(quest::length(p.step(open, arm, out, true, 11.25)) > 0, "the hand slowed, and thrust again: another");
        const Vec3 v = climb_throw(Vec3{-1.8f, 0, 0}, out, up, 1.0f);
        CHECK(v.x < -3.5f && v.z > 1.0f, "flown as a throw: out (%.1f) and a little up (%.1f)", v.x, v.z);
        CHECK(kPushNoWall >= 0.75 && kPushNoWall > kNoWall, "the game's wall not again for %.2f s after it", kPushNoWall);
    }

    // ================================= 0.6.8 (move47) no accidental hold or push: the hand frame by frame (HandSim, as tasm2vr)
    {
        const Vec3 wall_25{0.75f, 0, 1.4f}, wall_3{0.97f, 0, 1.4f}, wall_10{0.90f, 0, 1.4f};
        {  // a calm grip near the wall: the owner's "a grip near a wall takes the wall"
            HandSim h;
            h.p = wall_25;
            h.still(0.3, 0);
            h.still(0.3, 0.9f);
            CHECK(h.taken == 1 && h.latch.latched && h.offers == 0, "a calm grip 25 cm from the wall: it holds (%d)", h.taken);
        }
        {  // ... reached for at 1.2 m/s from 60 cm, the grip closed as it gets there
            HandSim h;
            h.p = {0.4f, 0, 1.4f};
            h.still(0.2, 0);
            h.move(wall_25, 1.2f, 0);
            h.still(0.3, 0.9f);
            CHECK(h.taken == 1 && h.offers == 0, "a reach for the wall and a grip there: a hold, no push (%d, %d)", h.taken,
                  h.offers);
        }
        {  // far from it
            HandSim h;
            h.p = {0.6f, 0, 1.4f};
            h.still(0.3, 0);
            h.still(0.3, 0.9f);
            CHECK(h.taken == 0 && !h.latch.latched, "a grip 40 cm from the wall: a fist");
        }
        {  // 0.6.10 (collide67; the owner's 0.6.9 "I can't climb walls anymore"): the palm right at the wall, 0 to 6 cm
            // off it (the touch's word "at a surface" or the near grip), a calm grip: a hold, in the air and from the ground
            for (const bool standing : {false, true}) {
                for (const float off : {0.0f, 0.02f, 0.04f, 0.06f}) {
                    HandSim h;
                    h.standing = standing;
                    h.p = {1.0f - off, 0, 1.4f};
                    h.still(0.3, 0);
                    h.still(0.3, 0.9f);
                    CHECK(h.taken == 1 && h.latch.latched && h.offers == 0, "%s, the palm %.0f cm off the wall, a grip: it "
                          "holds (%d, %d)", standing ? "on the ground" : "in the air", off * 100, h.taken, h.offers);
                }
            }
            // a grip with no surface seen at all (the touch has none: open air): a fist
            HandSim n;
            n.sn = {NAN, 0, 0};
            n.p = {0.9f, 0, 1.4f};
            n.still(0.3, 0);
            n.still(0.3, 0.9f);
            CHECK(n.taken == 0 && !n.latch.latched, "a grip with no surface seen: a fist (%d)", n.taken);
        }
        {  // a fight, the phone, a web: the fist, the phone and the web win
            const char* what[3] = {"in a fight", "the phone's grip (in this hand, or a new grip at the hip)", "a web's grip"};
            for (int k = 0; k < 3; k++) {
                HandSim h;
                h.fight = k == 0, h.phone = k == 1, h.web = k == 2;
                h.p = wall_25;
                h.still(0.3, 0);
                h.still(0.3, 0.9f);
                h.still(0.2, 0);
                h.move(wall_10, 2.2f, 0);
                h.still(0.4, 0);
                CHECK(h.taken == 0 && h.offers == 0, "%s: no hold and no push, near the wall (%d, %d)", what[k], h.taken,
                      h.offers);
            }
        }
        {  // a punch thrown at the wall, the fist made first, far from it: it stays a fist
            HandSim h;
            h.still(0.2, 0);
            h.still(0.05, 0.9f);
            h.move(wall_3, 3.5f, 0.9f);
            h.still(0.5, 0.9f);
            CHECK(h.taken == 0 && h.offers == 0, "a punch at the wall (the fist made first): a fist (%d, %d)", h.taken, h.offers);
        }
        {  // ... the fist closed on the way, 15 cm before the wall, the hand stopping by it
            HandSim h;
            h.still(0.2, 0);
            h.move({0.85f, 0, 1.4f}, 3.5f, 0);
            h.move(wall_10, 3.5f, 0.9f);
            h.still(0.5, 0.9f);
            CHECK(h.taken == 0, "a punch whose fist closes on the way, stopping near the wall: a fist (%d)", h.taken);
        }
        {  // ... the fist closed just as the hand stops 15 cm off it (its speed already down: the tenth of a second before)
            HandSim h;
            h.still(0.2, 0);
            h.move({0.85f, 0, 1.4f}, 3.5f, 0);
            h.still(0.5, 0.9f);
            CHECK(h.taken == 0, "a punch whose fist closes as it stops near the wall: a fist (%d)", h.taken);
            h.still(0.2, 0);
            h.still(0.3, 0.9f);
            CHECK(h.taken == 1, "... opened, and closed again with the hand still there: it holds (%d)", h.taken);
        }
        {  // ... from a calm hand by the wall, the fist closing as it is thrown (the latch's word of a moment ago is no hold)
            HandSim h;
            h.p = {0.72f, 0, 1.4f};
            h.still(0.3, 0);
            for (float v = 0.6f; v < 4.0f; v += 0.6f) {  // speeding up along it, the fist closed once it is past 2 m/s
                h.frame(h.p + Vec3{0, 0, -v / 72}, v > 2.2f ? 0.9f : 0);
            }
            h.still(0.4, 0.9f);
            CHECK(h.taken == 0, "a blow thrown from a calm hand beside the wall, the fist closing on the way: a fist (%d)",
                  h.taken);
        }
        {  // the ground he lands on, a top 25 cm under the hand in the air: no hold; right on it: as 0.6.7
            HandSim h;
            h.floor();
            h.p = {0.3f, 0, 0.25f};
            h.still(0.3, 0);
            h.still(0.3, 0.9f);
            CHECK(h.taken == 0, "in the air, a grip 25 cm over a top or the ground: a fist (%d)", h.taken);
            HandSim r;
            r.floor();
            r.p = {0.3f, 0, 0.005f};
            r.still(0.3, 0);
            r.still(0.3, 0.9f);
            CHECK(r.taken == 1, "in the air, right on a top: a hold, as 0.6.7 (%d)", r.taken);
            CHECK(!climb_near_wall({0, 0, 1}, {0, 0, 1}) && !climb_near_wall({0, 0, -1}, {0, 0, 1}) &&
                      climb_near_wall({-1, 0, 0}, {0, 0, 1}) && climb_near_wall({-0.8f, 0, 0.6f}, {0, 0, 1}) &&
                      !climb_near_wall({NAN, 0, 0}, {0, 0, 1}),
                  "near: a wall or a steep slope, never a floor, a top or a ceiling");
        }
        // ---- the push: once the thrust has ENDED with the hand still open
        {
            HandSim h;
            h.p = {0.5f, 0, 1.4f};
            h.still(0.2, 0);
            h.move(wall_10, 2.2f, 0);
            h.still(0.6, 0);
            CHECK(h.offers == 1 && h.offered.x < -1.6f && h.taken == 0,
                  "an open hand thrust at the wall at 2.2 m/s, kept open: one push, out of it (%d, %.2f)", h.offers,
                  h.offered.x);
            h.still(0.6, 0);
            h.move({0.5f, 0, 1.4f}, 0.8f, 0);
            h.still(0.2, 0);
            h.move(wall_10, 2.2f, 0);
            h.still(0.4, 0);
            CHECK(h.offers == 2, "... drawn back slowly and thrust again: another (%d)", h.offers);
        }
        {  // a reach at 1.8 m/s (a push's speed) whose grip closes 60 ms after it gets there: a hold, never a push
            HandSim h;
            h.p = {0.5f, 0, 1.4f};
            h.still(0.2, 0);
            h.move(wall_10, 1.8f, 0);
            h.still(0.06, 0);
            h.still(0.4, 0.9f);
            CHECK(h.offers == 0 && h.taken == 1, "a reach at 1.8 m/s, the grip closing 60 ms after: a hold, no push (%d, %d)",
                  h.offers, h.taken);
        }
        {  // ... a grip only half closed (0.4) then: no push either
            HandSim h;
            h.p = {0.5f, 0, 1.4f};
            h.still(0.2, 0);
            h.move(wall_10, 2.2f, 0);
            h.still(0.05, 0);
            h.still(0.4, 0.4f);
            CHECK(h.offers == 0, "a thrust whose grip squeezes halfway as it ends: no push (%d)", h.offers);
        }
        {  // a punch (the fist closed) at the wall: never a push
            HandSim h;
            h.p = {0.4f, 0, 1.4f};
            h.still(0.2, 0.9f);
            h.move(wall_10, 3.5f, 0.9f);
            h.still(0.4, 0.9f);
            h.still(0.4, 0);
            CHECK(h.offers == 0, "a punch at the wall: no push (%d)", h.offers);
        }
        {  // a web shot (the trigger) with the thrust, a slow reach, an arm swung far from the wall (a swing's, a run's arms)
            HandSim t;
            t.p = {0.5f, 0, 1.4f};
            t.still(0.2, 0, 0.9f);
            t.move(wall_10, 2.2f, 0, 0.9f);
            t.still(0.4, 0, 0.9f);
            CHECK(t.offers == 0, "a thrust with its trigger pulled (a web): no push (%d)", t.offers);
            HandSim s;
            s.p = {0.5f, 0, 1.4f};
            s.still(0.2, 0);
            s.move(wall_10, 1.0f, 0);
            s.still(0.4, 0);
            CHECK(s.offers == 0, "a slow reach (1 m/s): no push (%d)", s.offers);
            HandSim a;
            a.p = {-0.3f, 0, 1.2f};
            a.still(0.2, 0);
            for (int k = 0; k < 4; k++) {
                a.move({0.3f, 0.2f, 1.0f}, 3.0f, 0);
                a.still(0.15, 0);
                a.move({-0.3f, 0, 1.2f}, 3.0f, 0);
                a.still(0.15, 0);
            }
            CHECK(a.offers == 0, "open arms swung 70 cm and more from the wall (a swing, a run, a fall): no push (%d)", a.offers);
        }
        {  // a thrust that never ends (a steady sweep at the wall's side) is no push; one held long after: one push
            PushHand p;
            Vec3 out{0, 0, 0};
            int offers = 0;
            bool was = false;
            for (int f = 0; f < 72; f++) {
                const bool o = p.step(true, true, Vec3{-1.5f, 0, 0}, 10.0 + f / 72.0, out);
                offers += o && !was;
                was = o;
            }
            CHECK(offers == 0, "a steady 1.5 m/s for a second: no push (%d)", offers);
            PushHand q;
            q.step(true, true, Vec3{-2.0f, 0, 0}, 20.0, out);
            q.step(true, true, Vec3{-0.1f, 0, 0}, 20.02, out);
            CHECK(!q.step(true, true, Vec3{0, 0, 0}, 20.10, out), "ended 80 ms ago: not yet (the grip may still close)");
            CHECK(q.step(true, true, Vec3{0, 0, 0}, 20.15, out) && out.x < -1.9f, "ended 130 ms ago, open: the push");
            CHECK(q.step(true, true, Vec3{0, 0, 0}, 20.25, out), "... offered a moment (climb.cpp's steps)");
            CHECK(!q.step(true, true, Vec3{0, 0, 0}, 20.31, out), "... and no more");
            CHECK(!q.step(false, true, Vec3{-3.0f, 0, 0}, 21.0, out) && !q.step(true, false, Vec3{0, 0, 0}, 21.5, out),
                  "closed, or away from the wall: nothing");
        }
    }

    // =========================================================================================== 1.0.1 (item 55 a) onto the wall: told
    {
        struct Run {
            OntoWallWatch w;
            double t = 50;
            std::vector<OntoWallEvent> seen;
            void steps(int type, int n, bool holds = false, bool running = false, bool feet = false) {
                for (int i = 0; i < n; i++, t += 1.0 / 72.0) {
                    const OntoWallEvent e = w.step(type, t, holds, running, feet);
                    if (e.on) seen.push_back(e);
                }
            }
        };
        {  // the praised catch: swinging (19), a hand holds the wall in the air, AirToWall 100 ms, OnWall
            Run r;
            r.steps(19, 30), r.steps(20, 4, true), r.steps(31, 7, true), r.steps(26, 60, true);
            CHECK(r.seen.size() == 1 && r.seen[0].by == OntoBy::kHand && r.seen[0].air_to_wall && r.seen[0].from == 20 &&
                      std::fabs(r.seen[0].took - 7 / 72.0f) < 1e-3f,
                  "a swing caught by a hand: one entry, by the hand, through AirToWall for its 7 steps (%zu)", r.seen.size());
        }
        {  // the game's own (no hold yet), then the hand on the wall: the game's
            Run r;
            r.steps(20, 10), r.steps(31, 7), r.steps(26, 10), r.steps(26, 30, true);
            CHECK(r.seen.size() == 1 && r.seen[0].by == OntoBy::kGame && r.seen[0].air_to_wall, "the game's own way onto it");
        }
        {  // a wall run
            Run r;
            r.steps(32, 10, false, true), r.steps(31, 7, false, true), r.steps(26, 40, false, true);
            CHECK(r.seen.size() == 1 && r.seen[0].by == OntoBy::kRun && r.seen[0].from == 32, "a wall run onto it");
        }
        {  // from his feet: the hold drawn down asks the game's jump, then the air, AirToWall, OnWall
            Run r;
            r.steps(13, 20, true), r.steps(13, 3, true, false, true), r.steps(32, 30, true), r.steps(31, 7, true), r.steps(26, 30, true);
            CHECK(r.seen.size() == 1 && r.seen[0].by == OntoBy::kFeet && r.seen[0].from == 32 && r.seen[0].air_to_wall,
                  "from his feet by a hold: told as such");
            Run q;  // ... a jump asked long before is no longer his feet's
            q.steps(13, 3, true, false, true), q.steps(32, 200, true), q.steps(31, 7, true), q.steps(26, 10, true);
            CHECK(q.seen.size() == 1 && q.seen[0].by == OntoBy::kHand, "a hand 2.8 s after a jump from his feet: by the hand");
        }
        {  // the game's own ground-to-wall (its generic states 0 and 1, no AirToWall): straight into OnWall
            Run r;
            r.steps(13, 10), r.steps(0, 20), r.steps(1, 7), r.steps(26, 20);
            CHECK(r.seen.size() == 1 && !r.seen[0].air_to_wall && r.seen[0].from == 1 && r.seen[0].took == 0,
                  "the game's ground-to-wall: straight into OnWall, no AirToWall");
        }
        {  // on the wall and its own states (a turn, over the top, off it): no entry; off and back on: a new one
            Run r;
            r.steps(32, 5, true), r.steps(31, 7, true), r.steps(26, 20, true), r.steps(27, 10), r.steps(26, 10), r.steps(28, 40);
            r.steps(13, 30), r.steps(32, 20), r.steps(31, 7), r.steps(26, 5);
            CHECK(r.seen.size() == 2 && r.seen[0].by == OntoBy::kHand && r.seen[1].by == OntoBy::kGame,
                  "the wall's own states are no entry; off it and back: a new one (%zu)", r.seen.size());
            Run u;  // nothing told (menus, a cutscene): nothing under way
            u.steps(32, 5), u.steps(31, 3), u.steps(-1, 50), u.steps(26, 5);
            CHECK(u.seen.empty(), "the state not told between: no entry made up");
        }
        CHECK(std::string(onto_by_name(OntoBy::kFeet)).find("feet") != std::string::npos, "the log's names");
        // 1.0.1 (item 55 a, climb_from_feet_direct): lifted straight off his feet by a hold, then AirToWall and OnWall
        {
            struct Lift {
                OntoWallWatch w;
                double t = 50;
                std::vector<OntoWallEvent> seen;
                void steps(int type, int n, bool holds, bool feet_jump, bool lift) {
                    for (int i = 0; i < n; i++, t += 1.0 / 72.0) {
                        const OntoWallEvent e = w.step(type, t, holds, false, feet_jump, lift);
                        if (e.on) seen.push_back(e);
                    }
                }
            };
            Lift r;  // straight on: no jump asked, the game's way off his feet (32), AirToWall, OnWall
            r.steps(13, 20, true, false, false), r.steps(13, 4, true, false, true), r.steps(32, 3, true, false, false);
            r.steps(31, 7, true, false, false), r.steps(26, 30, true, false, false);
            CHECK(r.seen.size() == 1 && r.seen[0].by == OntoBy::kFeetDirect && r.seen[0].from == 32 && r.seen[0].air_to_wall,
                  "from his feet straight on: told as such (%zu)", r.seen.size());
            CHECK(std::string("vr: 1.0.1 climb: onto the wall by ") + onto_by_name(OntoBy::kFeetDirect) ==
                      "vr: 1.0.1 climb: onto the wall by a hand from his feet: straight on (no jump)",
                  "the log line's words: %s", onto_by_name(OntoBy::kFeetDirect));
            Lift q;  // the lift, then the game kept him on his feet: its jump as before (the newer): told as the jump
            q.steps(13, 11, true, false, true), q.steps(13, 3, true, true, false), q.steps(32, 30, true, false, false);
            q.steps(31, 7, true, false, false), q.steps(26, 10, true, false, false);
            CHECK(q.seen.size() == 1 && q.seen[0].by == OntoBy::kFeet, "a lift, then the jump as before: by the jump");
            Lift u;  // a lift long before: by the hand
            u.steps(13, 4, true, false, true), u.steps(32, 200, true, false, false), u.steps(31, 7, true, false, false);
            u.steps(26, 10, true, false, false);
            CHECK(u.seen.size() == 1 && u.seen[0].by == OntoBy::kHand, "a hand 2.8 s after a lift from his feet: by the hand");
        }
    }

    // =========================================================================================== 1.0.1 (item 55 a) FeetLift
    {
        const double s = 1.0 / 72.0;
        {  // Off: exactly 1.0.0's (the jump whenever the holds are drawn down; nothing kept)
            FeetLift f;
            bool same = true;
            for (int i = 0; i < 400; i++) {
                const bool drawn = (i / 7) % 3 != 0, wall = (i / 5) % 2 == 0;
                const FeetHold h = f.step(false, drawn, wall, 10 + i * s);
                same = same && h == (drawn ? FeetHold::kJump : FeetHold::kNone);
            }
            CHECK(same && f.lifts == 0 && f.jumps == 0 && f.since < 0 && !f.failed, "Off: the jump whenever drawn down, as 1.0.0");
        }
        {  // On: a wall's hold drawn down lifts him; not drawn down: nothing yet
            FeetLift f;
            CHECK(f.step(true, false, true, 20.0) == FeetHold::kNone && f.lifts == 0, "On: a hold not drawn down: nothing");
            CHECK(f.step(true, true, true, 20.0 + s) == FeetHold::kLift && f.lifts == 1, "On: drawn down on a wall: the lift");
            // ... it goes on while he is on his feet, drawn down or no longer (he rises to his hands), for kFeetLiftWait
            int lift = 0;
            double t = 20.0 + 2 * s;
            for (; t <= 20.0 + s + kFeetLiftWait + 1e-9; t += s) lift += f.step(true, t < 20.05, true, t) == FeetHold::kLift;
            CHECK(lift == static_cast<int>(kFeetLiftWait / s), "On: lifting for %.2f s on his feet (%d steps)", kFeetLiftWait,
                  lift);
            // ... then the game kept him there: the jump as before for these holds
            CHECK(f.step(true, true, true, t) == FeetHold::kJump && f.failed && f.jumps == 1, "kept on his feet: the jump");
            CHECK(f.step(true, true, true, t + s) == FeetHold::kJump && f.step(true, false, true, t + 2 * s) == FeetHold::kNone &&
                      f.lifts == 1, "... and no lift again for these holds");
            f.off();  // off his feet, or let go
            CHECK(f.step(true, true, true, t + 3 * s) == FeetHold::kLift && f.lifts == 2, "off his feet or let go: a lift again");
        }
        {  // On: a hold on no wall (a top, a rail): the jump as before
            FeetLift f;
            CHECK(f.step(true, true, false, 30.0) == FeetHold::kJump && f.lifts == 0, "On, a hold on no wall: the jump");
            CHECK(f.step(true, true, true, 30.0 + s) == FeetHold::kLift, "... a hand then on a wall: the lift");
        }
        CHECK(kFeetLiftWait >= 0.1 && kFeetLiftWait <= 0.2, "the wait before the jump as before: %.2f s (the game needs 50 ms)",
              kFeetLiftWait);
    }

    // 1.0.1 (rev_move) a snap turn with both hands on a wall: he keeps it, however wide his arms are (the farther hand may let go)
    for (const float span : {0.3f, 0.7f, 0.9f, 1.1f, 1.4f}) {
        for (const float deg : {45.0f, 90.0f, -90.0f}) {
            ClimbState s;
            ClimbIn in;
            Vec3 at{0, 0, 0};
            const float a = deg / 57.29578f;
            const Vec3 was[2] = {{-span / 2, 0.5f, 1.6f}, {span / 2, 0.5f, 1.8f}};
            for (int h = 0; h < 2; h++) {
                in.hold[h].on = true, in.hold[h].id = h + 1, in.hold[h].n = {0, -1, 0};
                in.hold[h].anchor = was[h];
                in.hold[h].hand = {was[h].x * std::cos(a) - was[h].y * std::sin(a), was[h].x * std::sin(a) + was[h].y * std::cos(a), was[h].z};
            }
            for (int i = 0; i < 60; i++) {
                in.turned = i < static_cast<int>(kClimbTurned * 36);
                climb_step(s, at, in, 1.0f / 36.0f);
                for (int h = 0; h < 2; h++) in.hold[h].on = in.hold[h].on && !s.slip[h];
                at = at + Vec3{s.move.x, 0, s.move.z} * (1.0f / 36.0f);
            }
            CHECK(in.hold[0].on || in.hold[1].on, "hands %.1f m apart, a %.0f degree snap turn: he falls off the wall", span, deg);
            if (span < 0.8f) CHECK(in.hold[0].on && in.hold[1].on, "hands %.1f m apart, a %.0f degree snap turn: a hand lets go", span, deg);
        }
    }

    printf("climb_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad == 0 ? 0 : 1;
}
