// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 72, VR menu > City > Time of day): the hour's light in the game's own materials.
//
// The city's light is painted into its pictures (light maps), for one hour: every level runs at 18:00 (the engine's light
// manager starts there and nothing in the game ever moves it; its three day times, 6, 12 and 18 o'clock, change the sun's
// angle and colour alone). What is live in every material of the game, the houses', the people's, the sky's, is its TONE: what
// a colour is multiplied with and what is added, near and in the far haze, and the same for the sky up and at the horizon
// (global_ToneGain_Near .. SkyToneOffset1; GlobalMaterialParams.xml). An hour here is a set of those: no pass of its own, no
// cost, both eyes alike, new blocks and missions with it as they come. The game's own values stay known, are given back the
// moment it is off, and win while the game sets others itself (a mission's own look, the shop's viewer).
// The menu's thread and GL's: this file is plain sums, nothing shared.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tvr::glx::day {

enum Kind { kNearGain, kNearOffset, kFarGain, kFarOffset, kSkyGain, kSkyOffset, kEdgeGain, kEdgeOffset, kSunLight, kKinds };

inline int kind_of(const char* uniform) {
    static constexpr const char* kNames[kKinds] = {"global_ToneGain_Near", "global_ToneOffset_Near", "global_ToneGain_Far", "global_ToneOffset_Far",
                                                   "SkyToneGain0", "SkyToneOffset0", "SkyToneGain1", "SkyToneOffset1", "LightColor"};
    for (int i = 0; i < kKinds; i++) {
        if (std::strcmp(uniform, kNames[i]) == 0) return i;
    }
    return -1;
}

struct Look {
    float c[kKinds][3];
};

// The game's own: its data's colours are hue, saturation, brightness (c1efa: 0c 1e fa), as the constants its shaders have for
// weak phones show (0.98 0.89 0.86 / 0.03 0.05 0.06 / 0.47 0.62 0.72).
inline constexpr Look kOwn = {{{0.980f, 0.897f, 0.865f}, {0.016f, 0.016f, 0.016f}, {0.035f, 0.052f, 0.063f}, {0.478f, 0.628f, 0.722f},
                               {1, 1, 1}, {0, 0, 0}, {0.910f, 0.910f, 0.910f}, {0, 0, 0}, {1, 1, 1}}};

struct Hour {
    float at;
    Look look;  // (the light: times the game's)
};

// The sky's picture is a dusk one: by day its gold is taken down and blue added, by night little of it is left.
inline constexpr Hour kDay[] = {
    //        near gain            near offset             far gain               far offset (the haze)    sky up               ... offset               horizon              ... offset               light
    {0.0f, {{{0.400f, 0.480f, 0.700f}, {0.012f, 0.018f, 0.042f}, {0.034f, 0.046f, 0.066f}, {0.088f, 0.118f, 0.230f}, {0.130f, 0.170f, 0.310f}, {0.012f, 0.022f, 0.062f}, {0.190f, 0.220f, 0.360f}, {0.035f, 0.050f, 0.115f}, {0.58f, 0.67f, 0.92f}}}},
    {5.0f, {{{0.460f, 0.500f, 0.690f}, {0.014f, 0.018f, 0.040f}, {0.034f, 0.046f, 0.066f}, {0.150f, 0.165f, 0.280f}, {0.180f, 0.210f, 0.370f}, {0.016f, 0.026f, 0.070f}, {0.320f, 0.290f, 0.400f}, {0.050f, 0.050f, 0.110f}, {0.63f, 0.68f, 0.90f}}}},
    {6.5f, {{{0.960f, 0.790f, 0.700f}, {0.020f, 0.014f, 0.024f}, {0.040f, 0.050f, 0.060f}, {0.740f, 0.560f, 0.500f}, {0.620f, 0.640f, 0.800f}, {0.020f, 0.030f, 0.080f}, {1.000f, 0.840f, 0.700f}, {0.060f, 0.020f, 0.010f}, {1.00f, 0.84f, 0.70f}}}},
    {9.0f, {{{0.970f, 0.950f, 0.950f}, {0.016f, 0.018f, 0.022f}, {0.035f, 0.052f, 0.063f}, {0.600f, 0.720f, 0.820f}, {0.700f, 0.820f, 0.940f}, {0.030f, 0.070f, 0.140f}, {0.860f, 0.920f, 0.980f}, {0.040f, 0.060f, 0.090f}, {1.00f, 0.97f, 0.93f}}}},
    {12.5f, {{{1.000f, 0.990f, 0.980f}, {0.018f, 0.022f, 0.028f}, {0.035f, 0.052f, 0.063f}, {0.590f, 0.750f, 0.900f}, {0.640f, 0.800f, 0.920f}, {0.050f, 0.110f, 0.210f}, {0.800f, 0.900f, 0.960f}, {0.070f, 0.100f, 0.150f}, {1.00f, 1.00f, 1.00f}}}},
    {16.0f, {{{0.995f, 0.945f, 0.910f}, {0.017f, 0.018f, 0.020f}, {0.035f, 0.052f, 0.063f}, {0.540f, 0.690f, 0.800f}, {0.820f, 0.900f, 0.970f}, {0.020f, 0.050f, 0.100f}, {0.860f, 0.900f, 0.940f}, {0.030f, 0.045f, 0.065f}, {1.00f, 1.00f, 1.00f}}}},
    {18.0f, kOwn},
    {19.5f, {{{0.830f, 0.620f, 0.580f}, {0.016f, 0.010f, 0.026f}, {0.036f, 0.044f, 0.060f}, {0.560f, 0.370f, 0.390f}, {0.560f, 0.480f, 0.660f}, {0.010f, 0.000f, 0.040f}, {0.960f, 0.640f, 0.500f}, {0.060f, 0.010f, 0.010f}, {0.95f, 0.72f, 0.60f}}}},
    {20.7f, {{{0.560f, 0.520f, 0.680f}, {0.014f, 0.014f, 0.038f}, {0.034f, 0.044f, 0.064f}, {0.270f, 0.230f, 0.340f}, {0.290f, 0.270f, 0.450f}, {0.012f, 0.014f, 0.060f}, {0.560f, 0.380f, 0.430f}, {0.045f, 0.025f, 0.060f}, {0.62f, 0.64f, 0.86f}}}},
    {22.0f, {{{0.400f, 0.480f, 0.700f}, {0.012f, 0.018f, 0.042f}, {0.034f, 0.046f, 0.066f}, {0.088f, 0.118f, 0.230f}, {0.130f, 0.170f, 0.310f}, {0.012f, 0.022f, 0.062f}, {0.190f, 0.220f, 0.360f}, {0.035f, 0.050f, 0.115f}, {0.58f, 0.67f, 0.92f}}}},
};
inline constexpr int kHours = static_cast<int>(sizeof kDay / sizeof kDay[0]);

// The look of an hour (any number: 25 is 1 o'clock).
inline Look at_hour(float hour) {
    hour = std::isfinite(hour) ? std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f) : 18.0f;
    int a = kHours - 1;
    while (a > 0 && kDay[a].at > hour) a--;
    const Hour& p = kDay[a];
    const Hour& q = kDay[(a + 1) % kHours];
    const float to = a + 1 < kHours ? q.at : 24.0f;
    const float t = to > p.at ? std::clamp((hour - p.at) / (to - p.at), 0.0f, 1.0f) : 0.0f;
    const float s = t * t * (3 - 2 * t);
    Look out;
    for (int k = 0; k < kKinds; k++) {
        for (int i = 0; i < 3; i++) out.c[k][i] = p.look.c[k][i] + (q.look.c[k][i] - p.look.c[k][i]) * s;
    }
    return out;
}

inline Look between(const Look& a, const Look& b, float t) {
    Look out;
    for (int k = 0; k < kKinds; k++) {
        for (int i = 0; i < 3; i++) out.c[k][i] = a.c[k][i] + (b.c[k][i] - a.c[k][i]) * t;
    }
    return out;
}

// The value a material gets for the one the game gave (`raw`), the look `part` (0 .. 1) in.
inline void map(const Look& look, float part, int kind, const float* raw, float* out) {
    for (int i = 0; i < 3; i++) {
        const float want = kind == kSunLight ? raw[i] * look.c[kind][i] : look.c[kind][i];
        const float v = raw[i] + (want - raw[i]) * part;
        out[i] = std::isfinite(v) ? v : raw[i];
    }
}

// Is a near tone the game set the city's usual one? (Its look by day; a mission's own differs.)
inline bool usual(const float* raw, const float* known) {
    return std::fabs(raw[0] - known[0]) < 0.03f && std::fabs(raw[1] - known[1]) < 0.03f && std::fabs(raw[2] - known[2]) < 0.03f;
}

// The clock: a fixed hour, or a day in 24 minutes (an hour a minute) that goes on from where it was.
struct Clock {
    float hour = 18;
    int day = 0;  // 0 Monday
    void set(float h, int d) {
        hour = std::fmod(std::fmod(std::isfinite(h) ? h : 18.0f, 24.0f) + 24.0f, 24.0f);
        day = ((d % 7) + 7) % 7;
    }
    void run(float seconds) {
        hour += std::clamp(seconds, 0.0f, 1.0f) / 60.0f;
        while (hour >= 24) hour -= 24, day = (day + 1) % 7;
    }
};

// What of the hour's look is in: all of it eases in and out, and it gives way while the game has a look of its own.
class Ease {
public:
    float step(bool on, bool games_own_look, float dt) {
        const float want = on && !games_own_look ? 1.0f : 0.0f;
        const float by = std::clamp(dt, 0.0f, 0.1f) / 1.2f;
        part = part < want ? std::min(want, part + by) : std::max(want, part - by);
        return part;
    }
    float part = 0;
};

}  // namespace tvr::glx::day
