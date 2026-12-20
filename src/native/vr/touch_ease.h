// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.5: what the world does to a hand, without jumps and without lag on the hand itself. Pure: no GL, no
// game (tests/touch_ease_test.cpp, tests/overlay_touch_test.cpp).
//
// A hand is drawn at its controller plus a push out of the surfaces at it. The controller's part is never filtered. The push
// follows the hand at once while the surfaces' say stays the same (a hand going into a wall is stopped at it in the same
// frame). Only when their say changes (a surface found or lost, the other face of an edge, a fit a few millimetres off the last
// one) the drawn hand stays where it was, and the difference is let go over about a tenth of a second.
#pragma once

#include <algorithm>
#include <cmath>

#include "xr.h"

namespace tvr {

// A difference let go: a critically damped spring to nothing, solved exactly (steady at any frame time).
struct LetGo {
    quest::Vec3 off{0, 0, 0}, vel{0, 0, 0};
    void clear() { off = vel = quest::Vec3{0, 0, 0}; }
    void step(float w, float dt) {
        const float t = std::clamp(dt, 0.0f, 0.1f), e = std::exp(-w * t);
        const quest::Vec3 a = vel + off * w;
        off = (off + a * t) * e;
        vel = (vel - a * (w * t)) * e;
        const float size = quest::length(off), speed = quest::length(vel);
        if (!std::isfinite(size) || !std::isfinite(speed) || (size < 3e-4f && speed < 0.02f)) clear();
    }
};

// What is still drawn past what the surfaces ask. Changes of a few millimetres (the depth's noise, a fit a little
// off the last) go slowly, so they never show; the others (a surface found, lost, its other face) in a tenth of a second.
struct PushEase {
    static constexpr float kSlow = 14.0f, kFast = 36.0f;  // 1 / seconds: nine tenths gone in 3.9 / this
    static constexpr float kNoise = 0.008f;               // metres
    LetGo small, large;
    void clear() { small.clear(), large.clear(); }
    quest::Vec3 off() const { return small.off + large.off; }
    void take(quest::Vec3 jump) {
        LetGo& to = quest::length(jump) < kNoise ? small : large;
        to.off = to.off + jump;
    }
    quest::Vec3 step(float dt) {
        small.step(kSlow, dt);
        large.step(kFast, dt);
        return off();
    }
};

// A share taken each frame at 72 a second, as the same share over `dt` seconds.
inline float share_over(float share72, float dt) {
    return 1.0f - std::pow(1.0f - share72, std::clamp(dt, 0.0f, 0.1f) * 72.0f);
}

// A hand whose fingers are its own (a fist, a web, a thwip) against the ones a surface bends: 0.6.1 to 0.6.4 switched from one
// to the other in a frame, up to 70 degrees a joint. In over 50 ms, out over 100. The same fingers either way: nothing.
struct OwnFingers {
    float w = 0;
    void step(bool own, const float pose[5], float curl[5], float dt) {
        w = std::clamp(w + (own ? dt / 0.05f : -dt / 0.10f), 0.0f, 1.0f);
        if (!std::isfinite(w)) w = own ? 1.0f : 0.0f;
        const float s = w * w * (3 - 2 * w);
        for (int i = 0; i < 5; i++) curl[i] = w >= 1 ? pose[i] : curl[i] + (pose[i] - curl[i]) * s;
    }
};

// 1.0.0 (session 74; the owner's video: an open hand held before him had its fingers "spread stiff, flat"): how far an open
// hand is held out flat: 0 at rest (its fingers then a little bent, more from the first to the little one: open_curls), 1
// flat. Flat while it pushes its palm out (a counter) and for a moment after, or reaches out with the arm nearly straight
// (an arm hanging down is at rest). A wall's fingers are the surfaces' (overlay.cpp world_finger), a web's, a fist's, the
// phone's and a hold's their own.
struct OpenHand {
    float flat = 0;
    float push = 0, push_left = 0;  // the palm push seen, and how long its flat hand is kept yet (seconds)
    bool had = false;
    quest::Vec3 was{0, 0, 0}, vel{0, 0, 0};
    static float ramp(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3 - 2 * x);
    }
    // `wrist`, `shoulder`: against the player's neck (metres, +Y up); `palm`: the way the palm looks (unit); `arm`: the
    // player's reach, shoulder to wrist (metres); `shoved`: the game's own palm push came of this hand this frame.
    void step(bool valid, quest::Vec3 wrist, quest::Vec3 shoulder, quest::Vec3 palm, float arm, bool shoved, float dt) {
        dt = std::isfinite(dt) ? std::clamp(dt, 0.0f, 0.1f) : 0.0f;
        const quest::Vec3 out = wrist - shoulder;
        const float far = quest::length(out), look = quest::length(palm);
        if (!valid || !std::isfinite(far) || !std::isfinite(look)) {
            had = false;
            push_left = 0;
            flat += (0.0f - flat) * (1.0f - std::exp(-dt / 0.18f));
            return;
        }
        if (had && dt > 1e-4f) {
            const quest::Vec3 v = (wrist - was) * (1.0f / dt);
            const float k = quest::length(v) < 15.0f ? 1.0f - std::exp(-dt / 0.03f) : 0.0f;  // (a jump is no push)
            vel = vel + (v - vel) * k;
        } else {
            vel = quest::Vec3{0, 0, 0};
        }
        was = wrist;
        had = true;
        const float along = vel.x * palm.x + vel.y * palm.y + vel.z * palm.z;
        const float now = shoved ? 1.0f : ramp((along - 0.7f) / 0.7f);
        if (now > 0.05f && now >= push) push = now, push_left = 0.25f;
        else if ((push_left -= dt) <= 0) push = now, push_left = 0;
        const float reach = far > 1e-3f && arm > 0.1f
                                ? ramp((far / arm - 0.80f) / 0.15f) * ramp((out.y / far + 0.75f) / 0.35f) * 0.85f
                                : 0.0f;
        const float want = std::max(reach, push);
        flat += (want - flat) * (1.0f - std::exp(-dt / (want > flat ? 0.04f : 0.18f)));
        if (!std::isfinite(flat)) flat = 0;
    }
};

// The fingers of an open hand (thumb, first, middle, ring, little; 0 straight .. 1 a fist) on the controls: `closed` the
// grip's way to the fist (0..1), `trig` the trigger's pull, `first` and `thumb` whether those fingers rest on the controls,
// `pressed` a button under the thumb, `flat` OpenHand's. Flat: 0.6.x's open hand (the first finger resting on its trigger
// nearly straight too).
inline void open_curls(float closed, float trig, bool first, bool thumb, bool pressed, float flat, float curl[5]) {
    static constexpr float kRest[5] = {0.24f, 0.16f, 0.26f, 0.30f, 0.34f}, kFlat[5] = {0.12f, 0.0f, 0.05f, 0.05f, 0.05f};
    flat = std::isfinite(flat) ? std::clamp(flat, 0.0f, 1.0f) : 0.0f;
    float at[5];
    for (int i = 0; i < 5; i++) at[i] = kRest[i] + (kFlat[i] - kRest[i]) * flat;
    if (first) at[1] = 0.26f + (0.08f - 0.26f) * flat;
    curl[0] = std::max(pressed ? 0.85f : thumb ? 0.55f : at[0], 0.85f * closed);
    curl[1] = std::max({closed, trig * 0.9f, at[1]});
    for (int i = 2; i < 5; i++) curl[i] = at[i] + (1.0f - at[i]) * closed;
}

}  // namespace tvr
