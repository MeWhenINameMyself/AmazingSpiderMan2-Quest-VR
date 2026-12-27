// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59, perf87): gl/frame_passes.h: a frame's passes, what each reads in and writes out, and the depths nobody needs.
// Run by tools/test_frame_passes.py.
#include "gl/frame_passes.h"

#include <cmath>
#include <cstdio>

using namespace tvr::glx;
namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    std::printf("%s %s (%g)\n", ok ? "ok   " : "FAIL ", what, v);
    g_bad += ok ? 0 : 1;
}
}  // namespace

int main() {
    const PassPicture sun_c{1, 16}, sun_d{2, 16}, scene_c{3, 32}, scene_d{4, 34}, half{5, 4}, eye_c{6, 17}, eye_d{7, 17}, flat_d{8, 17};
    {   // the game's frame, about: the sun's map (its depth read as a picture), the scene, a copy, a glow, the eye's picture
        FramePasses f;
        f.go(20, 2048, 2048, sun_c, sun_d);
        f.clear(true, true), f.draw(true), f.draw(true);
        f.go(19, 2016, 2112, scene_c, scene_d);
        f.clear(true, true), f.read(sun_d.id);
        for (int i = 0; i < 200; i++) f.draw(true);
        f.read(scene_c.id);
        f.go(9, 504, 528, half, {});
        f.draw(false);
        f.go(0, 2016, 2112, eye_c, eye_d);
        f.read(half.id), f.draw(false);
        const FramePasses::Totals t = f.end();
        std::printf("      %s\n", t.text.c_str());
        check(t.passes == 4, "four passes", t.passes);
        check(t.idle == 1 && std::fabs(t.idle_mb - 34) < 1e-6 && t.idle_text == "19 (2016x2112)", "the scene's depth is written out for nothing; the sun's is read", t.idle_mb);
        check(std::fabs(t.loaded[0] - 21) < 1e-6 && t.loaded[1] == 0, "the glow's and the eye's old pictures are read in to be drawn over", t.loaded[0]);
        check(std::fabs(t.stored[0] - 69) < 1e-6 && std::fabs(t.stored[1] - 50) < 1e-6, "written out in all (the eye's depth, never touched, is not)", t.stored[1]);
    }
    {   // the same framebuffer gone back to: its depth is needed between, not after
        FramePasses f;
        f.go(1, 100, 100, eye_c, flat_d);
        f.clear(true, true), f.draw(true);
        f.go(2, 100, 100, half, {});
        f.draw(false);
        f.go(1, 100, 100, eye_c, flat_d);
        f.draw(true);
        const FramePasses::Totals t = f.end();
        check(t.passes == 3 && t.idle == 1 && std::fabs(t.loaded[1] - 17) < 1e-6, "gone back to: read in once, needless only at the end", t.idle);
    }
    {   // a depth never cleared is what the next frame starts from
        FramePasses f;
        f.go(1, 100, 100, eye_c, flat_d);
        f.draw(true);
        check(f.end().idle == 0, "never cleared: the next frame's, kept");
        FramePasses g;
        check(g.end().passes == 0, "an empty frame");
        g.go(1, 10, 10, {}, {});
        g.clear(true, true), g.draw(true);
        check(g.end().passes == 0, "a framebuffer of nothing known: no pass");
    }
    std::printf("frame_passes_test: %s\n", g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad != 0;
}
