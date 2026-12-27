// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 19): src/native/gl/obj_writes.h on the PC: the byte ranges a buffer was written in (pieces sorted and
// joined, past 64 the closest joined: never fewer bytes), whole and mapped writes, the two frames' slots, the indices'
// range of a draw and the bytes a vertex attribute reads. Run: python -I tools/test_obj_writes.py
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "gl/obj_writes.h"

using namespace tvr::glx;

static int g_bad = 0;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main() {
    {  // pieces: sorted, touching ones joined, a hit only where bytes meet
        ObjWrites w;
        obj_writes_add(w, 100, 200);
        obj_writes_add(w, 300, 400);
        obj_writes_add(w, 200, 250);  // touches the first
        CHECK(w.r.size() == 2 && w.r[0].first == 100 && w.r[0].second == 250 && w.r[1].first == 300, "joined: %zu pieces", w.r.size());
        CHECK(obj_writes_hit(w, 0, 100) == kObjUntouched && obj_writes_hit(w, 250, 300) == kObjUntouched &&
                  obj_writes_hit(w, 400, 500) == kObjUntouched, "a hit where no byte meets");
        CHECK(obj_writes_hit(w, 99, 101) == kObjPiece && obj_writes_hit(w, 399, 400) == kObjPiece &&
                  obj_writes_hit(w, 0, 1000) == kObjPiece, "no hit where bytes meet");
        obj_writes_add(w, 50, 350);  // over both
        CHECK(w.r.size() == 1 && w.r[0].first == 50 && w.r[0].second == 400, "joined over both");
        obj_writes_add(w, 10, 10);  // nothing
        CHECK(w.r.size() == 1, "an empty write counted");
        obj_writes_whole(w, true);
        CHECK(obj_writes_hit(w, 0, 1) == kObjMapped && w.r.empty(), "a map: the whole buffer");
        obj_writes_add(w, 0, 10);
        CHECK(w.r.empty() && obj_writes_hit(w, 5000, 5001) == kObjMapped, "a piece after the whole");
        ObjWrites x;
        obj_writes_whole(x, false);
        CHECK(obj_writes_hit(x, 0, 1) == kObjWhole, "glBufferData: whole, not a map");
    }
    {  // past 64 pieces: never a written byte lost
        std::mt19937 rng(7);
        ObjWrites w;
        std::vector<bool> truth(100000, false);
        for (int n = 0; n < 2000; n++) {
            const std::uintptr_t lo = rng() % 99000, hi = lo + 1 + rng() % 200;
            obj_writes_add(w, lo, hi);
            for (std::uintptr_t b = lo; b < hi; b++) truth[b] = true;
            CHECK(w.r.size() <= kObjMostPieces, "%zu pieces", w.r.size());
        }
        int lost = 0;
        for (std::uintptr_t b = 0; b < truth.size(); b++) lost += truth[b] && obj_writes_hit(w, b, b + 1) == kObjUntouched;
        CHECK(lost == 0, "%d written bytes not counted as written", lost);
        for (size_t k = 1; k < w.r.size(); k++) CHECK(w.r[k - 1].second < w.r[k].first, "pieces not sorted and apart");
        ObjWrites few;
        for (int k = 0; k < 64; k++) obj_writes_add(few, static_cast<std::uintptr_t>(k) * 100, static_cast<std::uintptr_t>(k) * 100 + 10);
        CHECK(few.r.size() == 64 && obj_writes_hit(few, 50, 60) == kObjUntouched, "64 pieces joined before they had to be");
    }
    {  // the slots: this frame and the last, an older one forgotten without a loop over buffers
        ObjWrites wr[2];
        obj_writes_add(obj_writes_slot(wr, 10), 0, 100);
        CHECK(obj_written_at(wr, 10, 50, 60) == kObjPiece && obj_written_at(wr, 11, 50, 60) == kObjPiece, "this frame or the next");
        CHECK(obj_written_at(wr, 12, 50, 60) == kObjUntouched, "two frames later still written");
        obj_writes_add(obj_writes_slot(wr, 11), 200, 300);
        obj_writes_whole(obj_writes_slot(wr, 12), true);  // frame 12 takes frame 10's slot
        CHECK(obj_written_at(wr, 12, 50, 60) == kObjMapped && obj_written_at(wr, 13, 250, 260) == kObjMapped, "frame 12's map");
        CHECK(obj_written_at(wr, 14, 0, 1000) == kObjUntouched, "frame 14: none of the last two");
        ObjWrites neg[2];
        obj_writes_add(obj_writes_slot(neg, -1), 0, 4);
        CHECK(obj_written_at(neg, 0, 0, 4) == kObjPiece, "a write before the first frame");
    }
    {  // indices and attribute bytes
        std::vector<std::uint8_t> idx(64, 0);
        const std::uint16_t s[6] = {7, 5, 300, 6, 9, 5};
        std::memcpy(idx.data() + 8, s, sizeof s);
        std::uint32_t lo = 0, hi = 0;
        CHECK(obj_scan_indices(idx, 8, 6, 2, lo, hi) && lo == 5 && hi == 300, "16-bit: %u..%u", lo, hi);
        CHECK(obj_scan_indices(idx, 8, 2, 1, lo, hi) && lo == 0 && hi == 7, "8-bit: %u..%u", lo, hi);
        const std::uint32_t l[2] = {70000, 3};
        std::memcpy(idx.data() + 32, l, sizeof l);
        CHECK(obj_scan_indices(idx, 32, 2, 4, lo, hi) && lo == 3 && hi == 70000, "32-bit: %u..%u", lo, hi);
        CHECK(!obj_scan_indices(idx, 60, 3, 2, lo, hi) && !obj_scan_indices(idx, 65, 1, 1, lo, hi) &&
                  !obj_scan_indices(idx, 0, 0, 2, lo, hi) && !obj_scan_indices(idx, 0, 1, 3, lo, hi),
              "indices past the copy taken");
        std::uintptr_t a = 0, b = 0;
        obj_attrib_bytes(12, 20, 4, 5, 300, a, b);
        CHECK(a == 12 + 100 && b == 12 + 6000 + 4, "strided: %llu..%llu", (unsigned long long)a, (unsigned long long)b);
        obj_attrib_bytes(0, 0, 12, 2, 3, a, b);
        CHECK(a == 24 && b == 48, "packed: %llu..%llu", (unsigned long long)a, (unsigned long long)b);
        std::vector<ObjSpan> sp = {{0, 12, 2, 0, 3}, {12, 24, 2, 4, 7}, {24, 36, 2, 8, 11}};
        obj_spans_forget(sp, 12, 13);
        CHECK(sp.size() == 2 && sp[0].off == 0 && sp[1].off == 24, "a written span kept or an untouched one forgotten");
    }
    std::printf("%s  obj_writes (item 19): pieces, whole and mapped writes, two frames, indices and attribute bytes\n",
                g_bad ? "FAIL" : "PASS");
    return g_bad ? 1 : 0;
}
