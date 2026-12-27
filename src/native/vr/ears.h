// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 1.0.1 (item 97): how loud a sound with a place in the world is in each ear. Pure (tests/sprint_test.cpp drives it). His right is
// forward x up, as the game's own sound engine has it. Equal power; straight behind a little duller; never quite silent in the far ear
// (a head does not shut it out). `near_m` > 0: full that near, half at twice as far.
#include <algorithm>
#include <cmath>

namespace tvr {

struct EarGains {
    float left = 0, right = 0;
};

// (review98) The eyes' place is good for sound while it is no older than half a second: the camera keeps the last one for ever, and in third
// person or a flat cutscene the game's sound was heard from where first person had last been.
inline bool ears_fresh(bool valid, long at_frame, long now_frame) { return valid && at_frame <= now_frame && now_frame - at_frame <= 36; }

inline EarGains ears_at(const float eye[3], const float fwd[3], const float up[3], const float at[3], float units, float gain, float near_m) {
    const float r[3] = {fwd[1] * up[2] - fwd[2] * up[1], fwd[2] * up[0] - fwd[0] * up[2], fwd[0] * up[1] - fwd[1] * up[0]};
    const float d[3] = {(at[0] - eye[0]) / units, (at[1] - eye[1]) / units, (at[2] - eye[2]) / units};
    const float far = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!std::isfinite(far) || !std::isfinite(r[0] + r[1] + r[2])) return {gain, gain};
    const float side = (r[0] * d[0] + r[1] * d[1] + r[2] * d[2]) / std::max(far, 0.35f);  // (in his head: the middle)
    const float ahead = (fwd[0] * d[0] + fwd[1] * d[1] + fwd[2] * d[2]) / std::max(far, 0.35f);
    if (near_m > 0 && far > near_m) gain *= near_m / far;
    gain *= ahead < 0 ? 1 + 0.18f * ahead : 1.0f;
    const float a = (std::clamp(side, -1.0f, 1.0f) * 0.88f + 1) * 0.78539816f;  // 0 left .. pi/2 right
    return {std::min(1.0f, gain * 1.41421356f * std::cos(a)), std::min(1.0f, gain * 1.41421356f * std::sin(a))};
}

}  // namespace tvr
