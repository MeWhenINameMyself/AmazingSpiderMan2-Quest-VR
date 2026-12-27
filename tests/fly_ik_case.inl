// 1.0.1 (item 89b), inside skin_ik_test.cpp's main: he flies (skin_ik.h Targets::fly): his whole body lies forward round his head, his
// bones as long as ever, his arms still at the player's hands; at 0 the pose is the one it was, to the bit; not on the glider.
{
    Pose p;
    for (M3& e : p.extra) e = axis_angle(V{0, 0, 1}, 0.0f);
    p.yaw = 0.7f, p.at = V{500, -300, 2000};
    build(p);
    const V face = mul(axis_angle(V{0, 0, 1}, p.yaw), V{0, -1, 0}), up{0, 0, 1};
    float none[16 * kSlots_n], still[16 * kSlots_n];
    const auto flown = [&](float fly, bool hands, int n) {
        fresh();
        Targets t = base_targets(face);
        t.body_state = 2, t.fly = fly;
        for (int i = 0; i < n; i++) {
            if (hands) for (int k = 0; k < 2; k++) t.hand[k] = hand_at(k, g_w[g_rig.head].p + face * 42 + cross(face, up) * (k == 0 ? -17.0f : 17.0f) - up * 12, g_rig.bind[0].r, 1);
            frame(t);
        }
        return t;
    };
    flown(0, false, 4), std::memcpy(none, g_tout, sizeof none);
    flown(NAN, false, 4), std::memcpy(still, g_tout, sizeof still);
    check(std::memcmp(none, still, sizeof none) == 0, "flight: a broken number lays nobody down");
    const auto lean = [&] { return std::acos(std::clamp(dot(unit(g_f[g_rig.head].p - g_f[g_rig.root].p), up), -1.0f, 1.0f)); };
    flown(0, false, 40);
    const float upright = lean();
    const V head0 = g_f[g_rig.head].p;
    float ankle0 = 0, ankle = 0;
    for (const Side& s : g_rig.side) ankle0 += 0.5f * dot(g_f[s.foot].p - g_f[g_rig.head].p, face);
    flown(1.15f, false, 40);
    for (const Side& s : g_rig.side) ankle += 0.5f * dot(g_f[s.foot].p - g_f[g_rig.head].p, face);
    const float lies = lean(), long_as = lengths_err(g_f, g_fsc), head = len(g_f[g_rig.head].p - head0);
    std::printf("      flight: upright %.2f rad, lying %.2f rad; his ankles %.0f -> %.0f units ahead of his head, the head moved %.2f, bones off by %.2f\n", upright, lies, ankle0, ankle, head, long_as);
    check(lies > upright + 0.85f && lies < upright + 1.4f && ankle < -90 && head < 3 && long_as < 0.6f, "flight: he lies forward, his head where it was, his feet behind him");
    p.extra[g_rig.side[0].thigh] = axis_angle(V{0, 0, 1}, 0.8f), p.extra[g_rig.spine1] = axis_angle(V{0, 0, 1}, 0.9f), build(p);  // (a tumbling clip of the game's)
    flown(1.15f, false, 60);
    const float tumbled = lean();
    std::printf("      flight: in a tumbling clip %.2f rad\n", tumbled);
    check(tumbled > 0.95f && tumbled < 1.35f, "flight: ... whatever the game's falling clip does");
    const Targets t = flown(1.15f, true, 60);
    float off = 0;
    for (int k = 0; k < 2; k++) off = std::max(off, len(g_f[g_rig.side[k].hand].p - vec(t.hand[k].wrist)));
    std::printf("      flight: his wrists %.2f units off the player's\n", off);
    check(off < 2.5f && all_finite(g_tout, 16 * kSlots_n), "flight: both fists where the player's are");
}
