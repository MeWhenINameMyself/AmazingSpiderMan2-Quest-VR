// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 79, C4): the comic effects (option comic_effects: 0 Off, 1 those whose row has the word `comic`, 2 everyone):
// his body in the few flat tones of a printed page with deep ink in its shadows (gl/gl_layer.h set_comic), a burst where a blow lands, streaks
// behind a fast hand in a fight. To be seen only: no blow is another for it. Inside powers_play.inl.
struct ComicGlue {
    struct Burst { double at = -100; float place[3] = {}, size = 0, turn = 0; } burst[6];
    struct Arm { Vec3 was[12]; double at[12] = {}; int n = 0; } arm[2];
    int next = 0, mesh[3] = {-1, -1, -1};
    long hits_seen = -1;
    double touch_at = -10;
    bool on = false;
    int said = -1;
    // ---- rule 88
    double log_at = -10;
    long bursts = 0, by_touch = 0, by_game = 0, streaks = 0, draws = 0, frames = 0;
} g_comic;

bool comic_wanted() { return g_settings.comic_effects == 2 || (g_settings.comic_effects == 1 && powers_can(chars::now(), "comic")); }
void comic_burst(const float at[3], float size, double now) {
    ComicGlue& c = g_comic;
    if (!c.on) return;
    ComicGlue::Burst& b = c.burst[c.next];
    c.next = (c.next + 1) % 6;
    b.at = now, b.size = size, b.turn = 6.2831853f * powers_model::dice(static_cast<int>(c.bursts % 9973) + 300);
    std::copy(at, at + 3, b.place);
    c.bursts++;
}
void comic_log(double now) {
    ComicGlue& c = g_comic;
    const int said = g_settings.comic_effects * 2 + (c.on ? 1 : 0);
    if (said != c.said) {
        c.said = said, c.log_at = now, c.frames = c.draws = 0;
        TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 comic effects: set: %s; for him now: %s", g_settings.comic_effects == 0 ? "Off" : g_settings.comic_effects == 1 ? "those made for it" : "everyone", c.on ? "on" : "off");
    }
    if (now - c.log_at < 10.0) return;
    c.log_at = now;
    if (c.on)
        LOGI("vr: 1.0.1 comic effects, these 10 s: his body in flat tones in %ld draws, bursts %ld (%ld where a fist touched, %ld by the game's blow), streaks in %ld frames", c.draws, c.bursts, c.by_touch, c.by_game, c.streaks);
    if (c.on && c.frames > 200 && c.draws == 0) TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 comic effects: WRONG: on, and none of his draws had it in %ld frames", c.frames);
    c.bursts = c.by_touch = c.by_game = c.streaks = c.draws = c.frames = 0;
}
// Once a frame, between props_begin and the props' drawing: `w` as powers_draw; `seen`: this frame is the eyes' own (not the selfie's: his
// look stays, nothing of the port's is drawn).
void comic_draw(const WorldFromRoom& w, const quest::FrameInfo& fi, bool play, bool seen, double now) {
    ComicGlue& c = g_comic;
    const bool on = play && comic_wanted();
    if (on != c.on) {
        c.on = on, glx::set_comic(on);
        c.arm[0].n = c.arm[1].n = 0;
    }
    c.draws += glx::take_comic_draws(), c.frames++;
    comic_log(now);
    long hits = 0;
    const int struck = hit_enemy_last(hits);
    const bool landed = c.hits_seen >= 0 && hits != c.hits_seen;
    c.hits_seen = hits;
    if (!on || !seen || !w.valid) return;
    if (c.mesh[0] < 0) c.mesh[0] = g_props.view.add(powers_model::burst(0)), c.mesh[1] = g_props.view.add(powers_model::burst(1)), c.mesh[2] = g_props.view.add(powers_model::streak());
    float tint[3], at[3];
    const float plain[3] = {1, 1, 1};
    powers_colour(tint);
    // ---- the bursts: where his fist touched, or on whom the game's own blow landed
    bool touched = false;
    for (int h = 0; h < 2; h++) {
        const CombatContact& k = g_combat_contact[h];
        if (!g_first_person || !k.on) continue;
        world_of(w, k.point, at);
        comic_burst(at, powers::burst_size(k.speed), now), c.by_touch++, touched = true;
    }
    if (touched) c.touch_at = now;
    people_hold::Trunk t;
    if (landed && now - c.touch_at > 0.25 && people_hold::trunk(struck, t)) {
        for (int i = 0; i < 3; i++) at[i] = 0.35f * t.hips[i] + 0.65f * t.neck[i];
        comic_burst(at, powers::burst_size(2.6f) * (g_first_person ? 1.0f : 1.7f), now), c.by_game++;
    }
    const Vec3 eye = fi.head.position;
    for (int i = 0; i < 6; i++) {
        const ComicGlue::Burst& b = c.burst[i];
        const double age = now - b.at;
        if (age < 0 || age > powers::kBurstFor) continue;
        const Vec3 place = room_of(w, b.place), to = eye - place;
        const float far = quest::length(to);
        if (far < 0.05f) continue;
        const Vec3 way = to * (1.0f / far), from = place + way * std::min(0.06f, 0.3f * far);
        const float size = b.size * powers::burst_grown(age), alpha = std::clamp(static_cast<float>((powers::kBurstFor - age) / 0.07), 0.0f, 1.0f);
        powers_stroke(c.mesh[0], from, from + way, b.turn, size, plain, alpha, 90 + i, false);
        powers_stroke(c.mesh[1], from, from + way, b.turn, size, tint, alpha, 90 + i, false);
    }
    // ---- the streaks behind his hands, in a fight
    float me[3];
    const bool placed = g_first_person || player_position(me);
    for (int h = 0; h < 2; h++) {
        ComicGlue::Arm& a = c.arm[h];
        ArmJoints arm;
        const bool has = (g_claims_here & claims::kFight) != 0 && (g_first_person ? fi.hand_valid[h] : placed && player_arm_joints(h, arm));
        if (!has) {
            a.n = 0;
            continue;
        }
        // (in third person beside him, as he runs: the world's way from him to his wrist)
        const Vec3 now_at = g_first_person ? fi.hand_grip[h].position : Vec3{arm.wrist[0] - me[0], arm.wrist[1] - me[1], arm.wrist[2] - me[2]};
        for (int i = std::min(a.n, 11); i > 0; i--) a.was[i] = a.was[i - 1], a.at[i] = a.at[i - 1];
        a.was[0] = now_at, a.at[0] = now, a.n = std::min(a.n + 1, 12);
        int k = 0;
        while (k + 1 < a.n && now - a.at[k] < powers::kStreakBack) k++;
        const double dt = now - a.at[k];
        const float per = g_first_person ? 1.0f : std::max(1.0f, w.scale), way = quest::length(now_at - a.was[k]) / per;
        if (dt < 0.03 || dt > 0.3) continue;
        const float fast = way / static_cast<float>(dt), alpha = powers::streak_alpha(fast);
        if (alpha <= 0) continue;
        const auto put = [&](const Vec3& v) {
            if (g_first_person) return v;
            const float p[3] = {me[0] + v.x, me[1] + v.y, me[2] + v.z};
            return room_of(w, p);
        };
        const Vec3 from = put(now_at), back = put(a.was[k]) - from;
        powers_stroke(c.mesh[2], from + back * 0.12f, from + back * 1.25f, 1.3f * static_cast<float>(h), 1.0f, tint, alpha, 96 + h, false);
        c.streaks++;
    }
}
