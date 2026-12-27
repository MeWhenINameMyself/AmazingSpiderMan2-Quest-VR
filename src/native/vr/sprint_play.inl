// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (items 97, 98) of tasm2vr.cpp: the sprint's frame (sprint.h: the walking stick, before the pad is made of it) and the ears.
SprintKeeper g_sprint;

template <class In>
void sprint_frame(In& in, const quest::FrameInfo& fi, quest::FrameInfo& fi_play, const quest::FrameInfo*& fg, double now, float dt) {
    static bool s_own = false;
    static long s_began = 0, s_eased = 0, s_let = 0, s_slips = 0;
    static double s_since = 0, s_long = 0, s_told = 0;
    static float s_top = 0, s_near = 0, s_far = 0;  // (review98: the nearest he came to a sprint without one: s all the way, how far)
    static long s_jogs = 0;
    const bool own = g_settings.sprint != 0;
    if (own != s_own) s_own = own, g_sprint.reset(), LOGI("vr: 1.0.1 sprint: %s", own ? "the port's (all the way for a moment)" : "the game's own rule");
    const bool feet = g_body_state == kMoveStanding || g_body_state == kMoveRunning;
    // (the stick is another move's, a menu's, a card's; review98: a held stick stayed full for up to 0.4 s after it was let go there too)
    const bool other = in.scene_changed || g_gliding || g_glider_rides || g_flies || g_body_state == kMoveWall || in.climbing || in.on_wall || in.menus || !in.play;
    const chars::Character* who = chars::now();
    const bool super = g_settings.powers && who != nullptr && who->can("speed") && (!speed_by_switch() || speed_on());  // 1.0.1 (items 89b, 101: the Flash's while it is switched on, else he sprints like anybody)
    static bool s_super = false;
    if (super != s_super) s_super = super, LOGI("vr: 1.0.1 speed: his super speed is %s", !super ? "off" : speed_by_switch() ? "on: 31 m/s with the stick all the way" : "his: a sprint goes to 27 m/s");
    SprintKeeper::Out o;
    const auto& k = fg->controls;
    const float x = g_settings.left_handed ? k.right_x : k.left_x, y = g_settings.left_handed ? k.right_y : k.left_y;
    const bool flash = super && speed_by_switch();  // 1.0.1 (item 101): his own way of running (speed.h Stick, climb_speed.inl)
    static speed::Stick s_stick;
    float want = 0;
    if (!flash || other) s_stick.reset();
    if (flash && !other) {
        const speed::Stick::Out f = s_stick.step(x, y, dt, feet, player_fighting(), flash_pace());
        o.on = f.on, o.began = f.began, o.ended = f.ended ? 2 : 0, o.x = f.x, o.y = f.y, want = f.want;
        if (f.on && feet) flash_past(fi, o.x, o.y, now);
        g_sprint.reset();
    } else if ((own || super) && !other) o = g_sprint.step({x, y, dt, g_body_hspeed, player_fighting() && !super, feet});
    else g_sprint.reset(), o.x = x, o.y = y;
    sprint_say({(own || super) && !other, o.on, super ? 9.0f : o.quick, flash ? want : super ? kSuperFast : 0.0f, flash});
    if (super && o.began) {
        for (int h = 0; h < 2; h++) clip(h, now, 0.55f, 0.03f, 0.10f, kFeelSwing);
        TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 speed: he is off at %.1f m/s", static_cast<double>(g_body_hspeed));
    }
    if (o.began) s_began++, s_since = now;
    if (o.ended != 0) (o.ended == 1 ? s_eased : s_let)++, s_long = std::max(s_long, now - s_since);
    if (own && !other && !o.on) s_near = std::max(s_near, g_sprint.held()), s_far = std::max(s_far, std::sqrt(x * x + y * y)), s_jogs += g_sprint.jog();
    if (std::isfinite(o.x + o.y) && (std::fabs(o.x - x) > 0.001f || std::fabs(o.y - y) > 0.001f)) {  // (the sprint's, and a jog's)
        s_slips += o.on && !flash && std::sqrt(x * x + y * y) < 0.9f * g_sprint.reach() ? 1 : 0;
        if (fg == &fi) fi_play = fi;
        (g_settings.left_handed ? fi_play.controls.right_x : fi_play.controls.left_x) = o.x;
        (g_settings.left_handed ? fi_play.controls.right_y : fi_play.controls.left_y) = o.y;
        in.fi = fg = &fi_play;
    }
    if (o.on) s_top = std::max(s_top, g_body_hspeed);
    if (now - s_told > 30 && (s_began > 0 || s_near > 0)) {  // (item 88)
        s_told = now;
        LOGI("vr: 1.0.1 sprint: %ld begun, %ld eased off, %ld let go, %ld frames of slips held, longest %.1f s, top %.1f m/s, the stick's reach %.2f, %ld ground steps answered, %ld by the super speed; "
             "in the last 30 s without a sprint: the stick at most %.2f, all the way %.2f s at most (0.45 begins one, 1.0 in a fight); %ld frames of a jog",
             s_began, s_eased, s_let, s_slips, s_long, static_cast<double>(s_top), static_cast<double>(g_sprint.reach()), sprint_steps(), sprint_fast_steps(),
             static_cast<double>(s_far), static_cast<double>(s_near), s_jogs);
        s_top = s_near = s_far = 0;
    }
}

void ears_frame() {
    static long s_frames = 0;
    static int s_was = -1;
    Ears e;
    const OwnedView ov = engine_camera_owned();
    e.on = g_settings.ear_sound != 0 && ears_fresh(ov.valid, ov.frame, g_frames);
    std::copy(ov.eye, ov.eye + 3, e.eye), std::copy(ov.forward, ov.forward + 3, e.fwd), std::copy(ov.up, ov.up + 3, e.up);
    ears_say(e);
    if (s_was != static_cast<int>(e.on)) {
        s_was = e.on;
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 sound: from now on heard from %s", e.on ? "his own head" : "the game's camera");
    }
    if (s_frames++ % 2700 == 600) LOGI("vr: 1.0.1 sound: heard from %s (%ld sound steps from his head so far)", e.on ? "his own head" : "the game's camera", ears_heard());
}
