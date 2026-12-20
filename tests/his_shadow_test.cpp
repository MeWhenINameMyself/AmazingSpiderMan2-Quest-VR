// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.10 (vis67) his shadow whole (gl/his_shadow.h): render64 saw his head and arms but no torso in his shadow in the
// frames 0.6.9's body vanished. Here the count the headset tells: every piece of him drawn for the eyes (twice: both
// eyes, each mesh once) and into the light's pass every frame -> "his shadow whole"; the torso left out of the light's pass
// in 3 frames -> 3 frames with fewer; no light's pass in a frame -> one with none; a frame his body was not drawn for the
// eyes not counted; the eyes' least and most pieces; the count again from 0 once told. Run by tools/test_his_shadow.py.
#include "gl/his_shadow.h"

#include <cstdio>

using namespace tvr::glx;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, v);
}
skin::MeshKey piece(int i) {
    skin::MeshKey k;
    k.pos_buffer = 10 + i;
    k.elem_buffer = 20 + i;
    k.count = 300 * (i + 1);
    return k;
}
// A frame: his 4 pieces (head, torso, arms, legs) for both eyes; into the light's pass those of `light` (a bit mask)
void frame(HisShadowCount& c, long f, unsigned light, bool eyes = true) {
    for (int e = 0; e < 2 && eyes; e++) {
        for (int i = 1; i < 4; i++) c.draw(f, piece(i), true);  // (the head left out for the eyes: body_fade)
    }
    for (int i = 0; i < 4; i++) {
        if (light & (1u << i)) c.draw(f, piece(i), false);
    }
}
}  // namespace

int main() {
    {
        HisShadowCount c;
        for (long f = 1; f <= 100; f++) frame(c, f, 0xF);
        frame(c, 101, 0);  // (closes frame 100)
        const HisShadowCount::Told t = c.take();
        check(t.frames == 100, "frames his body was drawn", static_cast<double>(t.frames));
        check(t.light_most == 4 && t.light_least == 4 && t.fewer == 0 && t.none == 0, "every frame whole", t.light_least);
        check(t.eyes_min == 3 && t.eyes_most == 3, "the eyes' pieces: each mesh once, both eyes", t.eyes_most);
    }
    {
        HisShadowCount c;
        for (long f = 1; f <= 50; f++) frame(c, f, f >= 20 && f < 23 ? 0xD : 0xF);  // (the torso, piece 1, left out)
        frame(c, 51, 0xF);
        const HisShadowCount::Told t = c.take();
        check(t.frames == 50 && t.fewer == 3 && t.light_least == 3 && t.none == 0, "the torso out of 3 frames: 3 fewer",
              static_cast<double>(t.fewer));
        const HisShadowCount::Told again = c.take();
        check(again.frames == 0 && again.fewer == 0 && again.light_most == 0, "told: from 0 again");
    }
    {
        HisShadowCount c;
        frame(c, 1, 0xF);
        frame(c, 2, 0);               // no light's pass this frame
        frame(c, 3, 0xF, false);      // his body not drawn for the eyes: not counted
        frame(c, 4, 0xF);
        frame(c, 5, 0xF);
        const HisShadowCount::Told t = c.take();
        check(t.frames == 3 && t.none == 1 && t.fewer == 1, "a frame with none, a frame unseen not counted",
              static_cast<double>(t.frames));
    }
    {  // the shadows off: the light's pass never has him
        HisShadowCount c;
        for (long f = 1; f <= 10; f++) frame(c, f, 0);
        frame(c, 11, 0);
        const HisShadowCount::Told t = c.take();
        check(t.frames == 10 && t.light_most == 0 && t.none == 10 && t.fewer == 0, "no shadow: none, and not fewer");
    }
    std::printf(g_bad == 0 ? "his_shadow_test: every case holds\n" : "his_shadow_test: %d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
