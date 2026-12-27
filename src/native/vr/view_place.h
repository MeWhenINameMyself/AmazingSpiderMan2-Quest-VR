// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 76, VR menu > Height and view): where the view sits, by the player's own choice, all of it live.
//  - first person: the eyes higher or lower (eye_raise: his whole body goes with them, as with the player's own height), and
//    farther ahead of his head or back in it (view_forward);
//  - third person: the game's camera farther behind him or nearer (cam_back), higher or lower (cam_up), never through a wall
//    and never into him.
#pragma once

#include <algorithm>
#include <cmath>

namespace tvr {

// The eyes from his head joint, looking straight ahead (metres, tracking's axes): between the eyes, 7 cm up and 10 cm ahead.
inline constexpr float kEyesUp = 0.07f, kEyesAhead = 0.10f;
inline float eyes_ahead(float forward_cm) { return kEyesAhead + std::clamp(forward_cm, -6.0f, 12.0f) * 0.01f; }

// How far the player's own neck is from where it was as he was centred, up and down (metres: his crouch, as it is), with the
// height he chose. The most: his body crouches 1.2 m and rises 60 cm (skin_ik.cpp moves the whole of him past his legs' reach).
inline float neck_height(float neck_y, float raise_cm) {
    const float own = std::min(std::max(neck_y, -1.2f), 0.4f);
    return std::min(std::max(own + std::clamp(raise_cm, -40.0f, 40.0f) * 0.01f, -1.2f), 0.6f);
}

// Third person: back and up from the game's own camera (metres). `game_m` how far that is from what it looks at.
struct CameraPlace {
    float back = 0, up = 0;
    bool any() const { return std::fabs(back) > 1e-3f || std::fabs(up) > 1e-3f; }
};
inline CameraPlace camera_place(float back_cm, float up_cm, float game_m) {
    constexpr float kNearest = 1.2f;  // metres from him
    CameraPlace p{std::clamp(back_cm, -200.0f, 400.0f) * 0.01f, std::clamp(up_cm, -100.0f, 300.0f) * 0.01f};
    if (std::isfinite(game_m) && game_m > 0) p.back = std::max(p.back, std::min(0.0f, kNearest - game_m));
    return p;
}

// ... and how much of that way is free: a wall behind the game's camera brings the view in front of it at once, and it goes
// back out slowly. `met_m`: how far the world's ray went before it met something (< 0: nothing); `way_m`: the whole way.
class CameraRoom {
public:
    static constexpr float kFromWall = 0.30f, kOutPerSecond = 1.2f;
    float step(float met_m, float way_m, float dt) {
        const float want = way_m < 1e-3f || met_m < 0 ? 1.0f : std::clamp((met_m - kFromWall) / way_m, 0.0f, 1.0f);
        if (!std::isfinite(want)) return part;
        part = want < part ? want : std::min(want, part + kOutPerSecond * std::clamp(dt, 0.0f, 0.1f));
        return part;
    }
    float part = 1;
};

}  // namespace tvr
