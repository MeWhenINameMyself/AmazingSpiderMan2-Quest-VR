// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107): a jump of the room through the game's world is no movement. With smoother motion the
// headset draws every other picture itself by carrying the last one's movement on by half a picture; carried on over a
// snap turn, a placing or a scene's cut that shows a wrong picture for one display (a flash of a view that never was).
// space_warp_math.cpp calls it a cut only over 4 m or 25 degrees, the head's own turning in it: a snap turn of 15 or 22
// degrees, a placing of 1 to 4 m and a scene's cut to a camera near by went through. Another port's rule (1 m or 10
// degrees) cannot be taken as it is: a dive at 60 m/s is 1.7 m a picture. So: the ROOM's own step alone (never the head's
// turning, which the headset knows), at the head's place, against its step one picture before: only a sudden one is a jump.
// Never two in a row (the picture after a jump has no step before it): a wrong call costs one made picture.
// Pure: tests/space_warp_test.cpp.
#pragma once

#include <cmath>

#include "vr/space_warp.h"

namespace tvr {

// Why a picture was marked (the headset makes none from it).
enum WarpCutWhy { kCutFirst = 0, kCutView, kCutRecentre, kCutLens, kCutStep, kCutTurn, kCutFar, kCutWhys };

constexpr float kJumpStep = 1.0f;       // metres in a picture: under it nothing is a jump ...
constexpr float kJumpStepMore = 1.0f;   // ... and this much more than the step before (half of that step on top)
constexpr float kJumpTurnDeg = 10.0f;   // degrees in a picture (the fastest smooth turning is 9.5 at 36 pictures a second)
constexpr float kJumpTurnMore = 6.0f;   // ... and more than 1.5 times the turn before and this

inline WarpStep warp_step(const WarpMotion& m, const WarpView& now) {
    WarpStep s;
    if (m.cut || !m.delta_valid) return s;
    const quest::Vec3 head = quest::rotate(now.anchor_pose.orientation, now.base.position) + now.anchor_pose.position;
    s.step = quest::rotate(m.delta.orientation, head) + m.delta.position - head;
    const float w = std::fabs(m.delta.orientation.w);
    s.deg = 2.0f * std::acos(w < 1.0f ? w : 1.0f) * 57.29578f;
    s.known = std::isfinite(s.step.x) && std::isfinite(s.step.y) && std::isfinite(s.step.z) && std::isfinite(s.deg);
    return s;
}

inline int WarpJump::look(const WarpMotion& m, const WarpView& now) {
    const WarpStep s = warp_step(m, now);
    int why = -1;
    if (s.known && last.known) {
        const float far = quest::length(s.step), before = quest::length(last.step), sudden = quest::length(s.step - last.step);
        if (far > kJumpStep && sudden > kJumpStepMore + 0.5f * before) why = kCutStep;
        if (s.deg > kJumpTurnDeg && s.deg > 1.5f * last.deg + kJumpTurnMore) why = kCutTurn;
    }
    last = why >= 0 ? WarpStep{} : s;
    return why;
}

// Why warp_motion itself called it a cut (the log).
inline int warp_cut_why(const WarpView& then, const WarpView& now, const WarpMotion& m) {
    if (!then.valid || then.frame != now.frame - 1) return kCutFirst;
    if (then.kind != now.kind) return kCutView;
    if (then.anchor != now.anchor) return kCutRecentre;
    return m.lens_cut ? kCutLens : kCutFar;
}

}  // namespace tvr
