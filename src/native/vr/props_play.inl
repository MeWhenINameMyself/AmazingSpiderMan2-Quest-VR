// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 78, 80): the port's own solid things (props.h) in the frame, inside tasm2vr.cpp. Whoever has something to
// show (vr/pistol_play.inl; the glider's bombs, the loft's cup) gives it each frame between props_begin and props_draw_frame; the overlay
// draws them into both eyes' pictures, SpaceWarp into its motion images. Nothing given: nothing is done.
struct PropsGlue {
    PropsView view;
    PropDraw list[PropsView::kMost];
    int n = 0;
    PropLight light;
    MaskDepth depth;
    unsigned eye_depth[2] = {0, 0};
    Pose eye_was[2];
    bool was = false;
    long frames = 0, seen = 0;
    int groups = 0;
    double cpu = 0;
} g_props;

void props_begin() { g_props.n = 0; }
bool props_give(const PropDraw& d) {
    if (d.mesh < 0 || g_props.n >= PropsView::kMost) return false;
    g_props.list[g_props.n++] = d;
    return true;
}
void props_draw_eye(unsigned texture, int w, int h, const Pose& eye, const float fov[4], int which) {
    PropsGlue& g = g_props;
    MaskDepth d = g.depth;
    d.texture = g.eye_depth[which == 1 ? 1 : 0];
    const auto from = std::chrono::steady_clock::now();
    if (g.view.draw_eye(texture, w, h, eye, fov, g.list, g.n, g.light, d)) g.seen++;
    g.groups = std::max(g.groups, g.view.groups);
    g.cpu += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}
void props_draw_motion(int w, int h, int eye) {
    PropsGlue& g = g_props;
    const int e = eye == 1 ? 1 : 0;
    MaskDepth d = g.depth;
    d.texture = g.eye_depth[e];
    g.view.draw_motion(w, h, g_drawn_pose[e], g.was ? &g.eye_was[e] : nullptr, g_drawn_fov[e], g.list, g.n, d);
}
// After the scene's draws, before the eyes' own: true when there is something to draw. `w`: the world's place in the room.
bool props_draw_frame(const WorldFromRoom& w, const DepthSpace& depth, const unsigned eye_depth[2]) {
    PropsGlue& g = g_props;
    if (g.n == 0 || g.view.failed()) return false;
    g.frames++;
    g.light.light = glx::light_tapped();
    static float sun[3] = {0.3f, 0.8f, -0.5f}, up[3] = {0, 1, 0};  // (kept over a frame the game drew nothing in)
    if (w.valid) {
        const float s = std::max(1e-3f, w.scale), *L = g.light.light.dir;
        for (int k = 0; k < 3; k++) {
            sun[k] = (w.lin[k] * L[0] + w.lin[3 + k] * L[1] + w.lin[6 + k] * L[2]) / s;
            if (g_up_known) up[k] = w.lin[3 * g_up_axis + k] * g_up_sign / s;
        }
        if (!mask_detail::unit(sun)) sun[1] = 1;
    }
    std::copy(sun, sun + 3, g.light.sun);
    std::copy(up, up + 3, g.light.up);
    g.depth.on = depth.valid;
    g.depth.rows[0] = depth.p22, g.depth.rows[1] = depth.p23, g.depth.rows[2] = depth.p32, g.depth.rows[3] = depth.p33;
    g.depth.forward = depth.forward, g.depth.scale = depth.scale;
    g.depth.flip_x = depth.flip_x, g.depth.flip_y = depth.flip_y;
    g.eye_depth[0] = eye_depth[0], g.eye_depth[1] = eye_depth[1];
    return true;
}
// After both eyes and the motion images.
void props_end(bool drawn) {
    g_props.was = drawn;
    if (drawn) g_props.eye_was[0] = g_drawn_pose[0], g_props.eye_was[1] = g_drawn_pose[1];
}
void props_reset() { g_props.view.reset(), g_props.was = false; }  // a new GL context
