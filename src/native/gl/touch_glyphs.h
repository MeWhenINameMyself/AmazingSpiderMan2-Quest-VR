// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (item L): the game's controller prompts are Quest Touch ones (tools/touch_glyphs.py draws them into
// the game's prompt textures at build time). Left-handed (Options: the sticks and the buttons swap), what changes is in
// the same texture: its last row holds a signature (alpha 0, never drawn by any of the game's shapes): "TQVRGLY1", a count,
// the copies to make (src x, y, dst x, y, w, h: u16 each) and a CRC32 of all of that, in the RGB of the row's last 176
// pixels (from x 848 on a 1024 atlas; from 336 on the 512 spare pad picture, signed since session 62). The GL layer's upload hook (gl_layer.cpp) finds a signed atlas by it, for certain, and with the option on uploads a
// copy with every copy made from the game's pristine pixels (so A<->X is two copies); live, it re-patches the cells of
// the textures it knows when the option changes. Anything not exactly so (no signature, a wrong CRC, a copy outside the
// texture) is the game's own upload, untouched.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tvr::glyphs {

struct Copy {
    std::uint16_t sx, sy, dx, dy, w, h;
};

constexpr int kSigTail = 176;
constexpr int kSigX = 1024 - kSigTail;  // 848: on a 1024 atlas
inline int sig_x(int w) { return w - kSigTail; }
constexpr int kMaxCopies = 64;
constexpr char kMagic[8] = {'T', 'Q', 'V', 'R', 'G', 'L', 'Y', '1'};

inline std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c ^ 0xFFFFFFFFu;
}

// The copies a signed atlas holds: w x h RGBA8888, rows top first as the game uploads them. False: not one of ours.
inline bool read_sign(const std::uint8_t* px, int w, int h, std::vector<Copy>& out) {
    out.clear();
    if (px == nullptr || w <= kSigTail || h < 2) return false;
    const int sx0 = sig_x(w);
    const std::uint8_t* row = px + static_cast<std::size_t>(h - 1) * static_cast<std::size_t>(w) * 4;
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(kSigTail) * 3);
    for (int x = sx0; x < w; x++) {
        const std::uint8_t* p = row + static_cast<std::size_t>(x) * 4;
        raw.push_back(p[0]);
        raw.push_back(p[1]);
        raw.push_back(p[2]);
        if (raw.size() <= 10 && p[3] != 0) return false;  // its head is never drawn: alpha 0
    }
    if (raw.size() < 14 || std::memcmp(raw.data(), kMagic, 8) != 0) return false;
    const int n = raw[8] | (raw[9] << 8);
    const std::size_t end = 10 + 12 * static_cast<std::size_t>(n);
    if (n < 1 || n > kMaxCopies || end + 4 > raw.size()) return false;
    for (std::size_t i = 9; i < end + 4; i += 3) {  // every pixel of it: alpha 0
        if (row[(static_cast<std::size_t>(sx0) + i / 3) * 4 + 3] != 0) return false;
    }
    const std::uint32_t want = raw[end] | (raw[end + 1] << 8) | (raw[end + 2] << 16) | (static_cast<std::uint32_t>(raw[end + 3]) << 24);
    if (crc32(raw.data(), end) != want) return false;
    for (int k = 0; k < n; k++) {
        const std::uint8_t* q = raw.data() + 10 + 12 * k;
        Copy c{static_cast<std::uint16_t>(q[0] | (q[1] << 8)), static_cast<std::uint16_t>(q[2] | (q[3] << 8)),
               static_cast<std::uint16_t>(q[4] | (q[5] << 8)), static_cast<std::uint16_t>(q[6] | (q[7] << 8)),
               static_cast<std::uint16_t>(q[8] | (q[9] << 8)), static_cast<std::uint16_t>(q[10] | (q[11] << 8))};
        // inside the texture, off its signature row
        if (c.w == 0 || c.h == 0 || c.sx + c.w > w || c.dx + c.w > w || c.sy + c.h > h - 1 || c.dy + c.h > h - 1) {
            out.clear();
            return false;
        }
        out.push_back(c);
    }
    return true;
}

// dst (w x h RGBA, a copy of src) gets every copy, each read from the pristine src.
inline void apply(const std::uint8_t* src, std::uint8_t* dst, int w, const std::vector<Copy>& copies) {
    for (const Copy& c : copies) {
        for (int y = 0; y < c.h; y++) {
            std::memcpy(dst + ((static_cast<std::size_t>(c.dy) + y) * w + c.dx) * 4,
                        src + ((static_cast<std::size_t>(c.sy) + y) * w + c.sx) * 4, static_cast<std::size_t>(c.w) * 4);
        }
    }
}

// One cell's pixels both ways, for the live switch (glTexSubImage2D of the cell): right-handed = the game's own there,
// left-handed = what the copy puts there.
struct Cell {
    Copy at;
    std::vector<std::uint8_t> right, left;
};

inline std::vector<Cell> cells(const std::uint8_t* src, int w, const std::vector<Copy>& copies) {
    std::vector<Cell> out;
    out.reserve(copies.size());
    for (const Copy& c : copies) {
        Cell cell{c, {}, {}};
        cell.right.resize(static_cast<std::size_t>(c.w) * c.h * 4);
        cell.left.resize(cell.right.size());
        for (int y = 0; y < c.h; y++) {
            std::memcpy(cell.right.data() + static_cast<std::size_t>(y) * c.w * 4,
                        src + ((static_cast<std::size_t>(c.dy) + y) * w + c.dx) * 4, static_cast<std::size_t>(c.w) * 4);
            std::memcpy(cell.left.data() + static_cast<std::size_t>(y) * c.w * 4,
                        src + ((static_cast<std::size_t>(c.sy) + y) * w + c.sx) * 4, static_cast<std::size_t>(c.w) * 4);
        }
        out.push_back(std::move(cell));
    }
    return out;
}

}  // namespace tvr::glyphs
