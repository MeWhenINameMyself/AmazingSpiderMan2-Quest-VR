// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (items 80, 101): the Green Goblin's glider. The owner: a click "just summons the glider ... then from there it works as it needs", and
// again to send it off (the left stick's click, his newest word); "more feet based, so probably having it work based on head direction and
// stick". ability_play.inl hears the press; here is what the board does then: it sweeps in and comes up under his feet (on the street, in a jump, in
// a fall), carries him, and goes. The FEET ride, HEAD and MOVE STICK fly, the hands stay free. The head steers only while the stick is
// pushed: let go of it and the board slows, hovers, and he looks round and fights without it turning. swing_drive.cpp steps it as his
// speed in the air, so walls and the ground are the game's. Pure: tests/glider_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>

#include "vr/glide_flight.h"

namespace tvr::glider {

using glide::cross3;
using glide::dot3;
using quest::Vec3;

constexpr float kComes = 0.70f, kSoonest = 0.22f, kGoes = 1.10f;  // s from the click to his feet on it (sooner when the street is near); until it is out of sight
constexpr float kLift = 0.45f, kLiftMost = 1.20f;    // m the board floats over the street under his feet; at most, where the game will not have him so low
constexpr float kAheadS = 0.35f;                     // s of his way it feels the ground before him
constexpr float kWallBrake = 38.0f, kWallRoom = 0.75f;  // m/s2 before a wall; m from his middle to it as he stops
constexpr float kCruise = 24.0f, kBoost = 46.0f, kBack = 7.0f, kSide = 13.0f;  // m/s with the stick all the way
constexpr float kGo = 20.0f, kGoBoost = 32.0f, kBrake = 26.0f, kCoast = 9.0f;  // m/s2: his speed grows, ... with the boost, brakes, stick let go
constexpr float kLevel = 0.13f, kSteep = 1.05f;      // rad: a look this near to level flies level; from kSteep on all the way up or down
constexpr float kUpMost = 0.80f;                     // of his speed, straight up at most (down: all of it)
constexpr float kTurnSlow = 3.0f, kTurnFast = 1.25f; // rad/s at a walk's pace, at kBoost
constexpr float kCatch = 45.0f, kCatchMost = 95.0f;  // m/s2: out of a fall, softly; and when the street is near
constexpr float kBankMost = 0.62f, kNoseMost = 0.50f;  // rad, the board's own (his view never leans by it)

enum Where { kAway, kComing, kRiding, kGoing };
// What the frame asks of the drive (swing_drive.h DriveAsk). `calls` and `leaves` go up by one with each call and each send-off.
struct Ask {
    int calls = 0, leaves = 0;
    float hop = 0;                    // m/s up as he goes off it (A: a jump), with `leaves`
    bool body = false;                // In.body
    float x = 0, y = 0, lean = 0, crouch = 0;
    bool boost = false;
    float look[3] = {0, 0, 0};        // where he looks, world, unit
    float chest[3] = {0, 0, 0};       // the way his chest is (first person), 0 not known
};
enum Why { kNoWhy, kAsked, kFilm, kWeb, kWallHand, kWillNotRise, kNoHim };
// What the drive says back.
struct Told {
    Where where = kAway;
    float t = 0, comes = 0;           // s in this state; s it takes to his feet
    Vec3 nose{0, 1, 0}, off, v;       // world, unit; m from his feet; m/s
    float turn = 0, bank = 0, tip = 0, push = 0, height = NAN, lift = 0;  // (lift: m it floats)
    bool caught = false;              // it met him in a fall
    bool jump = false;                // he stands: the game's own jump, now, and it takes him
    Why why = kNoWhy;                 // ... he is off it
    int rides = 0;                    // begun, since the start (each a new number)
    long jumps = 0, landed = 0, walls = 0, others = 0, blind = 0;  // this ride: jumps asked for; times the game set him down; steps at a
                                                                   // wall; in a state of the game's own (a blow); with no ray under him
    float metres = 0, fastest = 0, hardest = 0, lowest = 1e9f;     // m flown, m/s, m/s2, m over the street
};
struct In {
    Vec3 up{0, 0, 1}, look{0, 1, 0};  // the world's, unit; where he looks, unit
    Vec3 chest;                       // the way his chest is, 0 not known: hovering, the board comes round under him once he has turned far
    float right = 1;                  // +1: the world's axes are right-handed, -1: not (glide_flight.h In)
    float x = 0, y = 0;               // the move stick, -1 .. 1: right, forward
    bool boost = false;               // claims.h boost_push
    float lean = 0;                   // -1 .. 1: his head off the board's middle to the right (option glider_lean), 0 none
    float crouch = 0;                 // 0 .. 1
    float height = 1e9f;              // m from his feet to what is under him
    float ahead = 1e9f;               // ... to what is under the place he comes to in kAheadS (below 0: higher than his feet)
    float lift = kLift;               // m to float over it
    Vec3 wall;                        // what he touches, facing this way (unit), 0 none
    Vec3 before;                      // a wall on his way, facing this way (unit), 0 none ...
    float before_m = 1e9f;            // ... m from his middle to it, straight at it
    bool body = false;                // the game holds him (a film, a QTE, indoors): the board cannot be here
};
struct Glider {
    Where where = kAway;
    float t = 0, comes = kComes;      // s in this state; s it takes to his feet this time
    Vec3 v;                           // m/s, world: his, while he rides
    Vec3 nose{0, 1, 0};               // the board's way on the level, unit
    float turn = 0;                   // rad/s to the right, as of the last step
    float bank = 0, tip = 0;          // the board's, rad: right side down; nose up
    float push = 0;                   // 0 .. 1 how hard the jets work (sound, haptics, flame)
    Vec3 off;                         // m from his feet, while it comes or goes
    Vec3 from, bow;                   // the way it takes there
    bool caught = false;              // it met him in a fall: that wears off softly
    float caught_t = 0;
    bool about = false;               // it comes round after his chest
    bool rides() const { return where == kRiding; }
    bool here() const { return where != kAway; }

    static Vec3 level(const Vec3& a, const Vec3& up) { return a - up * dot3(a, up); }
    static Vec3 unit(const Vec3& a, const Vec3& other) { const float l = quest::length(a); return l > 1e-4f ? a * (1 / l) : other; }

    // The click. False: not now (`in.body`). On its way already: it turns back.
    // `his`: his speed now (m/s): out of a fast fall near the street it is there in time.
    bool call(const In& in, const Vec3& his) {
        if (in.body) return false;
        if (where == kComing) return leave(in), true;
        if (where == kRiding) return true;
        nose = unit(level(in.look, in.up), nose);
        const Vec3 aside = cross3(in.up, nose) * in.right;  // (his left)
        // behind him, in over his shoulder's side; from below in the air, low over the street on the ground
        const bool air = in.height > 2.5f;
        from = where == kGoing ? off : nose * -15.0f + aside * 5.0f + in.up * (air ? -7.0f : 2.2f);
        bow = aside * -2.2f + in.up * (air ? -1.5f : 0.0f);
        // (in the air: well before the street, by the time his fall leaves him; standing, or high up: its full way)
        const float fall = glide::sound(his) ? -dot3(his, in.up) : 0.0f, high = std::clamp(in.height, 0.0f, 500.0f);
        const float left = (std::sqrt(std::max(0.0f, fall * fall + 2 * 20.0f * high)) - fall) / 20.0f;
        comes = in.height > 0.6f ? std::clamp(0.40f * left, kSoonest, kComes) : kComes;
        off = from, where = kComing, t = 0, push = 1, turn = 0;
        return true;
    }
    void leave(const In& in) {
        if (where == kAway || where == kGoing) return;
        const Vec3 aside = cross3(in.up, nose) * in.right;
        from = where == kComing ? off : Vec3{};
        bow = nose * 26.0f + aside * 9.0f + in.up * 11.0f;
        off = from, where = kGoing, t = 0, push = 1;
    }
    // His speed as he steps off: all of it in the air; on the street he is set down, no more than a run's.
    Vec3 parting(const In& in) const {
        if (in.height > 1.6f) return v;
        const Vec3 l = level(v, in.up);
        const float s = quest::length(l);
        return s > 6.0f ? l * (6.0f / s) : l;
    }

    // One step. `his`: his own speed now (m/s): the ride begins with it.
    void step(const In& in, const Vec3& his, float dt) {
        if (where == kAway || !(dt > 0)) return;
        dt = std::min(dt, 0.05f);
        t += dt;
        if (in.body && where != kGoing) leave(in);
        if (where == kComing) {
            const float s = std::min(1.0f, t / comes), k = 1 - s, ease = k * k * (1 + 0.6f * s);
            off = from * ease + bow * (4 * s * k * k);
            nose = unit(nose + (unit(level(in.look, in.up), nose) - nose) * std::min(1.0f, 6 * dt), nose);
            bank = 0.55f * k * std::sin(3.14159265f * s), tip = 0.20f * k;
            if (s >= 1) {
                where = kRiding, t = 0, off = Vec3{}, turn = 0;
                v = glide::sound(his) ? his : Vec3{};
                caught = dot3(v, in.up) < -4.0f, caught_t = 0;
            }
            return;
        }
        if (where == kGoing) {
            const float s = std::min(1.0f, t / kGoes);
            off = from * (1 - s) + bow * (s * s), bank += (-0.5f - bank) * std::min(1.0f, 5 * dt), tip += (0.35f - tip) * std::min(1.0f, 5 * dt);
            if (s >= 1) where = kAway, push = 0;
            return;
        }
        ride(in, dt);
    }

  private:
    static float past(float x, float dead) { return std::fabs(x) <= dead || !std::isfinite(x) ? 0.0f : (x - std::copysign(dead, x)) / (1 - dead); }
    void ride(const In& in, float dt) {
        const Vec3 left = cross3(in.up, nose) * in.right;
        float x = past(in.x, 0.15f), y = past(in.y, 0.15f);
        const float m = std::sqrt(x * x + y * y);
        if (m > 1) x /= m, y /= m;
        const bool on = y > 0 || in.boost, any = on || y < 0 || x != 0;
        const float ahead = in.boost ? std::max(y, 1.0f) : std::max(0.0f, y);
        const float speed = quest::length(v), fast = std::clamp(speed / kBoost, 0.0f, 1.0f);

        // ---- round: the nose comes after his look, only while he pushes on; the lean helps on the way
        const Vec3 l = level(in.look, in.up);
        const float ll = quest::length(l), most = kTurnSlow + (kTurnFast - kTurnSlow) * std::sqrt(fast);
        float want = 0;
        if (on && ll > 0.10f) {
            const float r = -dot3(l, left) / ll, f = dot3(l, nose) / ll, err = std::atan2(r, f);  // (to the right)
            want = std::copysign(std::min(most * std::clamp(0.35f + ahead, 0.0f, 1.0f), 5.0f * std::fabs(err)), err);  // (it eases into his look: no swinging past it)
        }
        // hovering his feet cannot turn on it: past 50 degrees off his chest it comes round slowly, to 17
        const Vec3 cl = level(in.chest, in.up);
        const float c = quest::length(cl);
        if (!on && speed < 9.0f && c > 0.3f) {
            const float off = std::atan2(-dot3(cl, left) / c, dot3(cl, nose) / c);
            about = std::fabs(off) > (about ? 0.30f : 0.87f);
            if (about) want = std::copysign(std::min(1.5f, 0.35f + 1.6f * (std::fabs(off) - 0.30f)), off);
        } else {
            about = false;
        }
        if (speed > 3) want += 0.75f * std::clamp(in.lean, -1.0f, 1.0f) * std::min(1.0f, speed / 14.0f);
        turn += (want - turn) * (1 - std::exp(-dt / 0.085f));
        const float a = turn * dt;
        nose = unit(level(nose * std::cos(a) - left * std::sin(a), in.up), nose);

        // ---- the speed he asks for
        const Vec3 side = cross3(in.up, nose) * -in.right;
        const float lookup = std::asin(std::clamp(dot3(in.look, in.up), -1.0f, 1.0f));
        const float k = std::clamp((std::fabs(lookup) - kLevel) / (kSteep - kLevel), 0.0f, 1.0f);
        const float slope = on ? std::copysign(k * (lookup > 0 ? kUpMost : 1.0f), lookup) : 0.0f;
        const float top = (in.boost ? kBoost : kCruise) * (1 + 0.15f * std::clamp(in.crouch, 0.0f, 1.0f));
        Vec3 ask = side * (x * kSide);
        if (on) ask = ask + (nose * std::sqrt(1 - slope * slope) + in.up * slope) * (top * ahead);
        else if (y < 0) ask = ask + nose * (y * kBack);
        // over the street: never lower than it floats; a dive flattens out in time
        const float h = std::min(in.height, std::max(in.ahead, -2.2f)) - in.lift;  // (a car or a kerb before him: over it in time)
        const float down = -dot3(ask, in.up);
        if (h < 60) {
            const float ahead_of_it = h - 0.12f * std::max(0.0f, -dot3(v, in.up));  // (what his speed does before it bends)
            const float may = ahead_of_it > 0 ? std::sqrt(2 * 24.0f * ahead_of_it) : 0.0f;
            float want_down = h < 0 ? std::max(-8.0f, h * 6.0f) : std::min(down, may);
            if (h > 0 && h < 0.8f && slope == 0) want_down = std::max(want_down, h * 3.0f);  // (it settles at its height over the street)
            if (on && slope < 0 && down > want_down) {  // a dive that ends at the street goes on along it, as fast
                const float all = top * ahead, had = all * std::sqrt(1 - slope * slope), still = std::max(0.0f, want_down);
                ask = ask + nose * (std::sqrt(std::max(0.0f, all * all - still * still)) - had);
            }
            ask = ask + in.up * (down - want_down);
        }

        // before a wall: only as fast at it as it can still stop; along it as fast as ever
        const float room = std::max(0.0f, in.before_m - kWallRoom - 0.05f * std::max(0.0f, -dot3(v, in.before)));
        const float at_it = std::sqrt(2 * kWallBrake * room), into_it = -dot3(ask, in.before);
        if (into_it > at_it) ask = ask + in.before * (into_it - at_it);

        // ---- and how it gets there
        const Vec3 d = ask - v;
        const float dl = quest::length(d);
        const bool slower = quest::length(ask) < speed;
        float g = in.boost ? kGoBoost : !any ? kCoast + 0.5f * speed : slower ? kBrake : kGo;
        g += 22.0f * std::fabs(turn) * fast;  // (round a curve the board holds: it does not slide out)
        const float fall = -dot3(v, in.up);
        float up_most = std::max(g, 16.0f);
        if (caught) {  // out of a fall: softly, harder only when the street is near
            caught_t += dt;
            const float ease = std::min(1.0f, caught_t / 0.20f), need = h > 0.3f ? fall * fall / (2 * h) : kCatchMost;
            up_most = std::clamp(std::max(kCatch * ease, need * 1.15f), 10.0f, kCatchMost);
            if (fall < 1.0f) caught = false;
        } else if (fall > 0 && h > 0.2f) {
            up_most = std::clamp(fall * fall / (2 * h) * 1.15f, up_most, kCatchMost);
        } else if (h <= 0.2f) {
            up_most = kCatchMost;
        }
        if (dl > 1e-4f) {
            const float du = dot3(d, in.up);
            const Vec3 dh = d - in.up * du;
            const float hl = quest::length(dh), ease = 1 - std::exp(-dt / 0.12f);  // (the last bit eases in: no jerk at its end)
            v = v + dh * std::min(ease, hl > 1e-4f ? g * dt / hl : 1.0f) + in.up * std::clamp(du * ease, -std::max(g, 16.0f) * dt, up_most * dt);
        }
        if (const float into = -dot3(v, in.before); into > at_it) v = v + in.before * std::min(into - at_it, 1.6f * kWallBrake * dt);
        if (const float into = dot3(v, in.wall); into < 0) v = v - in.wall * into;  // along a wall, never into it

        // ---- how the board lies, how hard it works
        const float to_bank = std::clamp(turn * (0.10f + 0.30f * std::min(1.0f, speed / 25.0f)) + 0.22f * x + 0.10f * in.lean, -kBankMost, kBankMost);
        const float climb = speed > 1 ? dot3(v, in.up) / speed * std::min(1.0f, speed / 10.0f) : 0.0f;
        const float gain = (dot3(ask, nose) - dot3(v, nose)) / kCruise;
        const float to_tip = std::clamp(0.42f * climb - 0.16f * std::clamp(gain, -1.0f, 1.0f), -kNoseMost, kNoseMost);
        const float soft = 1 - std::exp(-dt / 0.16f);
        bank += (to_bank - bank) * soft, tip += (to_tip - tip) * soft;
        const float work = std::clamp(0.18f + 0.5f * fast + 0.45f * std::clamp(dl / 20.0f, 0.0f, 1.0f) + (in.boost ? 0.35f : 0.0f), 0.0f, 1.0f);
        push += (work - push) * (1 - std::exp(-dt / 0.10f));
    }
};

// The jets: how loud, how high (VrSound.jet): `push` 0 .. 1, his speed (m/s), m from his feet.
inline void jet_sound(float push, float speed, float far, float& gain, float& rate) {
    if (!std::isfinite(push + speed + far)) return void(gain = 0);
    push = std::clamp(push, 0.0f, 1.0f);
    const float fast = std::clamp(speed / kBoost, 0.0f, 1.0f);
    gain = std::min(1.0f, (0.16f + 0.52f * push + 0.12f * fast) / (1.0f + 0.10f * std::max(0.0f, far)));
    rate = 0.72f + 0.46f * push + 0.22f * fast;
}

}  // namespace tvr::glider
