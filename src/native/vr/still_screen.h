// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.3 (the owner, testing 1.0.2: "it should just stay in one proper spot ... it shouldn't be sliding if I look up
// or down ... unless I click both the left and right stick at the same time to recenter"). The game's 2D (the loading, the title,
// the menus, the pause, the big screen) and the VR menu stand still in the room; 1.0.1's card that glided after his look is gone.
//  - FirstPlace: when the run's first card gets its one place. 1.0.0 took the first head pose there was, 4 s before the headset
//    showed anything (his log: placed at 2.008 s, shown from 6.404 s), so the loading stood cropped and off to one side. Now: once
//    the headset shows the game and his head has been still for a moment, or after kMost at the latest; the card is not shown
//    before, so it is never seen to jump. Once: afterwards only his two sticks (or the menu's Recentre) place it anew.
//  - carried(): the headset itself can count its room from a new place (a REFERENCE_SPACE_CHANGE event; his log at 40.815 s): the
//    numbers of the same spot are others then, and a screen left at the old ones jumps. It is carried over: it stays where it was.
// Pure: tests/still_screen_test.cpp (tools/test_still_screen.py).
#pragma once

#include <algorithm>
#include <cmath>

#include "rig.h"

namespace tvr {

struct FirstPlace {
    static constexpr double kStill = 0.30;   // seconds the head keeps within kMove and kTurn
    static constexpr double kMost = 1.2;     // seconds after the first frame shown: placed whatever he does
    static constexpr float kMove = 0.04f;    // metres
    static constexpr float kTurn = 0.07f;    // radians (4 degrees), round or up and down

    bool done = false;
    double shown_at = -1, still_at = -1;
    quest::Vec3 pos{};
    float yaw = 0, pitch = 0;

    // One frame. True once in a run: place the screens before this head now.
    bool step(bool shown, bool valid, const quest::Pose& head, double now) {
        if (done || !shown || !valid) return false;
        if (shown_at < 0) shown_at = now;
        const quest::Vec3 ahead = quest::rotate(head.orientation, quest::Vec3{0, 0, -1});
        const float y = quest::tracking_yaw(head.orientation);
        const float p = std::asin(std::clamp(ahead.y, -1.0f, 1.0f));
        const quest::Vec3 went = head.position - pos;
        const bool still = still_at >= 0 && quest::length(went) < kMove &&
                           std::fabs(quest::wrap_angle(y - yaw)) < kTurn && std::fabs(p - pitch) < kTurn;
        if (!still) still_at = now, pos = head.position, yaw = y, pitch = p;
        done = now - still_at >= kStill || now - shown_at >= kMost;
        return done;
    }
};

// The new room's origin in the old room's numbers, from the one head both saw. (Both count up the same way: round alone.)
inline quest::Pose origin_from_heads(const quest::Pose& head_old, const quest::Pose& head_new) {
    const quest::Quat q = quest::yaw_quat(quest::wrap_angle(quest::tracking_yaw(head_old.orientation) -
                                                            quest::tracking_yaw(head_new.orientation)));
    return quest::Pose{head_old.position - quest::rotate(q, head_new.position), q};
}

// A spot of the old room in the new room's numbers; `origin`: the new room's origin in the old one's.
inline quest::Pose carried(const quest::Pose& origin, const quest::Pose& p) {
    const quest::Quat back = quest::conjugate(origin.orientation);
    return quest::Pose{quest::rotate(back, p.position - origin.position), back * p.orientation};
}

}  // namespace tvr
