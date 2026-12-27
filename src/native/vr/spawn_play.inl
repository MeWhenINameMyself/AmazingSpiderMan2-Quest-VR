// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 62c): the Spawn page in the game: its buttons, its line, where he looks. vr/spawn.h has the rest.
// Inside tasm2vr.cpp after people_play.inl; before the game's step of the frame.
int g_spawn_asked = 0;  // a button of the page, menu_link.h's numbers
void spawn_frame(const quest::FrameInfo& fi, const glx::Camera& cam, bool play_3d, double now) {
    static bool s_taken = false;
    static double s_look = 0, s_say = 0;
    static bool s_mission = false;
    if (!s_taken) {
        s_taken = true;
        menu::link().on_action(menu::kSpawnNow, menu::kHealNow, [](int id) { g_spawn_asked = id; });
    }
    const int asked = std::exchange(g_spawn_asked, 0);
    const spawn::State is = spawn::state();
    if (asked != 0 || (is.here + is.coming > 0 && now - s_look > 0.5)) s_look = now, s_mission = read_crimes().any_begun;
    const float per = std::max(1.0f, g_settings.world_scale);
    spawn::frame({play_3d && !g_opts_shown && !engine_camera_play_held(), s_mission, per});
    if (asked == menu::kSpawnNow) {
        spawn::Order o;
        ArmSpace hands, view;
        float look[3];
        std::snprintf(o.type, sizeof o.type, "%s", g_settings.spawn_type.c_str());
        o.count = g_settings.spawn_count, o.per_metre = per;
        o.up[0] = o.up[1] = o.up[2] = 0, o.up[g_up_axis] = g_up_sign;
        int come = 0;
        if (g_up_known && player_position(o.feet) && people_spaces(fi, cam, hands, view) && arm_world_way(view, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}), look)) {
            look[g_up_axis] = 0;
            const float l = std::sqrt(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]);
            for (int i = 0; i < 3; i++) o.at[i] = o.feet[i] + (l > 1e-3f ? look[i] / l : 0.0f) * 6.0f * per;  // six metres before him
            come = spawn::want(o);
        }
        else LOGI("vr: 1.0.1 spawn: asked for, but he stands nowhere known now (play %d, axes %d)", play_3d, g_up_known);
        char t[120];
        if (come > 0) std::snprintf(t, sizeof t, "%d on the way: close the menu.", come);
        menu::link().note(come > 0 ? t : spawn::state().why[0] != 0 ? spawn::state().why : "Not now: stand free in the city first.");
    } else if (asked == menu::kSpawnClear) {
        const int left = spawn::clear("asked for");
        char t[120];
        std::snprintf(t, sizeof t, left == 0 ? "They are gone." : "%d you still hold: gone when you let go.", left);
        LOGI("vr: 1.0.1 spawn: sent away by the button, %d still there", left);
        menu::link().note(t);
    } else if (asked == menu::kHealNow) {
        people_hold::heal(1.0f);
        LOGI("vr: 1.0.1 cheats: health filled up by the button");
        menu::link().note("Your health is full.");
    }
    // (item 88: what the cheats did; the menu says which are on)
    static double s_cheats = 0;
    const bool on[6] = {g_settings.cheat_health, g_settings.cheat_one_hit, g_settings.cheat_still, g_settings.cheat_swing, g_settings.cheat_light, g_settings.cheat_infinite};
    const bool any = on[0] || on[1] || on[2] || on[3] || on[4] || on[5];
    if (now - s_cheats > 10) {
        s_cheats = now;
        const cheats::Stats c = cheats::take_stats();
        if (any || c.full + c.kept + c.one + c.spared + c.odd > 0) {
            LOGI("vr: 1.0.1 cheats over 10 s: life filled up %ld times, %ld blows taken without harm; %ld one-hit blows, %ld left as the game has them (a boss, a mission's), %ld odd; %d stand still; "
                 "Infinite Spidey %d, super swing %d, light gravity %d (the Physics swing: %s)", c.full, c.kept, c.one, c.spared, c.odd, c.still, on[5], on[3], on[4], g_physics_on ? "on, they work" : "not now, they do nothing");
        }
    }
    if (g_opts_shown && now - s_say > 0.5) {
        constexpr const char* kSaid[6] = {"Endless health", "One hit", "Enemies stand still", "Super swing", "Light gravity", "Infinite Spidey"};
        char c[160] = "";
        for (int i = 0; i < 6; i++) {
            const std::size_t l = std::strlen(c);
            if (on[i]) std::snprintf(c + l, sizeof c - l, "%s%s", l > 0 ? ", " : "ON: ", kSaid[i]);
        }
        menu::say("cheats", any ? c : "None is on. Your save is never touched.");
        s_say = now;
        char t[160];
        if (is.why[0] != 0) std::snprintf(t, sizeof t, "%d here. %s", is.here, is.why);
        else std::snprintf(t, sizeof t, "%d here, %d on the way, %d beaten", is.here, is.coming, is.beaten);
        menu::say("spawn", t);
    }
}
