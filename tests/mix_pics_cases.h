// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89b): what vr/mix_play.inl and vr/mix_body.inl give the drawer, moment by moment, written down for tests/mix_pics_gl.cpp to
// draw and look at. Only when asked: mix_glue_test pics <file>. After the nine and his body's in tests/mix_glue_test.cpp.
#pragma once

static void write_scene(std::FILE* f, const char* name, const Mixer& p, const Vec3& man, bool has_man) {
    std::fprintf(f, "scene %s %g %g %g %g %g %g %d %g %g %g %d\n", name, p.hand[0].x, p.hand[0].y, p.hand[0].z, p.hand[1].x, p.hand[1].y, p.hand[1].z, has_man, man.x, man.y, man.z, g_props.n);
    for (int i = 0; i < g_props.n; i++) {
        const PropDraw& d = g_props.list[i];
        int id = -1;
        for (int k = 0; k < 8; k++) if (g_mix.mesh[k] == d.mesh) id = k;
        for (int k = 0; k < 5; k++) if (g_mix_body.mesh[k] == d.mesh) id = 10 + k;
        for (int k = 0; k < 4; k++) if (g_powers.bolts[k] == d.mesh) id = 20 + k;
        std::fprintf(f, "%d", id);
        for (const float v : d.lin) std::fprintf(f, " %g", static_cast<double>(v));
        for (const float v : d.off) std::fprintf(f, " %g", static_cast<double>(v));
        for (const float v : d.tint) std::fprintf(f, " %g", static_cast<double>(v));
        std::fprintf(f, " %g %d %d\n", static_cast<double>(d.alpha), d.light, d.group);
    }
}
static Vec3 in_room(std::uint32_t e) {  // his feet, in the player's room
    const float at[3] = {f32(e + 0x20), f32(e + 0x24), f32(e + 0x28)};
    return room_of(overlay_world(), at);
}

static void pictures(const char* file) {
    std::FILE* f = std::fopen(file, "wb");
    if (f == nullptr) return;
    for (int k = 0; k < mx::kAttacks; k++) {
        const mx::Attack a = static_cast<mx::Attack>(k);
        const auto name = [&](const char* when) { static char t[60]; return std::snprintf(t, sizeof t, "%s_%s", mx::kAttack[k].word, when), t; };
        fresh(), s_fight = true;
        Mixer p({kWord[k]});
        p.hand[0] = Vec3{-0.25f, 1.38f, -0.46f}, p.hand[1] = Vec3{0.25f, 1.38f, -0.46f};
        const std::uint32_t e = p.foe(1, a == mx::kFire || a == mx::kIce ? 3.2f : 5);
        for (int h = 0; h < 2; h++) p.fist(h, true);
        p.step(4), p.pull(1, 1);
        const mx::Way way = mx::kAttack[k].way;
        if (way == mx::kStream) {
            p.step(1), write_scene(f, name("begins"), p, in_room(e), true);
            p.step(40), write_scene(f, name("on"), p, in_room(e), true);
            p.pull(0, 1), p.step(30), write_scene(f, name("both"), p, in_room(e), true);
            continue;
        }
        p.step(way == mx::kBolt ? 2 : 24), write_scene(f, name("hand"), p, in_room(e), true);
        if (way == mx::kCharge) p.step(70), write_scene(f, name("whole"), p, in_room(e), true);
        if (way == mx::kThrow) {
            const Vec3 from = p.hand[1];
            for (int i = 0; i < 8; i++) p.hand[1].z -= 0.055f, p.step(1);
            p.pull(1, 0), p.step(1), p.hand[1] = from;
        }
        if (way == mx::kCharge) p.pull(1, 0), p.step(1);
        const auto on_way = [&] { for (const mx::Flier& q : g_mix.flier) if (q.on()) return quest::length(q.at * 100.0f - p.palm(1)) / 100; return 0.0f; };
        for (int i = 0; i < 200 && on_way() < 1.4f; i++) p.step(1);
        write_scene(f, name("near"), p, in_room(e), true);
        for (int i = 0; i < 200 && on_way() > 0 && on_way() < 3.2f; i++) p.step(1);
        write_scene(f, name("way"), p, in_room(e), true);
        const auto burst = [&] { double t = -1; for (const auto& b : g_mix.burst) if (b.is != mx::kNoAttack) t = std::max(t, b.t); return g_test_time - t; };
        for (int i = 0; i < 200 && burst() > 0.05; i++) p.step(1);
        write_scene(f, name("burst"), p, in_room(e), true);
        p.step(9), write_scene(f, name("fades"), p, in_room(e), true);
    }
    {
        fresh(), s_fight = true;
        Body p({"thunderclap"});
        const std::uint32_t e = enemy(100, Port::me().x, Port::me().y + 400);
        p.go(Body::at(-0.42f, -0.16f, 0.34f), Body::at(0.42f, -0.16f, 0.34f), 20), p.step(4), p.go(Body::at(-0.04f, -0.16f, 0.34f), Body::at(0.04f, -0.16f, 0.34f), 9);
        for (int i = 0; i < 20 && g_mix_body.claps == 0; i++) p.step(1);
        p.step(6), write_scene(f, "clap_a", p, in_room(e), true);
        p.step(6), write_scene(f, "clap_b", p, in_room(e), true);
        p.step(9), write_scene(f, "clap_c", p, in_room(e), true);
    }
    {
        fresh(), s_fight = true;
        Body p({"stretch"});
        s_who.body = "suit";
        const std::uint32_t e = p.foe(1, 4);
        p.punch_at(1), p.step(4), write_scene(f, "stretch_half", p, in_room(e), true);
        p.step(4), write_scene(f, "stretch_out", p, in_room(e), true);
    }
    {
        fresh(), s_fight = true;
        Body p({"shield"});
        const std::uint32_t e = p.foe(1, 2);
        p.fist(0, true), p.fi.hand_grip[0].orientation = p.fi.hand_aim[0].orientation = quest::yaw_quat(-1.35f), p.hand[0] = Body::at(0.12f, -0.12f, 0.32f), p.step(20);
        write_scene(f, "shield_up", p, in_room(e), true);
        s_seen.held = 1, s_seen.life = 6, p.step(4), write_scene(f, "shield_struck", p, in_room(e), true);
        s_who.key = "captain-america", p.step(40), write_scene(f, "shield_star_up", p, in_room(e), true);
    }
    {  // the star itself: held flat before him, he looks down on it
        fresh(), s_fight = true;
        Mixer p({"disc"});
        s_who.key = "captain-america";
        const std::uint32_t e = p.foe(1, 5);
        p.hand[1] = Vec3{0.25f, 1.34f, -0.46f}, p.fist(1, true), p.step(3), p.pull(1, 1), p.step(10), write_scene(f, "disc_star_hand", p, in_room(e), true);
    }
    std::fclose(f);
}
