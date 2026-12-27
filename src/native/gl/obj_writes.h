// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 19, motion): SpaceWarp's cars and people by the bytes each draw reads. Until 1.0.0 a draw
// was left out of SpaceWarp's own motion when ANY write reached a buffer it reads in this frame or the last (gl_layer.cpp
// capture_object): the game's pools are written piece by piece every frame (its buffer unlock = glUnmapBufferOES, or
// glBufferSubData(target, the lock's offset, the lock's size): 0x695a2c-0x695a68), so about 180 rigid draws a frame
// (cars, props: logs (24) and (31)) stepped at the game's 36 Hz in the headset's 72 Hz pictures. Now the writes of the
// last two frames are kept as byte ranges per buffer: a glBufferData or a map = the whole buffer (what a map writes is
// not known), glBufferSubData = [offset, offset + size); a draw is left out only when the bytes IT reads were written.
// The pure part (no GL), tested on the PC by tests/obj_writes_test.cpp; gl_layer.cpp keeps one per buffer.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace tvr::glx {

// One frame's writes into one buffer
struct ObjWrites {
    long frame = -10;
    bool whole = false, map = false;  // the whole buffer (by glBufferData or a map: `map`)
    std::vector<std::pair<std::uintptr_t, std::uintptr_t>> r;  // the pieces [lo, hi): sorted, apart
};
constexpr std::size_t kObjMostPieces = 64;

// What a write is (obj_written_at): untouched, a piece written by sub-data, the whole buffer, the whole buffer by a map
enum { kObjUntouched = 0, kObjPiece = 1, kObjWhole = 2, kObjMapped = 3 };

// A piece [lo, hi) written: sorted in, joined with the pieces it touches; past kObjMostPieces the two closest neighbours
// are joined (the bytes between counted as written too: always more, never fewer)
inline void obj_writes_add(ObjWrites& w, std::uintptr_t lo, std::uintptr_t hi) {
    if (w.whole || hi <= lo) return;
    auto& r = w.r;
    std::size_t i = 0;
    while (i < r.size() && r[i].second < lo) i++;
    std::size_t j = i;
    std::uintptr_t a = lo, b = hi;
    while (j < r.size() && r[j].first <= hi) {
        a = std::min(a, r[j].first);
        b = std::max(b, r[j].second);
        j++;
    }
    r.erase(r.begin() + static_cast<std::ptrdiff_t>(i), r.begin() + static_cast<std::ptrdiff_t>(j));
    r.insert(r.begin() + static_cast<std::ptrdiff_t>(i), {a, b});
    if (r.size() > kObjMostPieces) {
        std::size_t k = 0;
        for (std::size_t n = 1; n + 1 < r.size(); n++) {
            if (r[n + 1].first - r[n].second < r[k + 1].first - r[k].second) k = n;
        }
        r[k].second = r[k + 1].second;
        r.erase(r.begin() + static_cast<std::ptrdiff_t>(k + 1));
    }
}
inline void obj_writes_whole(ObjWrites& w, bool map) {
    w.whole = true;
    w.map = w.map || map;
    w.r.clear();
}
// What [lo, hi) meets in one frame's writes
inline int obj_writes_hit(const ObjWrites& w, std::uintptr_t lo, std::uintptr_t hi) {
    if (w.whole) return w.map ? kObjMapped : kObjWhole;
    for (const auto& p : w.r) {
        if (p.first >= hi) break;
        if (p.second > lo) return kObjPiece;
    }
    return kObjUntouched;
}
// The slot of `frame` (wr[frame & 1]), emptied when it held an older frame's: no loop over the buffers each frame
inline ObjWrites& obj_writes_slot(ObjWrites (&wr)[2], long frame) {
    ObjWrites& w = wr[frame & 1];
    if (w.frame != frame) {
        w.frame = frame;
        w.whole = w.map = false;
        w.r.clear();
    }
    return w;
}
// What [lo, hi) meets in the writes of `frame` and the frame before (the most of the two)
inline int obj_written_at(const ObjWrites (&wr)[2], long frame, std::uintptr_t lo, std::uintptr_t hi) {
    int most = kObjUntouched;
    for (const ObjWrites& w : wr) {
        if (w.frame == frame || w.frame == frame - 1) most = std::max(most, obj_writes_hit(w, lo, hi));
    }
    return most;
}

// The vertices a draw of `count` indices of `el` bytes at byte `off` reads: the lowest and highest index (indices as
// the game wrote them, little-endian); false where they are not all there
inline bool obj_scan_indices(const std::vector<std::uint8_t>& idx, std::uintptr_t off, std::size_t count, std::size_t el,
                             std::uint32_t& lo, std::uint32_t& hi) {
    if (count == 0 || (el != 1 && el != 2 && el != 4) || off > idx.size() || count > (idx.size() - off) / el) return false;
    lo = 0xFFFFFFFFu;
    hi = 0;
    const std::uint8_t* at = idx.data() + off;
    for (std::size_t k = 0; k < count; k++) {
        std::uint32_t v = 0;
        if (el == 1) {
            v = at[k];
        } else if (el == 2) {
            v = static_cast<std::uint32_t>(at[2 * k]) | static_cast<std::uint32_t>(at[2 * k + 1]) << 8;
        } else {
            v = static_cast<std::uint32_t>(at[4 * k]) | static_cast<std::uint32_t>(at[4 * k + 1]) << 8 |
                static_cast<std::uint32_t>(at[4 * k + 2]) << 16 | static_cast<std::uint32_t>(at[4 * k + 3]) << 24;
        }
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    return true;
}

// A draw's indices' range, kept until a write reaches its bytes
struct ObjSpan {
    std::uintptr_t off = 0, end = 0;
    std::uint32_t el = 0, lo = 0, hi = 0;
};
constexpr std::size_t kObjMostSpans = 1024;
inline void obj_spans_forget(std::vector<ObjSpan>& s, std::uintptr_t lo, std::uintptr_t hi) {
    s.erase(std::remove_if(s.begin(), s.end(), [&](const ObjSpan& x) { return x.off < hi && x.end > lo; }), s.end());
}

// The bytes [lo, hi) of a vertex attribute read by vertices first..last (stride 0: packed)
inline void obj_attrib_bytes(std::uintptr_t offset, std::size_t stride, std::size_t elem, std::uint32_t first,
                             std::uint32_t last, std::uintptr_t& lo, std::uintptr_t& hi) {
    const std::size_t step = stride != 0 ? stride : elem;
    lo = offset + static_cast<std::uintptr_t>(first) * step;
    hi = offset + static_cast<std::uintptr_t>(last) * step + elem;
}

}  // namespace tvr::glx
