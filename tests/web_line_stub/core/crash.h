// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for core/crash.h (tests/web_line_test.cpp).
#pragma once

namespace tvr::crash {
inline constexpr const char* kPhaseSceneCall = "scene";
inline constexpr const char* kPhaseWebLineCall = "web line";
inline bool last_crash_in(const char*) { return false; }
struct Phase {
    explicit Phase(const char*) {}
};
}  // namespace tvr::crash
