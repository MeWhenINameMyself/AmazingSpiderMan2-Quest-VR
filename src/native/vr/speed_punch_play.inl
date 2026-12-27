// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 101, 103): the lightning of the Flash's blows in the frame (vr/speed_punch.h has the rules). Inside tasm2vr.cpp after
// speed_fx_play.inl (its shapes, its option: flash_fx Off is none of this). Where his fist touched (g_combat_contact), or on whom the game says
// his blow landed; sound from there, a small crackle in that hand after the thump. For everybody else nothing is asked.
struct SpeedPunchPlay {
    speed_punch::Blows blows;
    int crackle[speed_fx::kShapes] = {-1, -1, -1, -1}, bolt[speed_fx::kShapes] = {-1, -1, -1, -1};
    long hits_seen = -1;
    bool on = false;
    // the log (rule 88)
    double log_at = 0;
    long touched = 0, by_game = 0, known = 0, no_place = 0, drawn = 0, no_room = 0, ticks = 0;
} g_punch;

void speed_punch_draw(JNIEnv* env, const WorldFromRoom& w, const quest::FrameInfo& fi, bool play, double now) {
    using namespace speed_punch;
    SpeedPunchPlay& p = g_punch;
    if (!(play && w.valid && speed_by_switch() && g_settings.flash_fx > 0)) {
        if (p.on) p.blows.clear(), p.on = false, p.hits_seen = -1;
        return;
    }
    p.on = true;
    if (p.bolt[0] < 0) for (int i = 0; i < speed_fx::kShapes; i++) p.crackle[i] = g_props.view.add(speed_fx_model::crackle(i)), p.bolt[i] = g_props.view.add(speed_fx_model::stroke(i));
    const float per = 1 / std::max(1.0f, w.scale);
    const bool fast = speed_on();
    const Vec3 eye = fi.head.position;
    const auto world = [&](const Vec3& r) {
        float q[3];
        world_of(w, r, q);
        return Vec3{q[0], q[1], q[2]} * per;
    };
    const auto room = [&](const Vec3& m) {
        const float q[3] = {m.x / per, m.y / per, m.z / per};
        return room_of(w, q);
    };
    // ---- his wrists: a bolt goes from there into the place struck
    float a[12][3], b[12][3], r[12];
    Vec3 wrist[2];
    bool has[2] = {false, false};
    const auto wrists = [&] {
        const int limbs = g_first_person ? glx::skin::body_limbs(a, b, r, 12) : 0;
        for (int h = 0; h < 2; h++) {
            ArmJoints j;
            if (limbs > 5) wrist[h] = room_of(w, b[2 + h]), has[h] = true;
            else if (!g_first_person && player_arm_joints(h, j)) wrist[h] = room_of(w, j.wrist), has[h] = true;
        }
    };
    // ---- a blow that landed: once
    const auto land = [&](int h, const Vec3& at_room, const Vec3& out_room, bool touched) {
        const Vec3 at = world(at_room), out = world(at_room + out_room) - at;
        if (!p.blows.landed(h, at, out, touched, fast, now)) {
            p.known++;
            return;
        }
        (touched ? p.touched : p.by_game)++;
        const float place[3] = {at.x / per, at.y / per, at.z / per};
        powers_sound(env, "spark_hit", fast ? 0.75f : 0.45f, place);
    };
    for (int h = 0; h < 2 && g_first_person; h++) {
        const CombatContact& k = g_combat_contact[h];
        if (!k.on) continue;
        land(h, k.point, quest::length(k.normal) > 0.5f ? k.normal : eye - k.point, true);
    }
    long hits = 0;
    const int struck = hit_enemy_last(hits);
    if (p.hits_seen >= 0 && hits != p.hits_seen) {
        people_hold::Trunk t;
        if (people_hold::trunk(struck, t)) {
            float at[3];
            for (int i = 0; i < 3; i++) at[i] = 0.35f * t.hips[i] + 0.65f * t.neck[i];
            const Vec3 place = room_of(w, at);
            wrists();
            const int h = has[0] && (!has[1] || quest::length(wrist[0] - place) < quest::length(wrist[1] - place)) ? 0 : 1;
            Vec3 way = (has[h] ? wrist[h] : eye) - place;
            const float l = quest::length(way);
            if (l > 1e-3f) way = way * (1 / l), land(h, place + way * std::min(0.15f, 0.5f * l), way, false);  // (the chest's skin, not its middle)
        } else {
            p.no_place++;
        }
    }
    p.hits_seen = hits;
    // ---- to be seen
    const float warm[3] = {1.0f, 0.62f, 0.16f}, pale[3] = {1.0f, 0.86f, 0.46f};
    const auto put = [&](int mesh, const speed_fx::Seen& s, float across, const float* tint) {
        const bool ok = powers_stroke(mesh, s.from, s.to, s.turn, across, tint, std::min(1.0f, s.alpha), 300);
        if (ok) g_props.list[g_props.n - 1].over = true;
        p.drawn += ok, p.no_room += !ok && g_props.n >= PropsView::kMost;
    };
    bool asked = false;
    for (int i = 0; i < Blows::kMost; i++) {
        const Blow& k = p.blows.blow(i);
        const float alpha = Blows::light(g_settings.flash_fx, k, now);
        if (k.hand < 0 || !(alpha > 0.01f)) continue;
        const Vec3 at = room(k.at), out = room(k.at + k.out) - at;
        put(p.crackle[k.shape], {at + out * 0.02f, at + out * 1.02f, alpha, k.turn, k.shape}, k.strong > 0.9f ? 0.75f : 0.5f, warm);
        for (int j = 0; j < bolts(g_settings.flash_fx, k.strong > 0.9f); j++) {
            speed_fx::Seen s = Blows::bolt(k, j, alpha);
            s.from = room(s.from), s.to = room(s.to);
            put(p.bolt[s.shape], s, 0.8f, (j & 1) != 0 ? warm : pale);
        }
        if (!asked) wrists(), asked = true;
        if (has[k.hand] && quest::length(wrist[k.hand] - at) < 0.9f) put(p.bolt[(k.shape + 2) % speed_fx::kShapes], {wrist[k.hand], at, alpha, k.turn, 0}, 0.8f, pale);  // (his hand away: it breaks)
    }
    for (int h = 0; h < 2; h++) {
        const float f = p.blows.tick(h, now);
        if (f > 0) clip(h, now, f, 0.012f, 0.03f, kFeelCombat), p.ticks++;
    }
    if (now - p.log_at >= 10.0) {
        if (p.log_at > 0 && p.touched + p.by_game + p.known + p.no_place > 0)
            LOGI("vr: 1.0.1 lightning of his blows (super speed %s), these 10 s: %ld where his fist touched, %ld by the game's word, %ld known already, %ld on nobody known; %ld lights drawn, no room for %ld, %ld crackles in his hands%s",
                 fast ? "on" : "off", p.touched, p.by_game, p.known, p.no_place, p.drawn, p.no_room, p.ticks, p.touched + p.by_game > 0 && p.drawn == 0 ? " (WRONG: nothing was drawn)" : "");
        p.log_at = now, p.touched = p.by_game = p.known = p.no_place = p.drawn = p.no_room = p.ticks = 0;
    }
}
