// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (vis67; render64 saw his head and arms but no torso in his SHADOW in the frames his body vanished,
// 0.6.9). The game culls his model's pieces by its own box (body64's body_always keeps every piece of his drawn: vr/
// model_cull.h, the culling type of each node 0, which both of the game's cullers, the eyes' and, inferred, the shadows',
// draw always). This proves it on the headset: each frame, the pieces of his body (his posed draws, each mesh once: gl/
// skin_ik.h MeshKey) drawn for the eyes and drawn into the light's pass (the sun's depth: a draw the eyes do not see), and
// over 10 s how many pieces the light's pass had per frame: always as many when nothing of him is culled; fewer in some
// frames (a piece left out of his shadow) or none while the eyes drew him (no shadow) said so. Pure: tests/his_shadow_test.cpp.
#pragma once

#include "gl/skin_ik.h"

namespace tvr::glx {

struct HisShadowCount {
    static constexpr int kPieces = 24;
    long frame = -1;
    skin::MeshKey eyes[kPieces], light[kPieces];
    int n_eyes = 0, n_light = 0;
    // over the 10 s: frames his body was drawn for the eyes; of them, per count of the light's pieces (kPieces: more)
    long frames = 0;
    long light_hist[kPieces + 1] = {};
    int eyes_min = 0, eyes_most = 0;

    static void add(skin::MeshKey* set, int& n, const skin::MeshKey& k) {
        for (int i = 0; i < n; i++) {
            if (set[i] == k) return;
        }
        if (n < kPieces) set[n++] = k;
    }
    void close() {
        if (frame >= 0 && n_eyes > 0) {
            eyes_min = frames == 0 ? n_eyes : (n_eyes < eyes_min ? n_eyes : eyes_min);
            eyes_most = n_eyes > eyes_most ? n_eyes : eyes_most;
            frames++;
            light_hist[n_light < kPieces ? n_light : kPieces]++;
        }
        n_eyes = n_light = 0;
    }
    // One of his posed draws in frame `f`: for the eyes, or not (the light's pass).
    void draw(long f, const skin::MeshKey& k, bool for_eyes) {
        if (f != frame) {
            close();
            frame = f;
        }
        if (for_eyes) add(eyes, n_eyes, k);
        else add(light, n_light, k);
    }

    // The 10 s's figures: the light's most pieces in a frame, the frames with fewer, the frames with none.
    struct Told {
        long frames = 0, fewer = 0, none = 0;
        int light_most = 0, light_least = 0, eyes_min = 0, eyes_most = 0;
    };
    Told take() {
        Told t;
        t.frames = frames;
        t.eyes_min = eyes_min, t.eyes_most = eyes_most;
        for (int i = kPieces; i >= 0; i--) {
            if (light_hist[i] > 0) {
                t.light_most = i;
                break;
            }
        }
        t.light_least = t.light_most;
        for (int i = 0; i <= kPieces; i++) {
            if (light_hist[i] > 0) {
                t.light_least = i;
                break;
            }
        }
        for (int i = 0; i < t.light_most; i++) t.fewer += light_hist[i];
        t.none = light_hist[0];
        frames = 0;
        for (long& h : light_hist) h = 0;
        eyes_min = eyes_most = 0;
        return t;
    }
};

}  // namespace tvr::glx
