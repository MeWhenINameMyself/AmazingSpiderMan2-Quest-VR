// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (COVERAGE M3, option wrist_swing): a web shot and held by the wrist alone. claims.h WristFlick says when; from
// then on the hand's trigger counts as held (all of the port's own web follows: the shot, the hold, the pull, the swing), until
// the wrist snaps down, that trigger is tapped, the web is gone, or the play stops. In a fight it is one short pull: the web tap.
// Pure: tests/wrist_web_test.cpp; vr/glide_play.inl wrist_webs_frame drives it.
#pragma once
#include <algorithm>
#include <cmath>

#include "vr/claims.h"

namespace tvr {

struct WristWeb {
    static constexpr double kTapFor = 0.10, kFirst = 0.30, kGone = 0.45;  // s: a tap's pull; no snap before; the web must be there by
    static constexpr float kSnap = 0.55f;    // the aim's up part, lost within a moment ...
    static constexpr float kSnapStill = 1.0f;  // ... by the wrist: the arm slower than this (m/s); a pull of the arm is the swing's
    claims::WristFlick flick;
    int kind = 0;  // 0 nothing, 1 a web held, 2 a fight's tap
    double since = -10, seen = -10;
    float high = -1;
    bool pressed = false;

    // It would begin: 1 a web to hold, 2 a tap in a fight.
    int begins(const claims::HandNow& h, bool may, bool fight, double now) {
        if (kind != 0 || !may) return flick.level_at = flick.hung_at = -10, 0;
        if (fight) return flick.step_fight(h, true, now) ? 2 : 0;
        return flick.step(h, true, true, now) ? 1 : 0;
    }
    void take(int what, const claims::HandNow& h, double now) { kind = what, since = seen = now, high = h.point_up, pressed = false; }
    // Once a frame while it is his: the trigger's pull (1), or 0 and it is over (`why`). `alive`: the port has a web of this hand.
    float hold(const claims::HandNow& h, bool may, bool alive, double now, float dt, const char** why = nullptr) {
        if (kind == 0) return 0;
        const char* end = nullptr;
        const double on = now - since;
        if (alive) seen = now;
        if (!may) end = "the play stopped";
        else if (kind == 2) end = on >= kTapFor ? "the tap is done" : nullptr;
        else {
            if (h.valid) {
                high = h.speed > kSnapStill ? h.point_up : std::max(h.point_up, high - 1.5f * std::clamp(dt, 0.0f, 0.05f));
                if (h.trigger > 0.55f) pressed = true;
                if (on > kFirst && high - h.point_up >= kSnap) end = "the wrist snapped down";
                if (pressed && h.trigger < 0.3f) end = "the trigger";
            }
            if (now - seen > kGone) end = "the web is gone";
        }
        if (end == nullptr) return 1;
        kind = 0;
        if (why != nullptr) *why = end;
        return 0;
    }
};

}  // namespace tvr
