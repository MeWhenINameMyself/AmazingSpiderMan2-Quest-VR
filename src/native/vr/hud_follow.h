// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.0 (session 74, hud74): how the HUD's sheet (the game's map, prompts, subtitles, Skip) goes after the head.
// Until 0.6.11 it was dragged along by the edge of a dead zone: once he had turned, it hung 20 degrees to one side and 17 up or
// down for good, its near half past the view's edge (the owner's 0.6.10 videos: the map "wandering" half cut at the left on the
// street, the subtitles starting at the far left, the Skip and the tutorial lines small and slanted at the lower right).
// Now: still for small looks; past the dead zone it glides all the way till it is centred before him again, then is still. While
// he turns fast it is never further off than the dead zone and a little, so it never leaves the view.
// A cutscene's begins centred and level before him, with the wide dead zone: one calm place unless he turns right round.
// Pure math (tests/hud_follow_test.cpp, tools/test_hud_follow.py).
#pragma once

#include <algorithm>
#include <cmath>

namespace tvr {

class HudFollow {
public:
    enum Mode { kPlay, kFight, kCutscene };
    static constexpr float kUp = 0.61f, kDown = -0.78f;  // where a neck stays (35 degrees up, 45 down)
    static constexpr float kStill = 0.03f;               // centred (1.7 degrees)

    float yaw = 0, pitch = 0;  // the sheet's (radians, tracking space; pitch up)

    // Centred before the head, level (a recentre).
    void centre(float head_yaw) {
        yaw = wrap(head_yaw);
        pitch = 0;
        m_yaw.go = m_pitch.go = false;
        m_yaw.ease = m_pitch.ease = 0;
    }

    void update(float head_yaw, float head_pitch, float dt, Mode mode) {
        if (mode == kCutscene && m_mode != kCutscene) centre(head_yaw);  // (its first frame: one place for the film)
        m_mode = mode;
        const Zone z = mode == kFight ? Zone{0.20f, 0.17f, 7.0f} : mode == kCutscene ? Zone{0.40f, 0.33f, 3.5f}
                                                                                     : Zone{0.30f, 0.26f, 5.0f};
        yaw = wrap(yaw + m_yaw.step(wrap(head_yaw - yaw), z.yaw, z.rate, dt));
        // (a look past the neck's reach asks for no more than the reach: it comes to rest there)
        pitch = std::clamp(pitch, kDown, kUp);
        pitch += m_pitch.step(std::clamp(head_pitch, kDown, kUp) - pitch, z.pitch, z.rate, dt);
    }

private:
    struct Zone { float yaw, pitch, rate; };
    static float wrap(float a) {
        constexpr float kTurn = 6.28318530718f;
        a = std::fmod(a, kTurn);
        return a > kTurn * 0.5f ? a - kTurn : a < -kTurn * 0.5f ? a + kTurn : a;
    }
    struct Axis {
        bool go = false;
        float ease = 0;  // 0..1: it sets off softly (a fifth of a second)
        // How far to turn now for `off` left to go.
        float step(float off, float zone, float rate, float dt) {
            if (std::fabs(off) > zone) go = true;
            if (!go) return 0;
            ease = std::min(1.0f, ease + dt / 0.2f);
            float s = off * (1.0f - std::exp(-rate * ease * dt));
            const float most = zone * 1.35f;  // never further behind than this
            if (std::fabs(off - s) > most) s = off - std::copysign(most, off);
            if (std::fabs(off - s) < kStill) go = false, ease = 0;
            return s;
        }
    };
    Axis m_yaw, m_pitch;
    Mode m_mode = kPlay;
};

}  // namespace tvr
