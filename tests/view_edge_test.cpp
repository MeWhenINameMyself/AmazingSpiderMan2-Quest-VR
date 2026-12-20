// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.10 (vis67) how far the lens's view reaches past the picture given to it (vr/view_edge.h), for the owner's 0.6.9 point
// 7 (a black box at the bottom): the Quest 3's left eye (log 19: left -54 right 40 up 44 down -55) and a picture drawn with
// 6 degrees to spare all round covers it still and turned up to 6 degrees any way; a head that turned down 10 degrees since
// the picture was drawn leaves 4 short at the bottom and none at the top; turned left, short on the left; a roll short at
// the corners on the sides it turns to; a picture drawn with no spare covered exactly; a picture with 13 to spare turned
// 12 down covered; the count's sides and slack. Run by tools/test_view_edge.py.
#include "vr/view_edge.h"

#include <cmath>
#include <cstdio>

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, v);
}
constexpr float kRad = 3.14159265f / 180.0f;
quest::Quat about(float x, float y, float z, float deg) {
    const float h = deg * kRad * 0.5f, s = std::sin(h);
    return {x * s, y * s, z * s, std::cos(h)};
}
}  // namespace

int main() {
    const float lens[4] = {-54 * kRad, 40 * kRad, 44 * kRad, -55 * kRad};
    float pic[4];
    for (int k = 0; k < 4; k++) pic[k] = lens[k] + (k == 0 || k == 3 ? -6 : 6) * kRad;
    const quest::Quat still{};
    {
        const EdgeShort e = edge_short(still, lens, still, pic);
        check(e.most() == 0.0f, "the lens's view inside the picture with 6 to spare", e.most());
        const EdgeShort same = edge_short(still, lens, still, lens);
        check(same.most() < 0.01f, "a picture exactly the lens's view: covered", same.most());
    }
    for (const float deg : {5.5f, -5.5f}) {  // turned up/down, left/right within the spare
        const EdgeShort p = edge_short(about(1, 0, 0, deg), lens, still, pic);
        check(p.most() == 0.0f, "pitched within the spare: covered", deg);
        // (yaw: the spare on the flat picture in tangents is more than 6 at its edge; within it)
        const EdgeShort y = edge_short(about(0, 1, 0, deg), lens, still, pic);
        check(y.most() == 0.0f, "turned within the spare: covered", deg);
    }
    {  // the head turned 10 down since the picture: about 4 short at the bottom (a flat picture's tangents: near 4)
        const EdgeShort e = edge_short(about(1, 0, 0, -10), lens, still, pic);
        check(e.side[3] > 2.5f && e.side[3] < 5.5f, "10 down: short at the bottom", e.side[3]);
        check(e.side[2] == 0.0f, "10 down: none at the top", e.side[2]);
    }
    {  // turned 12 left (yaw +12 about up): short on the left only
        const EdgeShort e = edge_short(about(0, 1, 0, 12), lens, still, pic);
        check(e.side[0] > 2.0f, "12 left: short on the left", e.side[0]);
        check(e.side[1] == 0.0f, "12 left: none on the right", e.side[1]);
    }
    {  // a roll of 15 degrees: the corners reach out on the sides
        const EdgeShort e = edge_short(about(0, 0, 1, 15), lens, still, pic);
        check(e.most() > 1.0f, "a roll of 15: short at some corner", e.most());
    }
    {  // the picture with 13 to spare (turning), the head 12 down since: covered
        float wide[4];
        for (int k = 0; k < 4; k++) wide[k] = lens[k] + (k == 0 || k == 3 ? -13 : 13) * kRad;
        const EdgeShort e = edge_short(about(1, 0, 0, -12), lens, still, wide);
        check(e.side[3] == 0.0f, "13 to spare, 12 down: covered", e.side[3]);
    }
    {  // a picture drawn from a pose turned away 120 degrees: as far out as it goes (90) on that side
        const EdgeShort e = edge_short(about(0, 1, 0, 120), lens, still, pic);
        check(e.side[0] >= 89.0f, "turned right round: the left side wholly out", e.side[0]);
    }
    {  // the count
        EdgeCount c;
        EdgeShort none, bottom, tiny;
        bottom.side[3] = 3.0f;
        tiny.side[1] = 0.1f;
        c.add(none);
        c.add(bottom);
        c.add(tiny);
        check(c.frames == 3 && c.short_frames == 1, "the count: one frame short", static_cast<double>(c.short_frames));
        check(c.side_frames[3] == 1 && c.side_most[3] == 3.0f && c.side_frames[1] == 0, "the count: the bottom, the slack");
        check(c.most() == 3.0f, "the most");
        c.told();
        check(c.frames == 0 && c.most() == 0.0f, "told: again from 0");
    }
    std::printf(g_bad == 0 ? "view_edge_test: every case holds\n" : "view_edge_test: %d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
