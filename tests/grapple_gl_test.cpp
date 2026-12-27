// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 104): the grapple gun (vr/grapple_model.h, grapple_parts.h) on a real OpenGL ES 3 driver (ANGLE): its shapes, whole and turned
// outward; in the hand, the hook in its muzzle, on its way and dug in. Usage: grapple_gl_test [<folder for pictures>]
#define main props_main
#include "props_gl_test.cpp"
#undef main
#include "vr/grapple_parts.h"

int main(int argc, char** argv) {
    const std::string pics = argc > 1 ? argv[1] : "";
    namespace gr = grapple;
    const char* const kName[gr::kMeshes] = {"frame", "trigger", "reel", "hook", "claw", "grit"};
    const double least[] = {90, 0.3, 8, 3, 0.4, 0}, most[] = {600, 4, 60, 40, 6, 1e9};
    PropMesh meshes[gr::kMeshes];
    for (int i = 0; i < gr::kMeshes; i++) meshes[i] = gr::mesh_of(i), shape(kName[i], meshes[i], least[i], most[i], i != gr::kGrit);
    if (!start_gl()) return std::printf("grapple_gl_test: NO GL HERE\n"), 1;
    glGenTextures(1, &g_eye), glGenFramebuffers(1, &g_fbo);
    glBindTexture(GL_TEXTURE_2D, g_eye);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kN, kN);
    PropsView view;
    int id[gr::kMeshes];
    for (int i = 0; i < gr::kMeshes; i++) id[i] = view.add(meshes[i]);
    PropLight light;
    light.light.ok = true;
    const float sun[3] = {0.45f, 0.75f, 0.48f};
    std::memcpy(light.sun, sun, sizeof sun);
    const MaskDepth none;
    const Pose eyes[2] = {{Vec3{-0.032f, 0, 0}, {}}, {Vec3{0.032f, 0, 0}, {}}};
    const auto draw = [&](const gr::Gun& g, const Pose& hand, float trigger, double now, const Pose& eye, const float* fov, const char* name) {
        gr::Part p[gr::kMostParts];
        const Pose at = gr::in_hand(hand, hand, g.out, now - g.shot_at);
        const float size = gr::in_hand_size(g.out);
        const int n = gr::parts(g, at, size, trigger, now, p);
        std::vector<PropDraw> d;
        for (int i = 0; i < n; i++) {
            PropDraw q;
            q.mesh = id[p[i].mesh], q.group = p[i].far ? 2 : 1;
            prop_place(q, p[i].at, p[i].size);
            d.push_back(q);
        }
        clear(0.62f, 0.66f, 0.72f);
        view.draw_eye(g_eye, kN, kN, eye, fov, d.data(), static_cast<int>(d.size()), light, none);
        const Px got = get();
        save(pics, name, got);
        return seen(got, 0);
    };
    gr::Gun g;
    gr::In in;
    in.may = in.wants = true;
    for (int i = 0; i < 20; i++) in.now = 1 + 0.011 * i, g.step(in);
    check(g.out == 1 && !g.flown(), "the gun is in the hand, its hook in the muzzle");
    const Pose fore{Vec3{0.0f, -0.10f, -0.42f}, {}};
    struct Look { const char* name; quest::Quat q; };
    const Look looks[] = {{"side", turn({0, 1, 0}, 90)}, {"left", turn({0, 1, 0}, -90)}, {"behind", turn({1, 0, 0}, -8)}, {"front", turn({0, 1, 0}, 155)}, {"three", turn({0, 1, 0}, 50) * turn({1, 0, 0}, 18)}};
    for (const Look& l : looks) {
        Pose hand = fore;
        hand.orientation = l.q;
        hand.position = Vec3{0, 0, -0.40f} - quest::rotate(l.q, Vec3{0, 0.02f, -0.07f});
        draw(g, hand, 0.8f, 2, Pose{}, kNear, (std::string("gun_") + l.name).c_str());
    }
    // as he sees it: the hand before him, pointing up and ahead; both eyes; coming out of the palm; the hook on its way and dug in
    Pose hand;
    hand.position = Vec3{0.12f, -0.16f, -0.38f}, hand.orientation = turn({1, 0, 0}, 28);
    for (const float o : {0.25f, 0.6f, 1.0f}) {
        gr::Gun k = g;
        k.out = o;
        draw(k, hand, 0.5f, 2, eyes[0], kFov, ("own_out_" + std::to_string(static_cast<int>(o * 100))).c_str());
    }
    draw(g, hand, 1, 2, eyes[0], kFov, "own_L"), draw(g, hand, 1, 2, eyes[1], kFov, "own_R");
    for (const float far : {0.5f, 1.0f, 3.0f, 12.0f}) {
        gr::Gun k = g;
        k.line = gr::kFlies, k.claws = 1, k.shot_at = 5;
        const Pose at = gr::in_hand(hand, hand, 1, 5);
        k.tip = gr::muzzle_of(at, 1) + quest::rotate(hand.orientation, Vec3{0, 0, -far});
        draw(k, hand, 1, 5.02 + far / 200.0, eyes[0], kFov, ("own_flies_" + std::to_string(static_cast<int>(far * 10))).c_str());
    }
    {  // the hook from beside it, spread and dug in
        gr::Gun k = g;
        k.line = gr::kFlies, k.claws = 1, k.shot_at = 5, k.out = 1;
        Pose far;
        far.position = Vec3{-3.0f, 0, -0.35f}, far.orientation = turn({0, 1, 0}, -90);
        const Pose at = gr::in_hand(far, far, 1, 5);
        k.tip = gr::muzzle_of(at, 1) + Vec3{2.9f, 0, 0};
        far.position.x -= k.tip.x - 0.05f, k.tip.x = 0.05f;
        far.position.y -= k.tip.y, k.tip.y = 0;
        draw(k, far, 1, 5.02, Pose{}, kNear, "hook_spread");
        k.claws = gr::kGripped;
        draw(k, far, 1, 5.02, Pose{}, kNear, "hook_gripped");
        k.claws = 0;
        draw(k, far, 1, 5.02, Pose{}, kNear, "hook_folded");
    }
    std::printf("grapple_gl_test: %d checks, %d failed\n", g_checks, g_bad);
    return g_bad ? 1 : 0;
}
