// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57) for the tests: a suit's model and texture as the game's own files hold them (read from a built APK by
// tools/test_mask.py into build/tests/mask, never kept in the repository), handed on as gl/mask_tap.h hands them at run time.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "vr/mask_shape.h"

namespace mask_game {
struct Suit {
    const char* name;
    int lens;
    const char* tex;
};
inline const Suit kSuits[10] = {{"spiderman", 756, "spiderman"}, {"symbiote", 798, "1"}, {"iron", 438, "2"}, {"superior", 1362, "3"},
                                {"scarlet", 672, "4"}, {"ultimate", 1392, "5"}, {"future", 402, "6"}, {"endofearth", 204, "7"},
                                {"bigtime", 366, "8"}, {"bagman", 0, "7"}};
inline std::vector<unsigned char> file(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
inline std::uint32_t u32(const std::vector<unsigned char>& d, size_t o) {
    std::uint32_t v = 0;
    if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4);
    return v;
}
inline float f32(const std::vector<unsigned char>& d, size_t o) {
    float v = 0;
    if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4);
    return v;
}
// the head's cloth (weights on the head and the neck joints) and the lens piece, in bind space
inline bool model(const std::string& dir, const Suit& s, tvr::MaskMesh& cloth, tvr::MaskMesh& lens) {
    const auto d = file(dir + "/" + s.name + ".bdae");
    if (d.size() < 0x3000) return false;
    size_t weights = 0, nv = 0;
    for (size_t h = 0x2000; h + 0x200 < d.size(); h += 4) {
        const std::uint32_t n = u32(d, h + 0x48);
        if (n < 10 || n > 70 || u32(d, h + 0x90) != n || u32(d, h + 0x3c) != 0x3f800000u) continue;
        if (u32(d, h + 0x60) / 20 > nv) nv = u32(d, h + 0x60) / 20, weights = u32(d, h + 0x58);
    }
    if (nv < 100 || weights + nv * 20 > d.size()) return false;
    size_t vb = 0;
    for (size_t o = 0; o + nv * 56 <= d.size() && vb == 0; o += 4) {
        bool ok = true;
        for (size_t k = 0; k < nv && ok; k = k < 12 ? k + 1 : k + 7) {
            const size_t a = o + k * 56;
            const float l = f32(d, a + 12) * f32(d, a + 12) + f32(d, a + 16) * f32(d, a + 16) + f32(d, a + 20) * f32(d, a + 20);
            ok = std::fabs(l - 1) < 0.05f && std::fabs(f32(d, a)) < 200 && f32(d, a + 8) > -10 && f32(d, a + 8) < 200;
        }
        if (ok) vb = o;
    }
    if (vb == 0) return false;
    const std::uint32_t mark[5] = {4294902016u, 4294967042u, 4294967044u, 4294967043u, 65535u};
    size_t ib = vb + nv * 56;
    const auto vertex = [&](tvr::MaskMesh& m, std::vector<int>& at, std::uint32_t v) {
        if (at[v] < 0) {
            at[v] = static_cast<int>(m.verts());
            const size_t a = vb + v * 56;
            for (size_t i = 0; i < 3; i++) m.pos.push_back(f32(d, a + i * 4)), m.nrm.push_back(f32(d, a + 12 + i * 4));
            m.uv.push_back(f32(d, a + 24)), m.uv.push_back(f32(d, a + 28));
        }
        return static_cast<std::uint32_t>(at[v]);
    };
    std::vector<int> at_c(nv, -1), at_l(nv, -1);
    for (size_t p = 0; p + 80 < d.size(); p++) {
        if (std::memcmp(&d[p], mark, 20) != 0) continue;
        const std::uint32_t lo = u32(d, p + 20), count = u32(d, p + 28), bytes = u32(d, p + 52);
        const bool is_lens = s.lens != 0 && static_cast<int>(count) == s.lens;
        for (size_t t = 0; t + 2 < count; t += 3) {
            std::uint32_t v[3];
            bool head = true;
            for (size_t k = 0; k < 3; k++) {
                std::uint16_t i;
                std::memcpy(&i, &d[ib + (t + k) * 2], 2);
                v[k] = i + lo;
                if (v[k] >= nv) return false;
                float w = 0;
                for (size_t b = 0; b < 4; b++) {
                    const unsigned slot = d[weights + v[k] * 20 + b];
                    if (slot == 0 || slot == 25) w += f32(d, weights + v[k] * 20 + 4 + b * 4);
                }
                head = head && w > 0.5f;
            }
            if (is_lens) for (const std::uint32_t k : v) lens.idx.push_back(vertex(lens, at_l, k));
            else if (head) for (const std::uint32_t k : v) cloth.idx.push_back(vertex(cloth, at_c, k));
        }
        ib += bytes;
    }
    return !cloth.idx.empty();
}
// ETC1 (the game's textures), RGB
inline void etc1(const unsigned char* b, int w, int h, std::vector<unsigned char>& rgb) {
    static const int T[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    rgb.assign(static_cast<size_t>(w * h * 3), 0);
    for (int by = 0; by < h / 4; by++) {
        for (int bx = 0; bx < w / 4; bx++, b += 8) {
            const unsigned hi = static_cast<unsigned>(b[0]) << 24 | b[1] << 16 | b[2] << 8 | b[3];
            const unsigned lo = static_cast<unsigned>(b[4]) << 24 | b[5] << 16 | b[6] << 8 | b[7];
            const bool diff = hi & 2, flip = hi & 1;
            const int cw[2] = {static_cast<int>(hi >> 5 & 7), static_cast<int>(hi >> 2 & 7)};
            int c[2][3];
            for (int i = 0; i < 3; i++) {
                const int f = static_cast<int>(hi >> (24 - 8 * i) & 255);
                if (diff) {
                    const int a = f >> 3, dd = (f & 7) > 3 ? (f & 7) - 8 : f & 7, e = (a + dd) & 31;
                    c[0][i] = a << 3 | a >> 2, c[1][i] = e << 3 | e >> 2;
                } else {
                    c[0][i] = (f >> 4) * 17, c[1][i] = (f & 15) * 17;
                }
            }
            for (int x = 0; x < 4; x++) {
                for (int y = 0; y < 4; y++) {
                    const int k = x * 4 + y, sub = flip ? y / 2 : x / 2;
                    int t = T[cw[sub]][lo >> k & 1];
                    if (lo >> (k + 16) & 1) t = -t;
                    unsigned char* o = &rgb[static_cast<size_t>(((by * 4 + y) * w + bx * 4 + x) * 3)];
                    for (int i = 0; i < 3; i++) o[i] = static_cast<unsigned char>(std::min(255, std::max(0, c[sub][i] + t)));
                }
            }
        }
    }
}
struct Picture {
    int w = 0, h = 0;
    std::vector<unsigned char> px;  // RGBA (rgb), or RGB in `split`'s alpha
};
inline bool texture(const std::string& dir, const Suit& s, Picture& rgba) {
    rgba.w = rgba.h = 1024;
    if (std::strcmp(s.tex, "spiderman") == 0) {
        const auto d = file(dir + "/spiderman_d.and");
        if (d.size() < 52 + 1024 * 1024 * 4) return false;
        rgba.px.assign(d.begin() + 52, d.begin() + 52 + 1024 * 1024 * 4);
        return true;
    }
    const auto c = file(dir + "/" + s.tex + "_rgb.pvr"), a = file(dir + "/" + s.tex + "_alpha.pvr");
    if (c.size() < 52 || a.size() < 52) return false;
    std::vector<unsigned char> rgb, al;
    const int w = static_cast<int>(u32(c, 8)), h = static_cast<int>(u32(c, 4)), aw = static_cast<int>(u32(a, 8)), ah = static_cast<int>(u32(a, 4));
    etc1(&c[u32(c, 0)], w, h, rgb), etc1(&a[u32(a, 0)], aw, ah, al);
    rgba.w = w, rgba.h = h;
    rgba.px.resize(static_cast<size_t>(w * h * 4));
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const auto i = static_cast<size_t>(y * w + x);
            for (size_t k = 0; k < 3; k++) rgba.px[i * 4 + k] = rgb[i * 3 + k];
            rgba.px[i * 4 + 3] = al[static_cast<size_t>(y * ah / h * aw + x * aw / w) * 3];
        }
    }
    return true;
}
}  // namespace mask_game
