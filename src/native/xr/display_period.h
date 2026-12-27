// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107): how long the headset shows one picture, whatever it says. While smoother motion (space
// warp) is on, the headset names the time of TWO displays (predictedDisplayPeriod; measured on a Quest 3 by another port's
// author, and in the owner's logs: "period 27.78 ms" at 72 Hz), and it changes over some pictures late. So a rule that
// counts displays never asks whether smoother motion is on: it takes the rate the headset is known to run at (asked for and
// given, or told by the headset when it changes the rate by itself: heat, battery), and only where no rate is known the
// number itself: over 20 ms is two displays (no headset shows fewer than 50 pictures a second).
// Used by xr_openxr.cpp for the displays missed, the frames over their time and display_refresh() (dynamic foveation's
// budget, SpaceWarp by itself, the log). Pure: tests/xr_session_test.cpp.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace quest {

constexpr std::int64_t kTwoDisplaysFrom = 20'000'000;  // nanoseconds

// One display's time, nanoseconds. `rate`: the known rate (0: none), `predicted`: the runtime's predictedDisplayPeriod.
inline std::int64_t one_display(float rate, std::int64_t predicted) {
    if (rate > 1.0f) return static_cast<std::int64_t>(1e9 / static_cast<double>(rate) + 0.5);
    return predicted > kTwoDisplaysFrom ? predicted / 2 : predicted;
}

// The runtime's number is this rate's own time or two of it (within 4%): the rate still holds. false: the headset runs at
// another rate now, so it is asked again (xrGetDisplayRefreshRateFB).
inline bool rate_holds(float rate, std::int64_t predicted) {
    if (!(rate > 1.0f) || predicted <= 0) return true;
    const double one = 1e9 / static_cast<double>(rate), p = static_cast<double>(predicted);
    return std::fabs(p - one) < one * 0.04 || std::fabs(p - 2.0 * one) < 2.0 * one * 0.04;
}

// The log's line for a rate the headset took by itself.
inline std::string rate_changed_words(float from, float to, bool told) {
    char line[260];
    std::snprintf(line, sizeof line, "[openxr] 1.0.1 refresh rate: the headset itself went from %d to %d Hz (%s): every rule (the "
                  "displays missed, foveation, smoother motion) counts with it from now on", static_cast<int>(from + 0.5f),
                  static_cast<int>(to + 0.5f), told ? "its own word" : "asked, as its pictures came at another time");
    return line;
}

}  // namespace quest
