// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 101): the Flash's super speed in the frame (vr/speed.h has the rules). Inside tasm2vr.cpp after glider_play.inl,
// before sprint_play.inl, which runs him. His ability press begins it and ends it; a scene, a load, his end, somebody else end it too, each
// with a pulse, a sound and a line that says why.
Vec3 glider_up();  // (glider_fight.inl)
int glider_around(const Vec3& at, float reach, glider_arms::Body* out, int most, float per);
struct SpeedPlay {
    ability::Lasting on;
    // the log
    long begun = 0;
    float top = 0;
    double ran = 0;
    // the way round people
    Vec3 who[24];
    int many = 0;
    double look_at = -10;
    float turn = 0;
    long slipped = 0;
    double log_at = 0;
} g_sp;
bool speed_on() { return g_sp.on.on(); }
// He slips past whoever stands in his way (speed.h past): the stick `x`, `y` the game gets, turned a little. In a fight his enemies are who he
// goes for: only passers-by count then.
void flash_past(const quest::FrameInfo& fi, float& x, float& y, double now) {
    SpeedPlay& p = g_sp;
    const ArmSpace& a = g_arm_space;
    if (!a.valid || !a.player_ok || !fi.views_valid || !g_up_known) return;
    const float yaw = quest::tracking_yaw(fi.head.orientation), per = std::max(1.0f, g_settings.world_scale);
    const Vec3 f{-std::sin(yaw), 0, -std::cos(yaw)}, r{std::cos(yaw), 0, -std::sin(yaw)};
    float w[3];
    if (!arm_world_way(a, r * x + f * y, w)) return;
    const Vec3 up = glider_up(), way{w[0], w[1], w[2]}, left = glide::cross3(up, way), at = Vec3{a.player[0], a.player[1], a.player[2]} * (1 / per);
    if (now >= p.look_at) {
        p.look_at = now + 0.04;
        glider_arms::Body who[24];
        const int n = glider_around(at, 18.0f, who, 24, per);
        const bool fight = player_fighting();
        p.many = 0;
        for (int i = 0; i < n; i++) {
            if (fight && !who[i].civilian) continue;
            const Vec3 d = who[i].foot - at;
            if (std::fabs(glide::dot3(d, up)) < 2.0f) p.who[p.many++] = d;
        }
    }
    speed::Someone s[24];
    for (int i = 0; i < p.many; i++) s[i] = {glide::dot3(p.who[i], way), glide::dot3(p.who[i], left)};
    const float to = speed::past(s, p.many, g_body_hspeed);
    if (to != 0 && p.turn == 0) p.slipped++;
    p.turn += std::clamp(to - p.turn, -0.06f, 0.06f);
    if (std::fabs(p.turn) < 0.001f) return;
    const float c = std::cos(p.turn), sn = std::sin(p.turn), x0 = x;
    x = x0 * c - y * sn, y = x0 * sn + y * c;
}
// Whose super speed is his ability: on and off by the click, off with the option. (Somebody whom the player gave the power `speed` on the page Powers
// runs that fast by sprinting: sprint_play.inl.)
bool speed_by_switch() { return g_ab.has == ability::kSpeed; }

void flash_hints(const MotionInput& in, double now) {
    if (!(speed_by_switch() && g_ab.his && in.play && !in.menus && g_settings.hints)) return;
    const bool left = g_settings.left_handed;
    if (left) g_menu.hint("hint_flash_speed_left_handed_101", "The Flash (left-handed): click the right stick, short, and you run faster than anybody. Click it again and you run as the others do.", now, true);
    else g_menu.hint("hint_flash_speed_101", "The Flash: click the left stick, short, and you run faster than anybody. Click it again and you run as the others do.", now, true);
    if (!ability_turn_has()) return;
    if (left) g_menu.hint("hint_flash_time_left_handed_101", "The Flash (left-handed): click the left stick, short: the world slows down and you do not. Click it again and it is back.", now, true);
    else g_menu.hint("hint_flash_time_101", "The Flash: click the right stick, short: the world slows down and you do not. Click it again and it is back.", now, true);
}

void speed_frame(JNIEnv* env, const MotionInput& in, double now, float dt) {
    SpeedPlay& p = g_sp;
    flash_hints(in, now);
    float health = 0;
    std::uint32_t owner = 0;
    ability::World w;
    w.option = g_settings.ability_press, w.his = speed_by_switch() && g_ab.his, w.play = in.play && !in.menus, w.menu = in.menus || g_opts_shown;
    w.player = player_object(), w.dead = player_health(health, owner) && !(health > 0);
    ability::End end = p.on.step(w, now);
    if (g_ab.pressed == ability::kSpeed && end == ability::kStill) {
        if (p.on.on()) p.on.end(), end = ability::kHe;
        else {
            p.on.begin(now, w.player), p.begun++, p.top = 0, p.ran = 0;
            for (int h = 0; h < 2; h++) clip(h, now, 0.8f, 0.04f, 0.14f, kFeelSwing), clip(h, now + 0.13, 0.35f, 0.02f, 0.10f, kFeelSwing);
            port_sound(env, "speed_on", 0.8f);
            LOGI("vr: 1.0.1 speed: super speed ON (%ld); he goes %.1f m/s", p.begun, static_cast<double>(g_body_hspeed));
        }
    }
    if (end != ability::kStill) {
        for (int h = 0; h < 2; h++) clip(h, now, 0.4f, 0.02f, 0.10f, kFeelSwing);
        port_sound(env, "speed_off", end == ability::kHe ? 0.7f : 0.45f);
        LOGI("vr: 1.0.1 speed: super speed OFF after %.1f s: %s; he ran %.1f s of it, %.1f m/s at most", now - p.on.since(), ability::said(end), p.ran, static_cast<double>(p.top));
    }
    if (now - p.log_at >= 10.0) {  // (rule 88)
        const FlashTold t = flash_run_told();
        if (p.log_at > 0 && (p.on.on() || t.hops + t.ups > 0)) {
            LOGI("vr: 1.0.1 speed, these 10 s: %.1f m/s at most; hopped over %ld things (the highest %.2f m), up walls %ld times, over the top %ld, round a ledge %ld, off a wall by the stick let go %ld, stopped by something %ld; "
                 "past people %ld times, round posts %ld; %ld looks ahead, %ld of them blind; his legs at %.2f times their speed", static_cast<double>(t.top_speed), t.hops, static_cast<double>(t.hop_high), t.ups, t.tops, t.ledges, t.loose,
                 t.stuck, p.slipped, t.rounds, t.looks, t.blind, static_cast<double>(own_clip_legs()));
        }
        p.slipped = 0, p.log_at = now;
    }
    if (p.on.on()) p.top = std::max(p.top, g_body_hspeed), p.ran += g_body_hspeed > 8 ? static_cast<double>(dt) : 0.0;
}
