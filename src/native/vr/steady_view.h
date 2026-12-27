// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 96; the owner: "the camera moves alot by itself like up and down, lower and up, during combat", wants it as in Arkham
// Shadow: the head still): the view held still on the player's behalf (option steady_view).
//
// Until now the eyes hung on his ANIMATED head joint, only its shake steadied: in the owner's logs that joint is 1.54 m over his place
// as he stands and anything from 0.5 to 2.6 m in a fight (guard, ducks, lunges, kicks, flips), and the view went along. Held, the eyes
// are over his PLACE in the world (what the game moves him by: a step, a dash at an enemy, a jump) at the height his head has when he
// stands calm; to that comes, as ever, what the player's own head really does. His body is brought under the eyes (skin_ik.cpp: Targets
// bob and steady): his knees straighten, his trunk stays under his head, the kicks and steps stay the game's.
//
//  - his calm height is learned while he stands and does nothing (154.5 units, the logs' own, until then): in the game's units, his body
//    is as big whatever the World size (review98: in the room's metres it was 77 units over his head at 150);
//    Learned once in 2 s of standing; from then on his idle's breath and fidgets hardly touch it (review98: followed over half a
//    second they went into the held eyes, up to 17 cm); another body's height (5 cm off for 10 s on end) is gone over to gently;
//  - up and down his place is followed steadied (a kerb, a stair: no jolt), a fall or a jump with no lag to speak of;
//  - on and off over kIn seconds, never a jolt; a step of his place no walk makes (the game puts him at an enemy) is eased (ViewEase); a
//    dash that stops dead is not (review98: the eyes went on up to 23 cm past him and came back);
//  - several builds of the camera in a frame give the same answer for the same joint (the state steps once a frame).
// Pure (tests/steady_view_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>

#include "vr/climb_physics.h"

namespace tvr {

// (review98) On his feet, for the view: a kerb, a stair, a hop and a common jump take him off the ground for a moment, and at each the held eyes
// fell to his running head (15 to 30 cm) and rose again. So it goes on for kAir s in the air; longer (a fall, a dive), a web, a wall: his own way.
struct SteadyFeet {
    static constexpr double kAir = 1.2;
    double at = -10;
    bool step(bool feet, bool air, bool own_way, double now) {
        if (own_way) at = -10;
        else if (feet) at = now;
        return !own_way && (feet || (air && now - at < kAir));
    }
};

struct SteadyView {
    static constexpr float kCalm = 154.5f, kCalmLeast = 135.0f, kCalmMost = 175.0f;  // game units: his head joint over his place, standing
    static constexpr float kIn = 0.35f, kLearn = 0.5f, kLearnAfter = 0.4f;          // s
    static constexpr float kLearnFirst = 2.0f, kLearnSlow = 15.0f, kIdle = 1.5f;     // s of learning; s after it, and units it counts at most
    static constexpr float kOther = 5.0f, kOtherAfter = 10.0f, kOtherSpeed = 8.0f;  // another body: units off, s on end; units a second to it
    static constexpr float kFollow = 0.22f, kFollowSpeed = 0.024f;                  // his place's height: alpha, beta (a frame of 72)
    static constexpr float kCut = 1.2f;                                             // m in a frame: another place, taken as it is

    struct In {
        long frame = 0;
        float dt = 1.0f / 72.0f, scale = 100;
        bool held = false;  // the view is to be held now
        bool calm = false;  // he stands and does nothing (his height may be learned)
        quest::Vec3 joint, place, up{0, 0, 1};
        quest::Vec3 loose;  // where the eyes would hang without this (the joint, its shake steadied)
    };
    struct Out {
        quest::Vec3 head;   // where they hang
        float part = 0;     // how much it is held, 0..1
    };

    Out step(const In& i) {
        using namespace climb_detail;
        const float ul = quest::length(i.up);
        if (!finite(i.joint) || !finite(i.place) || !finite(i.loose) || !(i.scale > 1e-3f) || !(ul > 0.5f)) return {i.loose, 0};
        if (i.frame != frame_) {
            if (pending_ && i.frame - frame_ <= 3 && i.frame > frame_) was_ = now_;
            else was_ = State{};
            frame_ = i.frame;
        }
        const quest::Vec3 up = i.up * (1.0f / ul);
        const auto along = [&](const quest::Vec3& v) { return v.x * up.x + v.y * up.y + v.z * up.z; };
        const float dt = std::clamp(i.dt, 1.0f / 240.0f, 0.1f), z = along(i.place), h = along(i.joint - i.place);
        State s = was_;
        const bool first = !s.have;
        // his calm height
        s.calm_for = i.calm && h > kCalmLeast && h < kCalmMost ? s.calm_for + dt : 0;
        const float off = h - calm_;
        s.other = s.calm_for > 0 && std::fabs(off) > (s.other > kOtherAfter ? 0.5f : kOther) ? s.other + dt : 0;
        if (i.frame != learned_frame_) {
            learned_frame_ = i.frame;
            if (s.calm_for > kLearnAfter) {
                if (learned_for_ < kLearnFirst) calm_ += off * (1.0f - std::exp(-dt / kLearn)), learned_for_ += dt;
                else if (s.other > kOtherAfter) calm_ += std::clamp(off, -kOtherSpeed * dt, kOtherSpeed * dt);
                else calm_ += std::clamp(off, -kIdle, kIdle) * (1.0f - std::exp(-dt / kLearnSlow));
            }
        }
        // his place's height, steadied
        if (!s.have || std::fabs(z - s.z) > kCut * i.scale) {
            s.z = z, s.speed = 0;
        } else {
            const float n = dt * 72.0f, a = 1.0f - std::pow(1.0f - kFollow, n), pred = s.z + s.speed * n, r = z - pred;
            s.z = pred + a * r;
            s.speed += kFollowSpeed * r * std::min(n, 2.0f);
        }
        s.have = true;
        // on and off
        // (review98: the first frame after a cutscene, a menu, a loading: there is nothing to come from, it stands where it will be held)
        s.w = first ? (i.held ? 1.0f : 0.0f) : std::clamp(s.w + (i.held ? dt : -dt) / kIn, 0.0f, 1.0f);
        const quest::Vec3 go = s.moved ? i.place - s.at : quest::Vec3{0, 0, 0};
        const bool stops = quest::length(go) < 0.5f * quest::length(s.go);
        s.at = i.place, s.go = go, s.moved = true;
        const quest::Vec3 slip = ease_.step(i.frame, s.w > 0 && !stops, i.place, i.place, i.scale, dt);
        now_ = s;
        pending_ = true;
        const float part = s.w * s.w * (3.0f - 2.0f * s.w);
        if (part <= 0) return {i.loose, 0};
        const quest::Vec3 held = i.place + up * (s.z - z + calm_) + (slip - up * along(slip));
        return {i.loose + (held - i.loose) * part, part};
    }
    float calm() const { return calm_; }  // game units

private:
    struct State {
        bool have = false;
        float z = 0, speed = 0, w = 0, calm_for = 0, other = 0;
        bool moved = false;
        quest::Vec3 at{0, 0, 0}, go{0, 0, 0};  // his place last frame, and what it moved then
    };
    State was_, now_;
    ViewEase ease_;
    long frame_ = -1000, learned_frame_ = -1000;
    bool pending_ = false;
    float calm_ = kCalm, learned_for_ = 0;
};

}  // namespace tvr
