// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 5, the owner's video: the loading card cropped, off to one side for 13 s): before play the
// game's 2D (the loading, the title, the main menu) stood where he was recentred, so a head turned 25 degrees and up saw
// its edge alone. Now, once he has looked away from its middle for half a second, it glides before him, whole, upright, up
// and down too. Never while he presses on it or just did; while his pointer is on it only from further off, so a look at a
// button near its edge leaves it still. Recentring puts it back ahead.
// Pure: tests/card_follow_test.cpp (tools/test_card_follow.py).
#pragma once

#include <algorithm>
#include <cmath>

namespace tvr {

struct CardFollow {
    static constexpr float kFree = 0.21f;      // 12 degrees off its middle,
    static constexpr float kPointed = 0.38f;   // 22 with the pointer on it
    static constexpr double kHeld = 0.5;       // for this long: it comes
    static constexpr double kPress = 1.5;      // still this long after a press
    static constexpr float kThere = 0.02f;     // close enough: it stays
    static constexpr float kDown = -0.35f, kUp = 0.50f;  // its middle's height, as an angle

    float yaw = 0, pitch = 0;   // its middle from straight ahead of the recentred place (radians)
    bool going = false;
    double off_since = -1, pressed_at = -100;

    void reset() { *this = CardFollow{}; }
    static float wrap(float a) { return std::remainder(a, 6.2831853f); }

    // `look_yaw`, `look_pitch`: his look from the recentred forward. True: it began to come now (told once each time).
    bool step(float look_yaw, float look_pitch, bool pointed, bool pressed, double now, float dt) {
        if (!std::isfinite(look_yaw + look_pitch) || !(dt >= 0.0f)) return false;
        if (pressed) pressed_at = now;
        const float to_pitch = std::clamp(look_pitch, kDown, kUp);
        const float off = std::hypot(wrap(look_yaw - yaw), to_pitch - pitch);
        if (now - pressed_at < kPress) {
            going = false, off_since = -1;
            return false;
        }
        bool began = false;
        if (!going) {
            if (off < (pointed ? kPointed : kFree)) {
                off_since = -1;
                return false;
            }
            if (off_since < 0) off_since = now;
            if (now - off_since < kHeld) return false;
            going = began = true;
        }
        const float k = 1.0f - std::exp(-std::min(dt, 0.1f) * 6.0f);
        yaw = wrap(yaw + wrap(look_yaw - yaw) * k);
        pitch += (to_pitch - pitch) * k;
        if (std::hypot(wrap(look_yaw - yaw), to_pitch - pitch) < kThere) going = false, off_since = -1;
        return began;
    }
};

}  // namespace tvr
