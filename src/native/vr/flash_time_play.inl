// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 101): the Flash slows the world, in the frame (vr/flash_time.h has the rules, own_time.h leaves him his own speed,
// spidey_sense.cpp world_slow_step slows the game). Inside tasm2vr.cpp after speed_play.inl; flash_time_frame runs after speed_frame, before the
// game's step. For everybody else nothing of it runs.
struct FlashTimePlay {
    flash_time::Slow slow;
    int speed = 16;       // percent, as he began it
    double began = 0;
    // the log
    long begun = 0, by_him = 0, refused = 0, empty = 0;
    double log_at = 0;
    float ran = 0;
} g_ft;
bool world_slowed() { return g_ft.slow.on(); }

void flash_time_frame(JNIEnv* env, const MotionInput& in, double now, float dt) {
    using namespace flash_time;
    FlashTimePlay& p = g_ft;
    const bool has = ability_turn_has();
    if (!has && !p.slow.on() && !world_slow_on()) {
        own_time_say(0);
        return;
    }
    float health = 0;
    std::uint32_t owner = 0;
    In i;
    i.world.option = g_settings.flash_time && g_settings.ability_press, i.world.his = has;
    i.world.play = in.play && !in.menus, i.world.menu = in.menus || g_opts_shown;
    i.world.player = player_object(), i.world.dead = player_health(health, owner) && !(health > 0);
    i.click = g_ab.turned, i.answer = world_slow_answer();
    i.length = g_settings.flash_time_length, i.rest = g_settings.flash_time_rest, i.now = now, i.dt = dt;
    const Out o = p.slow.step(i);
    if (o.ask) p.speed = speed_of(g_settings.flash_time_speed);
    world_slow_say(p.speed, o.ask, o.hold);
    own_time_say(p.slow.on() || world_slow_on() ? p.speed : 0, kEase, i.world.play && !i.world.menu);
    const auto both = [&](float amp, float hold, float fade, double after = 0) {
        for (int h = 0; h < 2; h++) clip(h, now + after, amp, hold, fade, kFeelSwing);
    };
    switch (o.say) {
        case kBegan:
            p.begun++, p.began = now;
            both(0.7f, 0.05f, 0.22f), both(0.3f, 0.02f, 0.30f, 0.20);
            port_sound(env, "time_slow", 0.85f);
            LOGI("vr: 1.0.1 slowed world ON (%ld): the world at %d%%, he at his own speed; %s; he goes %.1f m/s, super speed %s", p.begun, p.speed,
                 i.length > 0 ? "" : "until he ends it", static_cast<double>(g_body_hspeed), speed_on() ? "on" : "off");
            break;
        case kOver:
            if (o.why == ability::kHe) p.by_him++;
            both(0.45f, 0.02f, 0.12f);
            port_sound(env, "time_back", o.why == ability::kHe || o.why == ability::kTime ? 0.8f : 0.45f);
            LOGI("vr: 1.0.1 slowed world OFF after %.1f s: %s; %.1f of %d s left", static_cast<double>(o.ran), ability::said(o.why), static_cast<double>(p.slow.left()), i.length);
            break;
        case kGameHas:
            p.refused++;
            both(0.25f, 0.02f, 0.05f);
            LOGI("vr: 1.0.1 slowed world: not now: the game did not take it (its own slow motion runs: %d%% of its speed)", static_cast<int>(spidey_game_time_scale() * 100));
            break;
        case kEmpty:
            p.empty++;
            both(0.25f, 0.02f, 0.05f), both(0.25f, 0.02f, 0.05f, 0.12);
            LOGI("vr: 1.0.1 slowed world: not yet: %.1f s of it are back, %.0f are needed", static_cast<double>(p.slow.left()), static_cast<double>(kLeast));
            break;
        case kSoonOver: both(0.18f, 0.02f, 0.05f), both(0.18f, 0.02f, 0.05f, 0.25); break;
        case kFull: both(0.15f, 0.02f, 0.04f); break;
        case kNothing: break;
    }
    if (p.slow.runs()) p.ran += dt;
    if (now - p.log_at >= 10.0) {  // (rule 88)
        const OwnTimeTold t = own_time_told();
        if (p.log_at > 0 && p.ran > 0) {
            const long n = std::max(1L, t.slowed);
            LOGI("vr: 1.0.1 slowed world, these 10 s: %.1f s of it at %d%% (the game's clock says %.0f%%); his steps %ld, with his own ms %ld (%.1f ms each, the world's %.1f)%s; his clips at %.2f times the game's, set %ld times%s; "
                 "begun again after the game's own %ld", static_cast<double>(p.ran), p.speed, static_cast<double>(spidey_game_time_scale() * 100), t.steps, t.slowed, static_cast<double>(t.his_ms) / n, static_cast<double>(t.game_ms) / n,
                 t.by_percent > 0 ? "; BY HIS PERCENT (the update's hook does not run)" : t.slowed == 0 ? " (WRONG: HE IS AS SLOW AS THE WORLD)" : "; by his update", static_cast<double>(t.clip), t.clips,
                 t.works ? "" : " (their speed cannot be set in this game)", world_slow_again());
        }
        if (p.log_at > 0 && p.refused + p.empty > 0) LOGI("vr: 1.0.1 slowed world, these 10 s: %ld clicks with the game's own slow motion on, %ld too early", p.refused, p.empty);
        p.refused = p.empty = 0, p.ran = 0, p.log_at = now;
    }
}
