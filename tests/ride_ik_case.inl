// 1.0.1 (item 80), inside skin_ik_test.cpp's main: he stands on the glider (skin_ik.h Targets::ride): whatever the game's clip does
// under it, his ankles over the wells and his soles along the board, his knees ahead, his head where the view is, his chest his own.
{
    unsigned dice = 5;
    const auto rnd = [&](float a, float b) { return dice = dice * 1103515245u + 12345u, a + (b - a) * static_cast<float>((dice >> 8) & 0xffff) / 65535.0f; };
    const auto board_of = [&](Targets& t, V at, float yaw, float bank, float tip) {
        const V n0 = mul(axis_angle(V{0, 0, 1}, yaw), V{0, -1, 0}), left = cross(V{0, 0, 1}, n0);
        const V n = unit(n0 * std::cos(tip) + V{0, 0, 1} * std::sin(tip)), u0 = unit(cross(n, left));
        const V u = unit(u0 * std::cos(bank) - left * -std::sin(bank));  // (right side down)
        t.ride = true;
        put(at, t.ride_at), put(n, t.ride_nose), put(u, t.ride_up);
        return cols(cross(u, n), -n, u);
    };
    const auto falling = [&](Pose& p, float k) {  // a falling clip: legs flung, trunk tipped
        p.extra[g_rig.side[0].thigh] = axis_angle(V{0, 0, 1}, 0.9f * k), p.extra[g_rig.side[1].thigh] = axis_angle(V{0, 0, 1}, -0.5f * k);
        p.extra[g_rig.side[0].calf] = axis_angle(V{0, 0, 1}, -1.1f * k), p.extra[g_rig.side[1].calf] = axis_angle(V{0, 0, 1}, -0.4f * k);
        p.extra[g_rig.spine1] = axis_angle(V{0, 0, 1}, 0.3f * k);
    };
    Pose still;
    for (M3& e : still.extra) e = M3{};
    const auto one = [&] { M3 m = axis_angle(V{0, 0, 1}, 0.0f); return m; };
    int worst_at = 0;
    float under_least = 1e9f, under_most = 0, foot_off = 0, sole_off = 0, knee_back = 1e9f, len_off = 0, head_off = 0, chest_off = 0;
    int bad = 0;
    for (int trial = 0; trial < 160; trial++) {
        Pose p;
        for (M3& e : p.extra) e = one();
        p.yaw = rnd(-3, 3), p.at = V{rnd(-9000, 9000), rnd(-9000, 9000), rnd(0, 9000)};
        falling(p, rnd(0, 1));
        build(p);
        const float byaw = p.yaw + rnd(-0.3f, 0.3f), look = rnd(-0.7f, 0.7f);
        fresh();
        Targets t = base_targets(mul(axis_angle(V{0, 0, 1}, byaw + look), V{0, -1, 0}));
        t.body_state = 2;
        const float squat = trial % 2 ? rnd(-45, 95) : rnd(0, 45);  // (he sat as he put the headset on, then stands up; he sits down on the floor)
        t.lean[2] = -squat;
        const V H = g_w[g_rig.head].p;
        const float bank = rnd(-0.6f, 0.6f), tip = rnd(-0.5f, 0.5f);
        const M3 B = board_of(t, H, byaw, bank, tip);
        const float under = ride_under(t.ride_nose, t.ride_up, 100.0f, -squat * 0.01f);
        under_least = std::min(under_least, under), under_most = std::max(under_most, under);
        t.ride_at[2] = H.z - under;
        for (int i = 0; i < 140; i++) frame(t);
        if (!all_finite(g_tout, kSlots_n * 16)) { bad++; continue; }
        for (int k = 0; k < 2; k++) {
            const Side& s = g_rig.side[k];
            const V want = vec(t.ride_at) + mul(B, V{k == 0 ? 22.5f : -22.5f, 6.0f, g_rig.bind[s.foot].p.z});
            if (const float off = len(g_f[s.foot].p - want); off > foot_off) foot_off = off, worst_at = static_cast<int>(squat);
            sole_off = std::max(sole_off, rot_err(g_f[s.foot].r, mul(B, g_rig.bind[s.foot].r)) / kDeg);
            const V mid = (g_f[s.thigh].p + g_f[s.foot].p) * 0.5f;
            const float ahead = dot(g_f[s.calf].p - mid, -col(B, 1));
            if (std::getenv("RIDE_ALL") && ahead < 4) std::printf("knee squat %.0f bank %.2f tip %.2f look %.2f leg %d ahead %.1f bend %.0f\n", squat, bank, tip, look, k, ahead, len(g_f[s.calf].p - mid));
            knee_back = std::min(knee_back, ahead);
        }
        len_off = std::max(len_off, lengths_err(g_f, g_fsc));
        if (std::getenv("RIDE_ALL")) std::printf("ride squat %.0f bank %.2f tip %.2f look %.2f under %.1f dz %.1f head %.1f\n", squat, bank, tip, look, under, g_f[g_rig.side[0].foot].p.z - (vec(t.ride_at) + mul(B, V{22.5f, 6.0f, g_rig.bind[g_rig.side[0].foot].p.z})).z, g_f[g_rig.head].p.z - H.z + squat);
        (void)head_off;
        const V chest = mul(g_f[g_rig.spine2].r, g_rig.face_spine2), view = vec(t.forward);
        chest_off = std::max(chest_off, std::fabs(angle_about(unit(perp(chest, V{0, 0, 1})), view, V{0, 0, 1})) / kDeg);
    }
    std::printf("      on the glider, 160 stances over a falling clip: ankles %.2f cm off the wells at most, soles %.2f deg, knees %.1f cm ahead at "
                "least, bones %.2f cm, chest %.0f deg off his; the board %.0f to %.0f cm under his head (worst: %d cm down)\n", foot_off, sole_off, knee_back, len_off, chest_off, under_least, under_most, worst_at);
    check(bad == 0 && foot_off < 1.0f && sole_off < 1.0f, "1.0.1 on the glider his feet stand in its wells, whatever it does");
    check(knee_back > 0.5f && len_off < 0.6f, "1.0.1 ... his knees ahead of him, his bones their lengths");
    check(chest_off < 14.0f, "1.0.1 ... his chest turned as the player's");
    // on and off it: no jump of any joint
    Pose p;
    for (M3& e : p.extra) e = one();
    falling(p, 0.8f);
    build(p);
    fresh();
    Targets t = base_targets(mul(axis_angle(V{0, 0, 1}, p.yaw), V{0, -1, 0}));
    t.body_state = 2;
    for (int i = 0; i < 100; i++) frame(t);
    float most = 0;
    Fr was[kJoints_n];
    std::copy(g_f, g_f + kJoints_n, was);
    const V H = g_w[g_rig.head].p;
    for (int i = 0; i < 240; i++) {
        board_of(t, H, p.yaw, 0.2f, 0.1f);
        t.ride_at[2] = H.z - ride_under(t.ride_nose, t.ride_up, 100.0f, 0);
        t.ride = i < 120;
        frame(t);
        for (int j = 0; j < kJoints_n; j++)
            if (g_rig.slot[j] >= 0 && j != g_rig.head && !g_rig.desc[g_rig.side[0].hand][j] && !g_rig.desc[g_rig.side[1].hand][j]) most = std::max(most, len(g_f[j].p - was[j].p));
        std::copy(g_f, g_f + kJoints_n, was);
    }
    std::printf("      onto it and off it: %.1f cm in a frame at most\n", most);
    check(most < 14.0f, "1.0.1 on and off the glider without a jump");
    if (const char* to = std::getenv("RIDE_DUMP")) {  // (for a picture: his palette and the board, four stances)
        FILE* f = std::fopen(to, "wb");
        const float kStance[4][4] = {{0, 0, 0, 0}, {0.45f, 0.10f, -22, 0.3f}, {-0.35f, -0.30f, -8, -0.4f}, {0.1f, 0.3f, -40, 0}};  // bank, nose, crouch, look
        Pose o;
        for (M3& e : o.extra) e = one();
        falling(o, 0.8f);
        build(o);
        for (const float* k : kStance) {
            fresh();
            Targets q = base_targets(mul(axis_angle(V{0, 0, 1}, k[3]), V{0, -1, 0}));
            q.body_state = 2, q.lean[2] = k[2], q.hide_head = false;
            const V at = g_w[g_rig.head].p;
            board_of(q, at, 0, k[0], k[1]);
            q.ride_at[2] = at.z - ride_under(q.ride_nose, q.ride_up, 100.0f, k[2] * 0.01f);
            for (int h = 0; h < 2; h++) {
                q.hand[h] = hand_at(h, at + V{h == 0 ? 42.0f : -42.0f, -30.0f, k[2] - 38.0f}, axis_angle(V{0, 0, 1}, 0), 0.6f);
                q.hand[h].fingers[0] = 0, q.hand[h].fingers[1] = -1, q.hand[h].fingers[2] = 0, q.hand[h].back[0] = h == 0 ? 0.8f : -0.8f, q.hand[h].back[1] = 0, q.hand[h].back[2] = 0.6f;
            }
            for (int i = 0; i < 140; i++) frame(q);
            const float board[9] = {q.ride_at[0], q.ride_at[1], q.ride_at[2], q.ride_nose[0], q.ride_nose[1], q.ride_nose[2], q.ride_up[0], q.ride_up[1], q.ride_up[2]};
            if (f != nullptr) std::fwrite(g_posed_n > 0 ? g_posed : g_tout, 4, kSlots_n * 16, f), std::fwrite(board, 4, 9, f);
        }
        if (f != nullptr) std::fclose(f);
    }
    from_the_game(t);
}
