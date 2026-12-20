// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for game/guest.h (tests/spidey_game_test.cpp).
#pragma once

#include <cstring>

#include "core/host.h"

namespace tvr::guest {
inline std::uint32_t read_u32(std::uint32_t a) {
    std::uint32_t v = 0;
    if (a + 4 <= kStubMemory) std::memcpy(&v, g_stub_memory + a, 4);
    return v;
}
}  // namespace tvr::guest
