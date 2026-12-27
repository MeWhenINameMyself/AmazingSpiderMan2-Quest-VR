// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 54; the owner: "quest 3/3s image quality/picture can be much clearer while maintaining good
// performance"): the Quest 3 / 3S Auto row (vr/clarity.h), the edge margin (gl/scene_size.h), the headset smoothing on the
// eyes' layer (xr/xr.h), foveation off while the GPU has room (fov_step), the motion images' size. Exit 0 when all hold.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gl/scene_size.h"
#include "vr/clarity.h"
#include "vr/picture_log.h"

using namespace tvr;

static int g_bad = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL  %s\n", what);
        g_bad++;
    }
}

int main() {
    const ClarityAuto q3 = clarity_auto("eureka", "Quest 3"), q3s = clarity_auto("panther", "Quest 3S");
    const ClarityAuto q2 = clarity_auto("hollywood", "Quest 2"), pro = clarity_auto("seacliff", "Quest Pro");
    const ClarityAuto q1 = clarity_auto("monterey", "Quest"), unk = clarity_auto("", "");

    // R1: a Quest 3 / 3S's dynamic foveation at most Medium (1.0.0 sat at Low to Medium in play; High's edges blurred
    // busy moments for 1-2 ms at most); the rest of their row as before; the other headsets' rows untouched
    check(q3.foveation == 2 && q3s.foveation == 2, "R1: a Quest 3 / 3S's Auto foveation is not Medium");
    check(q3.resolution == 120 && q3s.resolution == 120 && q3.lod_bias == -0.25f && !q3.sharp_profile,
          "R1: the rest of the Quest 3's row changed");
    check(q2.foveation == 2 && pro.foveation == 2 && q2.resolution == 100 && q2.sharp_profile, "R1: the Quest 2 / Pro row");
    check(q1.foveation == 3 && unk.foveation == 3 && q1.resolution == 120, "R1: the first Quest's / unknown's row");

    // R3: Texture sharpness Auto: 8x on a Quest 3 / 3S, 4x on every other headset (1.0.0's)
    check(q3.anisotropy == 8 && q3s.anisotropy == 8, "R3: a Quest 3 / 3S's Auto anisotropy is not 8x");
    check(q2.anisotropy == 4 && pro.anisotropy == 4 && q1.anisotropy == 4 && unk.anisotropy == 4,
          "R3: another headset's Auto anisotropy is not 4x");

    // R4: Headset smoothing: Auto Quality on a Quest 3S (its picture 1.10x its panel), Normal on a Quest 3, Off elsewhere;
    // on the eyes' layer with the sharpening when the headset does not pick the filter; the automatic path exactly 0.6.8's
    check(q3s.super_sampling == 2 && q3.super_sampling == 1, "R4: a Quest 3S / 3's Auto smoothing is not Quality / Normal");
    check(q2.super_sampling == 0 && pro.super_sampling == 0 && q1.super_sampling == 0 && unk.super_sampling == 0,
          "R4: another headset's Auto smoothing is not Off");
    check(q3s.foveation == q3.foveation && q3s.anisotropy == q3.anisotropy && q3s.resolution == q3.resolution &&
              q3s.lod_bias == q3.lod_bias,
          "R4: the 3S's own row differs from the Quest 3's past the smoothing");
    using namespace quest;
    check(eye_layer_flags(true, true, 2, false, 1) == (kLayerQualitySharpening | kLayerNormalSuperSampling),
          "R4: quality sharpening + normal smoothing not on the layer");
    check(eye_layer_flags(true, true, 1, false, 2) == (kLayerNormalSharpening | kLayerQualitySuperSampling),
          "R4: normal sharpening + quality smoothing not on the layer");
    check(eye_layer_flags(true, false, 0, true, 2) == kLayerQualitySuperSampling,
          "R4: smoothing alone (no automatic filter offered) not on the layer");
    for (int ss = 0; ss <= 2; ss++) {
        check(eye_layer_flags(true, true, 2, true, ss) == eye_layer_flags(true, true, 2, true),
              "R4: the headset's own pick (automatic filter) changed by the smoothing");
        check(eye_layer_flags(false, true, 2, false, ss) == 0, "R4: flags asked of a runtime without the layer settings");
    }
    check(eye_layer_flags(true, true, 2, false, 0) == eye_layer_flags(true, true, 2, false),
          "R4: smoothing Off is not 1.0.0's flags");

    // R6: foveation off while the GPU has room: On on a Quest 3 / 3S, Off elsewhere; Low -> off only with the GPU counter
    // and the GPU under 65% of the budget for 3 s; off -> Low the moment the GPU is late; `room` false: exactly fov_step
    check(q3.fov_room && q3s.fov_room && !q2.fov_room && !pro.fov_room && !q1.fov_room && !unk.fov_room,
          "R6: the Auto 'foveation off when there is room' is not On on a Quest 3 / 3S only");
    {
        const double p72 = 1.0 / 72.0;  // SpaceWarp: 27.8 ms a game frame; 65% = 18.1 ms
        double calm = 0, room = 0;
        FovStep st = fov_step_room(1, 2, 1.0, calm, room, true, 0, 15.0, 0.02, p72, 2);
        check(st.level == 1, "R6: off before 3 s of room");
        st = fov_step_room(1, 2, 3.5, calm, room, true, 0, 15.0, 0.02, p72, 2);
        check(st.level == 0, "R6: not off after 3 s with the GPU under 65%");
        st = fov_step_room(0, 2, 4.0, calm, room, true, 0, 20.0, 0.02, p72, 2);
        check(st.level == 0, "R6: off left with the GPU at 72%, nothing missed (not late)");
        st = fov_step_room(0, 2, 4.5, calm, room, true, 4, 23.0, 0.02, p72, 2);
        check(st.level == 1 && st.late, "R6: off not back to Low (only Low) with the GPU late");
        calm = room = 0;  // the GPU at 70% without misses: calm (Medium -> Low) but no room: never off
        st = fov_step_room(1, 2, 1.0, calm, room, true, 0, 19.5, 0.02, p72, 2);
        st = fov_step_room(1, 2, 5.0, calm, room, true, 0, 19.5, 0.02, p72, 2);
        check(st.level == 1, "R6: off without the GPU under 65%");
        calm = room = 0;  // no GPU counter: never off
        st = fov_step_room(1, 2, 1.0, calm, room, true, 0, 0.0, 0.010, p72, 2);
        st = fov_step_room(1, 2, 5.0, calm, room, true, 0, 0.0, 0.010, p72, 2);
        check(st.level == 1, "R6: off without the headset's GPU counter");
        // room false: exactly fov_step, never under Low (and a level 0 left by a live switch goes back to Low)
        double c1 = 0, c2 = 0, r2 = 0;
        bool same = true;
        const double gpus[] = {5.0, 15.0, 20.0, 25.0, 27.0, 0.0};
        int l1 = 2, l2 = 2;
        for (int k = 0; k < 24; k++) {
            const double g = gpus[k % 6], t = 0.5 * k;
            const long miss = k % 4 == 0 ? 3 : 0;
            l1 = fov_step(l1, 3, t, c1, miss, g, 0.02, p72, 2).level;
            l2 = fov_step_room(l2, 3, t, c2, r2, false, miss, g, 0.02, p72, 2).level;
            same = same && l1 == l2 && l2 >= 1;
        }
        check(same, "R6: room off is not exactly fov_step");
        double c3 = 0, r3 = 0;
        check(fov_step_room(0, 2, 1.0, c3, r3, false, 0, 5.0, 0.01, p72, 2).level == 1, "R6: off kept with the option off");
    }

    // R7: Smoother motion detail: the motion images at the runtime's size x 1 / 1.5 / 2, even; 1 exactly the runtime's
    {
        int w = 0, h = 0;
        quest::motion_image_size(420, 440, 1.0f, w, h);
        check(w == 420 && h == 440, "R7: Normal is not the runtime's own size");
        quest::motion_image_size(420, 440, 1.5f, w, h);
        check(w == 630 && h == 660, "R7: Fine is not 1.5x (630 x 660)");
        quest::motion_image_size(420, 440, 2.0f, w, h);
        check(w == 840 && h == 880, "R7: Finest is not 2x (840 x 880)");
        quest::motion_image_size(421, 441, 1.5f, w, h);
        check(w % 2 == 0 && h % 2 == 0, "R7: an odd size");
        quest::motion_image_size(420, 440, 7.0f, w, h);
        check(w == 840, "R7: a scale past 2 not held at 2");
        quest::motion_image_size(420, 440, 0.2f, w, h);
        check(w == 420, "R7: a scale under 1 made the images smaller");
    }

    // R2: the edge margin Auto (gl/scene_size.h SpareView tight): 4.5 degrees after 0.7 s of a really still head, 6 at once
    // on any turn past 20 degrees a second, 13 for a whip; off: never under 6; 1.0.0's way (neither) exactly as before
    {
        const float dt = 1.0f / 72.0f;
        glx::SpareView v;
        v.sharp = v.tight = true;
        for (int i = 0; i < 100; i++) v.step(2.0f, 1.0f, 0.0f, dt);  // 1.4 s still
        check(std::fabs(v.across - glx::kSpareTight) < 0.01f && std::fabs(v.down - glx::kSpareTight) < 0.01f,
              "R2: a still head did not get the tight margin");
        v.step(30.0f, 0.0f, 0.0f, dt);
        check(v.across == glx::kSpareStill && v.down == glx::kSpareStill, "R2: a turn of 30 degrees a second not 6 at once");
        for (int i = 0; i < 40; i++) v.step(5.0f, 0.0f, 0.0f, dt);  // 0.56 s: not yet
        check(v.across == glx::kSpareStill, "R2: back to the tight margin before 0.7 s of stillness");
        for (int i = 0; i < 20; i++) v.step(5.0f, 0.0f, 0.0f, dt);
        check(v.across == glx::kSpareTight, "R2: not tight again after 0.7 s still");
        v.step(150.0f, 0.0f, 0.0f, dt);
        check(v.across == glx::kSpareMost, "R2: a whip not the widest");
        v.tight = false;  // Edge margin 6 degrees chosen (or the guard): never under 6, at once
        for (int i = 0; i < 200; i++) v.step(1.0f, 0.0f, 0.0f, dt);
        check(v.across == glx::kSpareStill, "R2: tight off went under 6");
        glx::SpareView w;
        w.sharp = w.tight = true;
        for (int i = 0; i < 100; i++) w.step(1.0f, 0.0f, 0.0f, dt);
        w.tight = false;
        w.step(1.0f, 0.0f, 0.0f, dt);
        check(w.across == glx::kSpareStill, "R2: tight switched off at 4.5 not back to 6 at the next frame");
        glx::SpareView old;  // 1.0.0's (neither sharp nor tight): still -> 6 after 0.7 s; 30 degrees a second -> 13
        for (int i = 0; i < 100; i++) old.step(1.0f, 0.0f, 0.0f, dt);
        check(old.across == glx::kSpareStill, "R2: 1.0.0's still view changed");
        old.step(30.0f, 0.0f, 0.0f, dt);
        check(old.across == glx::kSpareMost, "R2: 1.0.0's turning view changed");
    }
    // R2: with Edge margin Auto the scene is sized for the tight view: at 4.5, 6 and 13 an eye's columns fit in the columns
    // handed (never scaled); 6 degrees: exactly 1.0.0's size (the Quest 3 at 120%: 2528 x 2112)
    {
        const float fov[2][4] = {{-0.9425f, 0.6981f, 0.7679f, -0.9599f}, {-0.6981f, 0.9425f, 0.7679f, -0.9599f}};
        int hand = 0, hand6 = 0;
        const glx::SceneSize s6 = glx::eyes_scene_size(2016, 2112, 1.0, fov, hand6);
        check(s6.w == 2528 && s6.h == 2112 && hand6 == 2016, "R2: 6 degrees' scene is not 1.0.0's 2528 x 2112");
        const glx::SceneSize s = glx::eyes_scene_size(2016, 2112, 1.0, fov, hand, glx::kSpareTight);
        const glx::EyeCorners c = glx::eye_corners(fov);
        bool fits = s.w > 0 && hand == 2016;
        for (float spare : {glx::kSpareTight, glx::kSpareStill, glx::kSpareMost}) {
            const glx::EyesFrustum f = glx::eyes_frustum(c, spare, spare);
            for (int e = 0; e < 2; e++) {
                float x0 = -1, x1 = 1;
                glx::eye_columns(c, f.pitch, e, spare, -f.tan_h, f.tan_h, x0, x1);
                fits = fits && (x1 - x0) * 0.5f * static_cast<float>(s.w) <= static_cast<float>(hand) + 0.5f;
            }
        }
        check(fits, "R2: an eye at the tight margin needs more columns than it is handed (scaled)");
        check(s.w < 2016 * 2 && s.w > 2016, "R2: the scene's size is not sane");
    }
    // R2: the guard: 3 short frames at the tight margin in a window hold 6 for the run (once, said); at 6 none count
    {
        MarginGuard g;
        check(!g.frame(true, true) && !g.frame(true, true) && !g.frame(false, true) && !g.held, "R2: the guard held early");
        check(g.frame(true, true) && g.held, "R2: the guard did not hold at the third short frame at 4.5");
        check(!g.frame(true, true), "R2: the guard said it twice");
        MarginGuard h;
        h.frame(true, true);
        h.frame(true, true);
        h.window();
        check(!h.frame(true, true) && !h.held, "R2: short frames of an older window counted");
        g.again();
        check(!g.held && g.short_tight == 0, "R2: Auto chosen again did not try again");
    }

    if (g_bad == 0) std::printf("PASS  clarity3_test: the Quest 3 / 3S picture (item 54)\n");
    return g_bad == 0 ? 0 : 1;
}
