// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59, perf87; in tests/mask_gl_test.cpp, its "open" run): what the worn mask's openings let through, dot by dot, against
//  - vr/mask_fov.h: the scene is asked for whole wherever it shows, and at a fraction of its dots under the cloth;
//  - the mask's motion (vr/space_warp.cpp): no dot of an opening is marked still.
// (The review, session 88: in the scene's own picture as the port has it: the camera pitched to the middle of the eyes' rows, each
// eye its own columns, 4.5 to 13 degrees to spare; it was a picture straight ahead without any.)
#pragma once

#include "gl/scene_size.h"

namespace {
constexpr long kStillMost = 40;  // of 262,144 dots: an edge's own
// vr/tasm2vr.cpp plan_eyes, corr_from_camera and eyes_drawn_views: eye e's picture of the scene, and how the mask is drawn into it
struct ScenePicture {
    quest::Quat to_cam;             // the eye's turn against the camera
    quest::Pose eye;                // the mask's eye in the head: the picture's own turn (mask_play.inl mask_draw_frame)
    float whole[4] = {}, fov[4] = {};  // the camera's own field of view, and the eye's columns of it
    int dots[2] = {}, wide = 0;
    ScenePicture(int e, float spare) {
        const glx::EyeCorners c = glx::eye_corners(kFov);
        const glx::EyesFrustum f = glx::eyes_frustum(c, spare, spare);
        const quest::Quat pitch{std::sin(0.5f * f.pitch), 0, 0, std::cos(0.5f * f.pitch)};
        to_cam = quest::conjugate(pitch);  // (the eyes turned as the head)
        eye = eye_at(e);
        eye.orientation = eye.orientation * quest::conjugate(to_cam);
        whole[1] = std::atan(f.tan_h), whole[0] = -whole[1], whole[2] = std::atan(f.tan_v), whole[3] = -whole[2];
        int hand = 0;
        const glx::SceneSize s = glx::eyes_scene_size(2208, 2288, 1.0, kFov, hand, glx::kSpareTight);
        wide = s.w;
        float x0 = -1, x1 = 1;
        glx::eye_columns(c, f.pitch, e, spare, -f.tan_h, f.tan_h, x0, x1);
        glx::eye_dots(x0, x1, wide, hand, dots);
        for (int k = 0; k < 2; k++) fov[k] = std::atan(-f.tan_h + 2 * f.tan_h * static_cast<float>(dots[k]) / static_cast<float>(wide));
        fov[2] = whole[2], fov[3] = whole[3];
    }
    // how many degrees past the eye's own field of view a dot of the picture is (0: seen; the rest is there to spare)
    float past(int e, float x, float y) const {
        const float l = std::tan(fov[0]), r = std::tan(fov[1]), u = std::tan(fov[2]), dn = std::tan(fov[3]);
        const quest::Vec3 d = quest::rotate(quest::conjugate(to_cam), quest::Vec3{(l + r + x * (r - l)) / 2, (u + dn + y * (u - dn)) / 2, -1});
        if (!(d.z < 0)) return 90;
        const float across = std::atan(d.x / -d.z), up = std::atan(d.y / -d.z);
        return 57.2958f * std::max({0.0f, kFov[e][0] - across, across - kFov[e][1], up - kFov[e][2], kFov[e][3] - up});
    }
    bool place(const quest::Vec3& dir, float& x, float& y) const {  // (tasm2vr.cpp scene_place)
        const quest::Vec3 d = quest::rotate(to_cam, dir);
        float a = 1, b = 0;
        if (!(d.z < -1e-4f) || !glx::crop_map(dots[0], dots[1], wide, a, b)) return false;
        const float t[4] = {std::tan(whole[0]), std::tan(whole[1]), std::tan(whole[2]), std::tan(whole[3])};
        x = a * ((2 * (d.x / -d.z) - (t[1] + t[0])) / (t[1] - t[0])) + b, y = (2 * (d.y / -d.z) - (t[2] + t[3])) / (t[2] - t[3]);
        return true;
    }
};
// gl/gl_layer.cpp fov_level (tools/test_mask.py: the same numbers): the foveation's level alone, its gain (0) and its area (1)
float level_gain(int l, int what) {
    static constexpr float kGain[] = {0, 1.25f, 1.75f, 2.5f, 3.25f};
    static constexpr float kArea[] = {0, 1.0f, 0.5f, 0.25f, 0.1f};
    static constexpr float kLeast[] = {1, 0.5f, 0.4f, 0.25f, 0.2f};
    return what == 1 ? kArea[l] : l == 0 ? 0.0f : std::min(kGain[l], std::sqrt(1.0f / kLeast[l] + kArea[l]));
}
void open_test(MaskView& view, const MaskShape& shape, const MaskShell& shell, const MaskLook& k, const char* suit) {
    constexpr int n = kHalf;
    for (const float spare : {glx::kSpareTight, glx::kSpareMost}) for (int e = 0; e < 2; e++) {
        const ScenePicture sp(e, spare);
        const std::vector<float> seen = through([&] { check(view.draw_worn(g_eye, n, n, sp.eye, sp.fov, k, 0, 1.0f), suit, "the worn mask is drawn"); }, n);
        const auto place = [&](const quest::Vec3& d, float& x, float& y) { return sp.place(d, x, y); };
        float ahead[2] = {};
        check(place({0, 0, -1}, ahead[0], ahead[1]), suit, "straight ahead is in the picture");
        if (spare == glx::kSpareTight) {   // the mask's motion, as vr/space_warp.cpp has it drawn: over the scene's own (1 here), its depth always passing
            static GLuint fb = 0, col = 0, dep = 0;
            if (fb == 0) {
                glGenFramebuffers(1, &fb), glGenTextures(1, &col), glGenTextures(1, &dep);
                glBindTexture(GL_TEXTURE_2D, col), glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, n, n);
                glBindTexture(GL_TEXTURE_2D, dep), glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH24_STENCIL8, n, n);
                glBindTexture(GL_TEXTURE_2D, 0);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, col, 0);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, dep, 0);
            check(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, suit, "the motion image can be drawn");
            glViewport(0, 0, n, n), glDisable(GL_SCISSOR_TEST), glDisable(GL_BLEND), glDisable(GL_CULL_FACE), glDisable(GL_STENCIL_TEST);
            glStencilMask(0xff), glClearStencil(e == 0 ? 1 : 0xff), glClearColor(1, 1, 1, 1), glClearDepthf(0.3f);
            glColorMask(1, 1, 1, 1), glDepthMask(1), glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            glEnable(GL_DEPTH_TEST), glDepthFunc(GL_ALWAYS);
            view.draw_worn_motion(n, n, sp.eye, sp.fov, 0, 0.995f);
            GLint stencil = 0, writes = 0;
            GLboolean dm = 0, cm[4] = {};
            glGetIntegerv(GL_STENCIL_TEST, &stencil), glGetBooleanv(GL_DEPTH_WRITEMASK, &dm), glGetBooleanv(GL_COLOR_WRITEMASK, cm), glGetIntegerv(GL_STENCIL_WRITEMASK, &writes);
            check(stencil == 0 && dm && cm[0] && cm[1] && cm[2] && cm[3], suit, "the motion's state is left as it was");
            Px px(static_cast<size_t>(n) * n * 4);
            glReadPixels(0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            glDisable(GL_DEPTH_TEST), glClearColor(0, 0, 0, 0), glClearDepthf(1), glClearStencil(0);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            long still = 0, moves = 0, cloth = 0;
            int box[4] = {n, -1, n, -1};  // (where the dots marked still lie: x, y)
            for (size_t i = 0; i < seen.size(); i++) {
                const bool is = px[i * 4] < 128;
                if (seen[i] > 0.5f && is) {
                    const int x = static_cast<int>(i) % n, y = static_cast<int>(i) / n;
                    still++, box[0] = std::min(box[0], x), box[1] = std::max(box[1], x), box[2] = std::min(box[2], y), box[3] = std::max(box[3], y);
                }
                if (seen[i] > 0.5f) continue;
                if (seen[i] < 0.01f) cloth++, moves += !is;
            }
            std::printf("  motion %-11s eye %d: %ld dots of the openings marked still, %ld of the cloth's %ld not\n", suit, e, still, moves, cloth);
            if (still > kStillMost) std::printf("    they lie at x %d to %d, y %d to %d of %d; straight ahead is %.0f, %.0f\n", box[0], box[1], box[2], box[3], n, (ahead[0] + 1) * n / 2, (ahead[1] + 1) * n / 2);
            check(still <= kStillMost && moves <= cloth / 500, suit, "the motion image: an opening moves with the scene, the cloth stays with the head", static_cast<double>(still));
        }
        for (int most = 1; most <= kMaskFovMost; most++) {
            MaskFov f;
            const auto from = std::chrono::steady_clock::now();
            if (!check(mask_fov(shape, shell, e, eye_at(e), place, most, f), suit, "the openings have their ellipses")) continue;
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            float g[kMaskFovMost][5];
            for (int i = 0; i < f.n; i++) mask_fov_gain(f.e[i], g[i]);
            Px pic(static_cast<size_t>(n) * n * 4);
            long shows = 0, coarse = 0;
            double asked = 0, under = 0;
            for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
                const size_t at = static_cast<size_t>(y) * n + static_cast<size_t>(x);
                const float d = glx::fov_density((static_cast<float>(x) + 0.5f) * 2 / n - 1, (static_cast<float>(y) + 0.5f) * 2 / n - 1, g, f.n);
                asked += d;
                const float out = sp.past(e, (static_cast<float>(x) + 0.5f) * 2 / n - 1, (static_cast<float>(y) + 0.5f) * 2 / n - 1);
                // (further than 6 degrees past the eye's own view the mask's sheet may end: a late frame never shows that much)
                if (seen[at] > 0.02f) shows++, coarse += d < 0.999f && out < 6;
                else under += d;
                pic[at * 4] = static_cast<unsigned char>(d * 200), pic[at * 4 + 1] = static_cast<unsigned char>(255 * std::clamp(seen[at], 0.0f, 1.0f));
                pic[at * 4 + 2] = out <= 0 ? 0 : out < 6 ? 120 : 255;
            }
            const double all = static_cast<double>(n) * n;
            std::printf("  open %-11s eye %d, %d of %d ellipses: the scene shows on %.1f%% of the picture, asked for %.1f%% of its dots (its own count %.1f%%; under the cloth %.1f%%); shown but not whole %ld dots; %.2f ms\n",
                        suit, e, f.n, most, 100 * static_cast<double>(shows) / all, 100 * asked / all, 100.0 * f.asks, 100 * under / std::max(1.0, all - static_cast<double>(shows)), coarse, ms);
            check(coarse == 0, suit, "every dot that shows through is asked for whole", static_cast<double>(coarse));
            check(std::fabs(asked / all - f.asks) < 0.01, suit, "its own count of the dots", asked / all - f.asks);
            // (the bag's right hole is nearly the whole view: nothing to save there)
            check(most < 2 || asked / all < (std::strcmp(suit, "bagman") == 0 ? 1.0 : 0.80), suit, "a fifth of the scene's dots or more left out", asked / all);
            for (int level = 1, was = 100; level <= 4; level++) {  // (the chip busy: fewer and fewer)
                float q[kMaskFovMost][5];
                for (int i = 0; i < f.n; i++) mask_fov_gain(f.e[i], q[i]);
                const float own[1][5] = {{ahead[0], ahead[1], level_gain(level, 0), level_gain(level, 0), level_gain(level, 1)}};
                const int share = static_cast<int>(std::lround(100 * glx::fov_asks(q, f.n))), alone = static_cast<int>(std::lround(100 * glx::fov_asks(own, 1)));
                // (the review: what shows through is never drawn coarser than that level draws it without the mask)
                long worse = 0;
                float least = 1;
                for (int y = 0; y < n && share < alone; y++) for (int x = 0; x < n; x++) {
                    if (!(seen[static_cast<size_t>(y) * n + static_cast<size_t>(x)] > 0.02f)) continue;
                    const float px = (static_cast<float>(x) + 0.5f) * 2 / n - 1, py = (static_cast<float>(y) + 0.5f) * 2 / n - 1;
                    if (sp.past(e, px, py) >= 6) continue;
                    const float d = glx::fov_density(px, py, q, f.n), was_d = glx::fov_density(px, py, own, 1);
                    if (d < was_d - 0.01f) worse++, least = std::min(least, d / was_d);
                }
                if (most == kMaskFovMost) std::printf("%s %d%% (alone %d%%%s", level == 1 ? "      foveation 1 to 4 asks for" : ",", share, alone, share < alone ? "" : ": that one");
                if (most == kMaskFovMost && worse > 0) std::printf("; %ld dots shown coarser than alone, down to %.2f of it", worse, least);
                if (most == kMaskFovMost) std::printf(")");
                check(worse == 0, suit, "what shows through is as sharp as without the mask at every level", static_cast<double>(worse));
                check(std::min(share, alone) <= was, suit, "a higher level asks for no more", share);
                was = std::min(share, alone);
            }
            if (most == kMaskFovMost) std::printf("\n");
            if (const char* pics = std::getenv("OPEN_PICS"); pics != nullptr && most == kMaskFovMost) save(pics, std::string(suit) + (e == 0 ? "_l" : "_r") + (spare == glx::kSpareTight ? "" : "_wide"), pic, n, n);
        }
    }
}
}  // namespace
