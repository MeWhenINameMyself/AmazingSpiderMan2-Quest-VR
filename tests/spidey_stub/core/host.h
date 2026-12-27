// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for core/host.h (tests/spidey_game_test.cpp): the game's memory is an array, its calls go to the test.
#pragma once

#include <cstdint>

namespace tvr {

struct Cpu {
    std::uint32_t r[16] = {};
};
inline std::uint32_t* guest_regs(Cpu& cpu) { return cpu.r; }
struct Host {
    std::uint32_t (*cpu_call)(std::uint32_t, const std::uint32_t*, unsigned long) = nullptr;
};
extern Host g_host;

constexpr std::uint32_t kGameLoadBias = 0x1000000u;
constexpr std::uint32_t kStubMemory = 0x2800000u;
extern unsigned char* g_stub_memory;

template <class T>
T* guest_ptr(std::uint32_t a) {
    return a != 0 && a < kStubMemory ? reinterpret_cast<T*>(g_stub_memory + a) : nullptr;
}

}  // namespace tvr
