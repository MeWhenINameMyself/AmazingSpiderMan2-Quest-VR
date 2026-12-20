// SPDX-License-Identifier: GPL-3.0-or-later
#include "gl/touch_glyphs.h"
#include <cassert>
#include <cmath>
#include <fstream>
using namespace tvr::glyphs;
int main(int argc, char** argv) {
    assert(argc == 4);
    // the texture's side from the file's size (1024: the atlases; 512: the spare pad picture, session 62)
    std::ifstream probe(argv[1], std::ios::binary | std::ios::ate);
    const int w = static_cast<int>(std::lround(std::sqrt(static_cast<double>(probe.tellg()) / 4)));
    assert(w == 1024 || w == 512);
    assert(sig_x(1024) == kSigX && sig_x(w) == w - kSigTail);
    std::vector<uint8_t> src(w*w*4), expected(src.size());
    assert(std::ifstream(argv[1], std::ios::binary).read((char*)src.data(), src.size()));
    assert(std::ifstream(argv[2], std::ios::binary).read((char*)expected.data(), expected.size()));
    std::vector<Copy> ops;
    assert(read_sign(src.data(), w, w, ops));
    auto dst = src;
    apply(src.data(), dst.data(), w, ops);
    assert(dst == expected && src != dst);
    for (auto& cell : cells(src.data(), w, ops)) {
        auto c = cell.at;
        for (int y=0; y<c.h; ++y) {
            int i=((c.dy+y)*w+c.dx)*4;
            assert(!memcmp(cell.left.data()+y*c.w*4, &expected[i], c.w*4));
            memcpy(&dst[i], cell.right.data()+y*c.w*4, c.w*4);
        }
    }
    assert(dst == src);
    int start = ((w-1)*w+sig_x(w))*4;
    int end = start + ((14+12*ops.size()+2)/3)*4;
    for (int i=start; i<end; ++i) {
        if (i == end-2) continue; // one padding byte
        src[i] ^= 1;
        assert(!read_sign(src.data(), w, w, ops));
        src[i] ^= 1;
    }
    assert(std::ifstream(argv[3], std::ios::binary).read((char*)src.data(), src.size()));
    assert(!read_sign(src.data(), w, w, ops));
}
