// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 41, the owner: the part of the world seen behind the pause menu flickers a bit): the world
// behind the menu is one still picture, yet every paused frame took another of the headset's images and drew it again into
// both eyes (a copy, the dim, the faded edge), at 32 to 50 frames a second of 72 in his log. Now it is drawn once and the
// layer goes on showing that very image, turned by the headset at the display's own rate, until something of it changes:
// another snapshot, the pictures' size, the calm place round it coming or going, or a frame that showed something else.
// Pure: tests/still_picture_test.cpp (tools/test_still_picture.py).
#pragma once

namespace tvr {

struct StillPicture {
    long frame = -10;    // the last frame that showed it
    long serial = -1;    // the snapshot it was drawn from
    int w = 0, h = 0;
    bool stage = false, whole = false;

    // Frame `now_frame` shows the same picture as the frame before did: kept (nothing drawn). False: draw it, then drawn().
    bool keep(long now_frame, long now_serial, int now_w, int now_h, bool now_stage) {
        if (!whole || now_frame != frame + 1 || now_serial != serial || now_w != w || now_h != h || now_stage != stage) return false;
        frame = now_frame;
        return true;
    }
    // Drawn now into both eyes; `all`: whole in both (with the calm place: its edges faded in both), else drawn again next.
    void drawn(long now_frame, long now_serial, int now_w, int now_h, bool now_stage, bool all) {
        frame = now_frame, serial = now_serial, w = now_w, h = now_h, stage = now_stage, whole = all;
    }
};

}  // namespace tvr
