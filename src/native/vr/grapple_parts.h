// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 104): the grapple gun's moving parts, each where it is this moment (vr/grapple.h's state on grapple_model.h's
// shapes): for the frame (vr/grapple_play.inl) and for the pictures (tests/grapple_gl_test.cpp), so that both see the same gun. Pure.
#include "vr/grapple.h"
#include "vr/grapple_model.h"

namespace tvr::grapple {

enum Mesh : int { kFrame = 0, kTrigger, kReel, kHook, kClaw, kGrit, kMeshes };
struct Part {
    int mesh = kFrame;
    bool far = false;  // the hook's: a group of its own once it has left the muzzle
    Pose at;
    float size = 1;
};
constexpr int kMostParts = 7;

inline PropMesh mesh_of(int k) {
    namespace m = grapple_model;
    return k == kFrame ? m::frame() : k == kTrigger ? m::trigger() : k == kReel ? m::reel() : k == kHook ? m::hook() : k == kClaw ? m::claw() : m::grit();
}
inline Pose on(const Pose& at, const Vec3& off, float size = 1) {
    return Pose{at.position + quest::rotate(at.orientation, off * size), at.orientation};
}
inline Vec3 muzzle_of(const Pose& gun, float size) { return on(gun, Vec3{0, grapple_model::kBarrelY, grapple_model::kMuzzleZ}, size).position; }

// `gun`, `size`: in_hand; `trigger` 0..1. The parts' number.
inline int parts(const Gun& g, const Pose& gun, float size, float trigger, double now, Part out[kMostParts]) {
    namespace m = grapple_model;
    int n = 0;
    out[n++] = Part{kFrame, false, gun, size};
    out[n++] = Part{kTrigger, false, on(gun, Vec3{0, 0, std::clamp(trigger, 0.0f, 1.0f) * m::kTriggerBack}, size), size};
    Pose reel = on(gun, Vec3{0, m::kReelY, m::kReelZ}, size);
    reel.orientation = reel.orientation * quest::Quat{std::sin(g.drum / 2), 0, 0, std::cos(g.drum / 2)};
    out[n++] = Part{kReel, false, reel, size};
    const bool gone = g.flown();
    const Vec3 muzzle = muzzle_of(gun, size), way = g.hook(muzzle) - muzzle;
    const float far = quest::length(way), hs = gone ? size * Gun::size(far) : size;
    const float roll = g.line == kFlies ? static_cast<float>(now - g.shot_at) * 7.0f : g.line == kBites ? static_cast<float>(g.bit_at - g.shot_at) * 7.0f : 0.0f;
    // (its point is where the line holds; in the muzzle its shaft is in it)
    Pose hook = gone ? hook_pose(g.hook(muzzle), way, gun, far < 0.12f, roll) : on(gun, Vec3{0, m::kBarrelY, m::kMuzzleZ + m::kHookIn}, size);
    if (gone) hook = on(hook, Vec3{0, 0, std::min(far, 0.075f * hs)});
    out[n++] = Part{kHook, gone, hook, hs};
    for (int k = 0; k < 3; k++) {
        const float a = 2.0943951f * static_cast<float>(k) + 1.5707963f, open = g.claws * m::kClawOpen;
        const quest::Quat round{0, 0, std::sin((a - 1.5707963f) / 2), std::cos((a - 1.5707963f) / 2)}, out_by{std::sin(open / 2), 0, 0, std::cos(open / 2)};
        Pose c = on(hook, Vec3{m::kClawAt * std::cos(a), m::kClawAt * std::sin(a), m::kClawZ}, hs);
        c.orientation = hook.orientation * round * out_by;
        out[n++] = Part{kClaw, gone, c, hs};
    }
    return n;
}
// Where the cable is made fast to the hook.
inline Vec3 eye_of(const Part* p, int n) {
    for (int i = 0; i < n; i++) if (p[i].mesh == kHook) return p[i].at.position;
    return Vec3{};
}

}  // namespace tvr::grapple
