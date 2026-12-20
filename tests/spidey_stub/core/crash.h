// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for core/crash.h (tests/spidey_game_test.cpp).
#pragma once

namespace tvr::crash {
inline constexpr const char* kPhaseSenseCall = "sense";
inline bool last_crash_in(const char*) { return false; }
struct Phase {
    explicit Phase(const char*) {}
};
}  // namespace tvr::crash
