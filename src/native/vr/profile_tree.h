// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 49, 50; pass80b: "log the profile values the game really reads"): the game's own value of a
// profile key, read (never written) from its GameOptions profile object as its getters run (game option hooks
// 0x634a24 bool / 0x633c38 int / 0x634330 float: r0 = the profile, r1 = the key). The layout (heli, session 81: the
// getters disassembled): three libstdc++ std::map<std::string, V> (32-bit): ints with their root at +0x08, floats at
// +0x20, bools at +0x38 (each map: compare word, header node, count); a node: left +0x08, right +0x0c, the key (a GNU
// COW string: its characters' address, the length 12 bytes before them) +0x10, the value +0x14 (a bool: one byte).
// Keys compare as std::string: bytes over the shorter length, then the length. Every read is bounded and checked (a
// pointer under 0x10000 or a failed read: not found), so a wrong guess only logs "-". Pure: tests/clarity_test.cpp.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tvr {

enum ProfileKind { kProfileBool = 0, kProfileInt = 1, kProfileFloat = 2 };

constexpr std::uint32_t kProfileRoot[3] = {0x38, 0x08, 0x20};  // bool, int, float maps' root (the header's parent)

// rd(address, out, bytes) -> bool. The value as text ("-" when the key is not in the map or anything is unreadable).
template <class Read>
std::string profile_value(const Read& rd, std::uint32_t profile, ProfileKind kind, const char* key, std::uint32_t len) {
    const auto r32 = [&](std::uint32_t a, std::uint32_t& out) { return a >= 0x10000 && rd(a, &out, 4); };
    std::uint32_t x = 0;
    if (profile < 0x10000 || !r32(profile + kProfileRoot[kind], x)) return "-";
    for (int steps = 0; x != 0 && steps < 64; steps++) {
        std::uint32_t chars = 0, nlen = 0;
        if (!r32(x + 0x10, chars) || chars < 0x10000 || !r32(chars - 12, nlen) || nlen > 256) return "-";
        char name[257];
        if (nlen > 0 && !rd(chars, name, nlen)) return "-";
        const std::uint32_t n = len < nlen ? len : nlen;
        int c = n > 0 ? std::memcmp(key, name, n) : 0;
        if (c == 0) c = len < nlen ? -1 : len > nlen ? 1 : 0;
        if (c == 0) {
            char out[32];
            if (kind == kProfileBool) {
                std::uint8_t b = 0;
                if (!rd(x + 0x14, &b, 1)) return "-";
                return b != 0 ? "true" : "false";
            }
            std::uint32_t v = 0;
            if (!r32(x + 0x14, v)) return "-";
            if (kind == kProfileInt) {
                std::snprintf(out, sizeof out, "%d", static_cast<int>(v));
            } else {
                float f = 0;
                std::memcpy(&f, &v, 4);
                std::snprintf(out, sizeof out, "%g", static_cast<double>(f));
            }
            return out;
        }
        if (!r32(x + (c < 0 ? 0x08 : 0x0c), x)) return "-";
    }
    return "-";
}

// Keys left out of the line (many, and nothing to do with the picture): the UI's colour matrices, voxel and memory pools.
inline bool profile_key_skipped(const char* key, std::uint32_t len) {
    const auto starts = [&](const char* p) { const auto n = std::strlen(p); return len >= n && std::memcmp(key, p, n) == 0; };
    return starts("UIMatrix_") || starts("Vox") || starts("Mem");
}

}  // namespace tvr
