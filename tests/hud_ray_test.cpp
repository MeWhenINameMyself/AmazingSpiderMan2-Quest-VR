// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s, log 21 at 98.204: the HUD pointer's ray flashed as a card's step ended and
// he shot a web): vr/hud_ray.h. At 72 Hz: a pointer in play for a few frames at a card's end draws no ray (with or without a
// trigger held); a card that stays: its ray from kSettle s on, every frame after; a hand whose trigger was held as it came: no
// ray until let go, then at once; the pointer gone and back: the wait again. Run by tools/test_hud_ray.py.
#include "vr/hud_ray.h"

#include <cstdio>
#include <initializer_list>

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, v);
}
constexpr double kFrame = 1.0 / 72.0;
}  // namespace

int main() {
    check(!HudRayGate::allow_held(true,false,false), "fight: a held frame cannot steal the web trigger");
    check(HudRayGate::allow_held(true,true,false), "Skip in a cutscene");
    check(HudRayGate::allow_held(true,false,true), "a real card keeps its pointer");
    check(HudRayGate::allow_held(false,false,false), "ordinary HUD touch");
    double t = 100.0;
    {  // a card's end: the pointer in play 1, 3, 8 frames (the log: the card gone and the pointer in play in one frame)
        for (int frames : {1, 3, 8, 17}) {
            for (int stale = 0; stale < 2; stale++) {
                HudRayGate g;
                int drawn = 0;
                for (int f = 0; f < frames; f++, t += kFrame) drawn += g.shown(f == 0, stale != 0, t) ? 1 : 0;
                check(drawn == 0, "a card's end: the ray drawn", frames);
                t += 1.0;  // (play goes on: the pointer out)
            }
        }
    }
    {  // a card that stays: drawn from kSettle on, every frame
        HudRayGate g;
        const double from = t;
        int first = -1, gaps = 0;
        for (int f = 0; f < 200; f++, t += kFrame) {
            const bool s = g.shown(f == 0, false, t);
            if (s && first < 0) first = f;
            if (!s && first >= 0) gaps++;
        }
        check(first >= 0 && first * kFrame + 1e-9 >= HudRayGate::kSettle && first * kFrame < HudRayGate::kSettle + 2 * kFrame,
              "a card: the ray not from kSettle s on", first);
        check(gaps == 0, "a card: the ray gone again", gaps);
        (void)from;
    }
    {  // a trigger held as it came: no ray until let go, then at once (past kSettle)
        HudRayGate g;
        int f = 0;
        bool any = false;
        for (; f < 60; f++, t += kFrame) any = g.shown(f == 0, true, t) || any;
        check(!any, "a held trigger: the ray drawn");
        check(g.shown(false, false, t), "let go past kSettle: the ray not drawn at once");
        t += kFrame;
    }
    {  // the pointer gone and back: the wait again
        HudRayGate g;
        for (int f = 0; f < 40; f++, t += kFrame) g.shown(f == 0, false, t);
        t += 0.5;
        check(!g.shown(true, false, t), "back: drawn at once");
    }
    // 1.0.1 (item 38; the owner's video 014429: the ray and dot from his right hand while an NPC talks): hidden in a talk; a
    // card/tutorial/skill pop-up over it, a cutscene's Skip, or option talk_pointer keeps them; out of a talk nothing changes
    check(HudRayGate::talk_hidden(true, false, false, false), "a talk: the ray and dot drawn");
    check(!HudRayGate::talk_hidden(true, true, false, false), "a card over a talk: its pointer hidden");
    check(!HudRayGate::talk_hidden(true, false, true, false), "a cutscene's Skip: its pointer hidden");
    check(!HudRayGate::talk_hidden(true, false, false, true), "option talk_pointer on: the ray hidden");
    check(!HudRayGate::talk_hidden(false, false, false, false), "no talk: the ray hidden");
    check(!HudRayGate::talk_hidden(false, true, false, false), "a card: the ray hidden");
    std::printf("hud_ray_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
