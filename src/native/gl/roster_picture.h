// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 84): a character's picture (gl/roster.h Picture) as plain RGBA on the processor, for what must be known
// of it beside the drawing: where the lenses are painted on his mask, their colour. ETC2 RGB8 whole (ETC1's two ways, T, H, planar),
// by the format's own tables. Pure (tests/roster_picture_test.cpp holds it against the graphics driver's own decoding).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gl/roster.h"

namespace tvr::glx::roster {

// One block of 8 bytes to 4 x 4 dots of RGB, `out[y * 4 + x]`.
inline void etc2_block(const std::uint8_t* b, std::uint8_t out[16][3]) {
    static constexpr int kTable[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    static constexpr int kFar[8] = {3, 6, 11, 16, 23, 32, 41, 64};
    const std::uint32_t hi = std::uint32_t{b[0]} << 24 | std::uint32_t{b[1]} << 16 | std::uint32_t{b[2]} << 8 | b[3];
    const std::uint32_t lo = std::uint32_t{b[4]} << 24 | std::uint32_t{b[5]} << 16 | std::uint32_t{b[6]} << 8 | b[7];
    const auto bits = [&](int from, int n) { return static_cast<int>(hi >> from & ((1u << n) - 1)); };  // (of the first word)
    const auto low = [&](int from, int n) { return static_cast<int>(lo >> from & ((1u << n) - 1)); };
    const auto byte = [](int v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 255)); };
    const auto pick = [&](int x, int y) { return static_cast<int>((lo >> (x * 4 + y + 16) & 1u) << 1 | (lo >> (x * 4 + y) & 1u)); };
    int base[2][3];
    const bool diff = (hi & 2u) != 0, flip = (hi & 1u) != 0;
    if (!diff) {
        for (int c = 0; c < 3; c++) base[0][c] = bits(28 - 8 * c, 4) * 17, base[1][c] = bits(24 - 8 * c, 4) * 17;
    } else {
        int past = -1;
        for (int c = 0; c < 3; c++) {
            const int a = bits(27 - 8 * c, 5), d = bits(24 - 8 * c, 3), e = a + (d > 3 ? d - 8 : d);
            if ((e < 0 || e > 31) && past < 0) past = c;
            const int f = std::clamp(e, 0, 31);
            base[0][c] = a << 3 | a >> 2, base[1][c] = f << 3 | f >> 2;
        }
        if (past == 0 || past == 1) {  // T or H: four colours of the block's own
            int p[2][3], far = 0;
            if (past == 0) {
                p[0][0] = (bits(27, 2) << 2 | bits(24, 2)) * 17, p[0][1] = bits(20, 4) * 17, p[0][2] = bits(16, 4) * 17;
                p[1][0] = bits(12, 4) * 17, p[1][1] = bits(8, 4) * 17, p[1][2] = bits(4, 4) * 17;
                far = kFar[bits(2, 2) << 1 | bits(0, 1)];
            } else {
                p[0][0] = bits(27, 4) * 17, p[0][1] = (bits(24, 3) << 1 | bits(20, 1)) * 17, p[0][2] = (bits(19, 1) << 3 | bits(15, 3)) * 17;
                p[1][0] = bits(11, 4) * 17, p[1][1] = bits(7, 4) * 17, p[1][2] = bits(3, 4) * 17;
                const int a = p[0][0] << 16 | p[0][1] << 8 | p[0][2], c = p[1][0] << 16 | p[1][1] << 8 | p[1][2];
                far = kFar[bits(2, 1) << 2 | bits(0, 1) << 1 | (a >= c ? 1 : 0)];
            }
            for (int y = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++) {
                    const int k = pick(x, y);
                    for (int c = 0; c < 3; c++) {
                        const int v = past == 0 ? (k == 0 ? p[0][c] : k == 1 ? p[1][c] + far : k == 2 ? p[1][c] : p[1][c] - far)
                                                : (k < 2 ? p[0][c] : p[1][c]) + (k % 2 == 0 ? far : -far);
                        out[y * 4 + x][c] = byte(v);
                    }
                }
            }
            return;
        }
        if (past == 2) {  // planar: three corners' colours, evenly between
            const auto six = [](int v) { return v << 2 | v >> 4; };
            const auto seven = [](int v) { return v << 1 | v >> 6; };
            const int o[3] = {six(bits(25, 6)), seven(bits(24, 1) << 6 | bits(17, 6)), six(bits(16, 1) << 5 | bits(11, 2) << 3 | bits(7, 3))};
            const int h[3] = {six(bits(2, 5) << 1 | bits(0, 1)), seven(low(25, 7)), six(low(19, 6))};
            const int v[3] = {six(low(13, 6)), seven(low(6, 7)), six(low(0, 6))};
            for (int y = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++) {
                    for (int c = 0; c < 3; c++) out[y * 4 + x][c] = byte((x * (h[c] - o[c]) + y * (v[c] - o[c]) + 4 * o[c] + 2) >> 2);
                }
            }
            return;
        }
    }
    const int table[2] = {bits(5, 3), bits(2, 3)};
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            const int part = (flip ? y : x) / 2, k = pick(x, y), step = kTable[table[part]][k & 1];
            for (int c = 0; c < 3; c++) out[y * 4 + x][c] = byte(base[part][c] + (k & 2 ? -step : step));
        }
    }
}

struct Texels {
    int w = 0, h = 0;
    std::vector<std::uint8_t> px;  // RGBA, as the file has them from its first row on (v = 0)
    // the nearest one, the picture repeated
    const std::uint8_t* at(float u, float v) const {
        const auto k = [](float x, int n) { return std::clamp(static_cast<int>((x - std::floor(x)) * static_cast<float>(n)), 0, n - 1); };
        return &px[(static_cast<std::size_t>(k(v, h)) * static_cast<std::size_t>(w) + static_cast<std::size_t>(k(u, w))) * 4];
    }
};
// The largest size of it no more than `most` dots a side. False: not a picture.
inline bool texels(const std::vector<std::uint8_t>& bytes, const Picture& p, int most, Texels& out) {
    out = Texels{};
    const Picture::Size* z = nullptr;
    for (const Picture::Size& s : p.sizes) {
        z = &s;
        if (s.w <= most && s.h <= most) break;
    }
    if (z == nullptr || z->at + z->bytes > bytes.size()) return false;
    out.w = z->w, out.h = z->h;
    out.px.assign(static_cast<std::size_t>(z->w) * static_cast<std::size_t>(z->h) * 4, 255);
    const std::uint8_t* d = bytes.data() + z->at;
    if (!p.etc2) {
        std::copy(d, d + out.px.size(), out.px.begin());
        return true;
    }
    for (int by = 0; by < (z->h + 3) / 4; by++) {
        for (int bx = 0; bx < (z->w + 3) / 4; bx++, d += 8) {
            std::uint8_t c[16][3];
            etc2_block(d, c);
            for (int k = 0; k < 16; k++) {
                const int x = bx * 4 + k % 4, y = by * 4 + k / 4;
                if (x < z->w && y < z->h) std::copy(c[k], c[k] + 3, &out.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(z->w) + static_cast<std::size_t>(x)) * 4]);
            }
        }
    }
    return true;
}

}  // namespace tvr::glx::roster
