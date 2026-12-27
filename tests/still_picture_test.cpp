// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 41) the paused world behind the menu: vr/still_picture.h. A pause of 10 s: drawn once, kept in every other
// frame (the base drew it 720 times); drawn again at once for another snapshot, another size, the calm place coming or going,
// a frame between that showed something else, and where it was not whole in both eyes. Run by tools/test_still_picture.py.
#include <cstdio>

#include "vr/still_picture.h"

using tvr::StillPicture;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, int v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%d)\n", what, v);
}
bool show(StillPicture& s, long frame, long serial = 1, int w = 2016, int h = 2112, bool stage = true, bool whole = true) {
    if (s.keep(frame, serial, w, h, stage)) return false;
    s.drawn(frame, serial, w, h, stage, whole);
    return true;  // (drawn)
}
}  // namespace

int main() {
    StillPicture s;
    int drawn = 0;
    for (long f = 100; f < 820; f++) drawn += show(s, f) ? 1 : 0;
    check(drawn == 1, "a pause of 720 frames is drawn once", drawn);
    check(show(s, 820, 2), "another snapshot: drawn");
    check(!show(s, 821, 2), "then kept");
    check(show(s, 822, 2, 1680, 1760), "another size: drawn");
    check(show(s, 823, 2, 1680, 1760, false), "the calm place gone: drawn");
    check(!show(s, 824, 2, 1680, 1760, false), "then kept");
    check(show(s, 826, 2, 1680, 1760, false), "a frame between that showed something else: drawn");
    s.whole = false;  // (a held frame: the eyes' images are its now)
    check(show(s, 827, 2, 1680, 1760, false), "after a held frame: drawn");
    check(show(s, 828, 3, 1680, 1760, true, false), "another snapshot: drawn, not whole in both eyes");
    check(show(s, 829, 3, 1680, 1760, true, true), "not whole before: drawn again");
    check(!show(s, 830, 3, 1680, 1760, true), "then kept");
    std::printf("still_picture_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
